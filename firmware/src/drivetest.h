#pragma once
#include <stdint.h>
#include "drive_bench.h"
#include "press.h"

// The `drivetest` command's decisions (docs/reference/drive.md, "Testing
// the relays (`drivetest`)"). Pure logic, host-tested
// (test/host/drivetest_test.cpp); drive_cmd.cpp owns the pins and the clock.
//
// What it is for: each lever line is switched by two relays in series. One
// that has failed short leaves presses working and its partner as the only
// barrier. The test fires each relay of a pair ALONE: with a sound partner
// the line stays open and nothing happens; with a shorted partner the lone
// fire is a full press.
//
// It runs inside a flush that it starts and stops itself, typed by a
// person at the machine:
//   1. a normal press starts the cycle: the lever line must read high and
//      the machine's shot timer must count (the sense path and the machine
//      both proven before anything is judged);
//   2. relay 1 alone; 3. relay 2 alone: the line must stay low AND the
//      cycle must go on. The second half is the machine itself as detector:
//      a relay shorted only partly could press while the tap reads low,
//      and then the cycle stops;
//   4. a normal press stops the cycle, and the timer must stop counting.

namespace drivetest {

// One lone fire. Ordered so the finding that matters is never hidden.
enum class Lone : uint8_t {
  QUIET,            // the pulse ran its width and the lever line never read high
  LINE_SEEN,        // the lever line read high: the partner relay conducts
  // Everything below: the fire itself went wrong, nothing is known.
  BACKSTOP,
  OTHER_LEVER,      // another lever line read high
  PARTNER_MOVED,    // the partner's channel fired too: not a lone fire
  OTHER_MOVED,      // a channel of the other line moved
  NO_RISE,
  HELD,
  RETRIGGERED,
  ENDED_WITH_GATE,
  WIDTH,            // outside press::WIDTH_MIN_US .. WIDTH_MAX_US
};

inline bool loneFault(Lone v) { return v != Lone::QUIET && v != Lone::LINE_SEEN; }

inline const char* loneName(Lone v) {
  switch (v) {
    case Lone::QUIET:           return "quiet (the lever line stayed low)";
    case Lone::LINE_SEEN:       return "THE LEVER LINE READ HIGH: the other relay of the pair conducts";
    case Lone::BACKSTOP:        return "FAULT: the hardware backstop dropped the gate enable";
    case Lone::OTHER_LEVER:     return "FAULT: another lever line read high";
    case Lone::PARTNER_MOVED:   return "FAULT: the partner channel fired too (bridge or cross-fire)";
    case Lone::OTHER_MOVED:     return "FAULT: a channel of the other line moved (bridge or cross-fire)";
    case Lone::NO_RISE:         return "FAULT: the channel did not fire";
    case Lone::HELD:            return "FAULT: the pulse was still high at the cap";
    case Lone::RETRIGGERED:     return "FAULT: the channel pulsed more than once";
    case Lone::ENDED_WITH_GATE: return "FAULT: the gate ended before the pulse did";
    case Lone::WIDTH:           return "FAULT: the pulse width was outside the window";
  }
  return "?";
}

// `fired`: the one channel triggered. `partner`: the other channel of the
// same line, which must not move. `gate` fed HIGH at 0, as in press::judge.
// A pulse cut short because the line was seen (the caller disarms at once)
// is still LINE_SEEN: that check comes before every width check.
inline Lone judgeLone(const QTrace& fired, const QTrace& partner, const QTrace other[2],
                      const QTrace& gate, const QTrace& sense,
                      bool held, bool backstop, bool other_lever) {
  if (backstop) return Lone::BACKSTOP;
  if (sense.rose() || sense.level) return Lone::LINE_SEEN;
  if (other_lever) return Lone::OTHER_LEVER;
  if (partner.edges || partner.level) return Lone::PARTNER_MOVED;
  if (other[0].edges || other[1].edges) return Lone::OTHER_MOVED;
  if (!fired.rose() || fired.rise_us > press::RISE_MAX_US) return Lone::NO_RISE;
  if (held || !fired.fell()) return Lone::HELD;
  if (fired.edges > 2) return Lone::RETRIGGERED;
  if (gate.fell() && gate.fall_us <= fired.fall_us + GATE_END_TOLERANCE_US) return Lone::ENDED_WITH_GATE;
  const int64_t w = fired.width_us();
  if (w < press::WIDTH_MIN_US || w > press::WIDTH_MAX_US) return Lone::WIDTH;
  return Lone::QUIET;
}

// ---- the sequence ---------------------------------------------------------

// Between two arm windows. Above press::MIN_GAP_MS, which the press guard
// enforces anyway.
static constexpr uint32_t STEP_GAP_MS = 3200;
// The cycle must be seen counting within this of the start press. The
// display's frames of the press itself are dropped (the press blocks
// loop()), and the timer shows its first tenth a moment after pump-on.
static constexpr uint32_t RUN_CONFIRM_MS = 2500;
// After an arm window, how long "not counting" is not believed: the frames
// of the window are dropped, and the run is judged on a rise within
// MachineContextTracker::TIMER_LIVE_US (0.5 s).
static constexpr uint32_t SETTLE_MS = 1200;
// After the stop press the timer must have stopped counting by here. It
// holds its last value; "counting" drops TIMER_LIVE_US after the last rise.
static constexpr uint32_t STOP_CONFIRM_MS = 2500;
static_assert(STEP_GAP_MS > press::MIN_GAP_MS, "a step must clear the press guard's gap");
static_assert(SETTLE_MS < STEP_GAP_MS && RUN_CONFIRM_MS < STEP_GAP_MS, "judged before the next step");

enum class Action : uint8_t { NONE, PRESS_START, FIRE_1, FIRE_2, PRESS_STOP };

enum class Result : uint8_t {
  RUNNING,
  PASS,             // both lone fires quiet, the cycle ran through them, and stopped on the press
  // A relay finding. Latched as a drive fault: no press until looked at.
  RELAY_2_CONDUCTS, // relay 1 alone closed the line (or stopped the cycle)
  RELAY_1_CONDUCTS, // relay 2 alone closed the line (or stopped the cycle)
  // Nothing learned about the relays.
  START_NOT_SEEN,   // the start press never showed on the lever line: jumpers open
  START_FAULT,      // the start press ended in a fault (latched by the press)
  NO_CYCLE,         // the line read high but the timer never counted
  ENDED_EARLY,      // the cycle was not counting when a step was due
  LONE_FAULT,       // a lone fire went wrong (latched)
  STOP_NOT_SEEN,    // the stop press did not show on the line, or faulted
  STOP_FAILED,      // the stop press showed, the timer went on counting
  REFUSED,          // a step was refused by the press guard mid-sequence
  CANCELLED,        // `drivetest stop`
};

inline bool finished(Result r) { return r != Result::RUNNING; }
// The cycle may still be running: the person stops it at the lever.
inline bool mayStillRun(Result r) {
  return r == Result::NO_CYCLE || r == Result::LONE_FAULT || r == Result::STOP_NOT_SEEN
      || r == Result::STOP_FAILED || r == Result::REFUSED || r == Result::CANCELLED
      || r == Result::START_FAULT;
}
// A finding that must block further presses until someone has looked.
inline bool relayFinding(Result r) {
  return r == Result::RELAY_1_CONDUCTS || r == Result::RELAY_2_CONDUCTS;
}

inline const char* resultName(Result r) {
  switch (r) {
    case Result::RUNNING:          return "running";
    case Result::PASS:             return "PASS: each relay alone left the line open and the cycle running";
    case Result::RELAY_2_CONDUCTS: return "FAIL: relay 1 fired alone acted as a press, so relay 2 conducts when it should be open";
    case Result::RELAY_1_CONDUCTS: return "FAIL: relay 2 fired alone acted as a press, so relay 1 conducts when it should be open";
    case Result::START_NOT_SEEN:   return "NOT RUN: the start press never showed on the lever line (output jumper or JP3 open?)";
    case Result::START_FAULT:      return "NOT RUN: the start press ended in a fault";
    case Result::NO_CYCLE:         return "NOT RUN: the lever line read high but the shot timer never counted";
    case Result::ENDED_EARLY:      return "INCONCLUSIVE: the cycle was no longer counting when a step was due";
    case Result::LONE_FAULT:       return "INCONCLUSIVE: a lone fire went wrong";
    case Result::STOP_NOT_SEEN:    return "INCONCLUSIVE: the stop press did not show on the lever line, or faulted";
    case Result::STOP_FAILED:      return "INCONCLUSIVE: the stop press showed on the line but the timer went on counting";
    case Result::REFUSED:          return "INCONCLUSIVE: a step was refused";
    case Result::CANCELLED:        return "CANCELLED";
  }
  return "?";
}

// Tick-driven: the caller asks step() what to do, does it (a press or a
// lone fire, each blocking ~0.3 s), and reports back. `counting`: the
// machine's shot timer rose within the last 0.5 s (a run on the glass).
class Sequence {
public:
  void begin() { *this = Sequence(); st = St::START; res = Result::RUNNING; }
  void cancel() { if (active()) end(Result::CANCELLED); }
  bool active() const { return st != St::OFF && res == Result::RUNNING; }
  Result result() const { return res; }
  // Which lone fire, if any, was under way or last done (for the report).
  uint8_t firesDone() const { return fires; }

  Action step(uint32_t now_ms, bool counting) {
    if (!active()) return Action::NONE;
    const uint32_t since = now_ms - mark_ms;
    switch (st) {
      case St::START:
        return Action::PRESS_START;
      case St::CONFIRM:           // the cycle must show itself
        if (counting) seen_counting = true;
        if (since < STEP_GAP_MS) {
          if (since >= RUN_CONFIRM_MS && !seen_counting) end(Result::NO_CYCLE);
          return Action::NONE;
        }
        if (!counting) { end(seen_counting ? Result::ENDED_EARLY : Result::NO_CYCLE); return Action::NONE; }
        return Action::FIRE_1;
      case St::AFTER_1:
      case St::AFTER_2:
        // The machine as detector: a cycle that stops after a lone fire
        // that read quiet was pressed all the same.
        if (since >= SETTLE_MS && !counting) {
          end(st == St::AFTER_1 ? Result::RELAY_2_CONDUCTS : Result::RELAY_1_CONDUCTS);
          stopped_quiet = true;
          return Action::NONE;
        }
        if (since < STEP_GAP_MS) return Action::NONE;
        return st == St::AFTER_1 ? Action::FIRE_2 : Action::PRESS_STOP;
      case St::STOPPING:
        if (since < SETTLE_MS) return Action::NONE;
        if (!counting) { end(Result::PASS); return Action::NONE; }
        if (since >= STOP_CONFIRM_MS) end(Result::STOP_FAILED);
        return Action::NONE;
      default:
        return Action::NONE;
    }
  }

  // The caller's reports. `at_ms`: when the arm window ended.
  void onRefused() { end(Result::REFUSED); }
  void onStartPress(press::Verdict v, uint32_t at_ms) {
    if (st != St::START) return;
    if (v == press::Verdict::NOT_SEEN) { end(Result::START_NOT_SEEN); return; }
    if (v != press::Verdict::PRESSED) { end(Result::START_FAULT); return; }
    st = St::CONFIRM; mark_ms = at_ms;
  }
  void onLone(Lone v, uint32_t at_ms) {
    if (st != St::CONFIRM && st != St::AFTER_1) return;
    const bool first = st == St::CONFIRM;
    fires = first ? 1 : 2;
    if (v == Lone::LINE_SEEN) { end(first ? Result::RELAY_2_CONDUCTS : Result::RELAY_1_CONDUCTS); return; }
    if (loneFault(v)) { end(Result::LONE_FAULT); return; }
    st = first ? St::AFTER_1 : St::AFTER_2; mark_ms = at_ms;
  }
  void onStopPress(press::Verdict v, uint32_t at_ms) {
    if (st != St::AFTER_2) return;
    if (v != press::Verdict::PRESSED) { end(Result::STOP_NOT_SEEN); return; }
    st = St::STOPPING; mark_ms = at_ms;
  }
  // The finding came from the cycle stopping, with the tap reading low.
  bool stoppedQuiet() const { return stopped_quiet; }

private:
  enum class St : uint8_t { OFF, START, CONFIRM, AFTER_1, AFTER_2, STOPPING };
  St st = St::OFF;
  Result res = Result::RUNNING;
  uint32_t mark_ms = 0;
  uint8_t fires = 0;
  bool seen_counting = false;
  bool stopped_quiet = false;
  void end(Result r) { res = r; st = St::OFF; }
};

}  // namespace drivetest
