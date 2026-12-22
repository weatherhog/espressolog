// Espresso shot logger firmware: BLE scales in, shot detection, records
// spooled to LittleFS and uploaded over HTTP with delete-on-confirm. The
// machine is read; it is driven only by `press`, `drivetest` and the stop
// press of `target` (CLAUDE.md, invariant 1). The bench commands `selftest` and
// `drive` are described where they are defined.

#include "app.h"
#include "press.h"

// The PWA trusts machine timers from 0.16.1 up (web/src/shotTime.js), so a
// version at or above that must carry the timer fix. For builds reporting
// 0.15.1 or 0.16.0 the version does not say which pin the bench `drive`
// command reads the 1Cup photoMOS 1 Q on (GPIO1 or GPIO11): `drive status`
// prints the pin. Earlier builds read GPIO1; 0.15.2 and 0.16.1 onward read
// GPIO11.
const char* FIRMWARE_VERSION = "0.24.0";
const char* DETECTOR_VERSION = "0a.9";

ScaleManager scales;
ShotDetector detector;
static WeighingDetector weighing[2];   // per role: yield, dose
Spool spool;
Net net;
static QueueHandle_t sample_queue;
bool raw_stream = true;
bool spool_ok = false;

// Weighings can complete on the dose scale while the yield scale is
// mid-pour; finished events wait here and reach flash only when no shot is
// in progress — invariant 2 holds globally, not per-scale.
struct PendingWeighing { uint8_t role; WeighingDetector::Event ev; };
static PendingWeighing pending_w[8];
static size_t pending_w_n = 0;

// ---------------------------------------------------------------- display bus
// The machine's own front display, tapped read-only at J5. Protocol and bit
// offsets are in display.h; the probe point is in
// docs/reference/display-bus.md. Idle it carries boiler temperature; during
// a brew it carries the machine's own shot timer, which is a truer
// pump-on/pump-off boundary than a scale can infer.
//
// OFF BY DEFAULT, enabled with `display on` (persisted in NVS). An
// unconnected input floats and would fire this ISR on mains hum at 100 Hz
// forever, so the interrupt is only attached once the tap is actually wired.
//
// Level conditioning. The bus is 5 V and these pins are NOT 5 V tolerant:
//
//     J5 line --[ 8.2K ]--+-- GPIO
//                         +--[ 16.4K ]-- GND   (two 8.2K in series)
//
// fact:divider-j5-shunt@1 16.4 K
// With the 16.4 K shunt the pin sees 3.33 V if the line is push-pull (above
// VDD, but the clamp is not conducting) and 2.80 V if it is open-drain
// through the machine's 4.7K pull-ups (VIH is 2.48 V); the machine's own
// high drops from 5.0 V to 4.20 V against a display needing 3.5 V. All
// calculated, none metered, and whether the line is open-drain or push-pull
// has not been tested. Never 15K: it fails its tolerance corner. Do NOT
// enable an internal pull-down: 45K in parallel with the shunt drops the
// open-drain case to 2.41 V and the pin stops reading high.
// docs/reference/taps-and-dividers.md has the arithmetic and how to meter it.
// DISPLAY_CLK_PIN (GPIO4) and DISPLAY_DATA_PIN (GPIO5) are in app.h.

static DisplayBus display_bus;
bool display_on = false;

// Same producer/consumer split as the BLE path: the ISR does nothing but
// stamp and enqueue, loop() is the single consumer. A plain ring rather than
// a FreeRTOS queue only because these edges arrive at ~10 kHz rather than the
// scales' 10 Hz, and per-edge queue overhead at that rate is not worth it.
// Framing is deliberately NOT done here — it lives in DisplayBus::feedEdge so
// the logic that ships is the logic the host tests exercise, and so no flash
// read can ever happen inside the ISR.
struct DbusEdge { uint32_t t_us; uint8_t bit; };
static constexpr uint16_t DBUS_RING = 512;      // 511 usable slots: ~50 ms of a burst at 9.9 kHz, but the bus
                                                 // averages ~3000 edges/s, so the ring holds ~170 ms of average
                                                 // traffic and ~135 ms of the densest (docs/reference/display-bus.md)
static volatile DbusEdge dbus_ring[DBUS_RING];
static volatile uint16_t dbus_head = 0, dbus_tail = 0;
static volatile uint32_t dbus_dropped = 0;
static uint32_t dbus_frames = 0;
// micros() of the newest clock edge, for ntcNow(): it converts only while
// the bus is between frames.
static volatile uint32_t dbus_last_edge_us = 0;
static volatile bool     dbus_any_edge = false;

static void IRAM_ATTR dbusIsr() {
  dbus_last_edge_us = micros();
  dbus_any_edge = true;
  uint16_t h = dbus_head;
  uint16_t nxt = (uint16_t)((h + 1) % DBUS_RING);
  if (nxt == dbus_tail) { dbus_dropped++; return; }   // consumer stalled
  dbus_ring[h].t_us = micros();
  dbus_ring[h].bit  = gpio_get_level((gpio_num_t)DISPLAY_DATA_PIN) ? 1 : 0;
  dbus_head = nxt;
}

// What the machine contributes to a shot record. The logic lives in
// machine_context.h so it can be host-tested: a previous shot's timer
// leaking into the next, or setpoint_touched staying true for the whole
// boot, are bugs a suite that cannot reach this code does not catch.
MachineContextTracker machine_ctx;

// Idempotent, like flowSetEnabled and switchesSetEnabled. `display on` while
// already on zeroes the frame and drop counters, which is the only way to get
// a per-event figure out of them: both are free-running since boot and nothing
// else resets them. With an early return when already on, "`display on`,
// one flush, then read dropped" could not be done without a reboot.
//
// Interrupt detached before the ring is zeroed, for the same race reason.
static uint32_t frames_seen = 0;      // dbus_frames as machineContextPoll last saw it
static uint32_t dbus_watch_ms = 0;    // millis() when the tap was last switched on (not micros:
                                      // a 71-min wrap would break the silence check)
static DisplayWatch dwatch;            // v6: the first-activity judgement (display_watch.h)
static uint32_t ctx_last_poll_ms = 0; // when machineContextPoll last ran
static uint32_t ctx_last_poll_us = 0; // the same instant in micros() (for PumpRun)

void displaySetEnabled(bool on) {
  const bool was_on = display_on;
  if (display_on) detachInterrupt(digitalPinToInterrupt(DISPLAY_CLK_PIN));
  if (on) {
    pinMode(DISPLAY_CLK_PIN, INPUT);
    pinMode(DISPLAY_DATA_PIN, INPUT);
    dbus_head = dbus_tail = 0;
    dbus_frames = dbus_dropped = 0;
    frames_seen = 0;   // else the zeroing above reads as a new frame
    dwatch.enable(millis());   // every enable: the ring was just cleared
    display_bus.beginCapture();   // drop the in-progress frame; see display.h
    attachInterrupt(digitalPinToInterrupt(DISPLAY_CLK_PIN), dbusIsr, RISING);
  }
  display_on = on;
  // Off, on or re-attached: the machine may have been edited while nothing
  // watched, so a remembered setpoint is no longer the machine's.
  machine_ctx.forgetSetpoint();
  // And whether the machine was switched on while nothing watched (v6) --
  // only when the tap actually changed: `display on` while on (the counter
  // reset) must not turn an exact on-time into a lower bound.
  // The watch start is moved only on a real change, for the same reason.
  if (on != was_on) {
    dbus_watch_ms = millis();
    machine_ctx.watchBusAgain(dbus_watch_ms);
  }
}

static void pollDisplay() {
  if (!display_on) return;
  const uint32_t drain_start = millis();
  while (dbus_tail != dbus_head) {
    DbusEdge e = { dbus_ring[dbus_tail].t_us, dbus_ring[dbus_tail].bit };
    dbus_tail = (uint16_t)((dbus_tail + 1) % DBUS_RING);
    if (display_bus.feedEdge(e.t_us, e.bit)) dbus_frames++;
  }
  if (display_bus.poll(micros())) dbus_frames++;   // bus went quiet mid-frame
  // v6: feed the first-activity judgement once per drain (display_watch.h).
  uint32_t first_us = 0;
  const bool have_first = display_bus.firstFrameUs(&first_us);
  const uint32_t now = millis();
  dwatch.afterDrain(drain_start, now, dbus_dropped, have_first,
                    have_first ? now - (micros() - first_us) / 1000 : 0);
}


static void machineContextPoll() {
  if (!display_on) return;
  // v6: any decoded frame means the machine is on (onBusFrame), which also
  // needs the previous poll's time: only silence a poll witnessed counts.
  const uint32_t now = millis();
  const uint32_t prev = ctx_last_poll_ms;
  ctx_last_poll_ms = now;
  ctx_last_poll_us = micros();
  if (dbus_frames != frames_seen) {
    frames_seen = dbus_frames;
    if (!machine_ctx.busSeen() && dwatch.first_noted) {
      // The first frame since watching started, judged on its OWN time: a
      // power-up is frame-silent until +4.1 s, a running machine is not.
      // Logged so one boot on a shared power strip shows the margin. Judged
      // in pollDisplay(), where the drops are known (display_watch.h).
      machine_ctx.onFirstFrame(dwatch.first_frame_ms, dwatch.first_silence, now);
      Serial.printf("# machine: first display activity %lu ms after watching started, %lu ms of whole capture before it -> %s\n",
                    (unsigned long)(dwatch.first_frame_ms - dbus_watch_ms), (unsigned long)dwatch.first_silence,
                    dwatch.first_silence >= MachineContextTracker::POWERUP_SILENCE_MS
                    ? "switched on (on-time exact)" : "already running, or not enough seen (on-time a lower bound)");
    } else {
      machine_ctx.onBusFrame(now, prev);
    }
  }
  machine_ctx.onReading(display_bus.reading(), display_bus.setpointTouched(), ntcNow());
}

// How fresh a display reading must be to be believed about the CURRENT state.
// The bus frames every ~41 ms, so 2 s is ~50 frames of slack.
//
// NOT MachineContextTracker::BOILER_MAX_AGE_US. That is a DATA-ATTRIBUTION
// bound ("how old a pre-shot temperature may be and still be called this
// shot's", deliberately 60 s) and a different decision; reusing it would
// couple the two.
//
// The micros() aliasing in DisplayBus::stale() is REDUCED, NOT REMOVED: a
// last-seen TIMER frame still reads fresh for 2 s out of every 71.58 min.
// Nothing below may take an irreversible action on that, which is why the
// press guards are not cleared here (machineBusy(), brew_guard.h).
static constexpr uint32_t DISPLAY_FRESH_US = 2000000;

// The machine is on and its display bus is decoding now.
// A frame decoded within `us`: for a reading that must be current.
bool displayFrameWithin(uint32_t us) { return display_on && !display_bus.stale(micros(), us); }
bool displayFresh() {
  return display_on && !display_bus.stale(micros(), DISPLAY_FRESH_US);
}

// The machine display on the live stream, for the PWA. Radio only, no flash,
// so it is safe during a shot (invariant 2). The rules live in
// live_display.h, where they are host-tested.
static LiveDisplayGate live_display;

static void liveDisplay(uint32_t now_ms) {
  if (!display_on) return;
  char frame[128];
  if (live_display.poll(display_bus.reading(), display_bus.stale(micros(), DISPLAY_FRESH_US),
                        net.liveUp(), now_ms, frame, sizeof(frame))) {
    if (net.sendLive(frame)) live_display.sent(now_ms);
    else                     live_display.failed(now_ms);
  }
}

void printDisplay(Stream& out) {
  if (!display_on) {
    out.println("# display bus off — 'display on' once the J5 tap is wired");
    return;
  }
  const DisplayBus::Reading& r = display_bus.reading();
  const char* mode = r.mode == DisplayBus::Mode::TEMPERATURE ? "temp"
                   : r.mode == DisplayBus::Mode::TIMER       ? "timer"
                   : r.mode == DisplayBus::Mode::SETPOINT    ? "setpoint"
                   : r.mode == DisplayBus::Mode::TARGET      ? "target"
                   : r.mode == DisplayBus::Mode::BLANK       ? "blank"
                   : r.mode == DisplayBus::Mode::TEXT        ? "text" : "none";
  out.printf("# display=[%s] mode=%s", r.text, mode);
  if (r.mode == DisplayBus::Mode::TEMPERATURE) out.printf(" %d C", (int)r.temp_c);
  else if (r.mode == DisplayBus::Mode::SETPOINT) out.printf(" %d C (being dialled)", (int)r.temp_c);
  else if (r.mode == DisplayBus::Mode::TARGET)   out.printf(" %d C (target, slow blink)", (int)r.temp_c);
  else if (r.mode == DisplayBus::Mode::TIMER)  out.printf(" %u.%u s", r.timer_dl / 10, r.timer_dl % 10);
  if (display_bus.adjusting())       out.print(" ADJUSTING");
  if (display_bus.programming())     out.print(" PrG");
  if (display_bus.setpointTouched()) out.print(" SETPOINT-TOUCHED");
  if (display_bus.stale(micros(), DISPLAY_FRESH_US)) out.print(" (STALE)");

  const DisplayBus::Buttons& b = display_bus.buttons();
  out.printf(" | buttons=%s%s", b.left ? "L" : "-", b.right ? "R" : "-");
  // UNITS DIFFER AND THEY ARE PRINTED SIDE BY SIDE: frames are completed
  // frames (~66-133 bits each), dropped are individual ISR edges. Comparing
  // them directly reads a ~1 % loss as a ~100 % one, so the line labels
  // them. Snapshot once so the printed counts and the percentage are
  // consistent. dbus_dropped is volatile (the ISR writes it); dbus_frames
  // is not, but reading both once is what keeps the three numbers from
  // coming out of different ISR states, which is widest during the storm
  // that makes anyone read this line.
  uint32_t fr = dbus_frames, dr = dbus_dropped;
  // ~128 bits/frame. The merged pair is 67+66 = 133, and the pair splits into
  // two separately-counted frames some of the time: about 1 % idle before
  // a flush, 3.6 % during it and 5.2 % settling, up to 6.6 % idle while the
  // boiler recovers (docs/reference/display-bus.md, "The 133-bit merge").
  // Those are the times this is read, so 133/(1+p) lands near 128. 64-bit because fr*128 overflows uint32 past ~33 M frames.
  // GUARD ON EITHER COUNTER. Guarding on frames alone would print "~0 %"
  // when frames==0 and dropped is climbing, which is what a clock line so
  // noisy that no frame ever completes looks like.
  uint64_t edges = (uint64_t)fr * 128ULL + dr;
  // Upper bound, not exact: when the clock line is so noisy that no frame
  // completes, most dropped edges belong to no frame at all, so this
  // denominator understates the true edge count and the printed percentage
  // reads high.
  out.printf(" | frames=%lu dropped_edges=%lu (~%lu%% of bus)\n",
             (unsigned long)fr, (unsigned long)dr,
             edges ? (unsigned long)(((uint64_t)dr * 100ULL) / edges) : 0UL);
}

// ----------------------------------- machine wiring (flowmeter and switches)
// The two taps that read the machine's own harness rather than its display.
// Every decision lives in machine_io.h so it is host-tested; what is here is
// an ISR, a poll, and the pin numbers.
//
// BOTH DEFAULT OFF, like the display bus and for the same reason: an
// unconnected input floats, and a floating line reads as a pulse train or a
// phantom press forever. Enable each only once its tap is physically wired.
//
// The pin choices are in docs/reference/board.md. They avoid 0/3/45/46
// (strapping), 19/20 (native USB), 26-32 (flash) and 33-37 (octal PSRAM on
// this N16R8 module; configuring one of those typically crashes the
// firmware). The pin map was checked for all seven pins
// (docs/reference/board.md, "How the pin map was checked").
//
// NEVER enable an internal pull-up or pull-down on any of these. The taps are
// resistor dividers in the hundreds of kilohms, and the ESP32's internal
// resistors are ~45 kR — they would sit across the shunt leg and collapse the
// level. The display bus carries the same warning for the same arithmetic.
// FLOW_PIN (GPIO6: J4 `#`, via 100K + 220K) is in app.h.
// SW_PINS is in app.h.

PulseCounter flow;
SwitchBank   switches;
bool flow_on = false, switches_on = false;

// Whether the flow tap was live FOR THIS SHOT, latched when the pour starts.
// Sampling flow_on at shot close instead gets it wrong in both directions:
// `flow on` typed during SETTLING would stamp a whole record of placeholder
// zeros as a measurement meaning "no water moved", and `flow off` mid-pour
// would discard real counts.
//
// The command handler REFUSES while POURING or SETTLING, so the tap cannot
// in fact change mid-shot. That refusal is what keeps it from changing; the clear
// there is belt-and-braces for a future caller that does not go through
// the CLI.
bool flow_tap_shot = false;

// The boiler-sensor tap (J3, GPIO1), a saved setting like the other taps
// and off by default: a board without the tap fitted reads a floating pin,
// and nothing in a record could tell that from a reading. Off, every
// record says "no reading" (INT16_MIN).
//
// ntcNow() is the latest reading in the ADC driver's millivolts, the mean
// of NTC_READS conversions, taken at most every NTC_PERIOD_MS. The scale
// delivers a sample about every 100 ms, so a sample normally gets a
// reading of its own; after a stalled loop() (the stop press blocks it)
// the queued samples share the one taken when they are drained. The pin is
// only ever an analog input and no pull is enabled on it.
//
// NOT WHILE A DISPLAY FRAME IS ON THE BUS. The ADC driver converts with
// interrupts masked on this core, and dbusIsr() reads the data pin when it
// runs, not at the clock edge: a conversion that delays it past the 35 us
// the clock is high reads the next bit, and a misread temperature frame
// before a pour is stored. So with the display tap on a conversion starts
// only in the gap between frames: NTC_QUIET_US after the last clock edge
// (a bit is 101 us, so the frame is over) and no later than NTC_GAP_US
// after it (the gap is 20 ms or more: display-bus.md, "Cadence"; the
// conversions are expected to take well under 1 ms, not measured), or
// with the bus silent for NTC_SILENT_US (machine off). Outside those the
// last reading is returned, for at most NTC_STALE_MS; then the bus is not
// behaving as described and a reading matters more than a frame. How long
// one conversion masks interrupts is not measured; the frame count in
// `status` was the same with `ntc` on and off (docs/status.md).
bool ntc_on = false;
static constexpr uint32_t NTC_PERIOD_MS = 50;
static constexpr int      NTC_READS = 8;
static constexpr uint32_t NTC_QUIET_US  = 2000;
static constexpr uint32_t NTC_GAP_US    = 10000;
static constexpr uint32_t NTC_SILENT_US = 100000;
static constexpr uint32_t NTC_STALE_MS  = 1000;
static bool ntcBusClear() {
  if (!display_on || !dbus_any_edge) return true;
  const uint32_t idle = micros() - dbus_last_edge_us;
  return (idle >= NTC_QUIET_US && idle <= NTC_GAP_US) || idle >= NTC_SILENT_US;
}
int16_t ntcNow() {
  static uint32_t at = 0;
  static int16_t  last = INT16_MIN;
  if (!ntc_on) { last = INT16_MIN; return INT16_MIN; }
  const uint32_t now = millis();
  if (last != INT16_MIN) {
    if (now - at < NTC_PERIOD_MS) return last;
    if (!ntcBusClear() && now - at < NTC_STALE_MS) return last;
  }
  uint32_t sum = 0, hi = 0;
  for (int i = 0; i < NTC_READS; i++) {
    const uint32_t mv = analogReadMilliVolts(NTC_ADC_PIN);
    sum += mv;
    if (mv > hi) hi = mv;
  }
  // One conversion beyond the ADC's range and the mean is not a
  // measurement either: store the largest, which says so by its value.
  const uint32_t mv = hi > NTC_RANGE_MV ? hi : (sum + NTC_READS / 2) / NTC_READS;
  last = mv > INT16_MAX ? INT16_MAX : (int16_t)mv;   // the driver tops out near 3200
  at = now;
  return last;
}

// Is the pump running? Asked by machineBusy() below; fed by pollFlow().
static BrewGuard brew_guard;

// Staleness on millis(), not micros(). PulseCounter::sinceLastUs is exact but
// wraps at ~71 min, so an overnight idle on a dead tap would report a few
// minutes and read as healthy. millis() wraps at ~49.7 days, which covers
// every span this diagnostic is asked about.
uint32_t flow_last_ms = 0;
// The newest counted edge's own time, on the millis() base (stop at weight).
static uint32_t flow_last_edge_ms = 0;
// Every counted pulse's millis() time, for the press-to-confirmation pulse
// train each shot carries (spool v4, machine_context.h capturePrePulses()).
// ~2 KB.
PulseLog pulse_log;
// Which edges the counts are taken on: a diagnostic, printed by `status`.
EdgeLevels edge_levels;
// The last flow_dropped value pollFlow() saw, to notice the ISR losing
// pulses. File scope so flowSetEnabled() can zero it with flow_dropped.
static uint32_t flow_dropped_seen = 0;
bool     flow_ever = false;

// Same producer/consumer split as the display bus: the ISR stamps and
// enqueues, loop() is the only consumer, and the glitch filter runs in the
// pure class so the logic that ships is the logic the host tests exercise.
// 64 entries is about a second even at ~59 Hz (a hot-water draw at the
// 5900-6500 counts/L a free flush has given), far above the ~16 Hz the
// datasheet's 2382 pulses/L gives at the sensor's rated maximum. In the
// machine this interrupt fires on both edges of the sensor's signal, so a
// count is not a sensor pulse (docs/reference/flowmeter-j4.md, "Which
// edges are counted"). The loop drains
// every ~5 ms, so an overflow here does not mean "busy": it means the line
// is carrying something that is not flow. That is a bench-test result,
// which is why it is counted rather than smoothed.
static constexpr uint16_t FLOW_RING = 64;
// Entries are flowStamp(): the micros() time with the pin level in bit 0.
static volatile uint32_t flow_ring[FLOW_RING];
static volatile uint16_t flow_head = 0, flow_tail = 0;
volatile uint32_t flow_dropped = 0;

// The Digmesa is an NPN open collector: pulled high by the machine's own
// 10.04K pull-up (4.69 V measured), it pulses low, so the falling edge is
// the pulse. In the machine the rising edge fires this FALLING interrupt
// as well, for a reason not established, so both edges are counted
// (docs/reference/flowmeter-j4.md, "Which edges are counted").
static void IRAM_ATTR flowIsr() {
  uint16_t h = flow_head;
  uint16_t nxt = (uint16_t)((h + 1) % FLOW_RING);
  if (nxt == flow_tail) { flow_dropped++; return; }
  flow_ring[h] = flowStamp(micros(), gpio_get_level((gpio_num_t)FLOW_PIN));
  flow_head = nxt;
}

// IDEMPOTENT ON PURPOSE: `flow on` while already on still zeroes the
// diagnostics, because that is how an operator gets a clean slate between
// bench runs. With an early return when already on, the reset would not run
// in the one case anyone types it for, and a stale glitch count would be
// read as current.
//
// The interrupt is detached before the ring is zeroed, in both paths. Zeroing
// flow_head/flow_tail while the ISR can still fire is a race that would drop
// or duplicate an edge, and re-running this on a live tap is a reachable
// case.
void flowSetEnabled(bool on) {
  if (flow_on) detachInterrupt(digitalPinToInterrupt(FLOW_PIN));
  brew_guard.forgetFlow();
  if (on) {
    pinMode(FLOW_PIN, INPUT);
    flow_head = flow_tail = 0;
    // Same rationale as switches.reset(): the taps go in one at a time, and
    // counts racked up by an earlier `flow on` against a floating pin describe
    // a tap that is no longer there. Without this the glitch warning in `status`
    // latches on for ~16 shots, and `flow_ever` never lets status print
    // "NEVER" again — the one message that identifies a dead, freshly-refitted
    // J4. flow_dropped is cleared for the same reason.
    flow.resetDiagnostics();
    edge_levels.reset();
    pulse_log.clear(millis());   // pulses before a re-enable describe another tap state
    flow_dropped = 0;
    flow_dropped_seen = 0;   // or a later drop count matching the old one goes unseen
    flow_ever = false;
    attachInterrupt(digitalPinToInterrupt(FLOW_PIN), flowIsr, FALLING);
  }
  flow_on = on;
}

static uint32_t sw_last_poll = 0;
uint32_t sw_max_gap = 0;
// A command that deliberately blocks loop() for seconds (selftest, drive)
// calls this when it ends, so the block is not recorded as a `worst poll
// gap` -- the number that diagnoses dropped presses and J5 frame drops.
void noteLoopBlocked() { sw_last_poll = 0; }

// Every character an ASCII digit (true for ""). The cast keeps a pasted
// non-ASCII byte out of isdigit()'s undefined range.
bool isAllDigits(const String& v) {
  for (unsigned i = 0; i < v.length(); i++)
    if (!isdigit((unsigned char)v[i])) return false;
  return true;
}

// Idempotent for the same reason as flowSetEnabled above: re-running
// `switches on` is how state adopted from a floating line gets dropped, and
// an early return when already on would make that a no-op.
void switchesSetEnabled(bool on) {
  if (on) {
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++) pinMode(SW_PINS[i], INPUT);
    // The taps go in one at a time, so an earlier `switches on` against an
    // unwired line may have adopted a floating high. Carried across the
    // rewire, the first poll afterwards would emit a release whose duration
    // was the hours in between (SwitchBank::reset()).
    switches.reset();
    machine_ctx.clearPresses();
    // Both, not just the first: sw_max_gap is only ever raised, so leaving
    // it would reset the debounce state but not the diagnostic the reset
    // exists to give a clean slate for.
    sw_last_poll = sw_max_gap = 0;
  }
  switches_on = on;
}

// Called at the TOP of loop(), before the scale-sample drain that tags each
// sample with flow.total(). At the bottom, every sample would carry the
// PREVIOUS iteration's count.
//
// What this does NOT fix: a backlog drained in a single iteration still
// shares one flow.total() snapshot, so a stall still yields a plateau and
// then a jump. Running first only puts that discontinuity before the
// backlog instead of after it.
void pollFlow() {
  if (!flow_on) return;
  // The ISR's ring overflowed since the last drain: pulses were lost before
  // they could reach the log, so a pre-drip window open now is incomplete.
  uint32_t dropped_now = flow_dropped;
  if (dropped_now != flow_dropped_seen) {
    flow_dropped_seen = dropped_now;
    pulse_log.markGap(millis());
    brew_guard.onFlowOverflow(millis());
  }
  while (flow_tail != flow_head) {
    uint32_t raw = flow_ring[flow_tail];
    uint32_t t_us = flowStampUs(raw);
    flow_tail = (uint16_t)((flow_tail + 1) % FLOW_RING);
    if (flow.feedEdge(t_us)) {
      edge_levels.onCounted(t_us, flowStampLevel(raw));
      flow_last_ms = millis();
      flow_ever = true;
      // The edge's own time on the millis() base the press and t=0 use:
      // millis() now, less how long ago the ISR stamped it. Not t_us / 1000 —
      // micros() wraps every 71.6 min and millis() does not wrap with it.
      flow_last_edge_ms = flow_last_ms - (uint32_t)(micros() - t_us) / 1000;
      pulse_log.push(flow_last_edge_ms);
      brew_guard.onFlowPulse(flow_last_edge_ms);
    }
  }
  // The level between pulses. Read after the drain, and thrown away if an
  // edge arrived meanwhile: the sample would be filed under the wrong pulse.
  uint32_t now_us = micros();
  bool level = gpio_get_level((gpio_num_t)FLOW_PIN);
  if (flow_tail == flow_head) edge_levels.onSample(now_us, level);
}

// The switch lines are POLLED, not interrupt-driven. A press is tens to
// hundreds of milliseconds against a ~5 ms loop, so polling has ample
// resolution, and it cannot be storm-triggered by a floating line the way
// four more edge interrupts could. The risk it does carry is a press missed
// entirely inside a long loop() stall, so the worst gap is measured and
// reported rather than assumed — if the bench shows gaps near a press
// length, this becomes interrupt-driven and the measurement will say so.
//
// A missed press is also not silent: the display bus runs the machine's own
// shot timer, so a brew with no switch event still leaves a trace.
static void reportSwitch(const SwitchBank::Event& e) {
  Serial.printf("# switch %s %lu ms%s%s\n", SwitchBank::lineName(e.line),
                (unsigned long)e.duration_ms,
                e.synthetic ? "  (press edge never seen — line was already high)" : "",
                e.reprogram ? "   *** HELD PAST 2 s: STORED TIMER REPROGRAMMED ***" : "");
  char frame[160];
  snprintf(frame, sizeof(frame),
           "{\"ev\":\"switch\",\"line\":\"%s\",\"t\":%lu,\"ms\":%lu,\"reprogram\":%d,\"synthetic\":%d}",
           SwitchBank::lineName(e.line), (unsigned long)e.pressed_at_ms,
           (unsigned long)e.duration_ms, e.reprogram ? 1 : 0, e.synthetic ? 1 : 0);
  net.sendLive(frame);
}

// ------------------------------------------------------- is the pump running?
// The detector cannot answer this. It is scale-driven, so it says IDLE from
// pump-on until first drip plus POUR_HOLD_MS, which is exactly the window
// invariant 2 cares about. The machine itself answers it three ways.
//
// PREFERRED: the display shows its brew timer. Mode::TIMER is the machine's
// own pump-on to pump-off measurement (docs/reference/display-bus.md): it
// starts when the pump starts and stops when it stops, including when a
// cycle is cut short by hand. That is exactly the window we must not write
// flash or block on HTTP in, with no guard time needed at either end.
//
// FALLBACK: a 1Cup/2Cup/Water press, for when the J5 tap is not fitted or
// the bus has gone stale. Then a press is the only start-of-cycle signal
// there is, and the stored duration is user-set state the firmware does not
// know (docs/reference/switches-j2.md, "The stored times are settings":
// factory 15 s and 60 s, other values on the machine this was built on).
//
// NEITHER IS THE BINDING CASE. Lever B latches the same way and a hot-water
// draw runs for "a couple of minutes" before the machine self-terminates, so
// fact:brew-guard-ms 75 s
// BREW_GUARD_MS (75 s) CAN EXPIRE WITH THE PUMP STILL RUNNING. See
// brew_guard.h.
//
// So the press guard is generous for the stored 1Cup/2Cup durations and
// INSUFFICIENT for a lever-B draw. It is still deliberately long: the cost of
// expiring early is a flash write during a pour, the cost of being long is
// only that an upload waits a minute.
//
// THE FLOWMETER covers what those two cannot: while it counts, the pump
// runs, whatever started it and however long it lasts (pollFlow() feeds
// brew_guard.onFlowPulse()). Only with `flow on`, and bounded, because a
// floating J4 input counts for ever (brew_guard.h, FLOW_RUN_MAX_MS).

// For `status`: the meter counts and the guard has stopped believing it.
bool flowGuardIgnored() { return flow_on && brew_guard.flowIgnored(millis()); }
// For `status` and the refusals: the meter is a reason the guard is busy.
bool flowGuardBusy() { return flow_on && brew_guard.flowBusy(millis()); }
// Pulses that were not a pump run (selftest).
void flowGuardForget() { brew_guard.forgetFlow(); }

// Gather what the guard needs and ask it. main.cpp owns the pin reads, the
// clock and the NVS tap flags; brew_guard.h owns the decision (see the
// header for why that split exists).
bool machineBusy() {
  // A press just ended: loop() was blocked through it and the display frames
  // of that time were dropped, so until fresh frames are decoded the guard
  // could read an old non-timer frame as "idle" while the pump starts.
  if (pressRecent(millis())) return true;
  // The levers and the display are polled just before `quiet` is decided;
  // the flowmeter only at the top of loop(), and a serial command arrives
  // after net.tick(), which can have blocked for seconds.
  pollFlow();
  BrewGuard::Inputs in;
  in.flow_on = flow_on;
  in.switches_on = switches_on;
  in.display_usable =
      display_on && !display_bus.stale(micros(), DISPLAY_FRESH_US);
  in.display_timer = display_bus.reading().mode == DisplayBus::Mode::TIMER;

  uint32_t now = millis();
  if (switches_on) {
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++) {
      in.pressed[i]   = switches.pressed(i);
      in.synthetic[i] = switches.pressedSynthetic(i);
      in.held_ms[i]   = switches.heldMs(i, now);
    }
  }
  return brew_guard.busy(now, in);
}

// The part of machineBusy() that `force` on a tap command never overrides:
// the display, freshly decoded, shows the shot timer, or a `press` just
// ended. The flowmeter is evidence too and is left out on purpose: a
// floating J4 input counts with no pump, and `flow off force` is the way
// out of that.
bool pumpSeenRunning() {
  if (pressRecent(millis())) return true;
  return display_on && !display_bus.stale(micros(), DISPLAY_FRESH_US)
      && display_bus.reading().mode == DisplayBus::Mode::TIMER;
}

// Read the four lever lines into the switch bank, without draining its
// events. The `press` command calls this from inside its arm window, which
// blocks loop() for longer than a press lasts: without it the poller would
// never see the press, and neither would the brew guard or the shot record.
// Nothing here prints or touches the network.
void sampleSwitches() {
  if (!switches_on) return;
  uint32_t now = millis();
  if (sw_last_poll && (now - sw_last_poll) > sw_max_gap) sw_max_gap = now - sw_last_poll;
  sw_last_poll = now;

  bool lv[SwitchBank::N_LINES];
  for (uint8_t i = 0; i < SwitchBank::N_LINES; i++)
    lv[i] = gpio_get_level((gpio_num_t)SW_PINS[i]) != 0;   // idle LOW, pressed HIGH
  switches.feed(now, lv);
}

// The last witnessed 1Cup/2Cup/Water press, for stop at weight: one after
// t=0 is the person stopping the shot by hand.
static bool hand_press_ever = false;
static uint32_t hand_press_ms = 0;

static void pollSwitches() {
  if (!switches_on) return;
  sampleSwitches();

  SwitchBank::Event e;
  while (switches.popEvent(e)) {
    // 1Cup, 2Cup and Water all run the pump. Remember when, because the
    // detector will not know for several seconds — see machineBusy().
    // Backdate to the press, not the release: the pump started then.
    // Ignore synthetic events — a line already high at the first poll was
    // never witnessed going high, and the firmware refuses to treat that as
    // evidence everywhere else (it forces `reprogram` false and prints
    // `high?` rather than `PRESSED`). A floating line settling must not arm
    // a 75 s upload block.
    if (!e.synthetic && e.line < SwitchBank::N_LINES && e.line != SwitchBank::STEAM) {
      brew_guard.onRelease(e.line, e.pressed_at_ms);
      // And remember it for the shot record (spool v3): which lever started
      // the pump, and when. Same filter, same reason.
      // v6: and how long the pump had stood idle before it, while the flow
      // tap is on to say (the pulse log is empty otherwise).
      uint32_t idle_ms = PUMP_IDLE_NONE;
      if (!flow_on || !pulse_log.idleBefore(e.pressed_at_ms, &idle_ms)) idle_ms = PUMP_IDLE_NONE;
      machine_ctx.onPumpPress(pumpLineForSwitch(e.line), e.pressed_at_ms, idle_ms);
      hand_press_ever = true;
      hand_press_ms = e.pressed_at_ms;
    }
    reportSwitch(e);
  }
}

// ---- stop at a target weight (stop_at_weight.h; drive.md) ---------------------
saw::Config saw_cfg;
// The saved brew ratio in thousandths, 0 = none (stop_at_weight.h, resolve).
uint16_t saw_ratio_pm = 0;
// The config the shot in progress is watched with: saw_cfg, its target
// replaced by ratio x dose when that applies. Set at pour start.
static saw::Config saw_shot;
static saw::Controller saw_ctl;
TargetRecord saw_rec;
// The latest plausible dose on the dose scale, until a real shot uses it.
static saw::DoseBook saw_doses;

static_assert((uint8_t)saw::Source::FIXED == TARGET_FIXED &&
              (uint8_t)saw::Source::RATIO == TARGET_RATIO &&
              (uint8_t)saw::Source::FALLBACK_DOSE == TARGET_FALLBACK_DOSE &&
              (uint8_t)saw::Source::FALLBACK_RANGE == TARGET_FALLBACK_RANGE,
              "saw::Source must match the record's TargetSource");

// This shot's target, at pour start, into saw_shot and the record. The
// settings cannot change before the shot is written: `target` refuses
// while the detector is pouring or settling or the machine is busy
// (runTarget), and a ratio from the server waits for the same (loop()).
static void sawResolveShot(uint32_t pour_start_ms) {
  const saw::Resolved r = saw::resolve(saw_cfg, saw_ratio_pm, saw_doses.dose, pour_start_ms);
  saw_shot = r.cfg;   // the dose is used up when a real shot completes (shotCompleted)
  const bool on = saw_shot.target_mg > 0;
  saw_rec.target_mg = on ? saw_shot.target_mg : 0;
  saw_rec.lag_ms    = on ? (uint16_t)saw_shot.lag_ms : 0;
  saw_rec.drip_mg   = on ? (uint16_t)saw_shot.drip_mg : 0;
  saw_rec.source    = (uint8_t)r.source;
  saw_rec.ratio_pm  = r.ratio_pm;
  saw_rec.dose_mg   = r.dose_used ? r.dose_mg : TARGET_DOSE_NONE;
  if (!on) return;
  switch (r.source) {
    case saw::Source::FIXED: break;
    case saw::Source::RATIO:
      Serial.printf("# target this shot: %.1f g = dose %.1f g x %.2f\n", saw_shot.target_mg / 1000.0,
                    r.dose_mg / 1000.0, r.ratio_pm / 1000.0);
      break;
    case saw::Source::FALLBACK_DOSE:
      Serial.printf("# target this shot: %.1f g, the fixed target: no dose of %ld to %ld g weighed on"
                    " the dose scale in the last %lu min\n", saw_shot.target_mg / 1000.0,
                    (long)(saw::DOSE_MIN_MG / 1000), (long)(saw::DOSE_MAX_MG / 1000),
                    (unsigned long)(saw::DOSE_MAX_AGE_MS / 60000));
      break;
    case saw::Source::FALLBACK_RANGE:
      Serial.printf("# target this shot: %.1f g, the fixed target: dose %.1f g x %.2f is outside"
                    " %ld to %ld g\n", saw_shot.target_mg / 1000.0, r.dose_mg / 1000.0,
                    r.ratio_pm / 1000.0, (long)(saw::RATIO_TARGET_MIN_MG / 1000),
                    (long)(saw::RATIO_TARGET_MAX_MG / 1000));
      break;
  }
}
// A saved setting the boot check turned off, kept to be shown by `target`.
static saw::Config saw_rejected{};
// What a person at the machine does when the logger did not stop a shot.
// The display keeps its last value ~5 s after the pump stops (display-bus.md),
// so "running" means the tenths still change.
static const char* const kStopByHand = "If the display's shot timer is still running (its tenths changing) 3 s after the cup passed the target, stop the shot at the lever; a number that stays put means the pump has stopped: do not press.";

void printTarget(Stream& out) {
  if (saw_cfg.target_mg <= 0) {
    out.println("# target: off ('target <g>' to stop 2Cup shots at a weight)");
    if (saw_ratio_pm)
      out.printf("#   ratio 1:%.2f saved, inactive while the target is off\n", saw_ratio_pm / 1000.0);
    if (saw_rejected.target_mg > 0)
      out.printf("#   the saved %.1f g (drip %.1f g, lag %lu ms) failed this firmware's check at boot\n",
                 saw_rejected.target_mg / 1000.0, saw_rejected.drip_mg / 1000.0,
                 (unsigned long)saw_rejected.lag_ms);
    return;
  }
  out.printf("# target: %.1f g, 2Cup only (drip %.1f g, lag %lu ms); reaches the machine with JP2 and JP3 fitted\n",
             saw_cfg.target_mg / 1000.0, saw_cfg.drip_mg / 1000.0, (unsigned long)saw_cfg.lag_ms);
  if (saw_ratio_pm == 0)
    out.println("#   ratio: none, every shot stops at that target ('target ratio <r>' or a bag's ratio in the web app)");
  else
    out.printf("#   ratio: 1:%.2f x the dose (%ld to %ld g on the dose scale, last %lu min), else the %.1f g above\n",
               saw_ratio_pm / 1000.0, (long)(saw::DOSE_MIN_MG / 1000), (long)(saw::DOSE_MAX_MG / 1000),
               (unsigned long)(saw::DOSE_MAX_AGE_MS / 60000), saw_cfg.target_mg / 1000.0);
  saw_doses.expire(millis());
  if (saw_doses.dose.have)
    out.printf("#   dose waiting: %.1f g, weighed %lu s ago\n", saw_doses.dose.mg / 1000.0,
               (unsigned long)((millis() - saw_doses.dose.at_ms) / 1000));
  const char* why = pressBlocked(millis());
  out.printf("#   press now: %s%s | taps: display %s, flow %s, switches %s\n",
             why ? "blocked: " : "ready", why ? why : "",
             display_on ? "on" : "OFF", flow_on ? "on" : "OFF", switches_on ? "on" : "OFF");
}

// A number with nothing after it, finite. strtof, not toFloat: "abc" must
// not read as 0 and turn the target off.
static bool parseNum(const String& s, float& v) {
  if (s.length() == 0) return false;
  char* end = nullptr;
  v = strtof(s.c_str(), &end);
  return end && *end == '\0' && isfinite(v) && v >= 0 && v < 1e6f;
}

// Save the brew ratio (thousandths, 0 = none). Callers check ratioSane and
// that no shot or pump is running (a flash write, invariant 2).
static void saveRatio(uint16_t pm) {
  Preferences p;
  p.begin("espl", false);
  p.putUShort("saw_ratio", pm);
  p.end();
  saw_ratio_pm = pm;
}

// `target` | `target <g>` | `target off` | `target drip <g>` | `target lag <ms>`
// | `target ratio <r>` | `target ratio off`
void runTarget(Stream& out, const String& arg) {
  String a = arg; a.trim();
  if (a == "") { printTarget(out); return; }
  // A setting is a flash write: never during a shot (invariant 2).
  if (detector.state() == ShotState::POURING || detector.state() == ShotState::SETTLING || machineBusy()) {
    out.printf("# target: REFUSED -- not while a shot or the pump runs (a flash write)%s\n",
               flowGuardBusy() ? FLOW_BUSY_HINT : "");
    return;
  }
  int sp = a.indexOf(' ');
  String key = sp < 0 ? a : a.substring(0, sp);
  String val = sp < 0 ? "" : a.substring(sp + 1); val.trim();
  saw::Config c = saw_cfg;
  // After a boot rejection, `target drip` or `target lag` adjusts the
  // rejected setting rather than saving "off" over it.
  if (c.target_mg == 0 && saw_rejected.target_mg > 0 && (key == "drip" || key == "lag")) c = saw_rejected;
  float v = 0;
  if (key == "ratio") {
    uint32_t pm = 0;
    if (val != "off") {
      if (!parseNum(val, v)) { out.println("# target ratio <r>, e.g. `target ratio 2` for 1:2, or `target ratio off`"); return; }
      pm = (uint32_t)lroundf(v * 1000.0f);
    }
    if (pm == 0 || !saw::ratioSane(pm)) {
      if (val != "off") {
        out.printf("# target: REFUSED -- ratio %.1f to %.1f\n", saw::RATIO_MIN_PM / 1000.0, saw::RATIO_MAX_PM / 1000.0);
        return;
      }
    }
    saveRatio((uint16_t)pm);
    out.println("# note: the server sends the loaded bag's ratio when the board connects and when that bag is loaded or its ratio edited, replacing this one");
    printTarget(out);
    return;
  }
  if (key == "off" && val == "") c.target_mg = 0;
  else if (key == "drip") {
    if (!parseNum(val, v)) { out.println("# target drip <g>, e.g. `target drip 0.4`"); return; }
    c.drip_mg = (int32_t)lroundf(v * 1000.0f);
  } else if (key == "lag") {
    if (!parseNum(val, v) || !isAllDigits(val)) { out.println("# target lag <ms>, e.g. `target lag 500`"); return; }
    c.lag_ms = (uint32_t)v;
  } else if (val == "" && parseNum(key, v)) c.target_mg = (int32_t)lroundf(v * 1000.0f);
  else { out.println("# target <g> | target off | target drip <g> | target lag <ms> | target ratio <r>|off"); return; }
  if (!saw::configSane(c)) {
    out.printf("# target: REFUSED -- target 10 to 100 g, drip 0 to 5 g, lag 0 to 2000 ms,"
               " and target - drip - %g g/s x lag at least %g g\n",
               saw::MAX_FLOW_MGPS / 1000.0, saw::MIN_THRESHOLD_MG / 1000.0);
    return;
  }
  Preferences p;
  p.begin("espl", false);
  p.putInt("saw_target", c.target_mg);
  p.putInt("saw_drip", c.drip_mg);
  p.putUInt("saw_lag", c.lag_ms);
  p.end();
  saw_cfg = c;
  saw_rejected = saw::Config{};   // a setting made now replaces the rejected one
  printTarget(out);
}

// The watch's decision into the shot's record (format v7).
static void noteTargetOutcome(TargetOutcome o, const saw::Inputs& in) {
  saw_rec.outcome  = o;
  saw_rec.yield_mg = in.yield_mg;
}

// Called for every yield sample while the detector is POURING.
static void stopAtWeight(const ScaleSample& smp) {
  if (saw_shot.target_mg <= 0 || saw_ctl.finished()) return;
  if (drivetestActive()) return;   // the test's flush is not a shot to stop (drive_cmd.cpp)
  saw::Inputs in;
  in.now_ms        = millis();
  in.sample_ms     = smp.t_ms;
  in.pouring       = detector.state() == ShotState::POURING;
  in.pour_start_ms = detector.result().started_at_ms;
  in.yield_mg      = smp.weight_mg - detector.baselineMg();
  in.flow_mgps     = detector.flowNowMgps();
  // The press the shot is pinned to, and the display run counting now.
  const MachineContext& mc = machine_ctx.context();
  in.lever       = mc.pump_line == PUMP_2CUP ? 2 : 0;
  in.lever_known = mc.pump_lead_ms != PUMP_LEAD_NONE;
  in.lead_ms     = mc.pump_lead_ms;
  uint32_t start_us = 0, rise_us = 0;
  const uint32_t now_us = micros();
  in.run_known = displayFresh() && machine_ctx.runFacts(now_us, start_us, rise_us);
  if (in.run_known && in.lever_known) {
    const uint32_t press_ms = in.pour_start_ms - in.lead_ms;
    const uint32_t run_start_ms = in.now_ms - (now_us - start_us) / 1000u;
    in.press_vs_run_ms = (int32_t)(press_ms - run_start_ms);
  } else {
    in.press_vs_run_ms = INT32_MAX;
  }
  in.display_counting = in.run_known && (uint32_t)(now_us - rise_us) < saw::DISPLAY_RISE_MS * 1000u;
  // Drain the flowmeter first, so its newest edge is judged by its own time.
  pollFlow();
  in.flow_counting = flow_on && flow_ever
                  && (uint32_t)(millis() - flow_last_edge_ms) < saw::FLOW_EDGE_MS;
  // The person stopping the shot by hand: a press after t=0, or a lever
  // line high right now (the poller has not seen it yet).
  in.hand_pressed = hand_press_ever && (int32_t)(hand_press_ms - in.pour_start_ms) > 0;
  if (switches_on)
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++)
      if (i != SwitchBank::STEAM && gpio_get_level((gpio_num_t)SW_PINS[i])) in.hand_pressed = true;

  const saw::Action act = saw_ctl.step(saw_shot, in);
  if (act == saw::Action::NONE) return;
  const int32_t thr = saw::Controller::threshold(saw_shot, in.flow_mgps);
  const char* what = "?";
  TargetOutcome outcome = TARGET_NONE;
  switch (act) {
    case saw::Action::NONE: return;
    case saw::Action::HAND:
      what = "hand"; outcome = TARGET_HAND;
      Serial.println("# target: a lever was pressed during the pour: no stop press this shot");
      break;
    case saw::Action::NOT_PINNED:
      what = "not_pinned"; outcome = TARGET_NOT_PINNED;
      Serial.printf("# target: threshold %.1f g reached at %.1f g, but this shot's start press is"
                    " not a known 2Cup press of this run (or the display tap lost the run):"
                    " no stop press. %s\n", thr / 1000.0,
                    in.yield_mg / 1000.0, kStopByHand);
      break;
    case saw::Action::LATE:
      what = "late"; outcome = TARGET_LATE;
      Serial.printf("# target: %.1f g is over the threshold %.1f g, but the crossing was not caught"
                    " in time (a gap in the samples, a hold): no stop press. %s\n",
                    in.yield_mg / 1000.0, thr / 1000.0, kStopByHand);
      break;
    case saw::Action::PUMP_STOPPED:
      what = "pump_stopped"; outcome = TARGET_PUMP_STOPPED;
      Serial.printf("# target: threshold %.1f g reached at %.1f g, but the pump was not running on"
                    " both signals (display %s, flow %s): no stop press. %s\n",
                    thr / 1000.0, in.yield_mg / 1000.0,
                    in.display_counting ? "yes" : "no", in.flow_counting ? "yes" : "no", kStopByHand);
      break;
    case saw::Action::PASSED:
      what = "passed"; outcome = TARGET_PASSED;
      Serial.printf("# target: %.1f g, at least %.1f g past the target %.1f g for %.1f s with no"
                    " stop decided (flow out of the band, stale samples): no stop press. %s\n",
                    in.yield_mg / 1000.0, saw::PASSED_MARGIN_MG / 1000.0,
                    saw_shot.target_mg / 1000.0, saw::PASSED_HOLD_MS / 1000.0, kStopByHand);
      break;
    case saw::Action::FIRE: {
      Serial.printf("# target: trying the stop press at %.1f g, flow %.2f g/s (threshold %.1f g, target %.1f g)\n",
                    in.yield_mg / 1000.0, in.flow_mgps / 1000.0, thr / 1000.0,
                    saw_shot.target_mg / 1000.0);
      press::Verdict v;
      bool line_held = false;
      const uint32_t drive_ms = millis() - in.pour_start_ms;   // when the relay is driven
      if (!pressLever(SwitchBank::TWO_CUP, Serial, &v, &line_held)) {
        what = line_held ? "refused_line_high" : "refused"; outcome = TARGET_REFUSED;
        if (line_held)
          Serial.println("# target: the stop press was refused with a lever line high (see above).");
        else
          Serial.printf("# target: the stop press was refused. %s\n", kStopByHand);
      } else {
        what = press::isFault(v) ? "fault" : v == press::Verdict::PRESSED ? "pressed" : "not_seen";
        outcome = press::isFault(v) ? TARGET_FAULT
                : v == press::Verdict::PRESSED ? TARGET_PRESSED : TARGET_NOT_SEEN;
        saw_rec.press_ms = drive_ms;
        if (v == press::Verdict::PRESSED) Serial.println("# target: stop press done");
        else if (!press::isFault(v))
          Serial.printf("# target: the stop press was not seen on the lever line. %s\n", kStopByHand);
        else if (line_held)
          Serial.printf("# target: the stop press FAULTED (%s), a relay shorted or a lever line"
                        " held: switch the machine off NOW at its power switch (see above), not the"
                        " lever.\n",
                        press::verdictName(v));
        else
          Serial.printf("# target: the stop press FAULTED (%s). %s\n", press::verdictName(v), kStopByHand);
        if (press::isFault(v)) {
          char f[256];
          snprintf(f, sizeof f, "{\"ev\":\"target\",\"action\":\"fault\",\"verdict\":\"%s\",\"held\":%d}",
                   press::verdictName(v), line_held ? 1 : 0);
          net.sendLive(f);
          noteTargetOutcome(outcome, in);
          return;
        }
      }
      break;
    }
  }
  noteTargetOutcome(outcome, in);
  char f[96];
  snprintf(f, sizeof f, "{\"ev\":\"target\",\"action\":\"%s\",\"yield_mg\":%ld}", what, (long)in.yield_mg);
  net.sendLive(f);
}

void setup() {
  // First thing in setup(), before the 2 s USB wait: drive pins INPUT and
  // GPIO38's latch LOW. The bootloader and core init still run before this;
  // through them GPIO38 is an unconfigured pad and the external pulls hold
  // the line, not this call: in the gate build GPIO38's 10 K holds the
  // GATE's R̅ low, and the drive channels' tied R̅ (arm) net is held low by
  // its own 10 K (and by U3's Q, when U3 is fitted); only in the no-gate
  // rework is GPIO38's 10 K the arm net's.
  driveRelease();
  Serial.begin(115200);
  Serial0.begin(115200);   // UART bridge (COM port): debug log + CLI
  // The display tap goes on FIRST, before the 2 s USB wait and the
  // storage/BLE/WiFi bring-up: the machine's power-up is recognised by its
  // frame silence until +4.1 s after rails up, and on a shared power strip
  // the board must be watching before then (machine_context.h onFirstFrame).
  bool display_pref;
  {
    Preferences p;
    p.begin("espl", true);
    display_pref = p.getBool("display", false);
    p.end();
  }
  if (display_pref) displaySetEnabled(true);
  // native USB CDC needs a moment before the first lines land. Drain the
  // display ring meanwhile: the machine's power-on burst would fill it and
  // the frames from +4.1 s would be dropped until loop() starts.
  for (uint32_t t0 = millis(); millis() - t0 < 2000; delay(5)) pollDisplay();
  Serial.printf("# espressolog %s (detector %s)\n", FIRMWARE_VERSION, DETECTOR_VERSION);

  // The held-shot buffers (handleShotComplete()). PSRAM, which this workload
  // otherwise leaves unused; without them a finished shot is written at once.
  bool all_held = true;
  for (HeldShot& h : held_shots) {
    h.samples = (sample_t*)ps_malloc(ShotDetector::MAX_SAMPLES * sizeof(sample_t));
    if (!h.samples) all_held = false;
  }
  if (!all_held) {
    for (HeldShot& h : held_shots) { free(h.samples); h.samples = nullptr; }
    Serial.println("# no PSRAM for the held-shot buffers -- shots are written as they finish, pump or not");
  }

  // 4th arg: our partition is labeled "littlefs", not the wrapper's default "spiffs"
  //
  // MOUNT WITHOUT FORMATTING. With format-on-fail = true any mount failure
  // (corruption, a partition-table change, a half-written block after a
  // brown-out) would silently reformat the partition and destroy every
  // unsent shot: invariant 6 broken by the recovery path. A failed mount is
  // reported and left alone, so the flash can be dumped and the records
  // recovered; formatting is a deliberate act, and `format` on the CLI is
  // where it belongs.
  //
  // The cost is that a blank partition does not self-format on first boot.
  // That happens once per board, is visible in this log line, and is worth
  // paying to never auto-erase a backlog.
  if (!LittleFS.begin(false, "/littlefs", 10, "littlefs")) {
    Serial.println("# LittleFS: MOUNT FAILED — shots will NOT be persisted.");
    Serial.println("# If this partition has never been used, run 'format' once."
                   " If it HAS held shots, do NOT format: dump the flash first,"
                   " because formatting destroys every record still waiting.");
  } else {
    spool_ok = spool.begin();
    Serial.printf("# LittleFS: %u/%u KB used, spool %s, %u pending\n",
                  (unsigned)(LittleFS.usedBytes() / 1024),
                  (unsigned)(LittleFS.totalBytes() / 1024),
                  spool_ok ? "ready" : "INIT FAILED",
                  (unsigned)spool.pendingCount());
  }

  sample_queue = xQueueCreate(64, sizeof(ScaleSample));
  pollDisplay();
  scales.begin(sample_queue);
  pollDisplay();
  net.begin(&spool);
  pollDisplay();

  {
    Preferences p;
    p.begin("espl", true);
    bool on = p.getBool("display", false);
    bool fl = p.getBool("flow", false);
    bool sw = p.getBool("switches", false);
    ntc_on = p.getBool("ntc", false);
    saw_cfg.target_mg = p.getInt("saw_target", 0);
    saw_cfg.drip_mg   = p.getInt("saw_drip", saw_cfg.drip_mg);
    saw_cfg.lag_ms    = p.getUInt("saw_lag", saw_cfg.lag_ms);
    saw_ratio_pm      = p.getUShort("saw_ratio", 0);
    p.end();
    if (!saw::ratioSane(saw_ratio_pm)) {
      Serial.printf("# target: saved ratio %u/1000 fails this firmware's check: none until set again\n",
                    (unsigned)saw_ratio_pm);
      saw_ratio_pm = 0;
    }
    // A setting saved by an older firmware may fail this one's check: off
    // in RAM (no flash write), and say so.
    if (!saw::configSane(saw_cfg)) {
      Serial.printf("# target: saved setting %.1f g (drip %.1f g, lag %lu ms) fails this firmware's"
                    " check: off until set again\n", saw_cfg.target_mg / 1000.0,
                    saw_cfg.drip_mg / 1000.0, (unsigned long)saw_cfg.lag_ms);
      saw_rejected = saw_cfg;
      saw_cfg.target_mg = 0;
    }
    // `on` (display) was acted on first thing in setup(); here it is only reported.
    if (fl) flowSetEnabled(true);
    if (sw) switchesSetEnabled(true);
    Serial.printf("# display bus %s (clk=GPIO%u data=GPIO%u)\n",
                  on ? "on" : "off (see 'display on')",
                  DISPLAY_CLK_PIN, DISPLAY_DATA_PIN);
    Serial.printf("# ntc %s (GPIO%u)\n", ntc_on ? "on: shots record the boiler sensor tap"
                                                 : "off (see 'ntc on')", NTC_ADC_PIN);
    Serial.printf("# flow %s (GPIO%u) | switches %s (1cup=GPIO%u 2cup=GPIO%u steam=GPIO%u water=GPIO%u)\n",
                  fl ? "on" : "off", FLOW_PIN, sw ? "on" : "off",
                  SW_PINS[0], SW_PINS[1], SW_PINS[2], SW_PINS[3]);
  }

  printTarget(Serial);
  Serial.println("# scanning for Bookoo… ('help' for commands)");
}

// Headless status glance: the DevKit's onboard RGB LED shows whether a shot
// would be captured right now. Off = cup scale not connected; amber = idle
// (settling toward a baseline); green = armed; blue = shot in progress.
// Dim on purpose — it lives in a kitchen. Boards with the LED on a
// different pin than the variant defines simply stay dark; nothing depends
// on it.
static void updateLed() {
#ifdef RGB_BUILTIN
  static uint8_t last = 255;
  uint8_t mode;
  if (!scales.connected(ScaleRole::YIELD)) mode = 0;
  else switch (detector.state()) {
    case ShotState::ARMED:   mode = 2; break;
    case ShotState::POURING:
    case ShotState::SETTLING: mode = 3; break;
    default:                 mode = 1; break;
  }
  if (mode == last) return;
  last = mode;
  switch (mode) {
    case 0: neopixelWrite(RGB_BUILTIN, 0, 0, 0); break;
    case 1: neopixelWrite(RGB_BUILTIN, 12, 6, 0); break;   // amber: idle
    case 2: neopixelWrite(RGB_BUILTIN, 0, 14, 0); break;   // green: armed
    case 3: neopixelWrite(RGB_BUILTIN, 0, 4, 16); break;   // blue: pouring
  }
#endif
}

static void queueWeighing(uint8_t role, const WeighingDetector::Event& ev) {
  Serial.printf("# weighing[%s]: %ld mg stable %lu ms\n",
                role == 0 ? "yield" : "dose", (long)ev.grams_mg, (unsigned long)ev.stable_ms);
  if (pending_w_n >= sizeof(pending_w) / sizeof(pending_w[0])) {
    Serial.println("# weighing queue full — event dropped");
    return;
  }
  pending_w[pending_w_n++] = { role, ev };
}

// A shot the detector finished, from feed() or tick(): spool it and tell
// the live stream.
static void shotCompleted() {
  // A shot can finish straight from POURING (a lift during the pour, a scale
  // lost mid-pour), never passing the SETTLING freeze in loop(): freeze the
  // machine timer at its stop here too, before handleShotComplete() copies
  // it. A no-op when SETTLING already did. Not for the sub-5 g flat abort,
  // which sets no stop_ms (0): freezing there would freeze at first drip,
  // and it is a reject, excluded at ingest.
  {
    const ShotResult& res = detector.result();
    if (res.stop_ms > 0)
      machine_ctx.onPourStop(micros(), millis() - (res.started_at_ms + res.stop_ms));
  }
  handleShotComplete(detector.result());
  saw_doses.shotDone(detector.result().valid, detector.result().placement,
                     detector.result().yield_final_mg);
  char frame[96];
  snprintf(frame, sizeof(frame),
           "{\"ev\":\"shot\",\"valid\":%d,\"fault\":%d,\"placement\":%d,\"disturbed\":%d}",
           detector.result().valid, detector.result().fault, detector.result().placement,
           detector.result().disturbed);
  net.sendLive(frame);
}

void loop() {
  // Before the drain below: every sample is tagged with flow.total(), so the
  // count must be current as of this iteration, not the previous one.
  pollFlow();

  // No stop while the pump runs (detector.h, PumpRun). What the tracker
  // knew at its last poll (after the previous drain), on millis(): each
  // sample is judged against its own time, so neither a stalled loop nor
  // dropped display frames can date a run from a late sample or read as
  // pump-off.
  detector.setPumpRun(makePumpRun(display_on && ctx_last_poll_us != 0,
                                  !display_bus.stale(ctx_last_poll_us, DISPLAY_FRESH_US),
                                  machine_ctx, display_bus.reading().at_us,
                                  ctx_last_poll_us, ctx_last_poll_ms));

  ScaleSample smp;
  while (xQueueReceive(sample_queue, &smp, 0) == pdTRUE) {
    bool shot_active = detector.state() == ShotState::POURING
                    || detector.state() == ShotState::SETTLING;

    char frame[96];
    if (smp.role == (uint8_t)ScaleRole::YIELD) {
      ShotState before = detector.state();
      detector.setNtc(ntcNow());
      bool complete = detector.feed(smp.t_ms, smp.weight_mg, flow.total());
      if (before != ShotState::POURING && detector.state() == ShotState::POURING) {
        {
          // First drip in micros(): t=0 is backdated, in millis().
          const uint32_t now_us = micros();
          const uint32_t t0_us = now_us - (millis() - detector.result().started_at_ms) * 1000u;
          machine_ctx.onPourStart(now_us,
                                  display_on && !display_bus.stale(now_us, DISPLAY_FRESH_US),
                                  t0_us);
        }
        // Which press started the pump: decided now, while t=0 is fresh and
        // before the stop press or a later flush can crowd it out.
        machine_ctx.resolvePump(detector.result().started_at_ms);
        saw_ctl.newShot();
        saw_rec = TargetRecord{};
        sawResolveShot(detector.result().started_at_ms);
        // Latch the tap state for THIS shot. See flow_tap_shot.
        flow_tap_shot = flow_on;
        // And the pulses between the press and first drip, while the log
        // surely still holds them (spool v4).
        machine_ctx.notePourConfirmed(millis());
        if (flow_tap_shot)
          machine_ctx.capturePrePulses(pulse_log, detector.result().started_at_ms);
        // The bus latch is per-boot; a new shot starts with a clean slate,
        // otherwise one tweak at the start of a session condemns every
        // shot after it.
        display_bus.clearSetpointTouched();
      }
      if (before == ShotState::POURING && detector.state() == ShotState::SETTLING) {
        // The stop is confirmed: freeze this shot's machine timer at it, so
        // a flush pressed while SETTLING cannot replace it.
        const ShotResult& res = detector.result();
        machine_ctx.onPourStop(micros(), millis() - (res.started_at_ms + res.stop_ms));
      }
      if (raw_stream) {
        Serial.printf("%lu,%ld,%s\n", (unsigned long)smp.t_ms,
                      (long)smp.weight_mg, stateName(detector.state()));
      }
      if (detector.state() != before && !complete) {
        Serial.printf("# state %s -> %s\n", stateName(before), stateName(detector.state()));
      }
      snprintf(frame, sizeof(frame), "{\"r\":0,\"t\":%lu,\"w\":%ld,\"s\":\"%s\"}",
               (unsigned long)smp.t_ms, (long)smp.weight_mg, stateName(detector.state()));
      net.sendLive(frame);
      if (detector.state() == ShotState::POURING) stopAtWeight(smp);
      if (complete) shotCompleted();
      shot_active = detector.state() == ShotState::POURING
                 || detector.state() == ShotState::SETTLING;
    } else {
      if (raw_stream) {
        Serial.printf("%lu,%ld,DOSE\n", (unsigned long)smp.t_ms, (long)smp.weight_mg);
      }
      snprintf(frame, sizeof(frame), "{\"r\":1,\"t\":%lu,\"w\":%ld}",
               (unsigned long)smp.t_ms, (long)smp.weight_mg);
      net.sendLive(frame);
    }

    // Every stable reading on any scale becomes an anonymous weighing —
    // attribution is the server's job when a shot closes.
    if (weighing[smp.role].feed(smp.t_ms, smp.weight_mg, shot_active)) {
      const WeighingDetector::Event& ev = weighing[smp.role].event();
      // A dose for the ratio target: on the dose scale only, so a cup on
      // the cup scale is never taken for one.
      saw_doses.weighed(smp.role == (uint8_t)ScaleRole::DOSE, ev.grams_mg, millis());
      queueWeighing(smp.role, ev);
    }
  }
  // POLL THE MACHINE BEFORE DECIDING WHETHER IT IS QUIET. Polled after the
  // decision, `quiet` would come from the PREVIOUS iteration's display
  // reading, and with a ~41 ms frame period that leaves machineBusy() blind
  // for roughly 50-150 ms after pump-on. One iteration in that window is
  // all it takes, because tryUploadOldest() is synchronous with 3 s connect
  // and 5 s response timeouts, and a multi-second stall at pump start is
  // what this guard exists to prevent.
  pollSwitches();
  pollDisplay();
  machineContextPoll();
  liveDisplay(millis());

  // A shot ends on time when the yield scale goes quiet for SCALE_QUIET_MS
  // (3 s), settling or a pour 65 s on (detector.cpp, tick()). Without this
  // a scale switched off with the cup, or one whose battery died mid-pour,
  // would leave the shot open and every spool write blocked. NOT gated on
  // the machine: the shot closes at once, so a flush or the next shot
  // cannot feed into it, and the spool write is what waits
  // (handleShotComplete(), invariant 2); a gated tick() would keep the shot
  // open. After the drain, so nothing queued before it is missed; a sample
  // stamped after it is fed next pass, and 3 s of silence cannot hinge on
  // it.
  if (detector.tick(millis())) {
    Serial.printf("# shot finished on time: the yield scale went quiet%s\n",
                  detector.result().fault
                    ? " mid-pour -- recorded as a fault, excluded on the server; un-exclude it if the shot was good"
                    : "");
    shotCompleted();
  }

  ShotState st = detector.state();
  // INVARIANT 2: never write flash or block on the network during a shot.
  //
  // The detector's state alone does not say that, because ARMED is not
  // quiet. The detector only reaches POURING at first drip plus
  // POUR_HOLD_MS, so ARMED spans pump-on, the whole of pre-infusion and the
  // first drops, with the pump running, the flow ISR counting and the
  // display bus decoding. A loop free to write a weighing to LittleFS or to
  // call net.tick() in that window (its HTTP path is synchronous with a 3 s
  // connect and 5 s response timeout) can stall for seconds with the server
  // unreachable and a record pending: the 64-entry sample queue holds
  // ~3-6 s, the 512-entry display ring ~170 ms of average traffic (~50 ms
  // of a continuous burst), and a switch press (as short as 80 ms,
  // docs/reference/switches-j2.md) is missed outright. That is a candidate
  // explanation, not a proven one, for the burst of ~6086 dropped display
  // edges at pump start that docs/reference/flowmeter-j4.md records as
  // unexplained.
  //
  // IT IS EASY TO HIT. ARM_BAND_MG is a FLATNESS band, not a band around
  // zero: the detector arms on a weight that is stable at ANY value for 1 s
  // (detector.cpp). So an un-tared cup of any mass sits still for a second,
  // the WeighingDetector episode is stable AND the detector is ARMED; the
  // pump starts and the first drips break the episode (RANGE_MG = 0.3 g)
  // while tryPourOnset still needs >300 mg/s for 300 ms, which pre-infusion
  // drips need not meet. emit() fires, queueWeighing() queues, and without
  // the machine guard the pending-weighing write below would hit LittleFS
  // mid-pre-infusion.
  //
  // `ARMED` IS DELIBERATELY STILL IN `quiet` BELOW. Removing it would block
  // every upload for as long as a cup sits on the scale, which is most of
  // the day. machineBusy() is what separates "armed and idle" from "armed
  // and the pump is running". With NO tap enabled (display_on,
  // switches_on and flow_on all default false and are NVS-persisted) it returns false
  // and nothing separates the two: invariant 2 then holds only as far as
  // the detector's state goes. With no machine signal there is nothing to
  // distinguish them with.
  bool quiet = (st == ShotState::IDLE || st == ShotState::ARMED) && !machineBusy();

  // Held shots go to flash first, once quiet -- or, past HOLD_MAX_MS idle
  // (HOLD_MAX_ARMED_MS armed), regardless (see handleShotComplete()).
  serviceHeldShots(quiet);

  if (quiet && spool_ok) {
    while (pending_w_n > 0) {
      pending_w_n--;
      String path = spool.writeWeighing(pending_w[pending_w_n].role,
                                        pending_w[pending_w_n].ev,
                                        scales.slotMac((ScaleRole)pending_w[pending_w_n].role));
      if (path.length()) Serial.printf("# spooled %s\n", path.c_str());
    }
  }

  saw_doses.expire(millis());
  // A ratio the server sent (the loaded bag's): saved only when quiet, a
  // flash write, and never in a pour or settle (the record took the
  // ratio at pour start).
  {
    uint16_t pm = 0;
    if (quiet && net.peekRatio(pm)) {
      net.clearRatio();
      if (!saw::ratioSane(pm))
        Serial.printf("# target: ratio %u/1000 from the server is out of range: ignored\n", (unsigned)pm);
      else if (pm != saw_ratio_pm) {
        saveRatio(pm);
        if (pm) Serial.printf("# target: ratio 1:%.2f from the server (the loaded bag)\n", pm / 1000.0);
        else Serial.println("# target: no ratio from the server (the loaded bag has none): the fixed target");
      }
    }
  }

  scales.tick(millis());
  // Network (and its flash reads) only while nothing is brewing.
  net.tick(millis(), quiet);
  updateLed();
  drivetestTick();
  pollSerial(Serial);
  pollSerial(Serial0);
  delay(5);   // ~10 Hz data; nothing here needs a tighter spin
}
