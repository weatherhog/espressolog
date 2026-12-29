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
  LINE_SEEN,        // the lever line read high as the relay closed: the partner conducts
  // Everything below: the fire itself went wrong, nothing is known.
  BACKSTOP,
  LINE_LATE,        // the line rose long after the relay closed: a hand, not the relay
  LINE_GLITCH,      // the line read high for less than LINE_MIN_US
  OTHER_LEVER,      // another lever line read high
  PARTNER_MOVED,    // the partner's channel fired too: not a lone fire
  OTHER_MOVED,      // a channel of the other line moved
  NO_RISE,
  HELD,
  RETRIGGERED,
  ENDED_WITH_GATE,
  WIDTH,            // outside press::WIDTH_MIN_US .. WIDTH_MAX_US
  NOT_IDLE,         // before arming: the drive side was not idle, nothing was fired
  GATE_NO_FIRE,     // the gate did not fire, nothing was fired
};

inline bool loneFault(Lone v) { return v != Lone::QUIET && v != Lone::LINE_SEEN; }

inline const char* loneName(Lone v) {
  switch (v) {
    case Lone::QUIET:           return "quiet (the lever line stayed low)";
    case Lone::LINE_SEEN:       return "THE LEVER LINE READ HIGH: the other relay of the pair conducts";
    case Lone::BACKSTOP:        return "FAULT: the hardware backstop dropped the gate enable";
    case Lone::LINE_LATE:       return "FAULT: the lever line rose long after the relay closed (a hand on the lever?)";
    case Lone::LINE_GLITCH:     return "FAULT: the lever line read high for a moment only (a glitch?)";
    case Lone::OTHER_LEVER:     return "FAULT: another lever line read high";
    case Lone::PARTNER_MOVED:   return "FAULT: the partner channel fired too (bridge or cross-fire)";
    case Lone::OTHER_MOVED:     return "FAULT: a channel of the other line moved (bridge or cross-fire)";
    case Lone::NO_RISE:         return "FAULT: the channel did not fire";
    case Lone::HELD:            return "FAULT: the pulse was still high at the cap";
    case Lone::RETRIGGERED:     return "FAULT: the channel pulsed more than once";
    case Lone::ENDED_WITH_GATE: return "FAULT: the gate ended before the pulse did";
    case Lone::WIDTH:           return "FAULT: the pulse width was outside the window";
    case Lone::NOT_IDLE:        return "FAULT: the drive side was not idle before arming; nothing was fired";
    case Lone::GATE_NO_FIRE:    return "FAULT: the gate did not fire; nothing was fired";
  }
  return "?";
}

// A partner that conducts closes the line as the fired relay closes: in a
// press the line rose 0.3 to 0.7 ms after the triggers (measured,
// docs/reference/drive.md). A rise later than this in the ~220 ms window is
// something else, a hand on the lever. Wide on purpose: a real finding
// called "a hand" is the worse mistake.
static constexpr int64_t LINE_RISE_MAX_US = 20000;
// The line counts as seen once it has read high without a break for this
// long, over at least LINE_MIN_SAMPLES samples; the caller keeps the window
// armed that long and then disarms. One raw sample among tens of thousands,
// with the pump running, is not a finding. Far under any press.
static constexpr int64_t LINE_MIN_US = 300;
static constexpr int LINE_MIN_SAMPLES = 3;

// What the caller saw of the lever line during the window.
struct LineSeen {
  bool    any_high = false;   // at least one high sample
  bool    seen = false;       // a high run of LINE_MIN_US and LINE_MIN_SAMPLES
  int64_t run_start_us = -1;  // when that run began
};
// Fed every sample by the caller; pure, so the host tests run it too.
class LineWatch {
public:
  void feed(bool high, int64_t t_us) {
    if (!high) { n = 0; return; }
    r.any_high = true;
    if (n == 0) start = t_us;
    n++;
    if (!r.seen && n >= LINE_MIN_SAMPLES && t_us - start >= LINE_MIN_US) {
      r.seen = true; r.run_start_us = start;
    }
  }
  const LineSeen& result() const { return r; }
private:
  LineSeen r;
  int n = 0;
  int64_t start = 0;
};

// `fired`: the one channel triggered. `partner`: the other channel of the
// same line, which must not move. `gate` fed HIGH at 0, as in press::judge.
// A pulse cut short because the line was seen (the caller disarms) is still
// LINE_SEEN: that check comes before every width check. But the line high
// says "the partner conducts" only if this was a lone fire: the fired
// channel rose, the partner's did not, and the line rose with it.
inline Lone judgeLone(const QTrace& fired, const QTrace& partner, const QTrace other[2],
                      const QTrace& gate, const LineSeen& line,
                      bool held, bool backstop, bool other_lever) {
  if (backstop) return Lone::BACKSTOP;
  if (line.seen) {
    if (partner.edges || partner.level) return Lone::PARTNER_MOVED;
    if (!fired.rose() || line.run_start_us > fired.rise_us + LINE_RISE_MAX_US) return Lone::LINE_LATE;
    return Lone::LINE_SEEN;
  }
  if (line.any_high) return Lone::LINE_GLITCH;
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

// What the display says about the cycle, each pass of loop().
enum class Cycle : uint8_t {
  COUNTING,   // a frame within FRAME_MAX_MS and the shot timer rose within the last 0.5 s
  STOPPED,    // a frame within FRAME_MAX_MS and it did not
  UNKNOWN,    // no frame that recent: the display says nothing either way
};

// Between two arm windows. Above press::MIN_GAP_MS, which the press guard
// enforces anyway (from the window's start; this runs from its end).
static constexpr uint32_t STEP_GAP_MS = 3200;
// The cycle must have been seen counting within this of the start press.
// Longer than the ~2 s of display traffic that a burst of dropped edges at
// pump start has cost (docs/reference/display-bus.md, "Dropped edges").
static constexpr uint32_t RUN_CONFIRM_MS = 4000;
// After an arm window, how long nothing is concluded: the frames of the
// window are dropped, and COUNTING lags a rise by up to 0.5 s.
static constexpr uint32_t SETTLE_MS = 1200;
// "Stopped" is believed only after it has been read without a break for
// this long, by passes no further apart than PASS_MAX_MS: one pass after a
// stall of loop(), or a dropout, reads STOPPED with the pump running.
static constexpr uint32_t STOP_HOLD_MS = 700;
static constexpr uint32_t PASS_MAX_MS  = 250;
// After the stop press the timer must be believed stopped by here.
static constexpr uint32_t STOP_CONFIRM_MS = 4000;
// The display saying nothing for this long ends the test.
static constexpr uint32_t UNKNOWN_MAX_MS = 3000;
// How old the newest display frame may be for a reading to count. It must
// be shorter than the 0.5 s after which a silent timer reads "not
// counting": then a dropout reads UNKNOWN before it can read STOPPED.
static constexpr uint32_t FRAME_MAX_MS = 300;
static_assert(FRAME_MAX_MS < 500, "a dropout must read UNKNOWN before it reads STOPPED");
// Two passes of loop() further apart than this (a blocking network
// connect takes up to 5 s) end the test: nothing was watched meanwhile.
static constexpr uint32_t STALL_MAX_MS = 1000;
// The whole test, from the first pass. A normal run takes about 13 s
// with the confirm after the stop press.
static constexpr uint32_t TOTAL_MAX_MS = 30000;
static_assert(STEP_GAP_MS > press::MIN_GAP_MS, "a step must clear the press guard's gap");
static_assert(SETTLE_MS + STOP_HOLD_MS < STEP_GAP_MS, "a stop after a lone fire is believed before the next step");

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
  ENDED_EARLY,      // the cycle stopped by itself between steps
  LONE_FAULT,       // a lone fire went wrong (latched)
  STOP_NOT_SEEN,    // the stop press did not show on the line, or faulted
  STOP_FAILED,      // the stop press showed, the timer went on counting
  DISPLAY_LOST,     // no fresh display frame for UNKNOWN_MAX_MS, or at a deadline
  STALLED,          // loop() did not pass for STALL_MAX_MS
  TIMED_OUT,        // not through after TOTAL_MAX_MS
  REFUSED,          // a step was refused before anything was driven
  CANCELLED,        // `drivetest stop`, or a lever line high between steps
};

inline bool finished(Result r) { return r != Result::RUNNING; }
// The flush may be running when the test ends: only a PASS has seen it
// stop. A relay finding too: the lone fire is cut short the moment the
// line reads high, and whether the machine takes so short a press is not
// known; and a "finding" may be a false one.
inline bool mayStillRun(Result r) { return r != Result::PASS && r != Result::RUNNING; }
// A finding that must block further presses until someone has looked.
inline bool relayFinding(Result r) {
  return r == Result::RELAY_1_CONDUCTS || r == Result::RELAY_2_CONDUCTS;
}

// After the test `target` stays held off until the machine is idle. A pour
// that begins inside that time is not stopped by the logger and is warned
// about, once per hold. The test's own flush is not such a pour: when the
// cup scale saw it while the test ran, its pour is still in the detector
// as the test ends. After a PASS the pump has stopped by then; any other
// ending after the start press has printed its own advice.
// Limits: a flush whose pour the detector sees only after the test ended
// is taken for a new pour, and a cycle started before the flush's pour has
// left the detector is taken for the flush. The warning's text is
// therefore conditional on the shot timer.
struct HoldWarning {
  bool own_pour = false;   // the pour in the detector is the test's flush
  bool warned = false;
  void begin() { own_pour = false; warned = false; }
  // Every pass while the test runs, once its start press has gone out.
  void duringTest(bool pouring) { if (pouring) own_pour = true; }
  // Every pass while the hold lasts after the test. True once: warn now.
  bool afterTest(bool pouring) {
    if (!pouring) { own_pour = false; return false; }
    if (own_pour || warned) return false;
    warned = true;
    return true;
  }
};


inline const char* resultName(Result r) {
  switch (r) {
    case Result::RUNNING:          return "running";
    case Result::PASS:             return "PASS: each relay alone left the line open and the cycle running";
    case Result::RELAY_2_CONDUCTS: return "FAIL: relay 1 fired alone acted as a press, so relay 2 conducts when it should be open";
    case Result::RELAY_1_CONDUCTS: return "FAIL: relay 2 fired alone acted as a press, so relay 1 conducts when it should be open";
    case Result::START_NOT_SEEN:   return "NOT RUN: the start press never showed on the lever line (output jumper or JP3 open, or the 2Cup tap)";
    case Result::START_FAULT:      return "NOT RUN: the start press ended in a fault";
    case Result::NO_CYCLE:         return "NOT RUN: the lever line read high but the shot timer never counted";
    case Result::ENDED_EARLY:      return "INCONCLUSIVE: the cycle stopped by itself before the test was through";
    case Result::LONE_FAULT:       return "INCONCLUSIVE: a lone fire went wrong";
    case Result::STOP_NOT_SEEN:    return "INCONCLUSIVE: the stop press did not show on the lever line, or faulted";
    case Result::STOP_FAILED:      return "INCONCLUSIVE: after the stop press the timer went on counting";
    case Result::DISPLAY_LOST:     return "INCONCLUSIVE: the display stopped decoding";
    case Result::STALLED:          return "INCONCLUSIVE: the firmware's main loop stalled (the network?), nothing was watched meanwhile";
    case Result::TIMED_OUT:        return "INCONCLUSIVE: the test did not get through in time";
    case Result::REFUSED:          return "INCONCLUSIVE: a step was refused, nothing was driven for it";
    case Result::CANCELLED:        return "CANCELLED";
  }
  return "?";
}

// Tick-driven: the caller asks step() what to do, does it (a press or a
// lone fire, each blocking ~0.3 s), and reports back. A step is only ever
// asked for on a pass that reads COUNTING.
class Sequence {
public:
  void begin() { *this = Sequence(); st = St::START; }
  void cancel() { if (active()) end(Result::CANCELLED); }
  bool active() const { return st != St::OFF; }
  Result result() const { return res; }

  Action step(uint32_t now_ms, Cycle c) {
    if (!active()) return Action::NONE;
    if (!have_t0) { have_t0 = true; t0_ms = now_ms; }
    if (st == St::START) return c == Cycle::STOPPED ? Action::PRESS_START : Action::NONE;
    if (now_ms - t0_ms >= TOTAL_MAX_MS) { end(Result::TIMED_OUT); return Action::NONE; }
    if (have_pass && now_ms - last_pass_ms > STALL_MAX_MS) { end(Result::STALLED); return Action::NONE; }
    const uint32_t since = now_ms - mark_ms;
    // Inside the settle time a STOPPED reading is not counted at all: the
    // window's dropped frames can make a running timer read stopped.
    const bool stopped = believedStopped(now_ms, c, st == St::CONFIRM || since >= SETTLE_MS);
    if (lost(now_ms, c)) { end(Result::DISPLAY_LOST); return Action::NONE; }
    const bool counting = c == Cycle::COUNTING;
    switch (st) {
      case St::CONFIRM:           // the positive control: the cycle must show itself
        if (counting) seen_counting = true;
        if (!seen_counting) {
          // "Never counted" needs the display to say so at the deadline.
          if (since >= RUN_CONFIRM_MS) end(c == Cycle::STOPPED ? Result::NO_CYCLE : Result::DISPLAY_LOST);
          return Action::NONE;
        }
        if (stopped) { end(Result::ENDED_EARLY); return Action::NONE; }
        return since >= STEP_GAP_MS && counting ? Action::FIRE_1 : Action::NONE;
      case St::AFTER_1:
      case St::AFTER_2:
        if (since < SETTLE_MS) return Action::NONE;
        // The machine as detector. A press stops the cycle at once, so a
        // cycle seen counting after the settle time was not stopped by the
        // lone fire: if it stops later, its program ended.
        if (counting) alive_after = true;
        if (stopped) {
          if (alive_after) { end(Result::ENDED_EARLY); return Action::NONE; }
          stopped_quiet = true;
          end(st == St::AFTER_1 ? Result::RELAY_2_CONDUCTS : Result::RELAY_1_CONDUCTS);
          return Action::NONE;
        }
        if (since < STEP_GAP_MS || !counting) return Action::NONE;
        return st == St::AFTER_1 ? Action::FIRE_2 : Action::PRESS_STOP;
      case St::STOPPING:
        if (since < SETTLE_MS) return Action::NONE;
        if (stopped) { end(Result::PASS); return Action::NONE; }
        // "Went on counting" needs the display to say so. STOPPED and not
        // yet believed: wait (TOTAL_MAX_MS bounds it).
        if (since >= STOP_CONFIRM_MS && counting) end(Result::STOP_FAILED);
        return Action::NONE;
      default:
        return Action::NONE;
    }
  }

  // The caller's reports. `at_ms`: when the arm window ended.
  void onRefused() { if (active()) end(Result::REFUSED); }
  void onStartPress(press::Verdict v, uint32_t at_ms) {
    if (st != St::START) return;
    if (v == press::Verdict::NOT_SEEN) { end(Result::START_NOT_SEEN); return; }
    if (v != press::Verdict::PRESSED) { end(Result::START_FAULT); return; }
    enter(St::CONFIRM, at_ms);
  }
  void onLone(Lone v, uint32_t at_ms) {
    if (st != St::CONFIRM && st != St::AFTER_1) return;
    const bool first = st == St::CONFIRM;
    if (v == Lone::LINE_SEEN) { end(first ? Result::RELAY_2_CONDUCTS : Result::RELAY_1_CONDUCTS); return; }
    if (loneFault(v)) { end(Result::LONE_FAULT); return; }
    enter(first ? St::AFTER_1 : St::AFTER_2, at_ms);
  }
  void onStopPress(press::Verdict v, uint32_t at_ms) {
    if (st != St::AFTER_2) return;
    if (v != press::Verdict::PRESSED) { end(Result::STOP_NOT_SEEN); return; }
    enter(St::STOPPING, at_ms);
  }
  // The finding came from the cycle stopping, with the tap reading low.
  bool stoppedQuiet() const { return stopped_quiet; }

private:
  enum class St : uint8_t { OFF, START, CONFIRM, AFTER_1, AFTER_2, STOPPING };
  St st = St::OFF;
  Result res = Result::RUNNING;
  uint32_t mark_ms = 0;
  bool seen_counting = false, alive_after = false, stopped_quiet = false;
  // Unbroken runs of STOPPED and of UNKNOWN readings.
  bool in_stop = false, in_unknown = false;
  uint32_t stop_since = 0, unknown_since = 0, last_pass_ms = 0;
  bool have_pass = false;
  bool have_t0 = false;
  uint32_t t0_ms = 0;

  void end(Result r) { res = r; st = St::OFF; }
  void enter(St s, uint32_t at_ms) {
    st = s; mark_ms = at_ms;
    alive_after = false; in_stop = false; in_unknown = false; have_pass = false;
  }
  bool believedStopped(uint32_t now_ms, Cycle c, bool settled) {
    const bool gap = have_pass && now_ms - last_pass_ms > PASS_MAX_MS;
    have_pass = true; last_pass_ms = now_ms;
    if (c != Cycle::STOPPED || !settled) { in_stop = false; return false; }
    if (!in_stop || gap) { in_stop = true; stop_since = now_ms; }
    return now_ms - stop_since >= STOP_HOLD_MS;
  }
  bool lost(uint32_t now_ms, Cycle c) {
    if (c != Cycle::UNKNOWN) { in_unknown = false; return false; }
    if (!in_unknown) { in_unknown = true; unknown_since = now_ms; }
    return now_ms - unknown_since >= UNKNOWN_MAX_MS;
  }
};

}  // namespace drivetest
