#pragma once
// 0a.9: what the detector's pump hold is told each loop() pass
// (ShotDetector::PumpRun, detector.h). Pure, so the host test can drive the
// real MachineContextTracker through display gaps into the real detector
// (pump_run_test.cpp) -- a simulated tracker missed that the tracker records
// a rise only on the second frame after a gap (review of 0379cd2).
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
  // The last DECODED frame, not the poll: polls go on through dropped
  // frames (review of 5e7653f).
  pr.read_until_ms = back(frame_us);
  return pr;
}
