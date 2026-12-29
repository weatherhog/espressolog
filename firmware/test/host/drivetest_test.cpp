// Host test for drivetest.h: the decisions of the `drivetest` command.
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/drivetest.h"
#include <cstdio>
#include <initializer_list>
#include <cassert>

using namespace drivetest;
using press::Verdict;

static QTrace pulse(int64_t rise, int64_t fall) {
  QTrace q;
  if (rise >= 0) q.feed(true, rise);
  if (fall >= 0) q.feed(false, fall);
  return q;
}
static QTrace gateFrom0(int64_t fall) {
  QTrace g;
  g.feed(true, 0);
  if (fall >= 0) g.feed(false, fall);
  return g;
}

static const Cycle C = Cycle::COUNTING, S = Cycle::STOPPED, U = Cycle::UNKNOWN;

// Tick every 10 ms with one reading until `want` is asked for.
static uint32_t runTo(Sequence& s, Action want, uint32_t t, Cycle c = C) {
  for (int i = 0; i < 100000; i++, t += 10) {
    Action a = s.step(t, c);
    if (a == want) return t;
    assert(a == Action::NONE);
    assert(s.active());
  }
  assert(!"action never asked for");
  return 0;
}
// Tick every 10 ms with one reading until the sequence ends, or `ms` pass.
static uint32_t runFor(Sequence& s, uint32_t t, uint32_t ms, Cycle c) {
  for (uint32_t e = t + ms; t < e && s.active(); t += 10) assert(s.step(t, c) == Action::NONE);
  return t;
}
// begin() and a start press seen, ending at `at`.
static void started(Sequence& s, uint32_t at = 300) {
  s.begin();
  assert(s.step(at - 300, S) == Action::PRESS_START);
  s.onStartPress(Verdict::PRESSED, at);
}
// Through both lone fires, quiet, to the stop press being asked for.
static uint32_t toStop(Sequence& s) {
  started(s);
  uint32_t t = runTo(s, Action::FIRE_1, 300);
  s.onLone(Lone::QUIET, t + 300);
  t = runTo(s, Action::FIRE_2, t + 300);
  s.onLone(Lone::QUIET, t + 300);
  return runTo(s, Action::PRESS_STOP, t + 300);
}

// The line watched through a window: samples every `step` µs, high in
// [from, to).
static LineSeen watched(int64_t from, int64_t to, int64_t step = 5) {
  LineWatch w;
  for (int64_t t = 0; t < 240000; t += step) w.feed(t >= from && t < to, t);
  return w.result();
}

int main() {
  const QTrace quiet2[2] = {};
  const QTrace still;
  const LineSeen dark;
  const QTrace good = pulse(10, 220000);
  const QTrace gate = gateFrom0(-1);

  // 1. A lone fire with a sound partner: the pulse runs, the line stays low.
  assert(judgeLone(good, still, quiet2, gate, dark, false, false, false) == Lone::QUIET);
  assert(!loneFault(Lone::QUIET) && !loneFault(Lone::LINE_SEEN));
  printf("1. a quiet lone fire OK\n");

  // 2. THE FINDING: the line read high as the relay closed. It must not hide
  //    behind any lesser verdict -- the caller disarms, so the pulse is cut
  //    short (a width fault), and the line may still be high.
  {
    QTrace cut = pulse(10, 3400);
    LineSeen line = watched(3000, 3500);
    assert(line.seen && line.run_start_us == 3000);
    assert(judgeLone(cut, still, quiet2, gate, line, false, false, false) == Lone::LINE_SEEN);
    assert(judgeLone(good, still, quiet2, gate, watched(3000, 1 << 30), true, false, true) == Lone::LINE_SEEN);
    assert(judgeLone(good, still, quiet2, gate, watched(10 + LINE_RISE_MAX_US, 1 << 30), false, false, false) == Lone::LINE_SEEN);
    // A contact that chatters as it closes: blips, then high. Still seen.
    LineWatch w;
    for (int64_t t = 0; t < 2000; t += 5) w.feed((t >= 500 && t < 550) || (t >= 560 && t < 600) || t >= 700, t);
    assert(w.result().seen && w.result().run_start_us == 700);
    assert(judgeLone(cut, still, quiet2, gate, w.result(), false, false, false) == Lone::LINE_SEEN);
    printf("2. a line seen high beats every lesser verdict, chatter included OK\n");
  }

  // 3. What "seen" takes: LINE_MIN_US of unbroken high over LINE_MIN_SAMPLES
  //    samples. A stray sample is not it, even with a stall of the sampling
  //    right after it.
  {
    assert(!watched(3000, 3000 + LINE_MIN_US - 5).seen && watched(3000, 3000 + LINE_MIN_US - 5).any_high);
    assert(watched(3000, 3000 + LINE_MIN_US + 5).seen);
    LineWatch w;                        // one high sample, a 1 ms stall, then low
    w.feed(false, 0); w.feed(true, 100); w.feed(false, 1100);
    assert(!w.result().seen && w.result().any_high);
    LineWatch v;                        // two high samples 1 ms apart: long enough, too few
    v.feed(true, 100); v.feed(true, 1100);
    assert(!v.result().seen);
    v.feed(true, 1105);
    assert(v.result().seen);
    assert(judgeLone(good, still, quiet2, gate, w.result(), false, false, false) == Lone::LINE_GLITCH);
    printf("3. a stray sample is a glitch, not a finding OK\n");
  }

  // 4. NOT A FINDING, and never QUIET: the backstop; a hand on the lever late
  //    in the window; the line high when this was no lone fire (the fired
  //    channel never rose, or the partner's fired too).
  {
    LineSeen line = watched(3000, 3500);
    assert(judgeLone(good, still, quiet2, gate, line, false, true, false) == Lone::BACKSTOP);
    assert(judgeLone(good, still, quiet2, gate, watched(10 + LINE_RISE_MAX_US + 5, 1 << 30), false, false, false) == Lone::LINE_LATE);
    assert(judgeLone(pulse(10, 150400), still, quiet2, gate, watched(150000, 150400), false, false, false) == Lone::LINE_LATE);
    assert(judgeLone(QTrace(), still, quiet2, gate, line, false, false, false) == Lone::LINE_LATE);
    assert(judgeLone(good, pulse(15, 220000), quiet2, gate, line, false, false, false) == Lone::PARTNER_MOVED);
    assert(loneFault(Lone::LINE_LATE) && loneFault(Lone::LINE_GLITCH) && loneFault(Lone::PARTNER_MOVED));
    printf("4. the backstop, a late rise, and a line high without a lone fire blame no relay OK\n");
  }

  // 5. The fire went wrong: nothing is known, and none of it reads as QUIET.
  {
    QTrace partner = pulse(15, 220000);
    assert(judgeLone(good, partner, quiet2, gate, dark, false, false, false) == Lone::PARTNER_MOVED);
    QTrace o1[2] = { QTrace(), pulse(5, 100000) };
    QTrace o0[2] = { pulse(5, 100000), QTrace() };
    assert(judgeLone(good, still, o1, gate, dark, false, false, false) == Lone::OTHER_MOVED);
    assert(judgeLone(good, still, o0, gate, dark, false, false, false) == Lone::OTHER_MOVED);
    assert(judgeLone(good, still, quiet2, gate, dark, false, false, true) == Lone::OTHER_LEVER);
    assert(judgeLone(QTrace(), still, quiet2, gate, dark, false, false, false) == Lone::NO_RISE);
    assert(judgeLone(pulse(press::RISE_MAX_US + 1, 220000), still, quiet2, gate, dark, false, false, false) == Lone::NO_RISE);
    assert(judgeLone(pulse(10, -1), still, quiet2, gate, dark, false, false, false) == Lone::HELD);
    assert(judgeLone(good, still, quiet2, gate, dark, true, false, false) == Lone::HELD);
    QTrace twice = pulse(10, 100000); twice.feed(true, 110000); twice.feed(false, 220000);
    assert(judgeLone(twice, still, quiet2, gate, dark, false, false, false) == Lone::RETRIGGERED);
    assert(judgeLone(good, still, quiet2, gateFrom0(220000), dark, false, false, false) == Lone::ENDED_WITH_GATE);
    assert(judgeLone(good, still, quiet2, gateFrom0(220000 + GATE_END_TOLERANCE_US), dark, false, false, false) == Lone::ENDED_WITH_GATE);
    assert(judgeLone(good, still, quiet2, gateFrom0(220000 + GATE_END_TOLERANCE_US + 1), dark, false, false, false) == Lone::QUIET);
    assert(judgeLone(pulse(10, 10 + press::WIDTH_MIN_US - 1), still, quiet2, gate, dark, false, false, false) == Lone::WIDTH);
    assert(judgeLone(pulse(10, 10 + press::WIDTH_MAX_US + 1), still, quiet2, gate, dark, false, false, false) == Lone::WIDTH);
    for (Lone v : {Lone::BACKSTOP, Lone::OTHER_LEVER, Lone::PARTNER_MOVED, Lone::OTHER_MOVED, Lone::NO_RISE,
                   Lone::HELD, Lone::RETRIGGERED, Lone::ENDED_WITH_GATE, Lone::WIDTH, Lone::NOT_IDLE,
                   Lone::GATE_NO_FIRE})
      assert(loneFault(v));
    printf("5. a fire that went wrong is a fault, never quiet OK\n");
  }

  // 6. THE WHOLE SEQUENCE, sound relays: press, lone 1, lone 2, press, PASS.
  //    Every step waits STEP_GAP_MS from the end of the window before it.
  {
    Sequence s;
    assert(!s.active() && s.step(0, S) == Action::NONE);         // nothing before begin()
    s.begin();
    assert(s.step(1000, S) == Action::PRESS_START);
    s.onStartPress(Verdict::PRESSED, 1300);
    assert(s.step(1300 + STEP_GAP_MS - 1, C) == Action::NONE);
    assert(s.step(1300 + STEP_GAP_MS, C) == Action::FIRE_1);
    uint32_t t = 1300 + STEP_GAP_MS + 300;
    s.onLone(Lone::QUIET, t);
    assert(s.step(t + STEP_GAP_MS - 1, C) == Action::NONE);
    assert(s.step(t + STEP_GAP_MS, C) == Action::FIRE_2);
    t += STEP_GAP_MS + 300;
    s.onLone(Lone::QUIET, t);
    assert(s.step(t + STEP_GAP_MS - 1, C) == Action::NONE);
    assert(s.step(t + STEP_GAP_MS, C) == Action::PRESS_STOP);
    t += STEP_GAP_MS + 300;
    s.onStopPress(Verdict::PRESSED, t);
    runFor(s, t, 60000, S);
    assert(s.result() == Result::PASS && !s.active());
    assert(!mayStillRun(Result::PASS) && !relayFinding(Result::PASS));
    printf("6. sound relays: four steps exactly %u ms apart, PASS OK\n", (unsigned)STEP_GAP_MS);
  }

  // 7. A SHORTED PARTNER SEEN ON THE LINE. Lone 1 names relay 2, lone 2
  //    names relay 1, and nothing further is fired. The flush may still
  //    run: the lone fire was cut short, and the finding may be false.
  {
    Sequence s; started(s);
    uint32_t t = runTo(s, Action::FIRE_1, 300);
    s.onLone(Lone::LINE_SEEN, t + 5);
    assert(s.result() == Result::RELAY_2_CONDUCTS && !s.stoppedQuiet());
    assert(s.step(t + 10000, C) == Action::NONE);

    Sequence u; started(u);
    t = runTo(u, Action::FIRE_1, 300);
    u.onLone(Lone::QUIET, t + 300);
    t = runTo(u, Action::FIRE_2, t + 300);
    u.onLone(Lone::LINE_SEEN, t + 5);
    assert(u.result() == Result::RELAY_1_CONDUCTS);
    assert(relayFinding(u.result()) && mayStillRun(u.result()));
    u.onLone(Lone::QUIET, t + 400);                          // a late report changes nothing
    u.cancel();
    assert(u.result() == Result::RELAY_1_CONDUCTS);
    printf("7. a line seen on a lone fire names the OTHER relay, and ends the test OK\n");
  }

  // 8. THE MACHINE AS DETECTOR. The tap read quiet, but the cycle stopped
  //    right after: a relay that conducts only partly pressed all the same.
  //    Believed only once STOPPED has been read for STOP_HOLD_MS without a
  //    break, and not inside SETTLE_MS.
  {
    Sequence s; started(s);
    uint32_t t = runTo(s, Action::FIRE_1, 300) + 300;
    s.onLone(Lone::QUIET, t);
    uint32_t e = runFor(s, t, 60000, S);
    assert(s.result() == Result::RELAY_2_CONDUCTS && s.stoppedQuiet());
    assert(e - t >= SETTLE_MS + STOP_HOLD_MS && e - t < SETTLE_MS + STOP_HOLD_MS + 30);

    Sequence u; started(u);
    t = runTo(u, Action::FIRE_1, 300) + 300;
    u.onLone(Lone::QUIET, t);
    t = runTo(u, Action::FIRE_2, t) + 300;
    u.onLone(Lone::QUIET, t);
    runFor(u, t, 60000, S);
    assert(u.result() == Result::RELAY_1_CONDUCTS && u.stoppedQuiet());
    printf("8. a cycle that stops right after a quiet lone fire is a finding too OK\n");
  }

  // 9. ...BUT A PROGRAM THAT ENDS BY ITSELF IS NOT. A press stops the cycle
  //    at once; a cycle seen counting after the settle time and stopping
  //    later ended by itself. No relay is blamed, nothing is latched.
  {
    Sequence s; started(s);
    uint32_t t = runTo(s, Action::FIRE_1, 300) + 300;
    s.onLone(Lone::QUIET, t);
    t = runFor(s, t, SETTLE_MS + 200, C);
    runFor(s, t, 60000, S);
    assert(s.result() == Result::ENDED_EARLY && !relayFinding(s.result()));

    Sequence u; started(u);                                   // before the first lone fire
    t = runFor(u, 300, 1500, C);
    runFor(u, t, 60000, S);
    assert(u.result() == Result::ENDED_EARLY);
    printf("9. a cycle that ran on and then ended by itself blames no relay OK\n");
  }

  // 10. A DROPOUT IS NOT A STOP. One STOPPED pass, a stall of loop() between
  //     two STOPPED passes, or the display saying nothing must not end the
  //     test as a finding or as a PASS.
  {
    Sequence s; started(s);
    uint32_t t = runTo(s, Action::FIRE_1, 300) + 300;
    s.onLone(Lone::QUIET, t);
    t += SETTLE_MS;
    for (int i = 0; i < 20; i++) {                            // STOPPED, never STOP_HOLD_MS in a row
      t = runFor(s, t, STOP_HOLD_MS - 20, S);
      assert(s.step(t, C) == Action::NONE || s.step(t, C) == Action::FIRE_2);
      t += 10;
      if (!s.active()) break;
    }
    assert(s.active());
    Sequence g; started(g);                                   // a stall: two STOPPED passes 0.8 s apart
    t = runTo(g, Action::FIRE_1, 300) + 300;
    g.onLone(Lone::QUIET, t);
    assert(g.step(t + SETTLE_MS, S) == Action::NONE);
    assert(g.step(t + SETTLE_MS + 800, S) == Action::NONE);
    assert(g.active());
    Sequence p; t = toStop(p) + 300;                          // after the stop press
    p.onStopPress(Verdict::PRESSED, t);
    assert(p.step(t + SETTLE_MS, S) == Action::NONE && p.active());       // one pass: not a PASS
    assert(p.step(t + SETTLE_MS + 10, U) == Action::NONE && p.active());
    Sequence q; started(q);                                   // the display gone for good
    t = runFor(q, 300, 1000, C);
    uint32_t e = runFor(q, t, 60000, U);
    assert(q.result() == Result::DISPLAY_LOST && mayStillRun(q.result()));
    assert(e - t >= UNKNOWN_MAX_MS && e - t < UNKNOWN_MAX_MS + 30);
    printf("10. a dropout, a stall and a dead display are not a stop OK\n");
  }

  // 11. NO STEP WITHOUT A CYCLE SEEN COUNTING ON THAT PASS: a lone fire into
  //     an idle machine would START a cycle if the partner conducts, and a
  //     stop press into one starts a cycle nobody stops.
  {
    Sequence s; started(s);
    uint32_t t = runFor(s, 300, 1000, C);
    for (uint32_t e = 300 + STEP_GAP_MS + 500; t < e; t += 10) {        // due, the display silent
      Action a = s.step(t, U);
      assert(a == Action::NONE);
    }
    assert(s.active());
    assert(s.step(t, C) == Action::FIRE_1);                   // and it goes on when it counts again
    Sequence u; u.begin();                                    // the start press needs a stopped machine
    assert(u.step(0, C) == Action::NONE && u.step(10, U) == Action::NONE);
    assert(u.step(20, S) == Action::PRESS_START);
    printf("11. no lone fire and no stop press unless the cycle counts on that pass OK\n");
  }

  // 12. THE POSITIVE CONTROL. No verdict on the relays without a press seen
  //     on the line AND a cycle seen counting.
  {
    Sequence a; a.begin(); a.step(0, S);
    a.onStartPress(Verdict::NOT_SEEN, 300);
    assert(a.result() == Result::START_NOT_SEEN && mayStillRun(a.result()));
    Sequence b; b.begin(); b.step(0, S);
    b.onStartPress(Verdict::LINE_HELD, 300);
    assert(b.result() == Result::START_FAULT && mayStillRun(b.result()));
    Sequence c; started(c);
    uint32_t e = runFor(c, 300, 60000, S);
    assert(c.result() == Result::NO_CYCLE && mayStillRun(c.result()));
    assert(e - 300 >= RUN_CONFIRM_MS && e - 300 < RUN_CONFIRM_MS + 30);
    Sequence d; started(d);                                   // counting only shows after 3.5 s
    uint32_t t = runFor(d, 300, 3500, S);
    assert(d.active());
    assert(d.step(t, C) == Action::FIRE_1);
    printf("12. no press seen, a press fault, no cycle: no relay verdict; a late first count is accepted OK\n");
  }

  // 13. A lone fire that went wrong ends the test with nothing fired after.
  {
    for (Lone v : {Lone::PARTNER_MOVED, Lone::LINE_LATE, Lone::LINE_GLITCH, Lone::NOT_IDLE, Lone::GATE_NO_FIRE}) {
      Sequence s; started(s);
      uint32_t t = runTo(s, Action::FIRE_1, 300);
      s.onLone(v, t + 300);
      assert(s.result() == Result::LONE_FAULT && mayStillRun(s.result()) && !relayFinding(s.result()));
      assert(s.step(t + 20000, C) == Action::NONE);
    }
    printf("13. a lone-fire fault is inconclusive and ends the test OK\n");
  }

  // 14. The stop press: not seen, a fault, or seen and the timer goes on
  //     (also what a stop press into an ended cycle gives: a new cycle).
  {
    Sequence a; uint32_t t = toStop(a);
    a.onStopPress(Verdict::NOT_SEEN, t + 300);
    assert(a.result() == Result::STOP_NOT_SEEN && mayStillRun(a.result()));
    Sequence f; t = toStop(f);
    f.onStopPress(Verdict::LINE_HELD, t + 300);
    assert(f.result() == Result::STOP_NOT_SEEN);
    Sequence b; t = toStop(b) + 300;
    b.onStopPress(Verdict::PRESSED, t);
    uint32_t e = runFor(b, t, 60000, C);
    assert(b.result() == Result::STOP_FAILED && mayStillRun(b.result()));
    assert(e - t >= STOP_CONFIRM_MS && e - t < STOP_CONFIRM_MS + 30);
    printf("14. a stop press not seen, faulted, or one the machine ignored OK\n");
  }

  // 15. Cancel and refusal; reports in the wrong state are ignored; a
  //     finished result is not overwritten; begin() starts afresh.
  {
    Sequence s; s.begin(); s.step(0, S);
    s.onLone(Lone::LINE_SEEN, 100);                       // no start press reported yet
    s.onStopPress(Verdict::PRESSED, 100);
    assert(s.active());
    s.onStartPress(Verdict::PRESSED, 300);
    s.onStartPress(Verdict::NOT_SEEN, 310);               // a second start report
    s.onStopPress(Verdict::PRESSED, 400);                 // not at the stop step
    assert(s.active());
    s.cancel();
    assert(s.result() == Result::CANCELLED && mayStillRun(s.result()));
    s.onRefused();
    assert(s.result() == Result::CANCELLED);
    Sequence r; started(r);
    runTo(r, Action::FIRE_1, 300);
    r.onRefused();
    assert(r.result() == Result::REFUSED && mayStillRun(r.result()));
    Sequence p; uint32_t t = toStop(p) + 300;
    p.onLone(Lone::LINE_SEEN, t);                         // a third lone report, after the second
    assert(p.active());
    p.onStopPress(Verdict::PRESSED, t);
    runFor(p, t, 60000, S);
    assert(p.result() == Result::PASS);
    p.cancel(); p.onRefused();
    assert(p.result() == Result::PASS);
    p.begin();
    assert(p.active() && p.result() == Result::RUNNING && p.step(0, S) == Action::PRESS_START);
    printf("15. cancel, refusal, out-of-order reports, and begin() again OK\n");
  }

  // 16. A REAL DROPOUT, as the firmware reads it: COUNTING for FRAME_MAX_MS
  //     after the last frame, then UNKNOWN -- never STOPPED. With the pump
  //     running throughout it must give no finding, no PASS, no "ended".
  {
    auto dropout = [](Sequence& s, uint32_t t, uint32_t ms) {
      uint32_t e = t + ms;
      for (; t < e && s.active(); t += 10) s.step(t, t < e - ms + FRAME_MAX_MS ? C : U);
      return t;
    };
    Sequence a; started(a);
    uint32_t t = runTo(a, Action::FIRE_1, 300) + 300;
    a.onLone(Lone::QUIET, t);
    t = dropout(a, t + 400, 2500);
    assert(a.active());                                   // 2.5 s: under UNKNOWN_MAX_MS
    Sequence b; t = toStop(b) + 300;
    b.onStopPress(Verdict::PRESSED, t);
    dropout(b, t + 400, 60000);
    assert(b.result() == Result::DISPLAY_LOST);           // not PASS
    Sequence c; started(c);
    dropout(c, 800, 60000);
    assert(c.result() == Result::DISPLAY_LOST);           // not ENDED_EARLY, not NO_CYCLE
    Sequence d; started(d);                               // nothing readable at the deadline
    runFor(d, 300, RUN_CONFIRM_MS - 20, S);
    d.step(300 + RUN_CONFIRM_MS, U);
    assert(d.result() == Result::DISPLAY_LOST);
    printf("16. a dropout as the firmware reads it: no finding, no PASS, no \"never counted\" OK\n");
  }

  // 17. Inside the settle time nothing is concluded -- and COUNTING read
  //     there (the timer reads so for 0.5 s after it stopped) is NOT taken
  //     as proof the cycle survived the lone fire. A partial short that
  //     stopped the cycle must still be found.
  {
    Sequence s; started(s);
    uint32_t t = runTo(s, Action::FIRE_1, 300) + 300;
    s.onLone(Lone::QUIET, t);
    uint32_t u = runFor(s, t, SETTLE_MS - 10, C);         // the lag: still "counting"
    runFor(s, u, 60000, S);
    assert(s.result() == Result::RELAY_2_CONDUCTS && s.stoppedQuiet());
    Sequence p; t = toStop(p) + 300;                      // STOPPED inside the settle time: no PASS yet
    p.onStopPress(Verdict::PRESSED, t);
    runFor(p, t, SETTLE_MS - 10, S);
    assert(p.active());
    printf("17. the settle time: no conclusion in it, and counting in it proves nothing OK\n");
  }

  // 18. A stall of loop() ends the test: nothing was watched meanwhile. The
  //     timeouts claim only what the display said: after the stop press,
  //     STOPPED not yet believed is waited for, and the whole test is bounded.
  {
    Sequence s; started(s);
    uint32_t t = runFor(s, 300, 1000, C);
    s.step(t + STALL_MAX_MS + 1, C);
    assert(s.result() == Result::STALLED && mayStillRun(s.result()));
    Sequence k; started(k);
    t = runFor(k, 300, 1000, C);
    assert(k.step(t + STALL_MAX_MS - 20, C) == Action::NONE && k.active());
    Sequence p; t = toStop(p) + 300;                      // S and U alternating: never believed, never lost
    p.onStopPress(Verdict::PRESSED, t);
    uint32_t t0 = t;
    for (; p.active() && t < t0 + 120000; t += 10) p.step(t, ((t / 500) & 1) ? S : U);
    assert(p.result() == Result::TIMED_OUT && mayStillRun(p.result()));
    assert(t < TOTAL_MAX_MS + 2000);
    Sequence q; t = toStop(q) + 300;                      // a stopped reading just past the deadline
    q.onStopPress(Verdict::PRESSED, t);
    runFor(q, t, STOP_CONFIRM_MS - 400, C);
    runFor(q, t + STOP_CONFIRM_MS - 400, 60000, S);
    assert(q.result() == Result::PASS);
    printf("18. a stall ends the test; timeouts say only what the display said; the test is bounded OK\n");
  }

  // 19. Entering a new step forgets the old step's stop and dropout runs.
  {
    Sequence s; started(s);
    uint32_t t = runFor(s, 300, 100, C);
    t = runFor(s, t, UNKNOWN_MAX_MS - 1400, U);
    t = runFor(s, t, 50, S);                              // a good frame: the run starts over
    t = runFor(s, t, UNKNOWN_MAX_MS - 1400, U);           // 3.2 s of silence in all, never 3 s on end
    assert(s.active());
    t = runTo(s, Action::FIRE_1, t) + 300;
    s.onLone(Lone::QUIET, t);
    t = runFor(s, t, SETTLE_MS + 100, C);
    t = runFor(s, t, STOP_HOLD_MS - 50, S);               // nearly believed stopped
    t = runTo(s, Action::FIRE_2, t) + 300;
    s.onLone(Lone::QUIET, t);
    t = runFor(s, t, SETTLE_MS, C);
    runFor(s, t, STOP_HOLD_MS - 50, S);                   // must not add to the old run
    assert(s.active());
    printf("19. stop and dropout runs do not carry across steps or good frames OK\n");
  }

  // 20. Across the millis() wrap.
  {
    Sequence s; s.begin(); s.step(0xFFFFF000u, S);
    s.onStartPress(Verdict::PRESSED, 0xFFFFF800u);
    uint32_t t = runTo(s, Action::FIRE_1, 0xFFFFF800u);
    assert((uint32_t)(t - 0xFFFFF800u) >= STEP_GAP_MS && (uint32_t)(t - 0xFFFFF800u) < STEP_GAP_MS + 20);
    printf("20. the step gap across the millis() wrap OK\n");
  }

  // 21. THE WARNING UNDER THE HOLD. The test's own flush, seen by the cup
  //     scale, is not "a shot the logger does not stop": no warning while
  //     its pour is still in the detector. A pour that begins after it,
  //     with the hold still on, is warned about, once.
  {
    HoldWarning w; w.begin();
    for (int i = 0; i < 50; i++) w.duringTest(i > 5);       // the flush pours on the scale
    for (int i = 0; i < 50; i++) assert(!w.afterTest(true)); // its pour settles after a PASS
    assert(!w.afterTest(false));                             // it has left the detector
    assert(w.afterTest(true));                               // a shot started under the hold
    assert(!w.afterTest(true));                              // said once
    assert(!w.afterTest(false) && !w.afterTest(true));       // and not again this hold

    HoldWarning n; n.begin();                                // no cup on the scale
    for (int i = 0; i < 50; i++) n.duringTest(false);
    assert(!n.afterTest(false));
    assert(n.afterTest(true) && !n.afterTest(true));

    HoldWarning b; b.begin();                                // the next test starts clean:
    b.duringTest(true);                                      // a flush seen, then a new test
    b.begin();
    assert(!b.own_pour && !b.warned);
    for (int i = 0; i < 50; i++) b.duringTest(false);        // no cup this time
    assert(b.afterTest(true));

    // Known limits, which is why the warning's text depends on the timer.
    HoldWarning l; l.begin();                                // the test ended before its flush
    assert(l.afterTest(true));                               // poured: taken for a new pour
    HoldWarning m; m.begin();
    m.duringTest(true);
    for (int i = 0; i < 50; i++) assert(!m.afterTest(true)); // a cycle restarted inside the
                                                             // flush's pour: taken for the flush
    printf("21. the test's own flush is not warned about; a shot under the hold is, once OK\n");
  }

  printf("\nall drivetest tests passed\n");
  return 0;
}
