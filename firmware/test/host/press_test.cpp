// Host test for press.h: the decisions of the `press` command.
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/press.h"
#include <cstdio>
#include <cassert>

using namespace press;
static constexpr int64_t L1 = LINE_FALL_MAX_1CUP_US;

static QTrace pulse(int64_t rise, int64_t fall) {
  QTrace q;
  if (rise >= 0) q.feed(true, rise);
  if (fall >= 0) q.feed(false, fall);
  return q;
}
static QTrace gateFrom0(int64_t fall) {   // checked high before the triggers
  QTrace g;
  g.feed(true, 0);
  if (fall >= 0) g.feed(false, fall);
  return g;
}

int main() {
  const QTrace quiet[2] = {};
  QTrace good[2] = { pulse(10, 219600), pulse(20, 226800) };
  QTrace gate = gateFrom0(-1);              // disarmed by firmware, never fell by itself
  QTrace line = pulse(3000, 219700);        // the lever line read high, fell with the first relay
  QTrace dark;                              // the lever line never moved

  // 1. A clean press, seen and not seen.
  assert(judge(good, gate, quiet, line, false, false, false, L1) == Verdict::PRESSED);
  assert(judge(good, gate, quiet, dark, false, false, false, L1) == Verdict::NOT_SEEN);
  assert(!isFault(Verdict::PRESSED) && !isFault(Verdict::NOT_SEEN));
  printf("1. a clean press: PRESSED / NOT SEEN OK\n");

  // 2. The backstop and a held pulse beat everything else.
  assert(judge(good, gate, quiet, line, false, true, false, L1) == Verdict::BACKSTOP);
  assert(judge(good, gate, quiet, line, true, false, false, L1) == Verdict::HELD);
  {
    QTrace d[2] = { pulse(10, 219600), pulse(20, -1) };   // one never fell, cap not flagged
    assert(judge(d, gate, quiet, line, false, false, false, L1) == Verdict::HELD);
  }
  printf("2. backstop and held OK\n");

  // 3. A channel that did not fire, or fired late.
  {
    QTrace d[2] = { pulse(10, 219600), QTrace() };
    assert(judge(d, gate, quiet, dark, false, false, false, L1) == Verdict::NO_RISE);
    QTrace late[2] = { pulse(10, 219600), pulse(RISE_MAX_US + 1, 226000) };
    assert(judge(late, gate, quiet, line, false, false, false, L1) == Verdict::NO_RISE);
  }
  printf("3. no rise OK\n");

  // 4. The other line moved: a bridge or a cross-fire.
  {
    QTrace o[2] = { QTrace(), pulse(5, 100000) };
    assert(judge(good, gate, o, line, false, false, false, L1) == Verdict::OTHER_MOVED);
  }
  printf("4. other line moved OK\n");

  // 5. Retriggered: a second pulse on a fired channel.
  {
    QTrace d[2] = { pulse(10, 219600), pulse(20, 226800) };
    d[0].feed(true, 230000); d[0].feed(false, 231000);
    assert(judge(d, gate, quiet, line, false, false, false, L1) == Verdict::RETRIGGERED);
  }
  printf("5. retriggered OK\n");

  // 6. The gate ended first or with a drive pulse: never a good press.
  {
    QTrace early = gateFrom0(200000);
    assert(judge(good, early, quiet, line, false, false, false, L1) == Verdict::ENDED_WITH_GATE);
    QTrace with = gateFrom0(226800 + GATE_END_TOLERANCE_US);
    assert(judge(good, with, quiet, line, false, false, false, L1) == Verdict::ENDED_WITH_GATE);
    QTrace after = gateFrom0(325000);
    assert(judge(good, after, quiet, line, false, false, false, L1) == Verdict::PRESSED);
  }
  printf("6. gate ordering OK\n");

  // 7. The width window, at its edges.
  {
    QTrace s[2] = { pulse(0, WIDTH_MIN_US - 1), pulse(0, 220000) };
    // The lever line falls with the first relay to open.
    assert(judge(s, gate, quiet, pulse(3000, WIDTH_MIN_US + 100), false, false, false, L1) == Verdict::TOO_SHORT);
    QTrace l[2] = { pulse(0, 220000), pulse(0, WIDTH_MAX_US + 1) };
    assert(judge(l, gate, quiet, line, false, false, false, L1) == Verdict::TOO_LONG);
    QTrace e[2] = { pulse(0, WIDTH_MIN_US), pulse(0, WIDTH_MAX_US) };
    assert(judge(e, gate, quiet, pulse(3000, WIDTH_MIN_US + 100), false, false, false, L1) == Verdict::PRESSED);
  }
  printf("7. width window OK\n");

  // 8. The window sits inside the measured spread and under the gate.
  static_assert(WIDTH_MIN_US < 219000 && WIDTH_MAX_US > 227000, "measured widths inside");
  static_assert(WIDTH_MAX_US < 320900, "drive must end before the gate's shortest pulse");
  static_assert(SAMPLE_CAP_US < (int64_t)BACKSTOP_US, "firmware gives up before the backstop");
  static_assert(BACKSTOP_US > 500000 && BACKSTOP_US < 2000000, "backstop between gate cap and reprogram");
  printf("8. limits ordered OK\n");

  // 9. The guard: minimum gap, fault latch, nothing until reboot.
  {
    Guard g;
    assert(g.refusal(0) == nullptr);
    g.noteFired(1000);
    assert(g.refusal(1000 + MIN_GAP_MS - 1) != nullptr);
    assert(g.refusal(1000 + MIN_GAP_MS) == nullptr);
    g.noteResult(Verdict::NOT_SEEN);
    g.noteResult(Verdict::PRESSED);
    assert(!g.fault && g.refusal(10000) == nullptr);
    g.noteResult(Verdict::TOO_SHORT);
    g.noteResult(Verdict::HELD);              // the first fault stays the one reported
    assert(g.fault && g.fault_verdict == Verdict::TOO_SHORT);
    assert(g.refusal(1000000) != nullptr);
    // millis() wrap: a press just before the wrap still blocks just after it.
    Guard w;
    w.noteFired(0xFFFFFF00u);
    assert(w.refusal(0x00000010u) != nullptr);
  }
  printf("9. guard OK\n");

  // 10. The lever line against the relays: a shorted relay is caught.
  {
    // Rose before both relays were driven: one relay alone closed the line.
    QTrace early = pulse(15, 219700);
    assert(judge(good, gate, quiet, early, false, false, false, L1) == Verdict::LINE_EARLY);
    QTrace d[2] = { pulse(10, 300), QTrace() };        // one channel never fired, the line rose anyway
    assert(judge(d, gate, quiet, pulse(100, 400), false, false, false, L1) == Verdict::LINE_EARLY);
    // Still high at the end: a relay did not open.
    QTrace still; still.feed(true, 3000);
    assert(judge(good, gate, quiet, still, false, false, false, L1) == Verdict::LINE_HELD);
    // Fell only after the LATER relay (226.8 ms, plus the line's own 4.3 ms
    // delay measured on 1Cup): the earlier one is shorted.
    assert(judge(good, gate, quiet, pulse(3000, 226800 + 4300), false, false, false, L1) == Verdict::LINE_HELD);
    // Fell just inside the bound after the earlier relay: fine.
    assert(judge(good, gate, quiet, pulse(3000, 219600 + L1), false, false, false, L1) == Verdict::PRESSED);
    // The line checks come before held and the width window.
    assert(judge(good, gate, quiet, still, true, false, false, L1) == Verdict::LINE_HELD);
    // Bounce on the way up, then a clean fall: judged by the first rise and fall.
    QTrace b; b.feed(true, 3000); b.feed(false, 3100); b.feed(true, 3200); b.feed(false, 219800);
    assert(judge(good, gate, quiet, b, false, false, false, L1) == Verdict::PRESSED);
    assert(isFault(Verdict::LINE_EARLY) && isFault(Verdict::LINE_HELD));
  }
  printf("10. lever line vs relays OK\n");

  // 11. Another lever line high during the press.
  assert(judge(good, gate, quiet, line, false, false, true, L1) == Verdict::OTHER_LEVER);
  assert(judge(good, gate, quiet, line, true, false, true, L1) == Verdict::OTHER_LEVER);
  printf("11. other lever OK\n");

  // 12. Fault precedence: other line moved beats retriggered and the gate.
  {
    QTrace re[2] = { pulse(10, 219600), pulse(20, 226800) };
    re[0].feed(true, 230000); re[0].feed(false, 231000);
    QTrace o[2] = { pulse(5, 100), QTrace() };
    assert(judge(re, gateFrom0(200000), o, line, false, false, false, L1) == Verdict::OTHER_MOVED);
  }
  printf("12. precedence OK\n");

  // 13. The guard after a millis() wrap: the gap holds, then clears.
  {
    Guard g;
    g.noteFired(0xFFFFFF00u);
    assert(g.refusal(0x00000100u) != nullptr);              // 512 ms later
    assert(g.refusal(0xFFFFFF00u + MIN_GAP_MS) == nullptr);  // wraps to 2744
  }
  printf("13. guard across a wrap OK\n");

  // 14. The per-line limits against the presses measured on the machine.
  {
    // 1Cup, 2026-12-15: relays open at 219.6 / 227.5 ms, the line falls at
    // 224.0 ms. Sound with the 1Cup limit; a shorted first relay (the line
    // falls 4.4 ms after the second) is caught.
    QTrace c1[2] = { pulse(65, 219607), pulse(65, 227457) };
    assert(judge(c1, gate, quiet, pulse(402, 224013), false, false, false, L1) == Verdict::PRESSED);
    // Press 3, the smallest 1Cup gap (7.25 ms), with a shorted first relay.
    QTrace c3[2] = { pulse(66, 219428), pulse(66, 226678) };
    assert(judge(c3, gate, quiet, pulse(392, 226678 + 4235), false, false, false, L1) == Verdict::LINE_HELD);
    // 2Cup: relays open at 220.7 / 223.4 ms, the line falls at 223.9 ms.
    QTrace c2[2] = { pulse(65, 220691), pulse(65, 223410) };
    const int64_t L2 = LINE_FALL_MAX_2CUP_US;
    assert(judge(c2, gate, quiet, pulse(640, 223893), false, false, false, L2) == Verdict::PRESSED);
    assert(judge(c2, gate, quiet, pulse(640, 223410 + 3200), false, false, false, L2) == Verdict::LINE_HELD);
    static_assert(LINE_FALL_MAX_1CUP_US > 4406 && LINE_FALL_MAX_1CUP_US < 7250 + 4235, "1Cup limit between sound and shorted");
    static_assert(LINE_FALL_MAX_2CUP_US > 3216 && LINE_FALL_MAX_2CUP_US < 2454 + 3202, "2Cup limit between sound and shorted");
  }
  printf("14. per-line limits vs measured presses OK\n");

  // 15. Which limit for which line, and why per line: a 2Cup shorted press
  // passes under the 1Cup limit.
  {
    assert(lineFallMaxUs(true) == LINE_FALL_MAX_1CUP_US);
    assert(lineFallMaxUs(false) == LINE_FALL_MAX_2CUP_US);
    QTrace c2[2] = { pulse(65, 220691), pulse(65, 223410) };
    assert(judge(c2, gate, quiet, pulse(640, 223410 + 3200), false, false, false, lineFallMaxUs(true)) == Verdict::PRESSED);
    assert(judge(c2, gate, quiet, pulse(640, 223410 + 3200), false, false, false, lineFallMaxUs(false)) == Verdict::LINE_HELD);
  }
  printf("15. limit per line OK\n");

  // 16. The per-press check report: gap, delay, and when it is inconclusive.
  {
    QTrace c1[2] = { pulse(65, 219607), pulse(65, 227457) };
    LineCheck a = lineCheck(c1, pulse(402, 224013), lineFallMaxUs(true), lineFallMinUs(true));
    assert(a.known && a.gap_us == 7850 && a.delay_us == 4406 && !a.inconclusive && !a.dip && !a.odd);
    // A 2Cup press whose pulses end 1.0 ms apart: a short would fall at
    // 1.0 + 3.2 = 4.2 ms, under the 4.5 ms limit, so the press cannot tell.
    QTrace n[2] = { pulse(65, 221000), pulse(65, 222000) };
    LineCheck b = lineCheck(n, pulse(640, 224200), lineFallMaxUs(false), lineFallMinUs(false));
    assert(b.known && b.gap_us == 1000 && b.delay_us == 3200 && b.inconclusive);
    QTrace order[2] = { pulse(65, 222000), pulse(65, 221000) };   // the second channel ends first
    LineCheck c = lineCheck(order, pulse(640, 224200), lineFallMaxUs(false), lineFallMinUs(false));
    assert(c.gap_us == 1000 && c.delay_us == 3200);
    assert(!lineCheck(c1, QTrace(), L1, 4000).known);
    // The case the flag exists for: the same 1.0 ms gap with a shorted first
    // relay. The line falls 3.2 ms after the SECOND relay, 4.2 ms after the
    // first: PRESSED under 4.5 ms, and the flag must still be up.
    LineCheck sh = lineCheck(n, pulse(640, 222000 + 3200), lineFallMaxUs(false), lineFallMinUs(false));
    assert(judge(n, gate, quiet, pulse(640, 222000 + 3200), false, false, false, lineFallMaxUs(false)) == Verdict::PRESSED);
    assert(sh.inconclusive);
    // A measured 2Cup press (gap 2.7 ms) is conclusive.
    QTrace m2[2] = { pulse(65, 220691), pulse(65, 223410) };
    assert(!lineCheck(m2, pulse(640, 223893), lineFallMaxUs(false), lineFallMinUs(false)).inconclusive);
    // A dip while high: the line "fell" before either relay opened.
    QTrace dipl; dipl.feed(true, 500); dipl.feed(false, 100000); dipl.feed(true, 100200); dipl.feed(false, 224000);
    LineCheck d = lineCheck(c1, dipl, L1, 4000);
    assert(d.known && d.dip && !d.odd);
    // A delay over the limit is odd (and LINE HELD).
    assert(lineCheck(c1, pulse(402, 219607 + 9000), L1, 4000).odd);
    // A line that rose and never fell: no report.
    QTrace up; up.feed(true, 500);
    assert(!lineCheck(c1, up, L1, 4000).known);
  }
  printf("16. line check report OK\n");

  // lineHeld: a shorted-relay verdict always; any fault with a line high
  // now; never a clean press, and not a line that came down.
  assert(lineHeld(Verdict::LINE_HELD, false, false));
  assert(lineHeld(Verdict::LINE_EARLY, false, false));
  assert(lineHeld(Verdict::BACKSTOP, true, true));
  assert(lineHeld(Verdict::BACKSTOP, false, true));
  assert(lineHeld(Verdict::OTHER_LEVER, false, true));
  assert(!lineHeld(Verdict::OTHER_LEVER, false, false));
  assert(!lineHeld(Verdict::TOO_LONG, false, false));
  assert(!lineHeld(Verdict::PRESSED, false, true));
  assert(!lineHeld(Verdict::NOT_SEEN, false, true));
  printf("lineHeld OK\n");
  printf("press_test: all OK\n");
  return 0;
}
