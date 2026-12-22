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

// Drive a sequence to the point where `want` is asked for, with the cycle
// counting throughout. Returns the time.
static uint32_t runTo(Sequence& s, Action want, uint32_t t) {
  for (int i = 0; i < 100000; i++, t += 10) {
    Action a = s.step(t, true);
    if (a == want) return t;
    assert(a == Action::NONE);
    assert(s.active());
  }
  assert(!"action never asked for");
  return 0;
}

int main() {
  const QTrace quiet2[2] = {};
  const QTrace still, dark;
  const QTrace good = pulse(10, 220000);
  const QTrace gate = gateFrom0(-1);

  // 1. A lone fire with a sound partner: the pulse runs, the line stays low.
  assert(judgeLone(good, still, quiet2, gate, dark, false, false, false) == Lone::QUIET);
  assert(!loneFault(Lone::QUIET) && !loneFault(Lone::LINE_SEEN));
  printf("1. a quiet lone fire OK\n");

  // 2. THE FINDING: the line read high. It must not hide behind any lesser
  //    verdict -- the caller disarms at once, so the pulse is cut short
  //    (a width fault), and the line may still be high (never fell).
  {
    QTrace cut = pulse(10, 3000);
    QTrace line = pulse(900, 3100);
    assert(judgeLone(cut, still, quiet2, gate, line, false, false, false) == Lone::LINE_SEEN);
    QTrace up = pulse(900, -1);
    assert(judgeLone(good, still, quiet2, gate, up, true, false, false) == Lone::LINE_SEEN);
    QTrace none;                                  // the channel itself never fired
    assert(judgeLone(none, still, quiet2, gate, line, false, false, false) == Lone::LINE_SEEN);
    QTrace partner = pulse(15, 220000);
    assert(judgeLone(good, partner, quiet2, gate, line, false, false, true) == Lone::LINE_SEEN);
    printf("2. a line seen high beats every lesser verdict OK\n");
  }

  // 3. Only the backstop comes first: then nothing about the line is trusted.
  {
    QTrace line = pulse(900, 3100);
    assert(judgeLone(good, still, quiet2, gate, line, false, true, false) == Lone::BACKSTOP);
    printf("3. the backstop beats the line OK\n");
  }

  // 4. The fire went wrong: nothing is known, and none of it reads as QUIET.
  {
    QTrace partner = pulse(15, 220000);
    assert(judgeLone(good, partner, quiet2, gate, dark, false, false, false) == Lone::PARTNER_MOVED);
    QTrace o[2] = { QTrace(), pulse(5, 100000) };
    assert(judgeLone(good, still, o, gate, dark, false, false, false) == Lone::OTHER_MOVED);
    assert(judgeLone(good, still, quiet2, gate, dark, false, false, true) == Lone::OTHER_LEVER);
    assert(judgeLone(QTrace(), still, quiet2, gate, dark, false, false, false) == Lone::NO_RISE);
    assert(judgeLone(pulse(press::RISE_MAX_US + 1, 220000), still, quiet2, gate, dark, false, false, false) == Lone::NO_RISE);
    assert(judgeLone(pulse(10, -1), still, quiet2, gate, dark, false, false, false) == Lone::HELD);
    assert(judgeLone(good, still, quiet2, gate, dark, true, false, false) == Lone::HELD);
    QTrace twice = pulse(10, 100000); twice.feed(true, 110000); twice.feed(false, 220000);
    assert(judgeLone(twice, still, quiet2, gate, dark, false, false, false) == Lone::RETRIGGERED);
    assert(judgeLone(good, still, quiet2, gateFrom0(220000), dark, false, false, false) == Lone::ENDED_WITH_GATE);
    assert(judgeLone(pulse(10, 10 + press::WIDTH_MIN_US - 1), still, quiet2, gate, dark, false, false, false) == Lone::WIDTH);
    assert(judgeLone(pulse(10, 10 + press::WIDTH_MAX_US + 1), still, quiet2, gate, dark, false, false, false) == Lone::WIDTH);
    for (Lone v : {Lone::BACKSTOP, Lone::OTHER_LEVER, Lone::PARTNER_MOVED, Lone::OTHER_MOVED, Lone::NO_RISE,
                   Lone::HELD, Lone::RETRIGGERED, Lone::ENDED_WITH_GATE, Lone::WIDTH})
      assert(loneFault(v));
    printf("4. a fire that went wrong is a fault, never quiet OK\n");
  }

  // 5. THE WHOLE SEQUENCE, sound relays: press, lone 1, lone 2, press, PASS.
  {
    Sequence s;
    assert(!s.active() && s.step(0, true) == Action::NONE);     // nothing before begin()
    s.begin();
    assert(s.step(1000, false) == Action::PRESS_START);
    s.onStartPress(Verdict::PRESSED, 1300);
    uint32_t t = runTo(s, Action::FIRE_1, 1300);
    assert(t - 1300 >= STEP_GAP_MS);
    s.onLone(Lone::QUIET, t + 300);
    uint32_t t2 = runTo(s, Action::FIRE_2, t + 300);
    assert(t2 - (t + 300) >= STEP_GAP_MS);
    s.onLone(Lone::QUIET, t2 + 300);
    uint32_t t3 = runTo(s, Action::PRESS_STOP, t2 + 300);
    assert(t3 - (t2 + 300) >= STEP_GAP_MS);
    s.onStopPress(Verdict::PRESSED, t3 + 300);
    assert(s.step(t3 + 300 + SETTLE_MS - 1, false) == Action::NONE && s.active());  // not believed yet
    assert(s.step(t3 + 300 + SETTLE_MS, false) == Action::NONE);
    assert(s.result() == Result::PASS && !s.active());
    assert(!mayStillRun(Result::PASS) && !relayFinding(Result::PASS));
    printf("5. sound relays: four steps at least %u ms apart, PASS OK\n", (unsigned)STEP_GAP_MS);
  }

  // 6. A SHORTED PARTNER SEEN ON THE LINE. Lone 1 names relay 2, lone 2
  //    names relay 1, and nothing further is fired.
  {
    Sequence s; s.begin(); s.step(0, false);
    s.onStartPress(Verdict::PRESSED, 300);
    uint32_t t = runTo(s, Action::FIRE_1, 300);
    s.onLone(Lone::LINE_SEEN, t + 5);
    assert(s.result() == Result::RELAY_2_CONDUCTS && !s.stoppedQuiet());
    assert(s.step(t + 10000, true) == Action::NONE);

    Sequence u; u.begin(); u.step(0, false);
    u.onStartPress(Verdict::PRESSED, 300);
    t = runTo(u, Action::FIRE_1, 300);
    u.onLone(Lone::QUIET, t + 300);
    t = runTo(u, Action::FIRE_2, t + 300);
    u.onLone(Lone::LINE_SEEN, t + 5);
    assert(u.result() == Result::RELAY_1_CONDUCTS);
    assert(relayFinding(u.result()) && !mayStillRun(u.result()));
    printf("6. a line seen on a lone fire names the OTHER relay, and ends the test OK\n");
  }

  // 7. THE MACHINE AS DETECTOR. The tap read quiet, but the cycle stopped:
  //    a relay that conducts only partly pressed all the same. Not believed
  //    inside SETTLE_MS (the frames of the arm window are dropped).
  {
    Sequence s; s.begin(); s.step(0, false);
    s.onStartPress(Verdict::PRESSED, 300);
    uint32_t t = runTo(s, Action::FIRE_1, 300);
    s.onLone(Lone::QUIET, t + 300);
    assert(s.step(t + 300 + SETTLE_MS - 1, false) == Action::NONE && s.active());
    assert(s.step(t + 300 + SETTLE_MS, false) == Action::NONE);
    assert(s.result() == Result::RELAY_2_CONDUCTS && s.stoppedQuiet());

    Sequence u; u.begin(); u.step(0, false);
    u.onStartPress(Verdict::PRESSED, 300);
    t = runTo(u, Action::FIRE_1, 300);
    u.onLone(Lone::QUIET, t + 300);
    t = runTo(u, Action::FIRE_2, t + 300);
    u.onLone(Lone::QUIET, t + 300);
    assert(u.step(t + 300 + 2000, false) == Action::NONE);
    assert(u.result() == Result::RELAY_1_CONDUCTS && u.stoppedQuiet());
    printf("7. a cycle that stops after a quiet lone fire is a finding too OK\n");
  }

  // 8. THE POSITIVE CONTROL. No verdict on the relays without a press seen
  //    on the line AND a cycle seen counting.
  {
    Sequence a; a.begin(); a.step(0, false);
    a.onStartPress(Verdict::NOT_SEEN, 300);
    assert(a.result() == Result::START_NOT_SEEN && !mayStillRun(a.result()));

    Sequence b; b.begin(); b.step(0, false);
    b.onStartPress(Verdict::LINE_HELD, 300);
    assert(b.result() == Result::START_FAULT);

    Sequence c; c.begin(); c.step(0, false);
    c.onStartPress(Verdict::PRESSED, 300);
    assert(c.step(300 + RUN_CONFIRM_MS - 1, false) == Action::NONE && c.active());
    assert(c.step(300 + RUN_CONFIRM_MS, false) == Action::NONE);
    assert(c.result() == Result::NO_CYCLE && mayStillRun(c.result()));

    Sequence d; d.begin(); d.step(0, false);                 // counted, then stopped by itself
    d.onStartPress(Verdict::PRESSED, 300);
    assert(d.step(1500, true) == Action::NONE);
    assert(d.step(300 + STEP_GAP_MS, false) == Action::NONE);
    assert(d.result() == Result::ENDED_EARLY);
    printf("8. no press seen, a press fault, no cycle, a cycle that ended: no relay verdict OK\n");
  }

  // 9. A lone fire that went wrong ends the test with nothing fired after.
  {
    Sequence s; s.begin(); s.step(0, false);
    s.onStartPress(Verdict::PRESSED, 300);
    uint32_t t = runTo(s, Action::FIRE_1, 300);
    s.onLone(Lone::PARTNER_MOVED, t + 300);
    assert(s.result() == Result::LONE_FAULT && mayStillRun(s.result()) && !relayFinding(s.result()));
    assert(s.step(t + 20000, true) == Action::NONE);
    printf("9. a lone-fire fault is inconclusive and ends the test OK\n");
  }

  // 10. The stop press: not seen, or seen and the timer goes on.
  {
    auto toStop = [](Sequence& s) {
      s.begin(); s.step(0, false);
      s.onStartPress(Verdict::PRESSED, 300);
      uint32_t t = runTo(s, Action::FIRE_1, 300);
      s.onLone(Lone::QUIET, t + 300);
      t = runTo(s, Action::FIRE_2, t + 300);
      s.onLone(Lone::QUIET, t + 300);
      return runTo(s, Action::PRESS_STOP, t + 300);
    };
    Sequence a; uint32_t t = toStop(a);
    a.onStopPress(Verdict::NOT_SEEN, t + 300);
    assert(a.result() == Result::STOP_NOT_SEEN && mayStillRun(a.result()));
    Sequence b; t = toStop(b);
    b.onStopPress(Verdict::PRESSED, t + 300);
    assert(b.step(t + 300 + STOP_CONFIRM_MS - 1, true) == Action::NONE && b.active());
    assert(b.step(t + 300 + STOP_CONFIRM_MS, true) == Action::NONE);
    assert(b.result() == Result::STOP_FAILED && mayStillRun(b.result()));
    printf("10. a stop press not seen, or one the machine ignored OK\n");
  }

  // 11. Cancel and refusal mid-sequence; reports out of order are ignored.
  {
    Sequence s; s.begin(); s.step(0, false);
    s.onLone(Lone::LINE_SEEN, 100);                       // no start press reported yet
    assert(s.active());
    s.onStartPress(Verdict::PRESSED, 300);
    s.onStopPress(Verdict::PRESSED, 400);                 // not at the stop step
    assert(s.active());
    s.cancel();
    assert(s.result() == Result::CANCELLED && mayStillRun(s.result()));
    Sequence r; r.begin(); r.step(0, false);
    r.onStartPress(Verdict::PRESSED, 300);
    runTo(r, Action::FIRE_1, 300);
    r.onRefused();
    assert(r.result() == Result::REFUSED);
    printf("11. cancel, a refused step, and out-of-order reports OK\n");
  }

  // 12. Across the millis() wrap.
  {
    Sequence s; s.begin(); s.step(0xFFFFF000u, false);
    s.onStartPress(Verdict::PRESSED, 0xFFFFF800u);
    uint32_t t = runTo(s, Action::FIRE_1, 0xFFFFF800u);
    assert((uint32_t)(t - 0xFFFFF800u) >= STEP_GAP_MS && (uint32_t)(t - 0xFFFFF800u) < STEP_GAP_MS + 20);
    printf("12. the step gap across the millis() wrap OK\n");
  }

  printf("\nall drivetest tests passed\n");
  return 0;
}
