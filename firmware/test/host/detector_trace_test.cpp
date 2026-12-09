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
// A second family of traces sits on the detector's constants: steps and
// intervals of one less than, exactly and one more than each threshold,
// which random traces almost never hit.
//
// Not reached, as two changed comparisons that pass show: the exact
// millisecond a pump run is taken to have ended (pumpOnAt) and the exact
// one at which tick() gives up on a pour that never stopped.
//
// When it fails, the line it prints names a range of seeds. `--seed N` (or
// `--edge N`) prints every call of one trace; build the same file against
// the detector as it was and diff the two outputs.
//
// If the detector was meant to change: a change to what is stored needs a
// new detector version (CLAUDE.md, working rules). Then, in this directory,
// `make detector_trace_test && ./detector_trace_test --write-golden`, and
// commit the file. If only the traces changed, write the golden with the
// detector unchanged, so that the file still vouches for it.
//
// WRITING TRACES: never two draws in one argument list, as in
// f(between(..), between(..)). C++ leaves their order to the compiler, and
// g++ on x86-64 takes them right to left, so the golden would depend on
// where it was built.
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
static bool print_ = false;   // --seed, --edge: every call on stdout

struct Run {
  ShotDetector det;
  uint32_t t;            // the clock
  int32_t w;             // what is on the scale, mg
  uint32_t pulses = 0;
  int noise;             // mg, peak
  // The pump timer as the firmware would report it.
  bool pump_on = false, pump_reported = false;
  ShotDetector::PumpRun pump;
  bool edges = false;    // the pump report sits on the PUMP_* constants
  ShotState seen = ShotState::IDLE;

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
    if (print_) {
      printf("RECORD valid=%d fault=%d trunc=%d placement=%d disturbed=%d t0=%u stop_ms=%u at_stop=%d final=%d settle=%d peak=%d mean=%d win=%u..%u n=%u\n",
             r.valid, r.fault, r.truncated, r.placement, r.disturbed, r.started_at_ms, r.stop_ms,
             r.yield_at_stop_mg, r.yield_final_mg, r.settle_offset_mg, r.peak_flow_mgps, r.mean_flow_mgps,
             r.flow_win_start_ms, r.flow_win_end_ms, r.sample_count);
      for (uint16_t i = 0; i < r.sample_count; i++)
        printf("  S %u,%d,%u\n", r.samples[i].t_ms, r.samples[i].weight_mg, r.samples[i].inlet_pulses);
    }
    for (uint16_t i = 0; i < r.sample_count; i++) {
      mix(r.samples[i].t_ms); mix((uint32_t)r.samples[i].weight_mg);
      mix(r.samples[i].inlet_pulses); mix((uint16_t)r.samples[i].temp_dc);
    }
  }
  void after(const char* call, bool done) {
    mix(done); mix((uint8_t)det.state()); mix((uint32_t)det.flowNowMgps()); mix((uint32_t)det.baselineMg());
    if (print_)
      printf("%s t=%u w=%d -> %d state=%u flow=%d baseline=%d\n", call, t, w, done,
             (unsigned)det.state(), det.flowNowMgps(), det.baselineMg());
    // The firmware reads these two the moment the state changes, for the
    // live view, long before the record is finished.
    if (det.state() != seen) {
      seen = det.state();
      mix(det.result().started_at_ms); mix(det.result().stop_ms);
    }
    if (done) record();
  }
  void reportPump() {
    if (edges && pump_on) {
      // How long ago the timer rose and a frame was read, on the constants.
      static const int32_t AGO[] = {0, 100, 499, 500, 501, 999, 1000, 1001, 1499, 1500, 1501};
      const int32_t rise = AGO[rnd() % 11];
      const int32_t read = AGO[rnd() % 11];
      pump.last_rise_ms = t - (uint32_t)rise;
      pump.read_until_ms = t - (uint32_t)(read < rise ? read : rise);
    } else if (pump_on) {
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
    if (chance(30)) after("tick", det.tick(t - 1));
    reportPump();
    if (pump_on && chance(60)) pulses += (uint32_t)between(1, 4);
    const int32_t jitter = between(-noise, noise);
    after("feed", det.feed(t, w + jitter, pulses));
  }
  void hold(int ms) { for (int e = 0; e < ms; e += 100) step(0); }
  // Nothing from the scale for a while; loop() still ticks.
  void quiet(int ms) {
    for (int e = 0; e < ms; e += 250) { t += 250; reportPump(); after("tick", det.tick(t)); }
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
    if (chance(50)) {                                                                  // first drips
      const int32_t drip_rate = between(20, 250);
      const int32_t drip_ms = between(500, 8000);
      r->pour(drip_rate, drip_ms);
    }
    if (chance(15)) { r->w = between(-100, 100); r->step(0); }                            // tared as it drips
    const int rate = chance(10) ? between(4000, 12000) : between(400, 4000);
    r->pour(rate, chance(6) ? between(45000, 75000) : between(1500, 40000));
    if (chance(20)) {                                                                  // stalls, resumes
      const int32_t stall_rate = between(0, 60);
      const int32_t stall_ms = between(1000, 6000);
      r->pour(stall_rate, stall_ms);
      r->pour(rate, between(1000, 10000));
    }
    if (r->pump_on && chance(85)) r->pumpStop();
    switch (between(0, 6)) {
      case 0: r->step(-r->w + between(-200, 200)); r->hold(between(200, 5000)); break;   // lifted at once
      case 1:                                                                            // lifted while settling,
        r->hold(between(500, 4000));
        if (chance(40)) r->step(-r->w, 0, 0); else r->step(-r->w);                       // some in the previous sample's ms
        r->hold(between(200, 5000));
        break;
      case 2: r->hold(between(1000, 6000)); r->step(between(600, 30000)); r->hold(between(0, 8000)); break;  // something lands
      case 3: {                                                                          // drips on
        const int32_t late_rate = between(20, 150);
        const int32_t late_ms = between(2000, 12000);
        r->pour(late_rate, late_ms);
        break;
      }
      case 4: r->quiet(between(1000, 9000)); r->hold(between(0, 6000)); break;            // the scale goes away
      default: r->hold(between(6000, 12000)); break;                                     // left alone
    }
    if (chance(60)) { r->step(-r->w + between(-100, 100)); r->hold(between(0, 3000)); }   // cup gone
    if (r->pump_on) r->pumpStop();
  }
  r->quiet(10000);
  delete r;
}

// One less than, exactly, or one more than a constant.
static int32_t around(int32_t k) { return k + between(-1, 1); }
static int32_t weightEdge() {
  static const int32_t K[] = {
    ShotDetector::PARKED_FLOW_MGPS, ShotDetector::STOP_DELTA_MG, ShotDetector::ARM_BAND_MG,
    ShotDetector::DRIP_STEP_MG, ShotDetector::REJECT_MIN_MG, ShotDetector::LIFT_DROP_MG,
    ShotDetector::PLACEMENT_STEP_MG, ShotDetector::MAX_POUR_MGPS, ShotDetector::PLACEMENT_RISE_MG,
  };
  return around(K[rnd() % 9]);
}
static int32_t timeEdge() {
  static const uint32_t K[] = {
    ShotDetector::POUR_HOLD_MS, ShotDetector::PUMP_COUNTING_MS, ShotDetector::FLOW_WINDOW_MS,
    ShotDetector::ARM_HOLD_MS, ShotDetector::PLACEMENT_RISE_MS, ShotDetector::PUMP_GAP_MS,
    ShotDetector::STOP_WINDOW_MS, ShotDetector::LIFT_HOLD_MS, ShotDetector::PARKED_HOLD_MS,
    ShotDetector::SCALE_QUIET_MS, ShotDetector::SETTLE_MS, ShotDetector::ABORT_FLAT_MS,
  };
  return around((int32_t)K[rnd() % 12]);
}

// A trace with no noise whose steps and intervals sit on the constants.
static void edgeScenario(uint64_t seed) {
  rng_ = seed * 0xD1B54A32D192ED03ull + 7;
  Run* r = new Run;
  r->edges = true;
  r->t = (uint32_t)between(1, 500000);
  r->w = chance(50) ? between(20000, 300000) : 0;
  r->noise = 0;
  mix(seed);

  // One sample `ms` after the last, the weight `dw` different.
  auto at = [r](int32_t dw, int32_t ms) { r->step(dw, ms, ms); };
  // Flat for exactly `ms`, sampled every 100 ms and once at the end.
  auto flat = [&at](int32_t ms) {
    for (; ms > 100; ms -= 100) at(0, 100);
    at(0, ms);
  };
  // Up or down by an amount on a constant. Two draws, in two statements.
  auto signedEdge = []() {
    const int32_t k = weightEdge();
    return chance(50) ? k : -k;
  };

  for (int shot = between(1, 2); shot > 0; shot--) {
    // Arming, and what moves an armed scale.
    flat(timeEdge());
    for (int i = between(0, 3); i > 0; i--) {
      const int32_t dw = signedEdge();
      at(dw, 100);
      flat(timeEdge());
    }
    if (chance(80)) {
      const int32_t ago = timeEdge();
      r->pumpStart(ago);
    }
    // A pour at a rate on the onset threshold, or plainly over it.
    static const int32_t PER_100MS[] = {4, 5, 6, 29, 30, 31, 150, 999, 1000, 1001};
    const int32_t rate = PER_100MS[rnd() % 10];
    for (int i = between(3, 120); i > 0; i--) {
      at(rate, 100);
      if (rarely(40)) { const int32_t dw = signedEdge(); at(dw, 100); }
      if (rarely(40)) at(rate, timeEdge());
      if (rarely(10)) r->pulses += 70000;          // more than a sample's uint16 holds
    }
    const int32_t body = PER_100MS[6 + rnd() % 4];
    for (int i = between(0, 250); i > 0; i--) {
      at(body, 100);
      if (rarely(15)) { const int32_t dip = weightEdge(); at(-dip, 100); flat(timeEdge()); at(dip, 100); }
      if (rarely(10)) flat(timeEdge());
      if (rarely(10)) r->quiet(timeEdge());
      if (r->pump_on && rarely(10)) r->pumpStop();
      if (r->pump_on && rarely(5)) {
        const int32_t moved = around((int32_t)ShotDetector::PUMP_NEW_RUN_MS);
        r->pump.start_ms += (uint32_t)(chance(50) ? moved : -moved);   // the tracker re-dates the run
      }
    }
    if (r->pump_on && chance(70)) r->pumpStop();
    // The end, each part as long as a constant.
    for (int i = between(1, 5); i > 0; i--) {
      switch (between(0, 5)) {
        case 0: flat(timeEdge()); break;
        case 1: { const int32_t dw = weightEdge(); at(dw, 100); flat(timeEdge()); break; }        // lands, or drips
        case 2: { const int32_t dw = weightEdge(); at(-dw, 100); flat(timeEdge()); at(dw, 100); break; }  // dips, comes back
        case 3: at(-r->w, 100); flat(timeEdge()); break;                                          // taken
        case 4: r->quiet(timeEdge()); break;
        default: { const int32_t dw = weightEdge(); at(dw, timeEdge()); break; }
      }
    }
    if (r->pump_on) r->pumpStop();
    flat(between(6000, 9000));
    if (chance(50)) { at(-r->w, 100); flat(timeEdge()); }
  }
  r->quiet(10000);
  delete r;
}

static const unsigned RANDOM_SEEDS = 4000, EDGE_SEEDS = 4000, PER_LINE = 100;
static const char* GOLDEN = "detector_trace.golden";

// The golden, as text: one hash per hundred traces, then the totals.
static size_t run(char* out, size_t cap) {
  size_t n = 0;
  for (int family = 0; family < 2; family++) {
    const unsigned seeds = family ? EDGE_SEEDS : RANDOM_SEEDS;
    for (unsigned first = 1; first <= seeds; first += PER_LINE) {
      hash_ = 1469598103934665603ull;
      for (unsigned seed = first; seed < first + PER_LINE; seed++) {
        if (family) edgeScenario(seed); else scenario(seed);
      }
      n += (size_t)snprintf(out + n, cap - n, "%s %u-%u %016" PRIx64 "\n",
                            family ? "edge" : "seed", first, first + PER_LINE - 1, hash_);
    }
  }
  n += (size_t)snprintf(out + n, cap - n, "records=%u valid=%u fault=%u truncated=%u placement=%u disturbed=%u samples=%u\n",
                        counts_.records, counts_.valid, counts_.fault, counts_.truncated,
                        counts_.placement, counts_.disturbed, counts_.samples);
  return n;
}

int main(int argc, char** argv) {
  if (argc == 3 && (!strcmp(argv[1], "--seed") || !strcmp(argv[1], "--edge"))) {
    print_ = true;
    const uint64_t seed = strtoull(argv[2], nullptr, 10);
    if (argv[1][2] == 'e') edgeScenario(seed); else scenario(seed);
    return 0;
  }
  const bool write = argc == 2 && !strcmp(argv[1], "--write-golden");
  if (argc != 1 && !write) {
    fprintf(stderr, "usage: %s [--write-golden | --seed N | --edge N]\n", argv[0]);
    return 2;
  }
  static char got[8192], want[8192];
  const size_t n = run(got, sizeof(got));

  if (write) {
    FILE* f = fopen(GOLDEN, "wb");
    if (!f || fwrite(got, 1, n, f) != n || fclose(f) != 0) {
      fprintf(stderr, "cannot write %s (run from firmware/test/host)\n", GOLDEN);
      return 1;
    }
    printf("wrote %s: %s", GOLDEN, strstr(got, "records="));
    return 0;
  }
  FILE* f = fopen(GOLDEN, "rb");
  if (!f) { fprintf(stderr, "cannot read %s (run from firmware/test/host)\n", GOLDEN); return 1; }
  const size_t m = fread(want, 1, sizeof(want) - 1, f);
  fclose(f);
  want[m] = 0;
  if (strcmp(want, got) != 0) {
    // The first line that differs names the traces.
    const char *a = want, *b = got;
    while (*a && *a == *b) { a++; b++; }
    while (a > want && a[-1] != '\n') { a--; b--; }
    printf("FAIL  the detector no longer does what it did\n  was: %.*s\n  now: %.*s\n",
           (int)strcspn(a, "\r\n"), a, (int)strcspn(b, "\r\n"), b);
    return 1;
  }
  printf("detector trace: all OK (%u records)\n", counts_.records);
  return 0;
}
