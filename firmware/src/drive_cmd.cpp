// The bench `drive` command, and `press`, which presses a lever on the machine.
#include <string.h>
#include "app.h"
#include "press.h"
#include "drivetest.h"

// ---- drive side: pins and helpers, used by the bench `drive` command
// (docs/build/drive-bench.md) and by `press` ------------------------------------
// The 74HC221 drive block's pins, fixed by the drive layout
// (docs/reference/board.md, the GPIO map; docs/reference/drive.md;
// on the PCB hardware/pcb/gen_schematic.py, the devkit maps A and K).
// Channel n's trigger fires U1/U2 and its Q comes back through 1 K.
struct DriveChan { const char* name; uint8_t trig; uint8_t q; };
static constexpr DriveChan DRIVE_CH[4] = {
  // Chip and pins as on the PCB, where the '221s are crossed (U1 drives
  // photoMOS 1 of each chain, U2 photoMOS 2).
  { "1Cup photoMOS 1", 42, 11 },    // U1 ch1: pin 1 A̅, pin 13 Q. Not GPIO1,
                                     // which is ADC1 and reads the J3 NTC
  { "1Cup photoMOS 2", 41, 2  },    // U2 ch1: pin 1 A̅, pin 13 Q
  { "2Cup photoMOS 1", 40, 47 },    // U1 ch2: pin 9 A̅, pin 5 Q
  { "2Cup photoMOS 2", 39, 21 },    // U2 ch2: pin 9 A̅, pin 5 Q
};
static constexpr uint8_t GATE_EN_PIN   = 38;   // U3 R̅, 10 K pull-down
static constexpr uint8_t GATE_TRIG_PIN = 10;   // U3 A̅, 10 K pull-up
static constexpr uint8_t GATE_Q_PIN    = 9;    // U3 Q (the tied R̅ net), via 1 K
// The run's hard cap: past this GPIO38 drops whatever Q is doing. Above
// the gate's 500 ms worst-corner cap, so a held gate shows as HELD rather
// than being cut at its own nominal end; far under the ~2 s reprogram
// threshold — which only matters with a drive-leg jumper fitted, which
// this tool is never run with.
static constexpr int64_t DRIVE_CAP_US = 1000000;

// Every drive pin an INPUT, GPIO38's latch written LOW first so a later
// pinMode(OUTPUT) cannot drive it HIGH from a latch a CPU reset left at 1
// (docs/reference/drive.md, "Firmware rules"). The external
// pulls hold the levels: A̅ high, R̅ low. Called at boot and after every run.
//
// The five Q readbacks get the internal pull-down (~45 K, against a '221's
// push-pull output through 1 K, so it never shifts a level): a readback
// whose chip or 1 K is out -- U3 on a board without the gate, any chip not yet in
// its socket -- reads LOW instead of floating, so a missing chip shows as
// NO PULSE rather than as noise, and no build needs a special case.
//
// `no_pd_pin` (the `nopd` option) is the one readback left without it, so a
// sweep's every release keeps the same condition. That pin floats when its
// chip or 1 K is out, and then can trip the idle check at random instead of
// showing NO PULSE.
void driveRelease(int no_pd_pin) {
  digitalWrite(GATE_EN_PIN, LOW);
  pinMode(GATE_EN_PIN, INPUT);
  pinMode(GATE_TRIG_PIN, INPUT);
  pinMode(GATE_Q_PIN, INPUT_PULLDOWN);
  for (const DriveChan& c : DRIVE_CH) {
    pinMode(c.trig, INPUT);
    pinMode(c.q, c.q == no_pd_pin ? INPUT : INPUT_PULLDOWN);
  }
}

// One falling edge on a trigger: latch HIGH before OUTPUT, so the pin never
// drives A̅ low by accident (pinMode sets the mode, not the level), then a
// few µs low, then back to INPUT on its pull-up.
static void drivePulseLow(uint8_t pin) {
  digitalWrite(pin, HIGH);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  delayMicroseconds(5);
  digitalWrite(pin, HIGH);
  pinMode(pin, INPUT);
}

static inline bool fastRead(uint8_t pin) {
  return pin < 32 ? (REG_READ(GPIO_IN_REG) >> pin) & 1
                  : (REG_READ(GPIO_IN1_REG) >> (pin - 32)) & 1;
}

// Sample the five Q readbacks continuously from t0 until the watched trace
// falls, or the cap. `stop_on` is the trace whose fall ends the run, plus
// RETRIGGER_TAIL_US to catch a second pulse; -1 = the gate.
//
// The loop is a busy-wait in loopTask, which blocks loop(), so no spool
// write or upload runs during it. What can still stall it: on this core,
// the flow and display ISRs (which is why a sweep refuses with either tap
// on), the USB-serial interrupt, the FreeRTOS tick, and the higher-priority
// arduino_events task (a Wi-Fi reconnect runs it); from the other core, a
// flash write (NimBLE or Wi-Fi writing NVS disables the cache on both). An
// edge seen late reads as a pulse a little long or short; an outlier run is
// repeated, not believed, and a sweep that ran across a Wi-Fi reconnect is
// run again.
// A stall that hits every run alike is not an outlier and this cannot see
// it -- hardware edge capture would, and is not built
// (docs/build/drive-bench.md).
static constexpr int64_t RETRIGGER_TAIL_US = 20000;
static bool driveSample(int64_t t0, QTrace q[4], QTrace& gate, int stop_on) {
  int64_t ended_at = -1;
  for (;;) {
    int64_t t = esp_timer_get_time() - t0;
    for (int i = 0; i < 4; i++) q[i].feed(fastRead(DRIVE_CH[i].q), t);
    gate.feed(fastRead(GATE_Q_PIN), t);   // pulled down: LOW with U3 out
    const QTrace& s = stop_on < 0 ? gate : q[stop_on];
    if (ended_at < 0 && s.fell()) ended_at = t;
    if (ended_at >= 0 && t - ended_at > RETRIGGER_TAIL_US) return false;
    if (t > DRIVE_CAP_US) return s.level;      // still high at the cap: held
    if (!s.rose() && t > 5000) return false;   // never started
  }
}

static void printTrace(Stream& out, const char* name, const QTrace& q) {
  if (!q.rose()) { out.printf("#   %-16s no pulse\n", name); return; }
  if (!q.fell()) { out.printf("#   %-16s rose +%.3f ms, still HIGH\n", name, q.rise_us / 1000.0); return; }
  out.printf("#   %-16s %.3f ms (rise +%.3f ms, %u edges)\n", name,
             q.width_us() / 1000.0, q.rise_us / 1000.0, (unsigned)q.edges);
}

// `drive status` | `drive gate [n]` | `drive fire <1-4> [n] [nopd]` | `drive direct <1-4> [n] [nopd]`
void runDrive(Stream& out, const String& arg) {
  String a = arg; a.trim();
  int sp = a.indexOf(' ');
  String sub = sp < 0 ? a : a.substring(0, sp);
  String rest = sp < 0 ? "" : a.substring(sp + 1);
  rest.trim();

  if (sub == "" || sub == "status") {
    out.printf("# drive pins (nothing driven): GPIO38 en=%d  gate A̅=%d Q=%d\n",
               digitalRead(GATE_EN_PIN), digitalRead(GATE_TRIG_PIN), digitalRead(GATE_Q_PIN));
    for (int i = 0; i < 4; i++)
      out.printf("#   ch%d %-16s A̅(GPIO%u)=%d  Q(GPIO%u)=%d\n", i + 1, DRIVE_CH[i].name,
                 DRIVE_CH[i].trig, digitalRead(DRIVE_CH[i].trig), DRIVE_CH[i].q, digitalRead(DRIVE_CH[i].q));
    out.println("# idle is: en 0, every A̅ 1, every Q 0 (Q pins pulled down: a missing chip reads 0)");
    return;
  }

  bool gate_only = sub == "gate", fire = sub == "fire", direct = sub == "direct";
  if (!gate_only && !fire && !direct) {
    out.println("# drive status | drive gate [n] | drive fire <1-4> [n] [nopd] | drive direct <1-4> [n] [nopd]");
    return;
  }
  // Arguments as whole words, in any order after the channel: a number is
  // the run count, `nopd` (fire/direct only) drops the internal pull-down on
  // the fired channel's readback for docs/build/drive-bench.md step 4 -- against a
  // 10 K readback the ~45 K pull-down leaves a HIGH at ~2.7 V, 0.2 V over
  // VIH. Anything else is refused by name, so `3nopd` cannot run silently
  // with the pull-down still on.
  int ch = -1, n = 1;
  bool nopd = false, have_ch = gate_only, have_n = false;
  while (rest.length()) {
    int sp2 = rest.indexOf(' ');
    String tok = sp2 < 0 ? rest : rest.substring(0, sp2);
    rest = sp2 < 0 ? "" : rest.substring(sp2 + 1);
    rest.trim();
    bool numeric = tok.length() > 0 && isAllDigits(tok);
    if (tok == "nopd") {
      if (gate_only) { out.println("# drive: `nopd` is for fire/direct"); return; }
      nopd = true;
    } else if (numeric && !have_ch) {
      ch = tok.toInt() - 1; have_ch = true;
    } else if (numeric && !have_n) {
      n = tok.toInt(); have_n = true;
    } else {
      out.printf("# drive: REFUSED — what is `%s`? (drive %s%s)\n", tok.c_str(),
                 sub.c_str(), gate_only ? " [n]" : " <1-4> [n] [nopd]");
      return;
    }
  }
  if (!gate_only && (ch < 0 || ch > 3)) { out.println("# drive: channel 1-4"); return; }
  // Refused, not clamped: 50 runs already block loop() for ~75 s, and the
  // detector is checked once, before the first run.
  if (n < 1 || n > 50) { out.println("# drive: REFUSED — run count 1-50"); return; }

  // BENCH ONLY. Invariant 1 is held by the open drive-leg jumpers, which
  // firmware cannot see; these refusals keep the tool off a live machine
  // anyway, so it is never the reason a jumper mistake becomes a press.
  if (detector.state() != ShotState::IDLE) {
    out.println("# drive: REFUSED — the scale is armed or a shot is running");
    return;
  }
  // Both taps off: their ISRs would stall the sampler, and with the display
  // ISR off the J5 pads can be read here as `pins` reads them.
  if (display_on || flow_on) {
    out.println("# drive: REFUSED — `display off` and `flow off` first (docs/build/drive-bench.md)");
    return;
  }
  // On the machine? J5's clock and data idle HIGH on the machine's 4.7 K
  // pull-ups whenever J5 is plugged and the machine is on, and read LOW
  // through the board's own 16.4 K shunts unplugged; J4's `#` reads HIGH
  // plugged with the turbine parked open, LOW through its 220 K shunt
  // unplugged. A live bus pulls both J5 lines LOW for part of every 41 ms
  // frame, so one read is not enough: watch for 50 ms, refuse on any HIGH.
  // J2 is in the set for a held lever only -- it carries no ground, so with
  // J4 and J5 unplugged its lines read LOW whether or not it is plugged.
  // None of this sees a harness plugged into a machine that is OFF.
  makeTapPinsReadable();
  {
    int64_t w0 = esp_timer_get_time();
    while (esp_timer_get_time() - w0 < 50000)
      for (const TapPin& t : TAP_PINS)
        if (gpio_get_level((gpio_num_t)t.pin)) {
          out.printf("# drive: REFUSED — %s/GPIO%u read HIGH, so a harness is on a powered"
                     " machine. Bench only: J2, J4 and J5 unplugged (docs/build/drive-bench.md).\n",
                     t.name, t.pin);
          out.println("# off the machine every one of these reads 0; a J5 line can read 0"
                      " mid-frame, so a 0 below does not clear it:");
          printPinLevels(out);
          noteLoopBlocked();
          return;
        }
  }

  out.println("# ***********************************************************");
  out.println("# * DRIVE BENCH: fires 74HC221 channels one at a time.");
  out.println("# * Off the machine only, drive-leg jumpers (a1)(a2) OPEN.");
  out.println("# * loop() blocks up to ~1.5 s per run; scales and uploads stall.");
  out.println("# ***********************************************************");

  const int no_pd_pin = nopd ? DRIVE_CH[ch].q : -1;   // the same in every release of the sweep
  WidthStats ws;
  uint16_t bad = 0;
  int done = 0;
  bool aborted = false;
  for (int run = 0; run < n; run++) {
    driveRelease(no_pd_pin);
    delayMicroseconds(100);   // let the pulls settle the just-released pins
    // Every A̅ an armed R̅ rise could fire must read HIGH, and every Q LOW,
    // first (docs/reference/drive.md: never let R̅ rise without reading them).
    bool idle = digitalRead(GATE_TRIG_PIN) == HIGH && digitalRead(GATE_EN_PIN) == LOW
             && digitalRead(GATE_Q_PIN) == LOW;
    for (const DriveChan& c : DRIVE_CH)
      idle = idle && digitalRead(c.trig) == HIGH && digitalRead(c.q) == LOW;
    if (!idle) {
      out.println("# drive: ABORTED — not idle (an A̅ low, a Q high, or the arm net high). See `drive status`.");
      aborted = true;
      break;
    }
    QTrace q[4], gate;
    bool held;
    int64_t t0;
    // Arm: GPIO38 high. With the gate fitted that only enables it (its A̅ is
    // high, so the R̅ rise is inert); in the no-gate rework (`direct`) it
    // drives the tied R̅ net and arms the four drive channels.
    digitalWrite(GATE_EN_PIN, HIGH);
    pinMode(GATE_EN_PIN, OUTPUT);
    delayMicroseconds(50);
    if (gate_only) {
      t0 = esp_timer_get_time();
      drivePulseLow(GATE_TRIG_PIN);
      held = driveSample(t0, q, gate, -1);
    } else {
      if (fire) {
        drivePulseLow(GATE_TRIG_PIN);
        int64_t g0 = esp_timer_get_time();
        while (!digitalRead(GATE_Q_PIN) && esp_timer_get_time() - g0 < 1000) {}
        if (!digitalRead(GATE_Q_PIN)) {
          driveRelease(no_pd_pin);
          out.println("# drive: ABORTED — the gate did not fire (U3 or its 1 K out? `direct` is the no-gate build)");
          aborted = true;
          break;
        }
        // The gate is already high when the drive fires; its trace starts at
        // the drive trigger, so its "width" here is not the gate's width.
        gate.feed(true, 0);
      }
      t0 = esp_timer_get_time();
      drivePulseLow(DRIVE_CH[ch].trig);
      held = driveSample(t0, q, gate, ch);
    }
    driveRelease(no_pd_pin);   // disarm unconditionally: ends any pulse still running

    const QTrace& fired = gate_only ? gate : q[ch];
    const QTrace* others[4];
    uint8_t no = 0;
    for (int i = 0; i < 4; i++) if (i != ch) others[no++] = &q[i];
    BenchVerdict v = judge(fired, (fire ? &gate : nullptr), others, no, held);
    out.printf("# run %d/%d: %s\n", run + 1, n, verdictName(v));
    if (gate_only) printTrace(out, "gate", gate);
    else {
      printTrace(out, DRIVE_CH[ch].name, q[ch]);
      if (fire) printTrace(out, "gate, from trig", gate);
    }
    for (int i = 0; i < 4; i++)
      if ((gate_only || i != ch) && q[i].edges) printTrace(out, DRIVE_CH[i].name, q[i]);
    if (v == BenchVerdict::OK) { ws.add(fired.width_us()); }
    else bad++;
    done++;
    delay(500);   // a gap between runs; the '221s are non-retriggerable anyway
  }
  driveRelease();
  // Printed on an abort too: the runs already finished are still data, but
  // the line says the sweep did not complete.
  const char* ab = aborted ? "ABORTED " : "";
  if (ws.n)
    out.printf("# %s%s: %d of %d runs, n=%u ok  min %.3f  mean %.3f  max %.3f ms  (%u bad)\n",
               ab, gate_only ? "gate" : DRIVE_CH[ch].name, done, n, (unsigned)ws.n,
               ws.min_us / 1000.0, ws.mean_us() / 1000.0, ws.max_us / 1000.0, (unsigned)bad);
  else
    out.printf("# %s%d of %d runs, no good runs (%u bad)\n", ab, done, n, (unsigned)bad);
  // The sweep needed `display off` and `flow off`, and both are SAVED. A board
  // back on the machine with them off logs no flow, boiler temperature or
  // setpoint -- and with both off the brew guard loses its TIMER
  // and flowmeter branches, so a 1Cup/2Cup shot whose press the poller missed is unguarded
  // and flash can be written mid-shot (invariant 2).
  out.println("# REMINDER: `display on` and `flow on` before this board goes back on the"
              " machine. With both off the brew guard is weakened: a missed 1Cup/2Cup press"
              " goes unguarded (invariant 2).");
  noteLoopBlocked();
}

// ---- `press`: one lever press on the machine -----------------------------------
// docs/reference/drive.md, "Pressing a lever". A press reaches the machine
// only with that line's output jumper (JP1 1Cup, JP2 2Cup) and the LED
// jumper (JP3) fitted; with them open it runs the same and reports NOT SEEN.
//
// Bounds on how long the arm net can stay high, innermost first:
//   1. firmware: GPIO38 drops once both drive pulses have ended, or at
//      press::SAMPLE_CAP_US;
//   2. the gate (U3): its own RC ends the arm window (~325 ms) whatever
//      the firmware does, as long as U3 is fitted and its R_X intact;
//   3. a hardware timer, from an IRAM interrupt, clears GPIO38 at
//      press::BACKSTOP_US even if loop() hangs or flash is being written.
// A panic restart does not reset GPIO38's latch; (2) still ends the window,
// and setup() writes the latch LOW first thing.

static press::Guard press_guard;
// `drivetest` (below): running, and the pass in which its start press is due.
static bool dt_running = false, dt_start_pending = false;
static hw_timer_t* press_timer = nullptr;
static volatile DRAM_ATTR bool press_backstop_fired = false;

// GPIO38 is bit 6 of the second output register. Write-1-to-clear: drops
// the gate enable whatever the pin's latch held. RAM only, no calls.
static void IRAM_ATTR pressBackstopIsr() {
  REG_WRITE(GPIO_OUT1_W1TC_REG, 1u << (GATE_EN_PIN - 32));
  press_backstop_fired = true;
}

// False when the timer could not be set up: then no press goes ahead.
static bool pressBackstopArm() {
  if (!press_timer) {
    press_timer = timerBegin(0, 80, true);   // 1 µs ticks off the 80 MHz APB
    if (!press_timer) return false;
    timerAttachInterruptFlag(press_timer, &pressBackstopIsr, false, ESP_INTR_FLAG_IRAM);
  }
  press_backstop_fired = false;
  timerWrite(press_timer, 0);
  timerAlarmWrite(press_timer, press::BACKSTOP_US, false);
  timerAlarmEnable(press_timer);
  return timerAlarmEnabled(press_timer);
}

static void pressBackstopDisarm() {
  if (press_timer) timerAlarmDisable(press_timer);
}

// When the last press ended (millis()); main.cpp's brew guard counts the
// machine busy for press::BUSY_AFTER_MS after it.
static bool press_ended_ever = false;
static uint32_t press_ended_ms = 0;
bool pressRecent(uint32_t now_ms) {
  return press_ended_ever && now_ms - press_ended_ms < press::BUSY_AFTER_MS;
}

// Why a press may not go ahead now, or nullptr. Shared by `press status`
// and the command, so status never says ready when the command refuses.
static const char* pressRefusal(uint32_t now) {
  if (const char* why = press_guard.refusal(now)) return why;
  // The person pressing needs to see what the machine did, and the brew
  // guard needs both taps to know the pump runs (invariant 2).
  if (!switches_on || !display_on) return "`switches on` and `display on` first";
  if (!displayFresh()) return "no display frames: is the machine on?";
  // `switches on` has the lever pins configured as inputs already. Any
  // lever line high: a lever held, or a relay that did not open.
  for (uint8_t i = 0; i < SwitchBank::N_LINES; i++)
    if (gpio_get_level((gpio_num_t)SW_PINS[i])) return "a lever line already reads high";
  return nullptr;
}

const char* pressBlocked(uint32_t now_ms) { return pressRefusal(now_ms); }

// `press 1cup` | `press 2cup` | `press status`
void runPress(Stream& out, const String& arg) {
  String a = arg; a.trim();
  if (a == "" || a == "status") {
    const char* why = pressRefusal(millis());
    out.printf("# press: %s%s%s\n", why ? "blocked: " : "ready",
               why ? why : "",
               press_guard.fault ? "" : " (jumpers decide whether it reaches the machine)");
    if (press_guard.fault)
      out.printf("#   latched: %s\n", press::verdictName(press_guard.fault_verdict));
    out.println("# press 1cup | press 2cup");
    return;
  }
  if (dt_running) { out.println("# press: REFUSED -- `drivetest` is running (`drivetest stop`)"); return; }
  int line;   // the SwitchBank line, and the pair of drive channels
  if (a == "1cup") line = SwitchBank::ONE_CUP;
  else if (a == "2cup") line = SwitchBank::TWO_CUP;
  else { out.println("# press: REFUSED -- `press 1cup` or `press 2cup`"); return; }
  press::Verdict v;
  bool held = false;
  if (!pressLever(line, out, &v, &held) || !press::isFault(v) || held) return;
  if (v == press::Verdict::NOT_IDLE || v == press::Verdict::GATE_NO_FIRE)
    out.println("# press: no relay was driven; further presses refused until reboot.");
  else
    out.printf("# press: %sIf a cycle is running (the display's shot timer counting, its tenths"
               " changing), stop it at the lever when you want it to end; a number that stays put"
               " means the pump has stopped: do not press.%s\n",
               line == SwitchBank::TWO_CUP ? "`target` will not stop this cycle. " : "",
               v == press::Verdict::OTHER_LEVER ? " Hot water shows no timer: if it runs, stop it"
               " at its lever." : "");
}

static const char* const kLineName[SwitchBank::N_LINES] = { "1Cup", "2Cup", "Steam", "Water" };

// The lever lines high now, as "2Cup, Steam"; empty when none. Valid only
// with `switches on` (the pins are configured then).
static void linesHigh(char* buf, size_t n, bool high[SwitchBank::N_LINES]) {
  buf[0] = 0;
  for (uint8_t i = 0; i < SwitchBank::N_LINES; i++) {
    high[i] = fastRead(SW_PINS[i]);
    if (high[i]) snprintf(buf + strlen(buf), n - strlen(buf), "%s%s", buf[0] ? ", " : "", kLineName[i]);
  }
}

// After a fault with a lever line high, or a shorted-relay verdict: the
// power switch, never the lever. JP3 (the LED supply) is named with the
// output jumpers: it carries the R7/R40 Steam-bridge path.
static void printHeldAdvice(Stream& out, const char* lines) {
  if (lines[0])
    out.printf("# press: a lever line reads high after the fault (%s)", lines);
  else
    out.print("# press: a relay may be shorted (the line rose early or fell late, or a hand was"
              " on the lever; none is high now)");
  out.println(". Switch the machine off NOW at its power switch, not the lever. With it off, take"
              " JP1, JP2 and JP3 off and meter the relays and the J2 cable. With the jumpers still"
              " off, set back the program of any line that stayed high over 2 s. Refit JP2 and"
              " JP3 only by repeating the press test; JP1 stays open.");
}

// One press of `line` (SwitchBank::ONE_CUP or TWO_CUP): `press`, the stop
// press of `target` (main.cpp) and the two presses of `drivetest`. Returns false when it refused and
// drove nothing; otherwise true with the verdict in *v_out.
bool pressLever(int line, Stream& out, press::Verdict* v_out, bool* held_out) {
  if (held_out) *held_out = false;
  const char* lname = line == SwitchBank::ONE_CUP ? "1cup" : "2cup";
  const int ch0 = line == SwitchBank::ONE_CUP ? 0 : 2;   // DRIVE_CH: 1Cup = 0,1; 2Cup = 2,3
  const int oth = line == SwitchBank::ONE_CUP ? 2 : 0;
  const uint8_t sense_pin = SW_PINS[line];

  const uint32_t now = millis();
  if (const char* why = pressRefusal(now)) {
    out.printf("# press: REFUSED -- %s\n", why);
    bool high[SwitchBank::N_LINES] = {};
    char lines[32] = "";
    if (switches_on) linesHigh(lines, sizeof lines, high);
    if (lines[0]) {
      out.printf("# press: %s reads high. If no hand is on a lever, switch the machine off NOW at"
                 " its power switch, not the lever: a held line reprograms that direction in 2 s.\n",
                 lines);
      if (held_out) *held_out = true;
    }
    return false;
  }
  if (!pressBackstopArm()) {
    pressBackstopDisarm();
    out.println("# press: REFUSED -- the backstop timer could not be set up");
    return false;
  }

  driveRelease();
  delayMicroseconds(100);
  // Never let a reset input rise without first reading every trigger it
  // releases as high (drive.md, "The gate"). Read after the timer setup,
  // right before GPIO38 rises.
  bool idle = digitalRead(GATE_TRIG_PIN) == HIGH && digitalRead(GATE_EN_PIN) == LOW
           && digitalRead(GATE_Q_PIN) == LOW;
  for (const DriveChan& c : DRIVE_CH)
    idle = idle && digitalRead(c.trig) == HIGH && digitalRead(c.q) == LOW;
  if (!idle) {
    pressBackstopDisarm();
    press_guard.noteResult(press::Verdict::NOT_IDLE);
    out.printf("# press: %s\n", press::verdictName(press::Verdict::NOT_IDLE));
    *v_out = press::Verdict::NOT_IDLE;
    return true;
  }

  press_guard.noteFired(now);
  digitalWrite(GATE_EN_PIN, HIGH);
  pinMode(GATE_EN_PIN, OUTPUT);
  delayMicroseconds(50);
  drivePulseLow(GATE_TRIG_PIN);
  {
    int64_t g0 = esp_timer_get_time();
    while (!fastRead(GATE_Q_PIN) && esp_timer_get_time() - g0 < 1000) {}
  }
  if (!fastRead(GATE_Q_PIN)) {
    driveRelease();
    pressBackstopDisarm();
    press_guard.noteResult(press::Verdict::GATE_NO_FIRE);
    out.printf("# press: %s\n", press::verdictName(press::Verdict::GATE_NO_FIRE));
    *v_out = press::Verdict::GATE_NO_FIRE;
    return true;
  }

  QTrace drive[2], other[2], gate, sense;
  gate.feed(true, 0);
  bool other_lever = false;
  auto sample = [&](int64_t t) {
    drive[0].feed(fastRead(DRIVE_CH[ch0].q), t);
    drive[1].feed(fastRead(DRIVE_CH[ch0 + 1].q), t);
    other[0].feed(fastRead(DRIVE_CH[oth].q), t);
    other[1].feed(fastRead(DRIVE_CH[oth + 1].q), t);
    gate.feed(fastRead(GATE_Q_PIN), t);
    sense.feed(fastRead(sense_pin), t);
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++)
      if (i != line && fastRead(SW_PINS[i])) other_lever = true;
  };
  const int64_t t0 = esp_timer_get_time();
  drivePulseLow(DRIVE_CH[ch0].trig);
  drivePulseLow(DRIVE_CH[ch0 + 1].trig);
  bool held = false;
  int64_t ended_at = -1, last_sw = -1, t = 0;
  for (;;) {
    t = esp_timer_get_time() - t0;
    sample(t);
    // Feed the switch bank every 2 ms, so the press is logged and the brew
    // guard and the shot record see the pump start (main.cpp).
    if (last_sw < 0 || t - last_sw >= 2000) { sampleSwitches(); last_sw = t; }
    if (ended_at < 0 && drive[0].fell() && drive[1].fell()) ended_at = t;
    if (ended_at >= 0 && t - ended_at > press::TAIL_US) break;
    if (t > press::SAMPLE_CAP_US) { held = drive[0].level || drive[1].level; break; }
    if (press_backstop_fired) break;
    // End at once on a fault already visible: the other line's relays, a
    // channel that did not fire (its partner alone is a press if it is
    // shorted), the lever line up before both relays, another lever line.
    if (other[0].edges || other[1].edges || other_lever) break;
    if (t > press::RISE_MAX_US && !(drive[0].rose() && drive[1].rose())) break;
    if (sense.rose() && !(drive[0].rose() && drive[1].rose())) break;
  }
  driveRelease();          // disarm unconditionally: ends any pulse still running
  pressBackstopDisarm();
  // Keep watching after the release: the lever line must be down now.
  for (const int64_t t_rel = t; t - t_rel <= press::TAIL_US; ) {
    t = esp_timer_get_time() - t0;
    sample(t);
  }
  sampleSwitches();
  press_ended_ever = true;
  press_ended_ms = millis();

  const int64_t fall_max = press::lineFallMaxUs(line == SwitchBank::ONE_CUP);
  press::Verdict v = press::judge(drive, gate, other, sense, held, press_backstop_fired, other_lever,
                                  fall_max);
  press_guard.noteResult(v);
  out.printf("# press %s: %s\n", lname, press::verdictName(v));
  printTrace(out, DRIVE_CH[ch0].name, drive[0]);
  printTrace(out, DRIVE_CH[ch0 + 1].name, drive[1]);
  printTrace(out, "lever line", sense);
  const bool one = line == SwitchBank::ONE_CUP;
  const press::LineCheck lc = press::lineCheck(drive, sense, fall_max, press::lineFallMinUs(one));
  if (lc.known)
    out.printf("#   relays end %.3f ms apart, line fell %.3f ms after the first (limit %.1f)%s%s%s\n",
               lc.gap_us / 1000.0, lc.delay_us / 1000.0, fall_max / 1000.0,
               lc.inconclusive ? ": shorted-first-relay check inconclusive on this press" : "",
               lc.dip ? ": the line dipped while high, its fall is not the real one" : "",
               lc.odd ? ": delay outside the measured range, look at it" : "");
  for (int i = 0; i < 2; i++)
    if (other[i].edges) printTrace(out, DRIVE_CH[oth + i].name, other[i]);
  bool high[SwitchBank::N_LINES] = {};
  char lines[32];
  linesHigh(lines, sizeof lines, high);
  const bool line_held = press::lineHeld(v, sense.level, lines[0] != 0);
  if (line_held) printHeldAdvice(out, lines);
  else if (press::isFault(v))
    out.printf("# press: further presses refused until reboot%s.\n",
               v == press::Verdict::OTHER_LEVER ? " (another lever line went high during the press)" : "");
  if (held_out) *held_out = line_held;
  noteLoopBlocked();
  *v_out = v;
  return true;
}

// ---- `drivetest`: is one relay of a pair shorted? ---------------------------
// docs/reference/drive.md, "Testing the relays (`drivetest`)"; the decisions
// are in drivetest.h. Typed by a person at the machine, never run by itself:
// it starts a 2Cup flush with a press, fires each relay of the pair alone,
// and stops the flush with a press. A lone fire with a shorted partner IS a
// press, and here it stops the flush.

static drivetest::Sequence dt_seq;
// Where the command was typed: the result must come out there.
static Stream* dt_out = &Serial;
// `target` stays held off after the test until the test's flush is over
// and its pour has left the detector: the flush is not a shot a person
// started at the lever (invariant 1), whatever ended the test.
static bool dt_hold = false;
// The start press went out: from here a flush may be running.
static bool dt_pressed = false;
static drivetest::HoldWarning dt_hold_warning;
// The power switch was named as what to do: no lever advice after it.
static bool dt_power_advised = false;

// Fire ONE channel of `line`'s pair (`which` 0 or 1) through the same arm
// window, bounds and sampling as pressLever(). Returns false when it
// refused and drove nothing. `*held_out`: a lever line reads high now.
static bool fireLone(int line, int which, Stream& out, drivetest::Lone* v_out, bool* held_out) {
  *held_out = false;
  const int ch0 = line == SwitchBank::ONE_CUP ? 0 : 2;
  const int oth = line == SwitchBank::ONE_CUP ? 2 : 0;
  const DriveChan& fired_ch = DRIVE_CH[ch0 + which];
  const DriveChan& partner_ch = DRIVE_CH[ch0 + 1 - which];
  const uint8_t sense_pin = SW_PINS[line];
  bool high[SwitchBank::N_LINES] = {};
  char lines[32] = "";

  const uint32_t now = millis();
  if (const char* why = pressRefusal(now)) {
    out.printf("# drivetest: REFUSED -- %s\n", why);
    if (switches_on) linesHigh(lines, sizeof lines, high);
    if (lines[0]) { printHeldAdvice(out, lines); *held_out = true; }
    return false;
  }
  if (!pressBackstopArm()) {
    pressBackstopDisarm();
    out.println("# drivetest: REFUSED -- the backstop timer could not be set up");
    return false;
  }
  driveRelease();
  delayMicroseconds(100);
  bool idle = digitalRead(GATE_TRIG_PIN) == HIGH && digitalRead(GATE_EN_PIN) == LOW
           && digitalRead(GATE_Q_PIN) == LOW;
  for (const DriveChan& c : DRIVE_CH)
    idle = idle && digitalRead(c.trig) == HIGH && digitalRead(c.q) == LOW;
  if (!idle) {
    pressBackstopDisarm();
    *v_out = drivetest::Lone::NOT_IDLE;
    out.printf("# drivetest: %s\n", drivetest::loneName(*v_out));
    return true;
  }

  press_guard.noteFired(now);
  digitalWrite(GATE_EN_PIN, HIGH);
  pinMode(GATE_EN_PIN, OUTPUT);
  delayMicroseconds(50);
  drivePulseLow(GATE_TRIG_PIN);
  {
    int64_t g0 = esp_timer_get_time();
    while (!fastRead(GATE_Q_PIN) && esp_timer_get_time() - g0 < 1000) {}
  }
  if (!fastRead(GATE_Q_PIN)) {
    driveRelease();
    pressBackstopDisarm();
    *v_out = drivetest::Lone::GATE_NO_FIRE;
    out.printf("# drivetest: %s\n", drivetest::loneName(*v_out));
    return true;
  }

  QTrace fired, partner, other[2], gate, sense;
  drivetest::LineWatch watch;
  gate.feed(true, 0);
  bool other_lever = false;
  auto sample = [&](int64_t t) {
    watch.feed(fastRead(sense_pin), t);
    fired.feed(fastRead(fired_ch.q), t);
    partner.feed(fastRead(partner_ch.q), t);
    other[0].feed(fastRead(DRIVE_CH[oth].q), t);
    other[1].feed(fastRead(DRIVE_CH[oth + 1].q), t);
    gate.feed(fastRead(GATE_Q_PIN), t);
    sense.feed(fastRead(sense_pin), t);
    for (uint8_t i = 0; i < SwitchBank::N_LINES; i++)
      if (i != line && fastRead(SW_PINS[i])) other_lever = true;
  };
  const int64_t t0 = esp_timer_get_time();
  drivePulseLow(fired_ch.trig);
  bool held = false;
  int64_t ended_at = -1, last_sw = -1, t = 0;
  for (;;) {
    t = esp_timer_get_time() - t0;
    sample(t);
    // The switch bank is fed as in a press. A line seen high here is up for
    // well under its 20 ms debounce, so it logs no press of its own.
    if (last_sw < 0 || t - last_sw >= 2000) { sampleSwitches(); last_sw = t; }
    if (ended_at < 0 && fired.fell()) ended_at = t;
    if (ended_at >= 0 && t - ended_at > press::TAIL_US) break;
    if (t > press::SAMPLE_CAP_US) { held = fired.level; break; }
    if (press_backstop_fired) break;
    // Disarm on what must not go on. The line seen high is the finding and
    // is a press: kept as short as it can be, LINE_MIN_US of unbroken high,
    // which tells it from a stray sample. A shorter blip does not end the
    // window: a contact that chatters as it closes is still seen.
    if (watch.result().seen) break;
    if (partner.edges || other[0].edges || other[1].edges || other_lever) break;
    if (t > press::RISE_MAX_US && !fired.rose()) break;
  }
  driveRelease();
  pressBackstopDisarm();
  for (const int64_t t_rel = t; t - t_rel <= press::TAIL_US; ) {
    t = esp_timer_get_time() - t0;
    sample(t);
  }
  sampleSwitches();
  press_ended_ever = true;
  press_ended_ms = millis();

  const drivetest::Lone v = drivetest::judgeLone(fired, partner, other, gate, watch.result(), held,
                                                 press_backstop_fired, other_lever);
  out.printf("# drivetest: %s alone: %s\n", fired_ch.name, drivetest::loneName(v));
  printTrace(out, fired_ch.name, fired);
  if (partner.edges) printTrace(out, partner_ch.name, partner);
  if (sense.edges) printTrace(out, "lever line", sense);
  for (int i = 0; i < 2; i++)
    if (other[i].edges) printTrace(out, DRIVE_CH[oth + i].name, other[i]);
  // The window is disarmed: a line still high now is held by something
  // else, and that reprograms the machine in 2 s.
  linesHigh(lines, sizeof lines, high);
  if (lines[0]) { printHeldAdvice(out, lines); *held_out = true; }
  noteLoopBlocked();
  *v_out = v;
  return true;
}

// `held`: a lever line read high where none should; the power-switch advice
// has been printed, and the lever advice must not follow it. `said`: the
// caller has printed what to do.
static void drivetestEnd(Stream& out, bool held, bool said = false) {
  dt_running = false;
  if (held) dt_power_advised = true;
  if (dt_hold)
    out.println("# drivetest: `target` stays held off until the machine has been idle for a few"
                " seconds; it says when it is free again.");
  const drivetest::Result r = dt_seq.result();
  out.printf("# drivetest 2cup: %s\n", drivetest::resultName(r));
  if (drivetest::relayFinding(r) || r == drivetest::Result::LONE_FAULT) {
    // No press until someone has looked.
    press_guard.noteResult(press::Verdict::DRIVETEST);
    out.println("# drivetest: presses and `target` are refused until reboot.");
  }
  if (r == drivetest::Result::PASS)
    out.println("# drivetest: the flush has stopped. Do not press a lever for it: a press starts a"
                " new cycle.");
  if (drivetest::relayFinding(r)) {
    dt_power_advised = true;
    if (dt_seq.stoppedQuiet())
      out.println("# drivetest: the lever line read low, but the cycle stopped right after that lone"
                  " fire: the machine took it as a press. If nobody touched the lever and the display"
                  " did not drop out, the relay conducts partly.");
    out.println("# drivetest: SWITCH THE MACHINE OFF at its power switch. With it off take JP1, JP2"
                " and JP3 off and meter the relay outputs open at rest. Refit JP2 and JP3 only by"
                " repeating the press test; JP1 stays open.");
    return;
  }
  if (said) return;
  if (held) {
    out.println("# drivetest: a lever line is or was held high: the power switch, NOT the lever (see"
                " above).");
    return;
  }
  if (dt_pressed && drivetest::mayStillRun(r))
    out.println("# drivetest: THE FLUSH MAY STILL BE RUNNING. If the display's shot timer is counting"
                " (its tenths changing), stop it at the lever now. A number that stays put has"
                " stopped: do not press.");
}

// `target` must not press on the test's flush (main.cpp, stopAtWeight()).
bool drivetestActive() { return dt_running || dt_hold; }
bool drivetestRunning() { return dt_running; }

static drivetest::Cycle cycleNow() {
  if (!displayFrameWithin(drivetest::FRAME_MAX_MS * 1000u)) return drivetest::Cycle::UNKNOWN;
  return machine_ctx.timerCounting(micros(), true) ? drivetest::Cycle::COUNTING
                                                   : drivetest::Cycle::STOPPED;
}

// Called every pass of loop().
void drivetestTick() {
  const bool pouring = detector.state() == ShotState::POURING || detector.state() == ShotState::SETTLING;
  if (!dt_running) {
    // The test is over; its flush and its pour may not be.
    if (!dt_hold) return;
    const bool warn = dt_hold_warning.afterTest(pouring);
    if (cycleNow() != drivetest::Cycle::COUNTING && !machineBusy() && !pouring) {
      dt_hold = false;
      dt_out->println("# drivetest: `target` is free again");
    } else if (warn && !dt_power_advised) {
      // A pour began before the machine had been idle: it is not stopped.
      // Which pour it is cannot always be told (drivetest.h, HoldWarning),
      // so the advice depends on the shot timer.
      dt_out->println("# drivetest: `target` is STILL held off after the test: a shot running now is NOT"
                      " STOPPED BY THE LOGGER. If the display's shot timer is counting (its tenths"
                      " changing), stop it at the lever. A number that stays put has stopped: do not"
                      " press.");
    }
    return;
  }
  if (dt_pressed) dt_hold_warning.duringTest(pouring);
  Stream& out = *dt_out;
  // Nothing else may stop the flush, or it would read as a relay finding;
  // and a line that is high with no window armed may be HELD, by a hand or
  // by the relays. Every window ends with the line watched down, so high
  // here is not the test's own pulse. A hand's press shorter than a pass of
  // loop() is missed; a pass longer than STALL_MAX_MS ends the test.
  bool high[SwitchBank::N_LINES] = {};
  char lines[32];
  linesHigh(lines, sizeof lines, high);
  if (lines[0]) {
    // One raw sample is not a line held: a hand's press outlasts this.
    delayMicroseconds(500);
    linesHigh(lines, sizeof lines, high);
  }
  if (lines[0]) {
    dt_seq.cancel();
    out.printf("# drivetest: stopped -- %s reads high outside the test's own pulses. IF NO HAND IS ON"
               " A LEVER, switch the machine off NOW at its power switch, not the lever: a held line"
               " reprograms that direction in 2 s. If it was your hand: the flush may be running or"
               " stopped, look at the shot timer.\n", lines);
    drivetestEnd(out, true, true);
    return;
  }
  const drivetest::Cycle c = cycleNow();
  bool held = false;
  if (dt_start_pending && (machineBusy() || detector.state() == ShotState::POURING
                           || detector.state() == ShotState::SETTLING)) {
    dt_start_pending = false;
    dt_seq.onRefused();
    out.println("# drivetest: REFUSED -- the pump may be running now; nothing was driven");
    drivetestEnd(out, held);
    return;
  }
  const drivetest::Action a = dt_seq.step(millis(), c);
  if (a == drivetest::Action::PRESS_START || a == drivetest::Action::PRESS_STOP) {
    press::Verdict v;
    out.printf("# drivetest: %s press\n", a == drivetest::Action::PRESS_START ? "start" : "stop");
    if (a == drivetest::Action::PRESS_START) dt_pressed = true;
    if (!pressLever(SwitchBank::TWO_CUP, out, &v, &held)) dt_seq.onRefused();
    else if (a == drivetest::Action::PRESS_START) dt_seq.onStartPress(v, millis());
    else dt_seq.onStopPress(v, millis());
  } else if (a == drivetest::Action::FIRE_1 || a == drivetest::Action::FIRE_2) {
    drivetest::Lone v;
    if (!fireLone(SwitchBank::TWO_CUP, a == drivetest::Action::FIRE_1 ? 0 : 1, out, &v, &held))
      dt_seq.onRefused();
    else dt_seq.onLone(v, millis());
  } else if (dt_start_pending) {
    // Still waiting to start: the machine must be as idle as when the
    // command was typed. loop() may have stalled since (an upload).
    dt_seq.onRefused();
    out.println("# drivetest: REFUSED -- the machine is no longer idle (the shot timer counts, or no"
                " display frames); nothing was driven");
  }
  dt_start_pending = false;
  if (drivetest::finished(dt_seq.result())) drivetestEnd(out, held);
}

// `drivetest 2cup` | `drivetest stop` | `drivetest`
void runDrivetest(Stream& out, const String& arg) {
  String a = arg; a.trim();
  if (a == "stop") {
    if (!dt_running) { out.println("# drivetest: not running"); return; }
    dt_seq.cancel();
    drivetestEnd(*dt_out, false);
    if (&out != dt_out) out.printf("# drivetest 2cup: %s\n", drivetest::resultName(dt_seq.result()));
    return;
  }
  if (a == "") {
    if (dt_hold && !dt_running) out.println("# drivetest: `target` is held off until the machine has been idle");
    if (dt_running) out.println("# drivetest: running");
    else if (drivetest::finished(dt_seq.result()))
      out.printf("# drivetest: not running. Last run since boot: %s\n", drivetest::resultName(dt_seq.result()));
    else out.println("# drivetest: not running, not run since boot");
    out.println("# drivetest 2cup -- starts a 2Cup flush, fires each relay of the pair alone, stops"
                " the flush: about 10 s of water. A jug under the group, NOT standing on the cup"
                " scale. Stand at the machine. drivetest stop -- fire nothing further.");
    return;
  }
  if (a == "1cup") {
    out.println("# drivetest: REFUSED -- 2cup only. JP1 is open, and the test needs a program that"
                " runs longer than it does.");
    return;
  }
  if (a != "2cup") { out.println("# drivetest: REFUSED -- `drivetest 2cup`"); return; }
  if (dt_running) { out.println("# drivetest: REFUSED -- already running"); return; }
  if (const char* why = pressRefusal(millis())) { out.printf("# drivetest: REFUSED -- %s\n", why); return; }
  // The machine must be idle: the test's first press has to START a cycle.
  if (detector.state() == ShotState::POURING || detector.state() == ShotState::SETTLING) {
    out.println("# drivetest: REFUSED -- a shot is in progress on the cup scale");
    return;
  }
  if (machineBusy() || cycleNow() != drivetest::Cycle::STOPPED) {
    out.println("# drivetest: REFUSED -- the pump may be running; start from an idle machine");
    return;
  }
  out.println("# drivetest 2cup: a 2Cup flush starts NOW and runs about 10 s; `target` is held off"
              " and other commands are refused meanwhile. Do not touch the levers while it runs. If a"
              " cycle runs on after it: the lever. If the output says so: the power switch.");
  dt_out = &out;
  dt_seq.begin();
  dt_running = true;
  dt_hold = true;
  dt_hold_warning.begin();
  dt_power_advised = false;
  dt_pressed = false;
  dt_start_pending = true;
}
