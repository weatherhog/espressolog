// 0a.9: the pump hold end to end on the host -- display frames through the
// REAL MachineContextTracker, makePumpRun() (pump_run.h, what main.cpp
// calls) and the real ShotDetector, in main.cpp's loop order: hand the
// detector what the tracker knew, drain the scale samples, then poll the
// display and feed the tracker its newest reading. The detector tests use a
// simulated tracker, which records a rise on the first frame after a gap;
// the real one records it on the second, and that difference ended the
// hold (review of 0379cd2).
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/pump_run.h"
#include <cstdio>
#include <cmath>
#include <cassert>
#include <vector>
#include <functional>

struct Gap { double from_s, to_s; };   // no frame decoded, seconds after the press

// One brew: press at P, timer counting from P+0.3 s until P+pump_off_s,
// the display holding the final value afterwards. Frames every 41 ms except
// in gaps; loop() every 50 ms; scale samples every 100 ms.
static std::vector<ShotResult> brew(const std::function<double(double)>& grams,
                                    double pump_off_s, const std::vector<Gap>& gaps,
                                    double secs = 60.0, uint32_t sample_phase_ms = 0) {
  ShotDetector d;
  MachineContextTracker m;
  const uint32_t base_ms = 100000;        // millis() at the start; micros() = 1000 x
  auto us = [](uint32_t ms) { return ms * 1000u; };
  const uint32_t P = base_ms + 3000;
  DisplayBus::Reading last;               // newest decoded frame
  uint32_t next_frame = base_ms, next_sample = base_ms + sample_phase_ms, poll_ms = 0, poll_us = 0;
  std::vector<ShotResult> out;
  for (uint32_t now = base_ms; now < P + (uint32_t)(secs * 1000); now += 50) {
    // 1. what the tracker knew at its last poll
    const bool fresh = last.mode != DisplayBus::Mode::NONE && (poll_us - last.at_us) <= 2000000u;
    d.setPumpRun(makePumpRun(poll_ms != 0, fresh, m, last.at_us, poll_us, poll_ms));
    // 2. drain the scale samples taken up to now
    for (; next_sample <= now; next_sample += 100) {
      double s = ((int32_t)(next_sample - P)) / 1000.0;
      if (d.feed(next_sample, (int32_t)llround(grams(s) * 1000.0))) out.push_back(d.result());
    }
    // 3. decode the frames up to now, then the tracker's poll
    for (; next_frame <= now; next_frame += 41) {
      double s = ((int32_t)(next_frame - P)) / 1000.0;
      bool dropped = false;
      for (const Gap& g : gaps) if (s >= g.from_s && s < g.to_s) dropped = true;
      if (dropped) continue;
      DisplayBus::Reading r;
      if (s >= 0.3 && s < pump_off_s + 5.0) {
        r.mode = DisplayBus::Mode::TIMER;
        double run = (s < pump_off_s ? s : pump_off_s) - 0.3;
        r.timer_dl = (uint16_t)floor(run * 10.0 + 1e-9);
      } else {
        r.mode = DisplayBus::Mode::TEMPERATURE;
        r.temp_c = 95;
      }
      r.at_us = us(next_frame);
      last = r;
    }
    poll_ms = now;
    poll_us = us(now);
    if (last.mode != DisplayBus::Mode::NONE) m.onReading(last, false);
  }
  return out;
}

// Shots 228/242's shape (detector_test.cpp, splitCurve): a jump to 14 g at
// 8 s, a sink to 8 g, the real pour from 13 s to 37 g.
static double split(double s) {
  if (s < 8.0) return 0.0;
  if (s < 9.3) return 14.0 * (s - 8.0) / 1.3;
  if (s < 13.0) { double k = (s - 9.3) / 0.8; if (k > 1) k = 1; return 14.0 - 6.0 * k; }
  double w = 8.0 + 1.6 * ((s < 31.0 ? s : 31.0) - 13.0);
  return w > 37.0 ? 37.0 : w;
}

int main() {
  // 1. The split, no gaps: one shot, flagged.
  {
    auto rs = brew(split, 32.0, {});
    printf("split, no gaps: %zu record(s)\n", rs.size());
    assert(rs.size() == 1 && rs[0].valid && rs[0].disturbed && rs[0].yield_final_mg > 36500);
    printf("1. the real tracker holds the split OK\n");
  }
  // 2. Frame gaps over the sink, 1.5-1.95 s, at two scale phases: the
  //    window where the first frame after the gap is past the 1.5 s bridge
  //    and the tracker has not yet recorded the rise (it needs a second
  //    agreeing frame). A sample judged in that one pass must not see
  //    pump-off. Swept, because whether a sample lands in that pass depends
  //    on where the gap ends against the scale's phase.
  {
    int cases = 0;
    for (uint32_t phase : {0u, 50u}) {
      for (int ms = 1500; ms <= 1950; ms += 25) {
        auto rs = brew(split, 32.0, {{10.0, 10.0 + ms / 1000.0}}, 60.0, phase);
        if (rs.size() != 1 || !rs[0].valid || rs[0].yield_final_mg <= 36500) {
          printf("split, frame gap %d ms over the sink, scale phase %u ms: %zu record(s)\n",
                 ms, phase, rs.size());
          assert(false);
        }
        ++cases;
      }
    }
    printf("split, frame gaps 1.5-1.95 s over the sink: one record in all %d cases\n", cases);
    printf("2. display gaps under 2 s keep the hold OK\n");
  }
  // 3. Pump-off is still seen: an ordinary shot stops near it -- within the
  //    ~0.5 s the read-past margin can add -- and is not flagged.
  {
    auto g = [](double s) { return s < 5.0 ? 0.0 : 1.8 * ((s < 30.0 ? s : 30.0) - 5.0); };
    auto rs = brew(g, 30.0, {});
    assert(rs.size() == 1);
    const double stop_s = ((int32_t)(rs[0].started_at_ms + rs[0].stop_ms - 103000)) / 1000.0;
    printf("ordinary shot: stop %.2f s after the press (pump off at 30.0, flat from 30.0)\n", stop_s);
    assert(rs[0].valid && !rs[0].disturbed && stop_s >= 29.9 && stop_s <= 30.8);
    printf("3. pump-off ends the hold OK\n");
  }
  // 4. A display gone for 3 s mid-hold is not known: 0a.8 for the sink
  //    inside it -- the split comes back. Documented, bounded.
  {
    auto rs = brew(split, 32.0, {{9.0, 12.0}});
    printf("split, display gone 3 s over the sink: %zu record(s)\n", rs.size());
    assert(rs.size() == 2);
    printf("4. a display silent over 2 s falls back to 0a.8 OK\n");
  }
  printf("\nall pump run tests passed\n");
  return 0;
}
