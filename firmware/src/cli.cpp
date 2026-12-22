// The serial commands.
#include "app.h"

// `ntc`: the J3 tap's voltage on GPIO1, in the millivolts the ADC driver
// reports (analogReadMilliVolts applies the chip's eFuse calibration). Not a
// temperature. The pin is only ever an analog input; no pull is enabled on
// it. Not timed. It cannot tell a board without the tap, or without the
// machine's ground on J4 or J5, from a real reading: that is why recording
// it is a setting, `ntc on|off`, saved and off by default. Bare `ntc`
// prints a reading either way and stores nothing.
static void runNtc(Stream& out, const String& arg) {
  if (arg == "on" || arg == "off") {
    // An NVS write is a flash write (invariant 2), and a record must not
    // change what it carries halfway. machineBusy() as well as the
    // detector's state: from the lever press through pre-infusion the
    // detector is still IDLE or ARMED while the pump runs.
    ShotState st_now = detector.state();
    if (st_now == ShotState::POURING || st_now == ShotState::SETTLING || machineBusy()) {
      out.printf("# refused — not while a shot or the pump runs (a flash write)%s\n",
                 flowGuardBusy() ? FLOW_BUSY_HINT : "");
      return;
    }
    bool on = (arg == "on");
    Preferences p;
    p.begin("espl", false);
    p.putBool("ntc", on);
    p.end();
    ntc_on = on;
    // A reading kept from before the change is not the next shot's.
    machine_ctx.forgetNtc();
  } else if (arg.length()) {
    out.println("# usage: ntc [on|off]");
    return;
  }
  static constexpr int N = 16;
  static constexpr uint32_t RANGE_MV = NTC_RANGE_MV;
  uint32_t sum = 0, lo = UINT32_MAX, hi = 0;
  for (int i = 0; i < N; i++) {
    uint32_t mv = analogReadMilliVolts(NTC_ADC_PIN);
    sum += mv;
    if (mv < lo) lo = mv;
    if (mv > hi) hi = mv;
  }
  out.printf("# ntc=%lu mV (min %lu, max %lu, %d samples) GPIO%u%s\n",
             (unsigned long)((sum + N / 2) / N), (unsigned long)lo,
             (unsigned long)hi, N, (unsigned)NTC_ADC_PIN,
             hi > RANGE_MV ? NTC_ABOVE_RANGE : "");
  out.println(ntc_on
    ? "# ntc: on (saved) — shots record this reading per sample, and at the start when the display tap gave a temperature"
    : "# ntc: off (saved) — shots record no boiler sensor reading. 'ntc on' only on a board with the J3 tap fitted.");
  printDisplay(out);
}

// `display`, `flow` and `switches` save their setting to NVS: a flash
// write, which invariant 2 forbids while the pump runs. Three checks, the
// reason for a refusal returned, nullptr = go ahead:
//  1. the detector is POURING or SETTLING;
//  2. the pump is SEEN running (pumpSeenRunning(): the display's timer, or
//     a `press` just ended);
//  3. the rest of the brew guard: the flowmeter counted within
//     FLOW_RECENT_MS, or a lever was pressed within BREW_GUARD_MS and
//     nothing shows the pump stopped -- a hot-water press always, a brew
//     press when the display is not decoding. From the lever press through
//     pre-infusion the detector is still IDLE or ARMED, so 2 and 3 are what
//     cover that time.
// `on force` / `off force` skips 3 only. The window is a guess at how long
// the pump may run, a floating flowmeter input counts with no pump at all,
// and a lever line that chatters would renew the window for as
// long as it does (a line stuck high does not: the guard ignores a hold
// past the window): without a way past it, such a tap could not be
// switched off.
static const char* tapWriteRefusal(bool force) {
  ShotState st = detector.state();
  if (st == ShotState::POURING || st == ShotState::SETTLING)
    return "a shot is in progress";
  if (pumpSeenRunning())
    return "the pump runs (the display's shot timer, or a press just ended); 'force' does not override this";
  if (!force && machineBusy())
    return "the pump may be running: the flowmeter counted in the last 5 s, or a lever was"
           " pressed in the last 75 s and nothing shows the pump has stopped."
           " Wait for it; only if you can see the pump is off, repeat with 'force'";
  return nullptr;
}
static_assert(BrewGuard::BREW_GUARD_MS == 75000 && BrewGuard::FLOW_RECENT_MS == 5000,
              "the refusal texts (here and FLOW_BUSY_HINT) say 75 s and 5 s");

// Strips a trailing `force` from `on force` / `off force` and nothing else.
static bool takeForce(String& arg) {
  if (arg != "on force" && arg != "off force") return false;
  arg = arg.substring(0, arg.length() - 6);
  return true;
}

static void handleCommand(String line, Stream& out) {
  line.trim();
  if (line.isEmpty()) return;
  int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String arg = sp < 0 ? "" : line.substring(sp + 1);

  // While `drivetest` runs nothing else may block loop(), switch a tap or
  // reboot: each would read as a relay finding or leave its flush running.
  if (drivetestRunning() && cmd != "drivetest") {
    out.println("# refused — `drivetest` is running (about 10 s); `drivetest stop` ends it");
    return;
  }

  if (cmd == "help" || cmd == "h") {
    out.println("# status|s  tare|t  raw|r  verbose|v  display [on|off [force]]  flow [on|off [force]|filter <us>]  switches [on|off [force]]  pins  ntc [on|off]  selftest [n] [hz]  drive [status|gate|fire|direct]  press <1cup|2cup|status>  drivetest [2cup|stop]  target [<g>|off|drip <g>|lag <ms>|ratio <r>|ratio off]  ls  dump <file>  rm <file>  format  fake  net  scales  assign <yield|dose> <mac|last>  set <ssid|pass|endpoint> <val>  reboot [force]");
  } else if (cmd == "status" || cmd == "s") {
    out.printf("# yield: state=%d mac=%s | dose: state=%d mac=%s\n",
               (int)scales.slotState(ScaleRole::YIELD), scales.slotMac(ScaleRole::YIELD).c_str(),
               (int)scales.slotState(ScaleRole::DOSE),
               scales.slotMac(ScaleRole::DOSE).isEmpty() ? "(unbound)" : scales.slotMac(ScaleRole::DOSE).c_str());
    out.printf("# detector=%s flow=%ld mg/s | spool=%u pending | heap=%lu\n",
               stateName(detector.state()), (long)detector.flowNowMgps(),
               (unsigned)spool.pendingCount(), (unsigned long)ESP.getFreeHeap());
    if (display_on) printDisplay(out);
    printMachine(out);
    printTarget(out);
  } else if (cmd == "display") {
    const bool force = takeForce(arg);
    if (arg == "on" || arg == "off") {
      bool on = (arg == "on");
      // Same guard as flow/switches. `display on` detaches the ISR, zeroes
      // the ring, discards the in-flight frame via beginCapture() and zeroes
      // the counters, on top of the NVS write. And the procedure for the
      // dropped-edge experiment is "`display on` to zero the counters, then
      // one flush", which is exactly what an operator types around a brew.
      if (const char* why = tapWriteRefusal(force)) {
        out.printf("# refused — %s (this would drop the in-flight frame and stall on flash)\n", why);
        printDisplay(out);
        return;
      }
      Preferences p;
      p.begin("espl", false);
      p.putBool("display", on);
      p.end();
      displaySetEnabled(on);
    }
    printDisplay(out);
  } else if (cmd == "flow" || cmd == "switches") {
    // Persisted in NVS exactly like `display`: the taps go in one at a time,
    // and a reboot must not silently re-enable an input whose wire is out.
    bool is_flow = (cmd == "flow");
    const bool force = takeForce(arg);
    bool is_filter = is_flow && arg.startsWith("filter");
    // A bare `flow filter` is a QUERY and must not be refused: it writes
    // nothing and changes no counting basis, and with the tap off
    // printMachine does not show the width, so the query is the only way to
    // read it.
    bool is_filter_set = is_filter && arg.substring(6).length() > 0;
    bool mutating = is_filter_set || arg == "on" || arg == "off";
    // `on` and `off` write NVS; `filter <us>` writes no flash.
    bool writes_flash = arg == "on" || arg == "off";

    // ONE GUARD FOR EVERY MUTATING FORM, including `filter`: inlet_pulses is
    // a delta on flow.total(), so changing the window mid-pour changes the
    // counting basis inside one record, and nothing in the record says which
    // width produced it (SPOOL_FLAG_FLOW_TAP only says the tap was live;
    // firmware_version is the same either way).
    //
    // The rule is general but the enforcement is not: `set`, `rm`, `fake` and
    // `dump` all touch flash with no such check.
    if (mutating) {
      ShotState st_now = detector.state();
      if (st_now == ShotState::POURING || st_now == ShotState::SETTLING) {
        // Two reasons, the same as for the flow/switches guard: an NVS
        // write is tens of ms of flash, which invariant 2 forbids during a
        // shot; and changing the tap or the filter width mid-pour changes the
        // counting basis inside a single record, which nothing in that record
        // would say.
        out.println("# refused — a shot is in progress"
                    " (flash write, and a mid-shot change to the counting basis)");
        printMachine(out);
        return;
      }
      // Before the pour is confirmed the detector is still IDLE or ARMED
      // while the pump runs: pre-infusion, a flush, a hot-water draw.
      if (const char* why = writes_flash ? tapWriteRefusal(force) : nullptr) {
        out.printf("# refused — %s (a flash write)\n", why);
        printMachine(out);
        return;
      }
    }

    if (is_filter) {
      String v = arg.substring(6); v.trim();
      if (!v.length()) {
        out.printf("# flow filter = %lu us (usage: flow filter <microseconds>)\n",
                   (unsigned long)flow.minPeriodUs());
      } else {
        // Digits only. String::toInt() is atol-shaped and yields 0 for
        // non-numeric text, so `flow filter abc` would pass the range check
        // and set 0, the one value that disables filtering entirely and makes
        // the next flush read as raw edge counts.
        bool numeric = isAllDigits(v);
        uint32_t us = numeric ? (uint32_t)v.toInt() : 0;
        if (!numeric) {
          out.printf("# refused — '%s' is not a number\n", v.c_str());
        } else if (us > 100000) {
          out.println("# refused — a filter above 100 ms would reject real flow");
        } else {
          flow.setMinPeriodUs(us);
          out.printf("# flow filter = %lu us%s\n", (unsigned long)us,
                     us == 0 ? "  *** OFF — EVERY EDGE COUNTS, including hash ***" : "");
          out.println("# NOT persisted; a reboot restores 2000 us.");
          // `flow on` resets only `rejected`/`dropped`. `counted` is never
          // reset by design (the detector takes a difference across it), and
          // `counted` is what prints as pulses= and is the ONLY number the
          // counts-per-gram comparison uses. So this hint must not say that
          // `flow on` zeroes the counters: the operator would read a
          // cumulative figure as a per-run one.
          out.println("# To compare runs: note pulses= BEFORE and AFTER each"
                      " run and subtract. 'flow on' does NOT zero pulses=.");
        }
      }
      printMachine(out);
      return;
    }

    if (arg == "on" || arg == "off") {
      bool on = (arg == "on");
      Preferences p;
      p.begin("espl", false);
      p.putBool(is_flow ? "flow" : "switches", on);
      p.end();
      if (is_flow) { flowSetEnabled(on); flow_tap_shot = false; }
      else switchesSetEnabled(on);
    }
    printMachine(out);
  } else if (cmd == "pins") {
    printPins(out);
  } else if (cmd == "ntc") {
    runNtc(out, arg);
  } else if (cmd == "drive") {
    runDrive(out, arg);
  } else if (cmd == "press") {
    runPress(out, arg);
  } else if (cmd == "drivetest") {
    runDrivetest(out, arg);
  } else if (cmd == "target") {
    runTarget(out, arg);
  } else if (cmd == "selftest") {
    int sp2 = arg.indexOf(' ');
    uint32_t n  = arg.isEmpty() ? 500 : (uint32_t)(sp2 < 0 ? arg : arg.substring(0, sp2)).toInt();
    uint32_t hz = sp2 < 0 ? 100 : (uint32_t)arg.substring(sp2 + 1).toInt();
    runSelfTest(out, n, hz);
  } else if (cmd == "tare" || cmd == "t") {
    out.printf("# tare: %s\n", scales.tare(ScaleRole::YIELD) ? "sent" : "not connected");
  } else if (cmd == "raw" || cmd == "r") {
    raw_stream = !raw_stream;
    out.printf("# raw stream %s\n", raw_stream ? "on" : "off");
  } else if (cmd == "verbose" || cmd == "v") {
    static bool verbose = false;
    verbose = !verbose;
    scales.setVerbose(verbose);
    out.printf("# verbose %s\n", verbose ? "on" : "off");
  } else if (cmd == "ls") {
    spool.list(out);
  } else if (cmd == "dump") {
    spool.dump(arg, out);
  } else if (cmd == "rm") {
    out.printf("# rm %s: %s\n", arg.c_str(), spool.remove(arg) ? "ok" : "failed");
  } else if (cmd == "format") {
    // Formatting is a deliberate act: LittleFS.begin() must never do it by
    // itself on a mount failure, which would destroy every unsent shot.
    // Needed once on a blank partition; never otherwise.
    if (detector.state() != ShotState::IDLE) {
      // ARMED is the ordinary resting state with a cup on the scale (it is
      // "stable at ANY value", see armed_test), so say which it is rather
      // than claiming a shot is running when one usually is not.
      out.printf("# format: REFUSED — detector is %s. Take the cup off the"
                 " scale (or wait for the shot to finish) and retry.\n",
                 stateName(detector.state()));
    } else if (arg != "yes") {
      // Count the quarantined records too. pendingCount() deliberately skips
      // /spool/bad, and this prompt, the one thing between the operator and
      // an irreversible erase, must not undercount exactly the records that
      // are already in trouble and that format also destroys.
      out.printf("# format: ERASES EVERYTHING on the spool: %u pending record(s)"
                 " and %u quarantined. There is no undo. Type 'format yes'.\n",
                 (unsigned)(spool_ok ? spool.pendingCount() : 0),
                 (unsigned)(spool_ok ? spool.quarantinedCount() : 0));
    } else {
      out.println("# format: erasing…");
      bool ok = LittleFS.format();
      // Re-probe UNCONDITIONALLY. Short-circuiting on `ok` would leave a
      // format that failed before unmounting (wrong partition label, busy)
      // with a perfectly healthy filesystem and spool_ok stuck false, and
      // the device would silently stop persisting every shot until reboot:
      // invariant 6 broken by the error path of the command that exists to
      // protect it.
      spool_ok = LittleFS.begin(false, "/littlefs", 10, "littlefs") && spool.begin();
      out.printf("# format: %s, spool %s\n", ok ? "done" : "FAILED",
                 spool_ok ? "ready" : "UNAVAILABLE");
      // spool.begin() redraws boot_id and resets seq, so the server's
      // (device, boot_id, seq) idempotency key changes here. Harmless after
      // an erase, worth knowing.

    }
  } else if (cmd == "fake") {
    spoolFakeShot(out);
  } else if (cmd == "net") {
    net.status(out);
  } else if (cmd == "scales") {
    scales.listDiscovered(out);
  } else if (cmd == "assign") {
    int sp2 = arg.indexOf(' ');
    String which = sp2 < 0 ? arg : arg.substring(0, sp2);
    String mac = sp2 < 0 ? "" : arg.substring(sp2 + 1);
    if ((which != "yield" && which != "dose") || mac.isEmpty()) {
      out.println("# usage: assign <yield|dose> <mac|last>");
    } else {
      scales.assign(which == "yield" ? ScaleRole::YIELD : ScaleRole::DOSE, mac, out);
    }
  } else if (cmd == "set") {
    int sp2 = arg.indexOf(' ');
    String key = sp2 < 0 ? arg : arg.substring(0, sp2);
    String val = sp2 < 0 ? "" : arg.substring(sp2 + 1);
    const char* nvs_key = key == "ssid" ? "wifi_ssid"
                        : key == "pass" ? "wifi_pass"
                        : key == "endpoint" ? "endpoint" : nullptr;
    if (!nvs_key || val.isEmpty()) {
      out.println("# usage: set <ssid|pass|endpoint> <value>");
    } else {
      Preferences p;
      p.begin("espl", false);
      p.putString(nvs_key, val);
      p.end();
      out.printf("# %s saved to NVS — 'reboot' to apply\n", nvs_key);
    }
  } else if (cmd == "reboot") {
    int still = writeAllHeld("reboot");
    if (still > 0 && arg != "force") {
      out.printf("# %d shot(s) held in RAM could not be written -- a reboot loses them."
                 " Fix the spool, or 'reboot force' to lose them.\n", still);
      return;
    }
    out.println("# rebooting");
    out.flush();
    ESP.restart();
  } else {
    out.printf("# unknown command: %s ('help' lists them)\n", cmd.c_str());
  }
}

// The CLI answers on both ports: USB CDC (Serial, also the data stream) and
// the UART bridge (Serial0, also the debug log) — whichever the cable is in.
void pollSerial(Stream& in) {
  static String lines[2];
  String& line = lines[&in == (Stream*)&Serial ? 0 : 1];
  while (in.available()) {
    char c = in.read();
    if (c == '\n' || c == '\r') {
      if (line.length()) handleCommand(line, in);
      line = "";
    } else if (line.length() < 96) {
      line += c;
    }
  }
}
