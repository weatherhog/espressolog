// The bench self-test and the commands that print what the taps see.
#include "app.h"

// ----------------------------------------------------------- bench self-test
// The loopback jig. Host tests prove the glitch filter and the debouncer; what
// they cannot prove is that the ISR, the ring and a real 5 ms loop keep up
// with a pulse train — there is no independent count to check against during
// a real shot, so a quiet undercount would look exactly like a slow pour.
// Here the expected count is known exactly.
//
// GPIO8 is deliberately NOT one of the seven tap pins, and is the only pin
// this firmware drives that can reach a machine line (through the jumper
// the operator fits for this test). The other outputs: updateLed() drives
// the onboard RGB LED on GPIO48, which reaches nothing outside the DevKit,
// and the bench `drive` command drives the drive block's inputs, whose
// outputs cannot reach the machine while their jumpers stay open
// (invariant 1). GPIO8 is returned to INPUT the moment the run ends.
static constexpr uint8_t SELFTEST_PIN = 8;

void runSelfTest(Stream& out, uint32_t pulses, uint32_t hz) {
  if (!flow_on) { out.println("# selftest: run 'flow on' first"); return; }
  // REFUSE UNLESS IDLE. This injects pulses straight into the count the
  // detector is folding into live samples, AND busy-waits for seconds. The
  // 64-deep sample queue holds ~3.2 s at 2x10 Hz and xQueueSend drops
  // silently, so a blocked loop() puts a hole in the curve: invariant 2's
  // harm reached without a flash write. ARMED is refused too, and is the
  // worst state to allow: it is cup-on-scale, about to pull. A pour started
  // during the run would arrive as a stale burst across a multi-second
  // hole, and the detector would either miss the onset or confirm it from a
  // backlog with a fabricated flow rate (invariant 6).
  if (detector.state() != ShotState::IDLE) {
    out.println("# selftest: REFUSED — the scale is armed or a shot is running."
                " Take the cup off the scale first.");
    return;
  }
  if (pulses < 1 || pulses > 5000) pulses = 500;
  // Cap the blocking time rather than silently substituting a rate.
  // Replacing any hz below 20 with the default 100 before this check would
  // quietly turn `selftest 500 1` (an easy argument-order
  // slip) into a 5 s run at 100 Hz, and `selftest 100 5` (5 Hz, the
  // realistic espresso rate and the most useful bench case) into something
  // else. Refusing and saying why is better than running a different test
  // than the one asked for.
  if (hz < 1 || hz > 400) hz = 100;
  if (pulses / hz > 30) {
    out.printf("# selftest: REFUSED — %lu pulses at %lu Hz blocks loop() for ~%lu s (max 30)."
               " Try fewer pulses or a higher rate.\n",
               (unsigned long)pulses, (unsigned long)hz, (unsigned long)(pulses / hz));
    return;
  }

  out.println("# ***********************************************************");
  out.printf("# * SELFTEST DRIVES GPIO%u AS AN OUTPUT.\n", SELFTEST_PIN);
  out.println("# * UNPLUG THE J4 LEAD FIRST. Hard invariant 1 says nothing");
  out.println("# * drives a machine line but `press`, `drivetest` and the");
  out.println("# * stop press of `target`, and this command can");
  out.println("# * break it. Bench only: jumper GPIO8 to GPIO6, nothing");
  out.println("# * else connected. BLE stalls for the duration.");
  out.println("# ***********************************************************");
  out.printf("# driving %lu pulses at %lu Hz (%lu ms)…\n",
             (unsigned long)pulses, (unsigned long)hz,
             (unsigned long)(pulses * 1000UL / hz));

  uint32_t c0 = flow.total(), g0 = flow.glitches(), d0 = flow_dropped;
  uint32_t half = 500000UL / hz;
  pinMode(SELFTEST_PIN, OUTPUT);
  digitalWrite(SELFTEST_PIN, HIGH);     // the line idles high, like the sensor
  delay(5);
  for (uint32_t i = 0; i < pulses; i++) {
    digitalWrite(SELFTEST_PIN, LOW);
    delayMicroseconds(half);
    digitalWrite(SELFTEST_PIN, HIGH);
    delayMicroseconds(half);
    pollFlow();                         // drain as loop() would, not in a lump
  }
  // NO mid-run abort here, deliberately. Re-checking detector.state() inside
  // this loop could never fire: detector.feed() is reached only from the
  // sample drain in loop(), which is exactly what this busy-wait is
  // blocking, so the state is frozen for the duration. scales.tick() only
  // enqueues. A guard that cannot reach its own condition is worse than no
  // guard, because it reads as coverage.
  //
  // What actually bounds the risk is the IDLE-only entry check plus the 30 s
  // cap: a shot cannot begin without weight on the scale, and weight on the
  // scale means not IDLE. The residual case — cup placed AND pour started
  // entirely within the run — is left open and is the reason this stays a
  // deliberate bench command rather than anything automatic.
  // Settle and drain while GPIO8 still HOLDS the line high. Releasing it first
  // leaves GPIO6 floating against the jumper, and a floating CMOS input can
  // oscillate — adding counts to the very delta this test is about to judge,
  // and failing a run that passed.
  delay(20);
  pollFlow();
  uint32_t counted = flow.total() - c0;
  uint32_t glitch  = flow.glitches() - g0;
  uint32_t dropped = flow_dropped - d0;
  pinMode(SELFTEST_PIN, INPUT);         // high-impedance again, measurement taken
  noteLoopBlocked();                    // this block was not a loop() stall
  // Its synthetic pulses are not a pump run: a shot's idle time must not be
  // measured from them.
  pulse_log.clear(millis());
  flowGuardForget();     // nor may they hold the brew guard busy
  edge_levels.reset();   // the test polls once per pulse: its intervals say nothing
  out.printf("# selftest: expected %lu, counted %lu (%+ld), glitches %lu, ring drops %lu\n",
             (unsigned long)pulses, (unsigned long)counted,
             (long)counted - (long)pulses, (unsigned long)glitch, (unsigned long)dropped);
  if (counted == pulses && glitch == 0 && dropped == 0)
    out.println("# selftest: PASS — every edge counted exactly once");
  else if (counted == 0)
    out.println("# selftest: FAIL — nothing counted. Is GPIO8 jumpered to GPIO6?");
  else
    out.println("# selftest: FAIL — see the deltas above; do NOT trust a shot's pulse count yet");
}

// Every sense pin INPUT, so gpio_get_level() reads the pad: `pins` and the
// `drive` refusals both need it.
void makeTapPinsReadable() {
  // The display pins too, but ONLY when the bus is off: they are configured
  // by displaySetEnabled otherwise, and there is no reason to touch a pad with
  // a live interrupt on it. Without this, `pins` would print clk=0 data=0
  // whenever the display tap is off: an ESP32-S3 pad comes out of reset with
  // its input buffer disabled, so gpio_get_level() reads 0 regardless of pin
  // voltage. Both J5 lines idle HIGH on the machine's pull-ups (4.7 K on
  // the schematic, not measured), so that output would read as a dead tap
  // on a working harness.
  for (const TapPin& t : TAP_PINS)
    if (!t.display || !display_on) pinMode(t.pin, INPUT);
  delayMicroseconds(100);   // a pad just switched to INPUT settles on its divider
}

void printPinLevels(Stream& out) {
  out.print("# pins:");
  for (size_t i = 0; i < sizeof(TAP_PINS) / sizeof(TAP_PINS[0]); i++) {
    const TapPin& t = TAP_PINS[i];
    bool new_group = i > 0 && t.group != TAP_PINS[i - 1].group;
    out.printf("%s%s/GPIO%u=%d", new_group ? " | " : " ", t.name, t.pin,
               gpio_get_level((gpio_num_t)t.pin));
  }
  out.print("\n");   // LF, as `pins` always ended this line
}

// Raw levels of every machine input. The bench tool for a divider: touch the
// line, watch the number. Also the first thing to run at the machine, before
// anything is counted, because it answers "is this tap on the net I think it
// is" without needing the machine to do anything.
void printPins(Stream& out) {
  // Make sure every line is readable even when its tap is still off — `pins`
  // is most useful BEFORE `flow on`/`switches on`, while a divider is being
  // checked with a jumper. INPUT is high-impedance, so this stays inside
  // invariant 1; it is also the state these pins should be in regardless.
  makeTapPinsReadable();
  printPinLevels(out);
  // `#` does not reliably idle high: the open collector parks on or off with
  // the turbine (docs/reference/flowmeter-j4.md), so either level is normal
  // at rest.
  out.println("# expected at rest, on the machine: flow=0 or 1 (it parks either way),"
              " all four switches=0 (idle low, a press reads 1), clk=1 data=1"
              " (either can read 0 mid-frame while the bus runs)");
}

void printMachine(Stream& out) {
  if (!flow_on) {
    out.println("# flow: off — 'flow on' once the J4 tap is wired."
                " READ docs/reference/flowmeter-j4.md FIRST: two J4 taps have faulted the machine (E01).");
  } else {
    out.printf("# flow: pulses=%lu glitches=%lu dropped=%lu filter=%luus last=",
               (unsigned long)flow.total(), (unsigned long)flow.glitches(),
               (unsigned long)flow_dropped, (unsigned long)flow.minPeriodUs());
    if (!flow_ever) out.println("NEVER (nothing has pulsed since boot)");
    else out.printf("%lu ms ago\n", (unsigned long)(millis() - flow_last_ms));
    if (flowGuardBusy())
      out.println("#   the brew guard reads the pump as running from these pulses");
    if (flowGuardIgnored())
      out.println("#   !! counting for over 10 min without a 5 s pause: the brew guard ignores the"
                  " flowmeter until it pauses. A floating J4 input does this");
    out.printf("# flow edges: at edge low=%lu high=%lu | low share per interval:"
               " 0-10%%=%lu 10-40%%=%lu 40-60%%=%lu 60-90%%=%lu 90-100%%=%lu unusable=%lu\n",
               (unsigned long)edge_levels.edgeLow(), (unsigned long)edge_levels.edgeHigh(),
               (unsigned long)edge_levels.bin(0), (unsigned long)edge_levels.bin(1),
               (unsigned long)edge_levels.bin(2), (unsigned long)edge_levels.bin(3),
               (unsigned long)edge_levels.bin(4), (unsigned long)edge_levels.unusable());
    if (flow.glitches() > flow.total() / 4 && flow.glitches() > 20)
      out.println("# flow: WARNING — glitches are a large fraction of counts."
                  " The filter rate-limits noise, it does not reject it:"
                  " the counted figure is suspect too.");
  }
  if (!ntc_on) out.println("# ntc: off — 'ntc on' once the J3 tap is fitted");
  else {
    const int mv = (int)ntcNow();
    out.printf("# ntc: on, %d mV%s\n", mv, mv > (int)NTC_RANGE_MV ? NTC_ABOVE_RANGE : "");
  }
  if (!switches_on) {
    out.println("# switches: off — 'switches on' once the J2 tap is wired");
  } else {
    uint32_t now = millis();
    out.print("# switches:");
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++) {
      bool syn = switches.pressedSynthetic(i);
      out.printf(" %s=%s", SwitchBank::lineName(i),
                 switches.pressed(i) ? (syn ? "high?" : "PRESSED") : "idle");
      uint32_t held = switches.heldMs(i, now);
      // >=, matching the event path in machine_io.cpp, so a line held at
      // exactly 2000 ms does not disagree with itself. Suppressed on an
      // unwitnessed press for the same reason the event path suppresses the
      // REPROGRAM alarm: "(3600s!)" on a line that merely read high at boot
      // sends the operator hunting a stuck lever. `high?` says what was
      // actually observed.
      if (!syn && held >= SwitchBank::REPROGRAM_MS)
        out.printf("(%lus!)", (unsigned long)(held / 1000));
    }
    out.printf(" | worst poll gap=%lu ms, events dropped=%lu\n",
               (unsigned long)sw_max_gap, (unsigned long)switches.dropped());
  }
}
