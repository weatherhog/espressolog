#pragma once
#include <stdint.h>
#include <stddef.h>

// The two taps that read the machine's own wiring: the flowmeter and the
// lever switches. Pure logic, no Arduino and no clock of its own: main.cpp
// owns the interrupt and the polling, this owns every decision, so it is
// host-tested (test/host/machine_io_test.cpp).
//
// Both taps are read-only dividers into a GPIO (invariant 1). The values
// and the measured node impedances are in docs/reference/taps-and-dividers.md;
// what matters here is what the levels mean:
//
//   flowmeter `#`  Digmesa FHKSC, NPN open collector. Pulled HIGH by the
//                  machine board's 10.04 k pull-up (measured 4.69 V) and
//                  pulses LOW; at rest it can sit either way. Count
//                  falling edges.
//   switches       +5 V -> 100 R -> switch common -> direction line.
//                  Idle LOW, pressed HIGH (measured).

// ---------------------------------------------------------------------------
// Flowmeter pulse counting.
//
// Raw pulses only, never millilitres (invariant 3).
//
// Datasheet, part #932-9525-B (1.00 mm orifice, 0 deg):
// fact:digmesa-k-factor@1 2382 pulses/L
// 2382 pulses/L, 0.41 g/pulse, rated 0.033-0.40 L/min. The rated range is
// where K is specified, not a hydraulic limit.
//
// What the counts measured in the machine are is unresolved: they run at
// several times the datasheet figure (docs/reference/flowmeter-j4.md).
// Derive nothing from them until that is settled.
class PulseCounter {
public:
  // Glitch floor. Espresso flow is about 2 ml/s; at the datasheet's
  // 2382 pulses/L that is about 4.8 Hz, and the sensor's rated maximum
  // (0.40 L/min) is 15.9 Hz, a 63 ms period. 2 ms rejects nothing real
  // below 500 Hz and limits contact bounce and switching noise.
  //
  // On a measured shot it rejected far more edges than it counted (about
  // 128 per second against 22 counted, on the bench rig), in bursts
  // shorter than 2 ms. Do not raise it to swallow mains hum: that would also swallow a
  // real signal near 100 Hz and hide a bad tap.
  static constexpr uint32_t MIN_PERIOD_US = 2000;   // the default

  // Settable at run time for a bench run that compares filter widths
  // (`flow filter <us>`; docs/reference/flowmeter-j4.md, "Further runs").
  // Not saved: a width left over from a bench run must not shape months of
  // shot data. A reboot restores the default.
  void setMinPeriodUs(uint32_t us) { min_period_us = us; }
  uint32_t minPeriodUs() const { return min_period_us; }

  // One timestamped falling edge, in ISR arrival order. Returns true if it
  // was counted, false if the glitch filter ate it.
  //
  // The filter bounds the RATE of false counts, not their total: sustained
  // noise is counted once per MIN_PERIOD_US, so 50 ms of 10 kHz noise gives
  // 25 phantom pulses. `glitches()` is therefore a diagnostic: a large
  // rejected count means the counted one is suspect too.
  bool feedEdge(uint32_t t_us);

  // Free-running since boot and never reset: users take differences across
  // it.
  uint32_t total() const { return counted; }
  uint32_t glitches() const { return rejected; }

  // Forget the diagnostics, keep the running total. main.cpp calls this when
  // the tap is enabled: with `flow on` on an unconnected pin the input
  // floats and racks up rejected edges that say nothing about the tap fitted
  // later. `counted` is not reset: the detector takes a difference across
  // it, and a jump there would corrupt a shot.
  void resetDiagnostics() { rejected = 0; }

  // Microseconds since the last counted pulse; UINT32_MAX if none yet.
  //
  // Only meaningful under about 71 minutes: micros() wraps there, so a
  // longer idle reads as elapsed modulo 71 min. main.cpp tracks long idle
  // times on millis().
  uint32_t sinceLastUs(uint32_t now_us) const {
    return have_last ? (uint32_t)(now_us - last_us) : UINT32_MAX;
  }

private:
  uint32_t min_period_us = MIN_PERIOD_US;
  uint32_t counted = 0;
  uint32_t rejected = 0;
  uint32_t last_us = 0;
  bool     have_last = false;
};

// A diagnostic for one open question (docs/reference/flowmeter-j4.md, "The
// time between pulses"): are the counted pulses one per sensor period, or
// does the tap count both edges of each period? The interrupt fires on
// falling edges only, but a slow or noisy rising edge produces falling
// edges too.
//
// Two measures, neither stored with a shot:
//
//  - the pin level the ISR read just after each counted edge. A true
//    falling edge reads low. A count taken on the way up may read either,
//    so this one is suggestive, not decisive.
//  - the pin level between counted pulses, sampled by loop(). If every
//    count is a true falling edge, each interval is low and then high
//    ("mixed"). If every other count is taken on the rising edge, intervals
//    alternate between all low and all high.
//
// Samples closer than SETTLE_US to the pulse before them are left out, to
// stay clear of the burst of rejected edges around an edge. An interval
// needs MIN_SAMPLES to be classified; 90 % one level counts as that level.
class EdgeLevels {
public:
  static constexpr uint32_t SETTLE_US   = 3000;
  static constexpr uint16_t MIN_SAMPLES = 3;

  // A counted pulse: closes the interval before it and opens the next.
  void onCounted(uint32_t t_us, bool level_at_edge) {
    if (level_at_edge) edge_high++; else edge_low++;
    if (open) classify();
    open = true;
    last_us = t_us;
    n_low = n_high = 0;
  }

  // The pin level read by loop() at t_us.
  void onSample(uint32_t t_us, bool level) {
    if (!open) return;
    uint32_t age = t_us - last_us;
    if (age < SETTLE_US) return;
    // No pulse for this long is a pause, not an interval between pulses.
    if (age > MAX_INTERVAL_US) { open = false; return; }
    if (level) { if (n_high < UINT16_MAX) n_high++; }
    else       { if (n_low  < UINT16_MAX) n_low++; }
  }

  void reset() { *this = EdgeLevels(); }

  uint32_t edgeLow()  const { return edge_low; }
  uint32_t edgeHigh() const { return edge_high; }
  uint32_t allLow()   const { return iv_low; }
  uint32_t allHigh()  const { return iv_high; }
  uint32_t mixed()    const { return iv_mixed; }
  uint32_t tooFew()   const { return iv_few; }

private:
  static constexpr uint32_t MAX_INTERVAL_US = 200000;

  void classify() {
    uint32_t n = (uint32_t)n_low + n_high;
    if (n < MIN_SAMPLES)        iv_few++;
    else if (n_low * 10 >= n * 9)  iv_low++;
    else if (n_high * 10 >= n * 9) iv_high++;
    else                        iv_mixed++;
  }

  bool     open = false;
  uint32_t last_us = 0;
  uint16_t n_low = 0, n_high = 0;
  uint32_t edge_low = 0, edge_high = 0;
  uint32_t iv_low = 0, iv_high = 0, iv_mixed = 0, iv_few = 0;
};

// ---------------------------------------------------------------------------
// Lever switches, all four direction lines.
//
// The levers are momentary (ON-OFF-ON, spring return to centre) and the
// machine latches: a short press starts the stored cycle or stops a running
// one, and the lever is back at centre long before the cycle ends. So a
// line level never means "a shot is in progress"; it means "a press is
// happening now". An event's duration is the press, not the brew.
//
// A hold past about 2 s reprograms that direction's stored duration. That
// is the machine changing its own configuration, so it is logged loudly.
class SwitchBank {
public:
  // The order of the GPIOs in SW_PINS (app.h), not of the J2 connector, which runs
  // +5 V, Steam, 2Cup, 1Cup, Water (measured).
  enum Line : uint8_t { ONE_CUP = 0, TWO_CUP, STEAM, HOT_WATER, N_LINES };

  // Bounce on a lever switch lasts up to a few ms. 20 ms is well past it
  // and well short of the shortest human press. It also covers the ~60 us
  // low pulse GPIO1-17 emit at power-up (docs/reference/board.md), which a
  // line that reads a press as HIGH could not take for one anyway.
  static constexpr uint32_t DEBOUNCE_MS  = 20;
  // The reprogram threshold, from the machine's observed behaviour ("over
  // about 2 s"), not from a datasheet. Flagged, never acted on.
  static constexpr uint32_t REPROGRAM_MS = 2000;

  struct Event {
    uint8_t  line;            // Line
    uint32_t pressed_at_ms;   // backdated to the first edge, not to confirmation
    uint32_t duration_ms;
    bool     reprogram;       // held long enough to have rewritten the timer
    // The press edge was never seen: the line already read high on the
    // first poll, so pressed_at_ms is when the firmware started looking and
    // duration_ms measures nothing. `reprogram` is forced false on these:
    // an unseen press is not evidence that the machine rewrote its stored
    // duration, and a floating line would otherwise raise that alarm.
    bool     synthetic;
  };

  // Raw levels for all four lines, true = pressed (line high). Timestamps
  // come from the caller so this stays host-testable and so a stretched
  // loop() distorts nothing it does not have to.
  void feed(uint32_t t_ms, const bool level[N_LINES]);

  // Forget every line and drop any queued event. main.cpp calls this when
  // the tap is enabled: otherwise a level adopted from a floating line
  // during an earlier `switches on` survives `switches off`, and the first
  // poll afterwards emits a release whose duration is the time in between.
  void reset();

  // Drain completed events. More than one can complete in a single feed(),
  // when both levers are released in the same tick.
  bool popEvent(Event& out);

  bool pressed(uint8_t line) const {
    return line < N_LINES && st[line].stable;
  }
  // True when the current press was never seen starting: the line already
  // read high on the first poll. Callers must not present such a press as
  // evidence of anything (a floating line reads like this).
  bool pressedSynthetic(uint8_t line) const {
    return line < N_LINES && st[line].stable && st[line].adopted;
  }
  // How long the current press has been held, 0 if not pressed. Lets
  // `status` show a stuck line; no event is made up for one.
  uint32_t heldMs(uint8_t line, uint32_t now_ms) const {
    if (line >= N_LINES || !st[line].stable) return 0;
    return now_ms - st[line].since_ms;
  }
  uint32_t dropped() const { return lost; }

  static const char* lineName(uint8_t line);

private:
  struct LineState {
    bool     stable = false;      // debounced level
    bool     cand = false;        // candidate awaiting confirmation
    uint32_t cand_since = 0;      // when the candidate first appeared
    uint32_t since_ms = 0;        // when the current stable level began
    bool     init = false;
    bool     adopted = false;     // stable==true was assumed at init, not witnessed
  };
  static constexpr size_t EV_N = 8;

  LineState st[N_LINES];
  Event     q[EV_N];
  size_t    q_head = 0, q_count = 0;
  uint32_t  lost = 0;

  void push(const Event& e);
};
