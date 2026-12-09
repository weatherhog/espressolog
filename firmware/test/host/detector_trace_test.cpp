// Everything the shot detector does on a fixed set of made-up scale traces,
// reduced to one number and compared with the one in detector_trace.golden.
//
// The other detector tests say what the detector should do in cases someone
// thought of. This one says only that it still does what it did: cups put
// down and taken, pours of every rate, lifts, bumps, objects landing, gaps
// in the samples, bursts within one millisecond, a pump timer that agrees
// with the curve or not, and time wrapping. It is there so that a change to
// how the detector is written can be shown to change nothing.
//
// When it fails, the detector's behaviour changed. If that was the point,
// the change needs a new detector version (CLAUDE.md, working rules); then
// run `./detector_trace_test --write-golden` and commit the file.
#include "../../src/detector.h"
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static uint64_t hash_ = 1469598103934665603ull;
static void mix(uint64_t v) {
  for (int i = 0; i < 8; i++) { hash_ ^= (v >> (8 * i)) & 0xFF; hash_ *= 1099511628211ull; }
}

// A generator of our own: rand() differs between C libraries.
static uint64_t rng_ = 0;
static uint32_t rnd() {
  rng_ = rng_ * 6364136223846793005ull + 1442695040888963407ull;
  return (uint32_t)(rng_ >> 33);
}
static int32_t between(int32_t lo, int32_t hi) { return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1)); }
static bool chance(int percent) { return (int)(rnd() % 100) < percent; }
static bool rarely(int per_mille) { return (int)(rnd() % 1000) < per_mille; }

struct Counts { unsigned records, valid, fault, truncated, placement, disturbed, samples; };
static Counts counts_;

struct Run {
  ShotDetector det;
  uint32_t t;            // the clock
  int32_t w;             // what is on the scale, mg
  uint32_t pulses = 0;
  int noise;             // mg, peak
  // The pump timer as the firmware would report it.
  bool pump_on = false, pump_reported = false;
  ShotDetector::PumpRun pump;

  void record() {
    const ShotResult& r = det.result();
    counts_.records++;
    counts_.valid += r.valid; counts_.fault += r.fault; counts_.truncated += r.truncated;
    counts_.placement += r.placement; counts_.disturbed += r.disturbed;
    counts_.samples += r.sample_count;
    mix(r.valid); mix(r.fault); mix(r.truncated); mix(r.placement); mix(r.disturbed);
    mix(r.started_at_ms); mix(r.stop_ms);
    mix((uint32_t)r.yield_at_stop_mg); mix((uint32_t)r.yield_final_mg); mix((uint32_t)r.settle_offset_mg);
    mix((uint32_t)r.peak_flow_mgps); mix((uint32_t)r.mean_flow_mgps);
    mix(r.flow_win_start_ms); mix(r.flow_win_end_ms); mix(r.sample_count);
    for (uint16_t i = 0; i < r.sample_count; i++) {
      mix(r.samples[i].t_ms); mix((uint32_t)r.samples[i].weight_mg);
      mix(r.samples[i].inlet_pulses); mix((uint16_t)r.samples[i].temp_dc);
    }
  }
  void after(bool done) {
    mix(done); mix((uint8_t)det.state()); mix((uint32_t)det.flowNowMgps()); mix((uint32_t)det.baselineMg());
    if (done) record();
  }
  void reportPump() {
    if (pump_on) {
      if (chance(80)) pump.last_rise_ms = t;      // the timer counted up
      if (chance(90)) pump.read_until_ms = t;     // a frame was decoded
    } else if (pump_reported && chance(70)) {
      pump.read_until_ms = t;                     // frames go on, the timer stands
    }
    if (pump_reported) det.setPumpRun(pump);
  }
  // One sample period: maybe a tick, the pump report, the sample.
  void step(int32_t dw, int dt_lo = 90, int dt_hi = 110) {
    w += dw;
    t += (uint32_t)between(dt_lo, dt_hi);
    if (chance(30)) after(det.tick(t - 1));
    reportPump();
    if (pump_on && chance(60)) pulses += (uint32_t)between(1, 4);
    after(det.feed(t, w + between(-noise, noise), pulses));
  }
  void hold(int ms) { for (int e = 0; e < ms; e += 100) step(0); }
  // Nothing from the scale for a while; loop() still ticks.
  void quiet(int ms) {
    for (int e = 0; e < ms; e += 250) { t += 250; reportPump(); after(det.tick(t)); }
  }
  void pumpStart(int32_t ago_ms) {
    pump_on = true;
    pump_reported = chance(85);
    pump.known = true;
    pump.start_ms = t - (uint32_t)ago_ms;
    pump.last_rise_ms = t;
    pump.read_until_ms = t;
  }
  void pumpStop() {
    pump_on = false;
    if (chance(15)) pump.known = false;   // the display went away
  }
  void pour(int rate_mgps, int ms) {
    for (int e = 0; e < ms; e += 100) {
      step(rate_mgps / 10 + between(-rate_mgps / 40, rate_mgps / 40));
      if (rarely(5)) { step(-between(200, 4000)); step(between(200, 4000)); }         // a bump
      if (rarely(2)) step(between(1000, 30000));                                     // something lands
      if (rarely(3)) {                                                               // a dip that stays a while
        const int32_t dip = between(5200, 12000);
        step(-dip); hold(between(300, 3500)); step(dip);
      }
      if (rarely(5)) { for (int i = between(2, 5); i > 0; i--) step(between(-50, 300), 0, 0); }  // a burst in one ms
      if (rarely(3)) quiet(between(500, 4000));
      if (pump_on && rarely(4)) pumpStop();
      if (pump_on && rarely(3)) pumpStart(0);                                         // a new run
    }
  }
};

static void scenario(uint64_t seed) {
  rng_ = seed * 0x9E3779B97F4A7C15ull + 1;
  Run* r = new Run;
  // Most runs start a little after boot, some just before millis() wraps.
  r->t = chance(8) ? 0xFFFFFFFFu - (uint32_t)between(1000, 60000) : (uint32_t)between(1, 2000000);
  r->w = chance(30) ? between(-300, 300) : 0;
  r->noise = chance(70) ? between(0, 30) : between(30, 200);
  mix(seed);

  for (int shot = between(1, 3); shot > 0; shot--) {
    r->hold(between(0, 3000));
    if (chance(80)) { r->step(between(20000, 400000)); r->hold(between(0, 2500)); }   // a cup
    if (chance(30)) { r->w = between(-200, 200); r->step(0); r->hold(between(0, 1500)); }  // a tare
    if (chance(85)) r->pumpStart(between(0, 12000));
    if (chance(50)) r->pour(between(20, 250), between(500, 8000));                      // first drips
    if (chance(15)) { r->w = between(-100, 100); r->step(0); }                            // tared as it drips
    const int rate = chance(10) ? between(4000, 12000) : between(400, 4000);
    r->pour(rate, chance(6) ? between(45000, 75000) : between(1500, 40000));
    if (chance(20)) { r->pour(between(0, 60), between(1000, 6000)); r->pour(rate, between(1000, 10000)); }  // stalls, resumes
    if (r->pump_on && chance(85)) r->pumpStop();
    switch (between(0, 6)) {
      case 0: r->step(-r->w + between(-200, 200)); r->hold(between(200, 5000)); break;   // lifted at once
      case 1:                                                                            // lifted while settling,
        r->hold(between(500, 4000));
        if (chance(40)) r->step(-r->w, 0, 0); else r->step(-r->w);                       // some in the previous sample's ms
        r->hold(between(200, 5000));
        break;
      case 2: r->hold(between(1000, 6000)); r->step(between(600, 30000)); r->hold(between(0, 8000)); break;  // something lands
      case 3: r->pour(between(20, 150), between(2000, 12000)); break;                    // drips on
      case 4: r->quiet(between(1000, 9000)); r->hold(between(0, 6000)); break;            // the scale goes away
      default: r->hold(between(6000, 12000)); break;                                     // left alone
    }
    if (chance(60)) { r->step(-r->w + between(-100, 100)); r->hold(between(0, 3000)); }   // cup gone
    if (r->pump_on) r->pumpStop();
  }
  r->quiet(10000);
  delete r;
}

int main(int argc, char** argv) {
  const char* path = "detector_trace.golden";
  for (uint64_t seed = 1; seed <= 4000; seed++) scenario(seed);

  char line[160];
  snprintf(line, sizeof(line), "%016" PRIx64 " records=%u valid=%u fault=%u truncated=%u placement=%u disturbed=%u samples=%u\n",
           hash_, counts_.records, counts_.valid, counts_.fault, counts_.truncated,
           counts_.placement, counts_.disturbed, counts_.samples);

  if (argc > 1 && !strcmp(argv[1], "--write-golden")) {
    FILE* f = fopen(path, "w");
    if (!f || fputs(line, f) < 0 || fclose(f) != 0) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    printf("wrote %s: %s", path, line);
    return 0;
  }
  char want[160] = "";
  FILE* f = fopen(path, "r");
  if (!f || !fgets(want, sizeof(want), f)) { fprintf(stderr, "cannot read %s\n", path); return 1; }
  fclose(f);
  if (strcmp(want, line) != 0) {
    printf("FAIL  the detector no longer does what it did\n  was: %s  now: %s", want, line);
    return 1;
  }
  printf("detector trace: all OK (%u records)\n", counts_.records);
  return 0;
}
