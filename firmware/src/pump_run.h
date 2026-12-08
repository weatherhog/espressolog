#pragma once
// What the detector's pump hold is told on each loop() pass
// (ShotDetector::PumpRun, detector.h; detector 0a.9). A pure function, so the
// host test drives the real MachineContextTracker through display gaps into
// the real detector (pump_run_test.cpp): the tracker records a rise only on
// the second frame after a gap, which a simulated tracker would not show.
#include <stdint.h>
#include "detector.h"
#include "machine_context.h"

// live:     the display tap is on and the tracker has been polled.
// fresh:    the newest decoded frame is recent (main.cpp: !display_bus.stale()).
// m:        the tracker, as of its last poll.
// frame_us: the newest decoded frame -- what the tracker was just fed.
// poll_us/poll_ms: that poll's instant, in micros() and millis().
inline ShotDetector::PumpRun makePumpRun(bool live, bool fresh, const MachineContextTracker& m,
                                         uint32_t frame_us, uint32_t poll_us, uint32_t poll_ms) {
  ShotDetector::PumpRun pr;
  uint32_t start_us = 0, rise_us = 0;
  if (!live || !fresh || !m.runFacts(poll_us, start_us, rise_us)) return pr;
  // Back from the poll instant; all three lie before it (signed: micros()
  // wraps every ~71.6 min).
  auto back = [&](uint32_t us) {
    return poll_ms - (uint32_t)((int32_t)(poll_us - us) / 1000);
  };
  pr.known = true;
  pr.start_ms = back(start_us);
  pr.last_rise_ms = back(rise_us);
  // The last decoded frame, not the poll: polls go on through dropped
  // frames.
  pr.read_until_ms = back(frame_us);
  return pr;
}
