// Host test for press.h: the decisions of the `press` command.
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/press.h"
#include <cstdio>
#include <cassert>

using namespace press;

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
  QTrace line = pulse(3000, 215000);        // the lever line read high
  QTrace dark;                              // the lever line never moved

  // 1. A clean press, seen and not seen.
  assert(judge(good, gate, quiet, line, false, false) == Verdict::PRESSED);
  assert(judge(good, gate, quiet, dark, false, false) == Verdict::NOT_SEEN);
  assert(!isFault(Verdict::PRESSED) && !isFault(Verdict::NOT_SEEN));
  printf("1. a clean press: PRESSED / NOT SEEN OK\n");

  // 2. The backstop and a held pulse beat everything else.
  assert(judge(good, gate, quiet, line, false, true) == Verdict::BACKSTOP);
  assert(judge(good, gate, quiet, line, true, false) == Verdict::HELD);
  {
    QTrace d[2] = { pulse(10, 219600), pulse(20, -1) };   // one never fell, cap not flagged
    assert(judge(d, gate, quiet, line, false, false) == Verdict::HELD);
  }
  printf("2. backstop and held OK\n");

  // 3. A channel that did not fire, or fired late.
  {
    QTrace d[2] = { pulse(10, 219600), QTrace() };
    assert(judge(d, gate, quiet, line, false, false) == Verdict::NO_RISE);
    QTrace late[2] = { pulse(10, 219600), pulse(RISE_MAX_US + 1, 226000) };
    assert(judge(late, gate, quiet, line, false, false) == Verdict::NO_RISE);
  }
  printf("3. no rise OK\n");

  // 4. The other line moved: a bridge or a cross-fire.
  {
    QTrace o[2] = { QTrace(), pulse(5, 100000) };
    assert(judge(good, gate, o, line, false, false) == Verdict::OTHER_MOVED);
  }
  printf("4. other line moved OK\n");

  // 5. Retriggered: a second pulse on a fired channel.
  {
    QTrace d[2] = { pulse(10, 219600), pulse(20, 226800) };
    d[0].feed(true, 230000); d[0].feed(false, 231000);
    assert(judge(d, gate, quiet, line, false, false) == Verdict::RETRIGGERED);
  }
  printf("5. retriggered OK\n");

  // 6. The gate ended first or with a drive pulse: never a good press.
  {
    QTrace early = gateFrom0(200000);
    assert(judge(good, early, quiet, line, false, false) == Verdict::ENDED_WITH_GATE);
    QTrace with = gateFrom0(226800 + GATE_END_TOLERANCE_US);
    assert(judge(good, with, quiet, line, false, false) == Verdict::ENDED_WITH_GATE);
    QTrace after = gateFrom0(325000);
    assert(judge(good, after, quiet, line, false, false) == Verdict::PRESSED);
  }
  printf("6. gate ordering OK\n");

  // 7. The width window, at its edges.
  {
    QTrace s[2] = { pulse(0, WIDTH_MIN_US - 1), pulse(0, 220000) };
    assert(judge(s, gate, quiet, line, false, false) == Verdict::TOO_SHORT);
    QTrace l[2] = { pulse(0, 220000), pulse(0, WIDTH_MAX_US + 1) };
    assert(judge(l, gate, quiet, line, false, false) == Verdict::TOO_LONG);
    QTrace e[2] = { pulse(0, WIDTH_MIN_US), pulse(0, WIDTH_MAX_US) };
    assert(judge(e, gate, quiet, line, false, false) == Verdict::PRESSED);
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

  printf("press_test: all OK\n");
  return 0;
}
