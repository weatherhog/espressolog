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
// Flow outside this is not a pour (a cup lifted, a knock): no press on it.
// Shots run ~1.4 to 2.3 g/s; an empty basket or a gushing puck 4 to 9 g/s
// (shot of 2026-12-15: mean 4.4, peak 9.4).
static constexpr int32_t  MIN_FLOW_MGPS = 200;
static constexpr int32_t  MAX_FLOW_MGPS = 12000;
// Flow over JUMP_FLOW_MGPS is a jump (the 2Cup scale jump, 12 to 16 g at
// ~10 g/s, detector.h; a knock) unless it lasts SUSTAIN_MS: then it is a
// fast pour and counts. A jump is held off JUMP_HOLD_MS after its last
// sample: the detector's flow is a 700 ms window, so it falls back under
// 5 g/s while the weight still sits at the jump's top.
static constexpr int32_t  JUMP_FLOW_MGPS = 5000;
static constexpr uint32_t SUSTAIN_MS     = 2500;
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
static constexpr uint32_t JUMP_HOLD_MS = 1500;
// The threshold must stay above this at the highest flow allowed.
static constexpr int32_t  MIN_THRESHOLD_MG = 5000;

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
};

class Controller {
public:
  // Call when a new pour starts (the detector entered POURING).
  void newShot() { done = false; streak = 0; jumped = false; in_high = false; sustained = false; }
  bool finished() const { return done; }

  // The weight at which the stop press goes: the target, less what the lag
  // and the drip will still add.
  static int32_t threshold(const Config& c, int32_t flow_mgps) {
    int32_t lead = (int32_t)(((int64_t)flow_mgps * c.lag_ms) / 1000) + c.drip_mg;
    return c.target_mg - lead;
  }

  Action step(const Config& c, const Inputs& in) {
    if (done || c.target_mg <= 0 || !in.pouring) { streak = 0; return Action::NONE; }
    if (in.hand_pressed) { done = true; return Action::HAND; }
    if (in.now_ms - in.sample_ms > MAX_SAMPLE_AGE_MS) { streak = 0; return Action::NONE; }
    // High flow is tracked from the first sample, so a jump just before
    // MIN_POUR_MS is still held off after it.
    if (in.flow_mgps > JUMP_FLOW_MGPS) {
      if (!in_high) { in_high = true; high_since = in.sample_ms; }
      if (in.sample_ms - high_since >= SUSTAIN_MS) sustained = true;
      if (!sustained || in.flow_mgps > MAX_FLOW_MGPS) {
        jumped = !sustained; jump_ms = in.sample_ms; streak = 0; return Action::NONE;
      }
    } else if (in_high) {
      in_high = false;
      sustained = false;   // the next high run is judged afresh
    }
    if (in.sample_ms - in.pour_start_ms < MIN_POUR_MS) { streak = 0; return Action::NONE; }
    if (jumped && in.sample_ms - jump_ms < JUMP_HOLD_MS) { streak = 0; return Action::NONE; }
    if (in.flow_mgps < MIN_FLOW_MGPS) { streak = 0; return Action::NONE; }
    if (in.yield_mg < threshold(c, in.flow_mgps)) { streak = 0; return Action::NONE; }
    if (++streak < CONFIRM_SAMPLES) return Action::NONE;
    done = true;
    if (!leverIsThisShots(in)) return Action::NOT_PINNED;
    return in.display_counting && in.flow_counting ? Action::FIRE : Action::PUMP_STOPPED;
  }

private:
  bool done = false;
  uint8_t streak = 0;
  bool jumped = false;      // a short high run ended: hold until jump_ms + JUMP_HOLD_MS
  uint32_t jump_ms = 0;
  bool in_high = false;     // flow is over JUMP_FLOW_MGPS now
  bool sustained = false;   // and has been for SUSTAIN_MS: a fast pour
  uint32_t high_since = 0;
};

}  // namespace saw
