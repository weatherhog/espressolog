#pragma once
#include <stdint.h>

// Stop at a target weight (docs/reference/drive.md, "Stopping at a target
// weight"). Pure logic, host-tested (test/host/stop_at_weight_test.cpp);
// main.cpp feeds it every yield-scale sample and fires the stop press.
//
// The person starts the shot at the lever as always. This decides, on each
// sample, whether to press the same lever again to stop it. It fires at
// most once per shot, and only while the pump is still running on two
// independent signals: a stop press after the machine has stopped by itself
// would START a new cycle. When anything is missing it does nothing, and the
// machine's own program ends the shot as it would without the logger.
//
// The pump signals lag pump-off by up to DISPLAY_RISE_MS / FLOW_EDGE_MS, so a
// press can still land just after the machine stopped by itself and start a
// new cycle. Only the margin between the target and where the machine's own
// program ends keeps that from happening (drive.md gives the number).
// 2Cup only: the lever every shot is pulled on. 1Cup is used for backflush
// cleaning only and its output jumper JP1 stays open, so a 1Cup press could
// not reach the machine, and a fault on that line would latch and disable
// the 2Cup stop.

namespace saw {

// No stop press in the first seconds of a pour: a cup knocked or set down
// at the start must not read as the target.
static constexpr uint32_t MIN_POUR_MS = 5000;
// The threshold has to hold on this many samples in a row.
static constexpr uint8_t  CONFIRM_SAMPLES = 2;
// A sample older than this when it is judged is not used: a stalled loop
// would otherwise press on a weight that is already out of date.
static constexpr uint32_t MAX_SAMPLE_AGE_MS = 300;
// Flow outside this is not a pour: no press on it. Shots run ~1.4 to
// 2.3 g/s. With no puck at all the pump ran 4.3 to 6.25 g/s on the
// detector's 700 ms flow (shot 346, an empty basket, calculated from
// measured weights); flushes 4.8 to 5.5 g/s (flowmeter-j4.md). Over 7 g/s
// is taken for a jump on the scale (the 2Cup scale jump, 12 to 16 g at
// ~10 g/s, detector.h), a knock or a cup set down (inferred; a real pour
// can briefly exceed it, and then is not pressed, the safe side): nothing
// counts until JUMP_HOLD_MS after its last sample, because the 700 ms flow
// falls back while the weight still sits at the jump's top.
static constexpr int32_t  MIN_FLOW_MGPS = 200;
static constexpr int32_t  MAX_FLOW_MGPS = 7000;
static constexpr uint32_t JUMP_HOLD_MS  = 1500;
// The pump counts as running when the display's shot timer rose within
// DISPLAY_RISE_MS (it rises every 100 ms) and a flowmeter edge was stamped
// within FLOW_EDGE_MS (about 30 counted edges a second in a shot). A lost
// frame or two makes it read "stopped": then no press, the safe side.
static constexpr uint32_t DISPLAY_RISE_MS = 300;
static constexpr uint32_t FLOW_EDGE_MS    = 250;
// The press the shot is pinned to must lie this close before first drip
// (19 recent 2Cup shots: 9.6 to 16 s), and within RUN_MATCH_MS of the start
// of the display run that is counting: else it may be an older press (a
// flush's stop press) and pressing that lever could start a cycle.
static constexpr uint32_t LEAD_MAX_MS  = 25000;
static constexpr int32_t  RUN_MATCH_MS = 1500;
// The threshold must stay above this at the highest flow allowed.
static constexpr int32_t  MIN_THRESHOLD_MG = 5000;
// The crossing must be caught in time, judged by time, not weight (the
// threshold moves with the flow): the first sample over the threshold
// counts only if the last sample below its threshold was at most CATCH_MS
// earlier; the confirming sample must follow within CATCH_MS +
// CONFIRM_WINDOW_MS of that below sample. Otherwise the crossing came too long ago
// (a Bluetooth gap, the first 5 s, a jump hold, a stale sample) and the
// pump may be near its own end. Two such samples in a row end the shot's
// watch with no press (LATE; gated samples between do not break the
// count, the safe side). So the press lands at most CATCH_MS +
// CONFIRM_WINDOW_MS of pour, plus sample age, after the last sample below. 240 ms
// gaps between samples are routine (detector.h); 300 ms keeps them in.
static constexpr uint32_t CATCH_MS          = 300;
static constexpr uint32_t CONFIRM_WINDOW_MS = 300;
// The watch gives up and says so (PASSED) when every sample for PASSED_HOLD_MS
// has been PASSED_MARGIN_MG or more past the target with no crossing pending.
// A fresh sample in the band over the threshold is decided within two
// samples (FIRE, LATE, ...), so in practice PASSED takes only what the gates
// hold off: flow out of the band, stale samples (also after a caught
// crossing). Held as long as a jump, so a knock that falls back under the
// margin within 1.5 s does not end a shot that will still cross (calculated
// against the controller, host test).
static constexpr int32_t PASSED_MARGIN_MG = 3000;
static constexpr uint32_t PASSED_HOLD_MS = 1500;
static_assert(PASSED_HOLD_MS > CATCH_MS + CONFIRM_WINDOW_MS, "PASSED must come after any confirm window");

// Saved settings. target_mg 0 = off.
struct Config {
  int32_t  target_mg = 0;
  // Weight that still reaches the cup after the stop press, beyond what the
  // lag term predicts. Default from 23 shots stopped by the machine's own
  // program (2026-12-08 to 12-15): 0.2 to 0.8 g after the stop, median 0.4.
  int32_t  drip_mg = 400;
  // Time from the scale reading to the pump stopping: Bluetooth, the scale's
  // own filter, the loop, the press. Assumed, to be tuned on real shots.
  uint32_t lag_ms = 500;
};

struct Inputs {
  uint32_t now_ms;         // millis() when judged
  uint32_t sample_ms;      // the sample's own time
  bool     pouring;        // the detector is in POURING
  uint32_t pour_start_ms;  // the detector's t=0 (backdated first drip)
  int32_t  yield_mg;       // weight in the cup, relative to the armed baseline
  int32_t  flow_mgps;      // the detector's current flow
  uint8_t  lever;          // which lever the shot is pinned to: 2 = 2Cup, else not pressed
  bool     lever_known;     // the pinned press lies within LEAD_MAX_MS of t=0
  uint32_t lead_ms;         // that press to t=0
  bool     run_known;       // the display has a counting run
  int32_t  press_vs_run_ms; // the press time minus that run's start
  bool     hand_pressed;    // a lever was pressed or read high after t=0
  bool     display_counting;  // the shot timer rose within DISPLAY_RISE_MS
  bool     flow_counting;     // a flowmeter edge within FLOW_EDGE_MS
};

// True when the press the shot is pinned to is this shot's own start press.
inline bool leverIsThisShots(const Inputs& in) {
  if (in.lever != 2 || !in.lever_known || in.lead_ms > LEAD_MAX_MS || !in.run_known) return false;
  int32_t d = in.press_vs_run_ms;
  return d <= RUN_MATCH_MS && d >= -RUN_MATCH_MS;
}

// A setting that could press at a nonsense weight is refused.
inline bool configSane(const Config& c) {
  if (c.target_mg == 0) return true;
  if (c.target_mg < 10000 || c.target_mg > 100000) return false;
  if (c.drip_mg < 0 || c.drip_mg > 5000 || c.lag_ms > 2000) return false;
  return c.target_mg - c.drip_mg - (int32_t)(((int64_t)MAX_FLOW_MGPS * c.lag_ms) / 1000) >= MIN_THRESHOLD_MG;
}

enum class Action : uint8_t {
  NONE,              // keep watching
  FIRE,              // press `lever` now; nothing more this shot
  PUMP_STOPPED,      // the threshold was reached but the pump was not running
                     // on both signals: no press, nothing more this shot
  HAND,              // a lever was pressed during the pour: the person is
                     // stopping it; nothing more this shot
  NOT_PINNED,        // the threshold was reached but the shot's start press
                     // is not known to be a 2Cup press of this run: no press
  LATE,              // two samples in a row over the threshold with no crossing
                     // caught in time (CATCH_MS): no press, nothing more
  PASSED,            // PASSED_MARGIN_MG past the target for PASSED_HOLD_MS with no
                     // crossing pending (flow out of the band, stale samples): no press,
                     // nothing more, so the advice to stop by hand can never
                     // be followed by a press of ours
};

class Controller {
public:
  // Call when a new pour starts (the detector entered POURING).
  void newShot() { done = false; streak = 0; past = 0; jumped = false; below = false; far = false; }
  bool finished() const { return done; }

  // The weight at which the stop press goes: the target, less what the lag
  // and the drip will still add.
  // Flow is clamped to the band. step() never passes a flow outside it
  // (the band gates first); the clamp is defensive, for other callers.
  static int32_t threshold(const Config& c, int32_t flow_mgps) {
    const int32_t f = clampFlow(flow_mgps);
    int32_t lead = (int32_t)(((int64_t)f * c.lag_ms) / 1000) + c.drip_mg;
    return c.target_mg - lead;
  }

  Action step(const Config& c, const Inputs& in) {
    if (done || c.target_mg <= 0 || !in.pouring) { streak = 0; return Action::NONE; }
    if (in.hand_pressed) { done = true; return Action::HAND; }
    // Well past the target for a while with nothing pending: the watch
    // failed somehow. Ending it before any advice keeps the advice and a
    // press apart. A sample under the margin restarts the wait.
    if (in.yield_mg < c.target_mg + PASSED_MARGIN_MG
        || (int32_t)(in.sample_ms - in.pour_start_ms) < (int32_t)MIN_POUR_MS) {
      far = false;
    } else if (!far) {
      far = true; far_ms = in.sample_ms;
    } else if ((int32_t)(in.sample_ms - far_ms) >= (int32_t)PASSED_HOLD_MS) {
      // No crossing can still be pending: the below sample of a caught one
      // was under its threshold, at or under the target (drip >= 0 by
      // configSane, flow >= 0 by the clamp), so it cleared `far` after it, and its confirm
      // window (CATCH_MS + CONFIRM_WINDOW_MS) closed before PASSED_HOLD_MS.
      done = true;
      return leverIsThisShots(in) ? Action::PASSED : Action::NOT_PINNED;
    }
    // A jump is remembered before anything else (age, MIN_POUR_MS), so one
    // just before 5 s, or on a stale sample, is still held off after it.
    // A jump, its hold, or a flow too low to judge: the weight says nothing
    // about the crossing, and breaks the run of samples below it.
    if (in.flow_mgps > MAX_FLOW_MGPS) { jumped = true; jump_ms = in.sample_ms; return gate(); }
    if (jumped && (int32_t)(in.sample_ms - jump_ms) < (int32_t)JUMP_HOLD_MS) return gate();
    if (in.flow_mgps < MIN_FLOW_MGPS) return gate();
    const int32_t thr = threshold(c, in.flow_mgps);
    // Below the threshold: a real weight at a real time, even on a stale or
    // early sample, so it still marks when the weight was below.
    if (in.yield_mg < thr) {
      streak = 0; past = 0; below = true; below_ms = in.sample_ms;
      return Action::NONE;
    }
    // Over it, but too old to act on: skipped, nothing changes (the confirm
    // window still bounds how late a press can come). In the first 5 s: no
    // press on it.
    if ((int32_t)(in.now_ms - in.sample_ms) > (int32_t)MAX_SAMPLE_AGE_MS) return Action::NONE;
    if ((int32_t)(in.sample_ms - in.pour_start_ms) < (int32_t)MIN_POUR_MS) { streak = 0; return Action::NONE; }
    // Over the threshold. The confirming sample of a crossing caught in time:
    if (streak > 0 && (int32_t)(in.sample_ms - cross_ms) <= (int32_t)(CATCH_MS + CONFIRM_WINDOW_MS)) {
      if (++streak < CONFIRM_SAMPLES) return Action::NONE;
      done = true;
      if (!leverIsThisShots(in)) return Action::NOT_PINNED;
      return in.display_counting && in.flow_counting ? Action::FIRE : Action::PUMP_STOPPED;
    }
    // A first sample over it: caught in time if the sample before was below
    // and recent.
    const bool caught = below && (int32_t)(in.sample_ms - below_ms) <= (int32_t)CATCH_MS;
    below = false;
    if (!caught) {
      streak = 0;
      if (++past < 2) return Action::NONE;
      done = true;
      return leverIsThisShots(in) ? Action::LATE : Action::NOT_PINNED;
    }
    past = 0;
    streak = 1;
    cross_ms = below_ms;
    return Action::NONE;
  }

private:
  // A sample that cannot be judged breaks the streak and the "below" run.
  Action gate() { streak = 0; below = false; return Action::NONE; }
  static int32_t clampFlow(int32_t f) {
    return f < 0 ? 0 : (f > MAX_FLOW_MGPS ? MAX_FLOW_MGPS : f);
  }
  bool done = false;
  uint8_t streak = 0;       // samples of the crossing caught in time
  uint8_t past = 0;         // over-threshold samples not caught in time since the last below
  uint32_t cross_ms = 0;    // the last sample below, before the crossing
  bool far = false;         // PASSED_MARGIN_MG past the target since far_ms
  uint32_t far_ms = 0;
  bool below = false;       // the last judged sample was below its threshold
  uint32_t below_ms = 0;    // and was stamped then
  bool jumped = false;      // hold until jump_ms + JUMP_HOLD_MS
  uint32_t jump_ms = 0;
};

// ---- the target from a brew ratio (drive.md, "A target from a brew ratio") ----
// With a ratio saved, a shot's target is the dose times the ratio: the
// latest weighing on the dose scale, if it is a plausible dose and recent.
// Otherwise, or when the product falls outside the range below, the fixed
// target stands (the fallback). A ratio never turns the stop on: with
// `target` off it does nothing.
static constexpr uint16_t RATIO_MIN_PM = 1000;     // 1:1
static constexpr uint16_t RATIO_MAX_PM = 4000;     // 1:4
// A dose is a dose-scale weighing of 12 to 24 g (the window the server
// attributes doses with, architecture.md), at most DOSE_MAX_AGE_MS before
// first drip (chosen: a dose weighed, ground and pulled in one go; a
// longer warm-up between weighing and pulling falls back), and used for
// one real shot only (DoseBook).
static constexpr int32_t  DOSE_MIN_MG = 12000;
static constexpr int32_t  DOSE_MAX_MG = 24000;
static constexpr uint32_t DOSE_MAX_AGE_MS = 600000;
// The product must land here, and pass configSane with the saved drip and
// lag, or the fixed target is used. The upper end is the margin rule: the
// 2Cup program must end at least 6 g above any target (drive.md), and with
// a puck its end is known only as "well past 42 g" (the owner's
// statement, not logged). 42 g is the owner's cap until a full program
// run with a puck is logged (1:2 covers doses up to 21 g).
static constexpr int32_t  RATIO_TARGET_MIN_MG = 25000;
static constexpr int32_t  RATIO_TARGET_MAX_MG = 42000;
static_assert(RATIO_TARGET_MIN_MG - 5000 - MAX_FLOW_MGPS * 2 >= MIN_THRESHOLD_MG,
              "every product in the range must pass configSane at drip 5 g, lag 2000 ms");

// Where a shot's target came from. The numbers are TargetSource on the wire
// (spool.h, format v8): append only.
enum class Source : uint8_t { FIXED = 0, RATIO = 1, FALLBACK_DOSE = 2, FALLBACK_RANGE = 3 };

inline bool ratioSane(uint32_t pm) { return pm == 0 || (pm >= RATIO_MIN_PM && pm <= RATIO_MAX_PM); }
inline bool isDose(int32_t mg) { return mg >= DOSE_MIN_MG && mg <= DOSE_MAX_MG; }

struct Dose {
  bool     have = false;
  int32_t  mg = 0;
  uint32_t at_ms = 0;      // millis() when the weighing completed
};

// The dose between weighing and shot. A dose is used up by the first REAL
// shot after it, not at first drip: a knock at the lever press, a piece
// split off in pre-infusion or a cup set down can reach POURING before the
// real shot (shot-detection.md), and must not take its dose. Real is what
// the server's fragment rule calls one: valid, not a placement, at least
// REAL_SHOT_MIN_MG final (server/internal/store/dose.go, fragmentMaxG).
static constexpr int32_t REAL_SHOT_MIN_MG = 15000;

struct DoseBook {
  Dose dose;
  // A completed weighing; only the dose scale's count.
  void weighed(bool dose_scale, int32_t mg, uint32_t now_ms) {
    if (dose_scale && isDose(mg)) dose = Dose{true, mg, now_ms};
  }
  // Forget a dose past DOSE_MAX_AGE_MS, so a stale one is never shown as
  // waiting nor read as fresh again after the millis() wrap.
  void expire(uint32_t now_ms) {
    if (dose.have && (uint32_t)(now_ms - dose.at_ms) > DOSE_MAX_AGE_MS) dose.have = false;
  }
  // A shot completed.
  void shotDone(bool valid, bool placement, int32_t yield_final_mg) {
    if (valid && !placement && yield_final_mg >= REAL_SHOT_MIN_MG) dose.have = false;
  }
};

struct Resolved {
  Config   cfg;            // the config for this shot: target_mg replaced on RATIO
  Source   source = Source::FIXED;
  uint16_t ratio_pm = 0;   // the saved ratio, 0 with target off
  bool     dose_used = false;  // a recent dose was considered (dose_mg valid)
  int32_t  dose_mg = 0;
};

inline Resolved resolve(const Config& c, uint16_t ratio_pm, const Dose& d, uint32_t pour_start_ms) {
  Resolved r;
  r.cfg = c;
  if (c.target_mg <= 0 || ratio_pm == 0 || !ratioSane(ratio_pm)) return r;
  r.ratio_pm = ratio_pm;
  const int32_t age = (int32_t)(pour_start_ms - d.at_ms);
  if (!d.have || !isDose(d.mg) || age < 0 || (uint32_t)age > DOSE_MAX_AGE_MS) {
    r.source = Source::FALLBACK_DOSE;
    return r;
  }
  r.dose_used = true;
  r.dose_mg = d.mg;
  Config t = c;
  t.target_mg = (int32_t)(((int64_t)d.mg * ratio_pm + 500) / 1000);
  if (t.target_mg < RATIO_TARGET_MIN_MG || t.target_mg > RATIO_TARGET_MAX_MG || !configSane(t)) {
    r.source = Source::FALLBACK_RANGE;
    return r;
  }
  r.cfg = t;
  r.source = Source::RATIO;
  return r;
}

}  // namespace saw
