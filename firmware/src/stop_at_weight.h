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
static constexpr int32_t  MIN_FLOW_MGPS = 200;
static constexpr int32_t  MAX_FLOW_MGPS = 10000;
// The pump counts as running when the display's shot timer rose and a
// flowmeter edge arrived within this.
static constexpr uint32_t RUNNING_MS = 500;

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
  uint8_t  lever;          // which lever started the pump: 1 = 1Cup, 2 = 2Cup, else none
  bool     display_counting;  // the shot timer rose within RUNNING_MS
  bool     flow_counting;     // a flowmeter edge within RUNNING_MS
};

enum class Action : uint8_t {
  NONE,              // keep watching
  FIRE,              // press `lever` now; nothing more this shot
  PUMP_STOPPED,      // the threshold was reached but the pump was not running
                     // on both signals: no press, nothing more this shot
};

class Controller {
public:
  // Call when a new pour starts (the detector entered POURING).
  void newShot() { done = false; streak = 0; }
  bool finished() const { return done; }

  // The weight at which the stop press goes: the target, less what the lag
  // and the drip will still add.
  static int32_t threshold(const Config& c, int32_t flow_mgps) {
    int32_t lead = (int32_t)(((int64_t)flow_mgps * c.lag_ms) / 1000) + c.drip_mg;
    return c.target_mg - lead;
  }

  Action step(const Config& c, const Inputs& in) {
    if (done || c.target_mg <= 0 || !in.pouring) { streak = 0; return Action::NONE; }
    if (in.lever != 1 && in.lever != 2) { streak = 0; return Action::NONE; }
    if (in.now_ms - in.sample_ms > MAX_SAMPLE_AGE_MS) return Action::NONE;   // keep the streak
    if (in.sample_ms - in.pour_start_ms < MIN_POUR_MS) { streak = 0; return Action::NONE; }
    if (in.flow_mgps < MIN_FLOW_MGPS || in.flow_mgps > MAX_FLOW_MGPS) { streak = 0; return Action::NONE; }
    if (in.yield_mg < threshold(c, in.flow_mgps)) { streak = 0; return Action::NONE; }
    if (++streak < CONFIRM_SAMPLES) return Action::NONE;
    done = true;
    return in.display_counting && in.flow_counting ? Action::FIRE : Action::PUMP_STOPPED;
  }

private:
  bool done = false;
  uint8_t streak = 0;
};

}  // namespace saw
