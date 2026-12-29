# Espresso shot logger

A logger for an Ascaso Dream PID espresso machine and a Eureka Mignon Single
Dose grinder: an ESP32-S3 reads two Bluetooth scales and three of the
machine's own signals, and uploads each shot to a Go service with a web app.
Currently **Phase 1: logging, and pressing a lever**: a manual `press`
command tested on the machine, and stop at a target weight (the dose times
the loaded bag's brew ratio), in daily use on 2Cup shots. What works, what
is open and what the phases are:
`docs/status.md`.

This file is loaded into every session. It holds the rules, the conclusions
that change what you do, and where to read the rest. The measurements and
arguments behind them are in `docs/reference/`.

---

## Hard invariants

Violating any of these is a bug, not a design choice.

1. **Nothing actuates the machine except `press` and `drivetest`, typed
   by a person at the machine, and the stop press of `target`, which only
   stops a 2Cup shot a person started at the lever, while the pump runs**
   (and `selftest` on the bench, below). `drivetest` starts one 2Cup
   flush, fires each 2Cup relay alone, and stops the flush if it gets
   that far (`docs/reference/drive.md`, "Testing the relays"); an agent
   never sends it. No machine signal is driven otherwise,
   and nothing we add joins two machine signals through a path the
   machine did not already have. The exceptions: a sense tap that is
   high-impedance or passive; and the 2Cup relay pair, whose output jumper
   JP2 stays fitted with JP3 by the owner's decision since the `press`
   test passed on the machine (2026-12-15). JP1 (1Cup, used for backflush
   cleaning) is open; the owner intends to fit it later, as a decision of
   its own (`docs/reference/drive.md`, "Jumpers"). The test is *does the machine still read what
   it would have read*, not an absolute current.
   - "While the pump runs" means seen running on the display timer and the
     flowmeter within the last 300 ms. A press can still land just after
     the machine stopped by itself and start a new cycle; only a 2Cup
     program ending at least 6 g above the target <!-- fact:target-margin 6 g -->
     (for shots; an empty basket needs more) prevents that
     (`docs/reference/drive.md`, "Stopping at a target weight").
   - How high-impedance: the J4 tap moves its node by **134 mV (2.9 %)**,
     checked against a meter; J2 by about 1 mV and J5 from 5.0 V to 4.20 V
     (16 %), both calculated.
     <!-- fact:j4-node-disturbance@3 134 mV|2.9 % -->
   - **Drive hardware may be present on the board** only while an **open
     jumper in series with its OUTPUT** leaves it unable to conduct, except
     JP2 (fitted for good, above) and JP1 during a supervised test. With
     JP2 fitted the board can press 2Cup whenever the machine is on,
     unattended included: a relay pair shorted, or a bridge across it,
     starts a cycle and **reprograms 2Cup**, and nothing stops that but the
     machine's power switch. With JP3 fitted, a bridge from R7 pad 1 to
     R40 pad 2 is a Steam press. A
     disable that only cuts a control input does not count: it does not
     survive the controlled part failing short. An open jumper is a visible
     mechanical barrier, not an impossibility: a shunt fitted in error or a
     solder splash closes it.
   - **The cables are not covered by this rule and are the larger risk.**
     The J2 cable carries the machine's +5 V switch common next to four
     lever lines; a bridge there starts a cycle, and held for 2 s it
     reprograms the machine. The J4 and J5 cables carry raw machine lines
     with nothing in series. The J23 cable carries the boiler sensor: an
     open conductor there, or an unseated NTC plug, is an open sensor
     (below, "Traps that fail silently").
   - `selftest` makes GPIO8 an output that can reach the flowmeter line
     through a jumper the operator fits. **Take the J24 OUT cable off
     first; on a branch fit, the J4 branch plug off the board.** This is an
     operating rule, not a structural one.
   - Whether this invariant covers plumbing is undecided.
2. **Never write flash during a shot.** A flash write blocks for tens of ms,
   stalls BLE and puts gaps in the curve. Buffer in RAM, write when the pump
   has stopped.
3. **Store raw sensor values, never derived ones.** Flowmeter pulses, not
   millilitres: the calibration will be revised. One exception: the
   boiler NTC is stored in the ADC driver's calibrated millivolts, not
   counts, because a count means nothing without that chip's calibration
   (`docs/reference/record-format.md`, "Boiler sensor"). Still never a
   temperature.
4. **Weights are integer milligrams** on the wire and in the samples.
5. **Grind settings are meaningless without their epoch.** Never compare or
   fit across `grind_epoch` boundaries.
6. **Never lose a shot.** Spool to flash, upload, delete only on confirmed
   success.

## The J4 `+` rule

<!-- fact:j4-plus-readonly read-only, through a high-impedance meter, and nothing else|nothing that sources or sinks current|never power the ESP32 from it|3 W IRM-03-5 -->
> **`+` is read-only, through a high-impedance meter, and nothing else.**
> Nothing with an input clamp (no analyser, no GPIO, no divider) **and
> nothing that sources or sinks current: never power the ESP32 from it,
> never feed it from another supply, never hang a pull-up on it.** It is
> the machine's own sensor rail off a 3 W IRM-03-5. A 20 MΩ meter is fine.

It stands outside every table on purpose: it has been lost before when a
table around it was rewritten. `docs/build/safety.md` carries a deliberate
second copy, and `tools/check-facts.py` fails if either loses a clause. On
the PCB `+` crosses the board as an isolated trace between its two header
pins and connects to nothing.

---

## Before you do something, read this

| If you are about to… | read | what you must know |
|---|---|---|
| touch any machine signal | the invariants above, then `docs/build/safety.md` | four fits of a tap have disturbed the machine; meter every cable and the board first |
| choose or substitute a divider resistor | `docs/reference/taps-and-dividers.md` | J2 **150 K / 220 K** <!-- fact:divider-j2 150 K / 220 K -->, J4 **100 K + 220 K** <!-- fact:divider-j4 100 K + 220 K -->, J5 8.2 K series with a **16.4 K** shunt <!-- fact:divider-j5-shunt 16.4 K -->. Never 150 K at J4, never 15 K at J5, never 220 K / 220 K at J2. `Disp-P4` gets nothing, ever |
| work on J5 or the display decode | `docs/reference/display-bus.md` | the bus is I²C to an **AS1115** at **address 0x00** <!-- fact:display-bus-driver AS1115|address 0x00 -->; a 67-bit keyscan frame and a 66-bit digit frame; a 133-bit run is the two merged, not a frame, so accept 66, 67 and 133. GPIO4 is the clock, GPIO5 the data, and a swap is silent (`frames=0` with perfect levels). Never 10 nF on the bus |
| read `boiler_temp_start_c` or `machine_timer_dl` | `docs/reference/display-bus.md` | at ` 95` the display cannot be told from the setpoint; around steam or a setpoint change the value is unreliable; the timer is this shot's pump run or 0 from firmware 0.16.1, with two rare exceptions listed there |
| work on J4 or believe a pulse count | `docs/reference/flowmeter-j4.md` | datasheet **2382 pulses/L** <!-- fact:digmesa-k-factor 2382 pulses/L -->; the interrupt is FALLING but **the tap counts both edges** <!-- fact:j4-counts-per-pulse both edges -->, about 1.8 counts per sensor pulse (the share varies by run), so never apply 2382 to a raw count. What a count means in a shot is **unresolved**: a shot counts more per gram the higher the pressure, which favours the over-pressure valve recirculating (inferred); next is the valve run; `+` is the MIDDLE conductor |
| work on J2 or anything that presses a lever | `docs/reference/switches-j2.md`, then `docs/reference/drive.md` | the machine latches a short press and a hold over about 2 s **reprograms** that direction, and a cycle very likely ends on a pulse count, not a time (inferred); position 1 is +5 V, then Steam, 2Cup, 1Cup, Water; J2 has no ground |
| trust the brew guard | `docs/reference/switches-j2.md`, `firmware/src/brew_guard.h` | `BREW_GUARD_MS` is **75 s** <!-- fact:brew-guard-ms 75 s -->, too short for a hot-water draw, a brew against a choked puck or a 2Cup cycle at the maximum program, and the guard can fail to arm at all on a very short press |
| write drive or one-shot code | `docs/reference/drive.md`, `docs/build/drive-bench.md` | a **74HC221**, never a '123. Pulse target **250 ms** <!-- fact:oneshot-target 250 ms -->; RC **330 K / 1 µF**, measured **220 ms** <!-- fact:oneshot-rc 330 K / 1 µF|220 ms -->. The gate caps an arm window at **500 ms** <!-- fact:arm-window-cap 500 ms -->, RC **470 K / 1 µF**, measured **315 ms** on a breadboard <!-- fact:gate-rc-candidate 470 K / 1 µF|315 ms -->. A pulse that is too short fails silently. Never subscribe `loopTask` to the task watchdog |
| pick or check a GPIO | `docs/reference/board.md`, `firmware/src/app.h`, `firmware/src/drive_cmd.cpp`, `firmware/src/selftest.cpp` | sense 4, 5, 6, 7, 15, 16, 17; `selftest` 8; drive 38–42, 10; readbacks 11, 2, 47, 21, 9; NTC 1; LED 48. GPIO33–37 are unusable (octal PSRAM). 5Vin sits beside GND on the header |
| build, meter or fit the PCB | `docs/build/safety.md`, then `docs/build/hardware.md` | one board is built and reads the machine as a branch, the boiler sensor (J3) through its pass-through with the NTC tap fitted; the other pass-throughs and the OUT cables are untested, and its drive stage passed the `press` test on the machine, 2026-12-15. A plug pinned for another board can be mirrored on this one: meter every branch plug seated on this board before power (`#` to board ground must not read near 0 Ω). On the PCB J5's pads are numbered the other way round from the machine (pad 1 is `Disp-P4`, pad 4 ground). Never an earthed computer on a board that is on the machine |
| regenerate or re-route the PCB | `hardware/pcb/README.md` | generated by scripts, never edited in the GUI |
| open the water circuit | `docs/reference/hydraulics.md` | compression fittings, no spare ports, the gauge end cannot be teed |
| change how board, server and web app talk | `docs/reference/architecture.md` | the board deletes a record only on a 2xx with `X-Espressolog-Ingest`; **deploy the server before flashing a format bump**; no MQTT, OTA or authentication exists |
| read or change the record layout | `docs/reference/record-format.md` | current format v9 (firmware 0.23.0, the boiler NTC in millivolts), the server decodes v1 to v9; unknown is a sentinel stored as NULL; all eight flag bits are used |
| query shot data or touch the detector | `docs/reference/shot-detection.md` | `stop_ms` is backdated only on a flat stop; use `v_shot_end` to find lifts; `v_shot` does not filter `excluded`; each detector version is its own stratum |
| build or flash the software | `docs/build/software.md`, `docs/reference/architecture.md` | `memory_type = qio_opi`; partitions stay below 0x800000 (architecture, "Board constraints"); `format yes` once on a new board |

## Traps that fail silently

- **Connector positions come from the physical plug, never from wire colour
  or a drawing.** The J5 harness is red/black/red/black with ground on a red
  wire, and the machine's square J5 pad is pin 4 (`Disp-P4`), not ground.
- **Stored durations and the over-pressure valve are user state**, not
  machine constants. Record which machine and when. Nothing records the
  valve setting, so flow data either side of an adjustment is not
  comparable (the same class as invariant 5).
- **A column of NULLs can mean a tap was off**, not that nothing happened.
- **Opening the board's UART port resets it. Never flash or reset the board
  while the machine is brewing.** An agent builds firmware and never
  flashes it; the person at the machine does. Nothing checks that a person
  typed `press` or `drivetest`: an agent never sends either.
- **`target` is a saved setting.** A board with a target set presses 2Cup
  on every 2Cup shot, for anyone who uses the machine. Only records from
  firmware 0.21.0 (format v7) say a shot was stopped by the logger
  (`stopped_by = 'auto_weight'`); earlier ones do not. It means the stop
  press read high at the tap, not that the machine took it: a press the
  machine ignores is recorded the same, and has happened on two shots
  (`docs/reference/drive.md`, "`drivetest` on the machine"). From firmware
  0.22.0 the server can change the stop weight: it sends the loaded bag's
  brew ratio, and the board stops at dose × ratio (25 to 42 g), else at
  <!-- fact:ratio-target-range 25 to 42 g -->
  the fixed target (`docs/reference/drive.md`, "A target from a brew
  ratio").
- **With the 2Cup program at the machine's maximum, a shot the logger
  does not stop runs on.** If the display's shot timer is still running,
  its tenths changing, 3 s after the cup passed the target, stop it at the
  lever; a number that stays put has stopped. Never judge by the weight: the cup keeps filling after the pump
  stops, and a press on a stopped pump starts a new cycle.
- **`display off`, `switches off` and `flow off` are saved settings.** A
  board left with them off logs shots without machine data, and without
  the display or switch tap the brew guard is weakened: with `switches
  off` a hot-water draw is never guarded.
- **`ntc` is a saved setting too, and off by default.** Off, shots carry
  no boiler sensor reading (a column of NULLs). On, on a board without
  the J3 tap fitted, a floating pin is recorded as if it were a reading.
- **An open J3 is not a fault to the machine: it heats until its thermal
  cutout opens.** J3 runs through the board. Whenever the board comes off
  the machine, or the J23 cable or the NTC plug comes off the board, the
  NTC plug goes back on the machine's own J3 before the machine is
  switched on; after any J3 plug change, meter the closed loop before
  power (`hardware/pcb/README.md`, "The J3 NTC tap").
- **Never enable an internal pull-up or pull-down on a tap pin**, and
  never plug or unplug a harness plug or OUT cable while the machine is on
  (`docs/build/safety.md`).
- **A record with an unknown `record_type` blocks the upload queue** behind
  it. No firmware writes one.

---

## Architecture (decided)

```
Bookoo ×2 ──BLE──► ESP32-S3 ──WebSocket──► Go service ──► SQLite
display bus ──────►  (buffer   (live)          │
lever lines ──────►   in RAM)                  ├─► serves the web app
flowmeter ────────►         ──HTTP POST──►     └◄─ Home Assistant
                              (shot complete)      (room temp, humidity)
```

- The tablet only ever talks to the Go service. The ESP32 owns the radio
  and the timing.
- Shot upload is HTTP POST of the packed binary record, the same bytes that
  are on flash. Never JSON.
- Go for the service (`modernc.org/sqlite`, no CGO, web app in `embed.FS`),
  Python for analysis, SQLite as the interface between them.
- Never ask the UI to declare intent before a weighing. Every stable
  reading is stored and the server attributes the dose afterwards.
- The service assumes a trusted network.

## Repo layout

```
firmware/        PlatformIO, Arduino. src/ and host tests in test/host/
server/          Go: cmd/{espressolog,sample}, internal/{ambient,api,live,record,store,web}, migrations/
web/             Vite + React PWA
analysis/        a notebook and two scripts reading the SQLite file, and the fit
                 behind the boiler temperature with its data
tools/           decode-display-bus.py, check-facts.py, check-links.py,
                 build-pulseview-macos.sh, tests/
hardware/pcb/    the PCB, generated by scripts; hardware/case/ a draft case
docs/status.md   what works, what is open, what comes next
docs/build/      software · hardware · safety · drive-bench
docs/reference/  architecture · board · display-bus · drive · flowmeter-j4 ·
                 hydraulics · record-format · shot-detection · switches-j2 ·
                 taps-and-dividers
```

Code wins over any document: the schema is `server/migrations/`, the sense
pins are in `firmware/src/app.h`, the drive pins in
`firmware/src/drive_cmd.cpp` and GPIO8 in `firmware/src/selftest.cpp`, the
detector constants in
`firmware/src/detector.h`, the record layout in `firmware/src/spool.h` and
`server/internal/record/record.go`.

---

## Working rules

- **One home per fact.** A reference doc states it; other files link there.
  Some numbers repeated in this file carry a `fact` marker, and
  `python3 tools/check-facts.py` (a CI job) fails when two copies of a
  marked value disagree or the text beside a marker stops saying it. It
  does not see untagged copies: **when you change a number, grep for it.**
- **Keep the evidence grade** with a claim: measured, datasheet, calculated,
  inferred, assumed, unresolved. Do not promote one silently.
- **Write what is true now.** No dated retraction notes, no "this said X
  until", no session logs. History is in git and at the tag
  `archive/pre-cleanup`.
- **No private data**: hostnames, addresses and MACs are placeholders
  (`espressolog.lan`, `espresso.example.com`, `homeassistant.example`,
  `aa:bb:cc:dd:ee:0N`). No names, shops or prices.
- **Before proposing an experiment, check whether the operator already does
  it** in daily use and it is merely unrecorded.
- **A detector change that alters what is stored needs a new detector
  version; a record layout change needs a new format version** and a server
  that decodes it deployed first.
- Before a pull request: `CONTRIBUTING.md` lists what to run.

Related projects: GaggiMate (`jniebuhr/gaggimate`) for scale handling and
shot lifecycle; Gaggiuino for pressure and flow profiling.
