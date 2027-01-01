# Status

What is built, what has been tested and how, what is open, and what comes
next. As of 2027-01-01.

The project is in **Phase 1**: it logs, and stops 2Cup shots at a weight
(`target`, below; `press` works on the machine). The logger records each
shot of one Ascaso Dream PID: the weight curve from a scale under the cup,
the dose from a second scale, and what the machine itself reports. Every
tap is read-only; only the drive stage presses a lever. Fitting a tap has
nonetheless disturbed the machine four times, and the cables are not
protected against a fault ([safety](build/safety.md)).

The phases. Only 0, 1 and 3 come from the project's build plan (in git at
the tag `archive/pre-cleanup`); 2 and 5 each rest on one passing mention,
and there is no Phase 4.

| Phase | What | State |
|---|---|---|
| 0 | log everything, actuate nothing | its goal is met: some hundreds of shots and a measured answer on shot-to-shot noise. Logging goes on, with [open questions](#open-questions) |
| 1 | press the levers | here: `press`, and the stop at a target weight. Left: [what comes next](#what-comes-next), items 1 and 2, and 1Cup (JP1 is open) |
| 2 | a stepper motor on the grinder's adjustment | an idea. Its only trace is an unused `grind_steps` column in the database |
| 3 | closed-loop control from the logged shots | an idea ([what comes next](#what-comes-next), "Further out") |
| 5 | pressure and flow profiling | an idea, named once beside a pointer to Gaggiuino. Nothing is designed. It would very likely need a pressure sensor in the water circuit ([hydraulics](reference/hydraulics.md#the-gauge-branch)) and control of the pump (assumed), and the pump is a machine signal that invariant 1 does not allow driving |

What the board itself says about Phase 0 at its jumpers, and which of them
are fitted: [PCB README](../hardware/pcb/README.md#what-the-board-carries).

---

## What works

In daily use on one machine:

| Part | State | Tested by |
|---|---|---|
| Two Bluetooth scales, shot detection from the weight curve (helped by the machine's timer when the display is tapped), dose attribution | in use; detector version 0a.9 | daily shots; host tests replay stored curves ([shot detection](reference/shot-detection.md)) |
| Flash spool and upload, nothing lost across a server outage or a reboot between shots | in use; record format v9 since firmware 0.23.0 | daily shots; the host tests and the server's tests on firmware-written records; [architecture](reference/architecture.md) lists the ways a shot can still be lost |
| Server, database (20 migrations), web app with a live view | in use | Go tests, and tests of the web app's time rule and API client; daily use ([overview](overview.md)) |
| Display bus: boiler temperature before the pour, the machine's own shot timer, setpoint edits | in use | decoded on captures and on the machine ([display bus](reference/display-bus.md)) |
| Lever switches: which lever started the pump, time from press to first drip | in use | each direction logged its own name on the machine ([lever switches](reference/switches-j2.md)) |
| Flowmeter pulses | counted and stored | the counting path counts a known pulse train exactly (`selftest`); a real count can miss pulses when the buffer overflows, unflagged, or include edges that are not flow; it counts both edges of each sensor period, about 1.8 per sensor pulse, and **what a count means in a shot is unresolved**, below |
| Room temperature and humidity from Home Assistant | in use | Go tests |
| Stop at a target weight (`target`, 2Cup only), at the dose times the loaded bag's brew ratio | in use; `lag` set to 950 ms on this board | 11 of 11 2Cup shots stopped by the logger, −0.44 to +0.68 g from the target, mean −0.02 g (2026-12-18 to 12-21, [drive](reference/drive.md#stopping-at-a-target-weight-target)); two later shots (2026-12-27, 2026-12-28) ran on, the machine ignoring the stop press ([drive](reference/drive.md#drivetest-on-the-machine)) |

The firmware on the board is 0.24.1 (flashed 2027-01-01). New since
0.23.0: a tap setting is refused while the pump runs (0.23.1), the
flowmeter tells the brew guard that the pump runs (0.23.2),
`drivetest` (0.24.0), and, after a `drivetest` PASS, a line saying not
to press, with the stop-at-the-lever warning left out for a flush the
cup scale saw during the test (0.24.1, the latter host-tested only).
0.23.0 added the `ntc` command and the recording of the
boiler sensor (`ntc on`). It also has: the
shorted-relay limit per line from the presses measured on the machine,
and `target` stopping 2Cup, the lever in daily use. It counts flow up to 7 g/s (an empty basket's pump
flow), presses only on a crossing caught within 300 ms and confirmed
within 600 ms of the last sample below the threshold, ends the watch
when it has been 3 g past the target for 1.5 s with nothing pending
(`passed`), prints the
stop-by-hand rule on every outcome without a press but a hand press
(power-switch advice instead when a lever line is held after a press
fault), and
re-checks the saved target at boot. The target is the loaded bag's
brew ratio times the dose weighed on the dose scale, with the fixed
target as the fallback. Each shot's record says what `target` did and
where the target came from (format v8), and the server marks a shot the
logger stopped (`stopped_by = 'auto_weight'`,
[drive](reference/drive.md#stopping-at-a-target-weight-target)). The 2Cup program is set to the machine's maximum, 60 s
of free flow, since 2026-12-15, for `target`
([switches](reference/switches-j2.md)): a 2Cup shot the logger does not
stop runs on to that program (with a puck well past 42 g, the owner's
statement) unless a person stops it.

**The hardware:** a hand-wired prototype carried the sense circuit on the
machine and logged every shot from 2026-11-13 to 2026-12-14. This repository does
not describe it; its record is at the tag `archive/pre-cleanup`. Since
2026-12-14 the first populated PCB sits in its place, connected the way
the prototype was: through T-pieces in the machine's harness, whose branch
plugs go on the PCB's headers. On the machine it read the display, all
four lever directions and the flowmeter (measured, two sessions on one
day), first with the drive stage's sockets empty and then with its timer
chips and relays fitted behind the open jumpers. It has logged the daily
shots since, and with JP2 fitted made the first `target` stops
(2026-12-16).

**The logger hung once on the PCB, cause unknown.** On the first power-up
with the timer chips and relays fitted, its serial console went silent
as a flush began and stayed silent. The machine ran normally. Reopening
the port did not bring it back, and neither did taking the board off the
machine and plugging its USB in again; the devkit's reset button did.
What the machine's display showed while the board was unpowered was not
watched. The same test straight afterwards ran clean. A hung board logs nothing, so until this is understood, check
that each shot arrives.

## What is designed and not validated

- **The PCB's pass-through** ([hardware guide](build/hardware.md)). One
  board is populated, metered and reading the machine as a branch. Running
  the machine's own signals across the board, with the harness plug on
  the IN header and an OUT cable to the machine's header, is new and
  untried for J5, J4 and J2: their OUT cables are not made. J3, the boiler
  sensor, does run across the board, with the NTC tap fitted and read by
  the `ntc` command, and shots are recorded with it (below)
  ([PCB README](../hardware/pcb/README.md#the-j3-ntc-tap)).
- **The drive stage** ([drive](reference/drive.md)), which presses the
  1Cup and 2Cup levers. On the PCB, behind jumpers; JP2 and JP3 are fitted
  for good since `press` passed on the machine on both lines, 2026-12-15
  ([drive](reference/drive.md#pressing-a-lever-press)). Its bench test
  ([`drive-bench.md`](build/drive-bench.md)) passed once, cold: every
  channel's pulse width and every relay switching
  ([drive](reference/drive.md#the-gate-decided)). The gate stays and the
  readback resistors stay 1 kΩ, by decision; the warm run and the
  readback-value test were dropped, so the widths are known cold only.
- **The boiler-sensor tap** on the PCB: fitted and read by `ntc` (above).
  From firmware 0.23.0 its reading is recorded with each shot, per sample
  and at the start (record format v9, [record format](reference/record-format.md)),
  once `ntc on` is set; the server stores it. `ntc on` has been set since
  2026-12-22, and shots carry the reading since 2026-12-23. With
  it on the display bus decoded as many frames as with it off (19.9 a
  second over 42 s each, no dropped edges; measured once, the machine
  idle and heating to its setpoint, whether a scale was sending not
  recorded; a misread frame that still decodes would not show in that
  count). The server converts a reading to an approximate temperature
  when it serves a shot, and the web app draws it for a single selected
  shot ([record format](reference/record-format.md#boiler-sensor-an-approximate-temperature)).
- **The case**: a draft; only its rail clip has been printed.

## What does not exist

- Anything that starts a shot by itself. The logger presses a lever only
  for `press` and `drivetest`, typed by a person, and to stop a 2Cup shot
  at a target weight ([press](reference/drive.md#pressing-a-lever-press),
  [drivetest](reference/drive.md#testing-the-relays-drivetest),
  [target](reference/drive.md#stopping-at-a-target-weight-target)).
- MQTT, over-the-air update, authentication.
- A way to create a grind epoch (after the burrs have been out) other than
  by hand in the database.
- Measured sample data: a fresh server has no shots, and `make sample`
  ([software](build/software.md)) fills a database with made-up ones.

---

## Results so far

- **The display bus is decoded**: I²C at address 0x00, to what is inferred
  to be an AS1115 LED driver; no chip on this machine has been read
  ([display bus](reference/display-bus.md)).
- **Shot-to-shot noise with nothing changed**: σ = 0.21 g/s on mean flow
  (12.2 %), 46 shots, one recipe, one detector version
  ([shot detection](reference/shot-detection.md)). This bundles puck
  preparation with the machine, so it is an upper bound on what control
  could remove.
- **Later shots in a session flow about 9 % faster than the first.**
  The cause is not known.
- **Weight overshoot after the stop**: +0.20 g, σ 0.071 g at 2 s. Stopping
  at a target weight is a threshold problem, and it works (above).
- **Any lever press that reaches the machine and lasts longer than about 140 ms latches**, and a hold of
  about 2 s reprograms that direction. The threshold is somewhere
  below 140 ms; the shortest press that latches is not measured.

## Open questions

The largest, with where each is written up. Most reference docs end with
their own list (open questions, known limits or not known).

| Question | What would settle it | Where |
|---|---|---|
| **What the flowmeter counts are in a shot.** The tap counts both edges <!-- fact:j4-counts-per-pulse both edges --> of each sensor period, and in sensor pulses a free flush comes out within about a quarter of the datasheet figure (calculated). A shot at 9 bar counts more per gram than a shot at 6 bar or a flush, and a blind basket counts with nothing delivered, which favours the over-pressure valve recirculating (inferred) | one shot with the over-pressure valve raised, watching the gauge | [flowmeter](reference/flowmeter-j4.md#experiments-that-would-settle-it) |
| **What the stored boiler temperature means.** At ` 95` the displayed temperature cannot be told from the setpoint, and during steam, just after it, or after a setpoint change the stored value is unreliable | a capture with the boiler pulled off setpoint and left to recover | [display bus](reference/display-bus.md#what-the-stored-boiler-temperature-means) |
| **What ends a programmed cycle.** One blind-basket run timed by eye favours a count of flowmeter pulses over a time (inferred) | the same program run in free flow and against the blind basket with the serial console logged | [lever switches](reference/switches-j2.md#what-ends-a-cycle) |
| **Whether the brew guard's flowmeter signal holds on the machine.** From firmware 0.23.2, on the board since 2026-12-23, a flowmeter pulse in the last 5 s counts as "pump running", which is meant to cover a hot-water draw of any length, a long 2Cup shot without a display and a missed press. Host-tested only. With `flow off` the firmware can still write to flash during those | a hot-water draw past 75 s with a weighing pending, watching that it stays in RAM, and the pulse rate of that draw | [lever switches](reference/switches-j2.md#the-brew-guard) |
| **Whether the ignored 2Cup presses are gone.** The machine ignored three presses the tap saw, two of them stop presses of `target` recorded as stopped by the logger; the operator found a loose crimp in the J2 branch cable and remade the cables (in use since 2026-12-29). Nothing in the firmware acts on such a press; only the serial console flags its fall delay | more shots on the new cables, second shots of a session above all; metering the J2 branch cable end to end while flexing it, machine off; the fall delay `press` prints, 3.2 to 3.5 ms when the press lands | [drive](reference/drive.md#drivetest-on-the-machine) |
| **The display bus's pull-up value and drive type**, which every J5 figure rests on | one resistance reading, machine unplugged | [taps and dividers](reference/taps-and-dividers.md#two-measurements-worth-taking) |
| **What `Disp-P4` is** | a meter check with the display board out | [display bus](reference/display-bus.md#what-disp-p4-is) |
| **Why the first shot of a session is slower** | varying the warm-up time across mornings | [shot detection](reference/shot-detection.md#the-first-shot-of-a-session-is-slower) |
| **The shortest press the machine latches** | a logic analyser on a tap junction | [lever switches](reference/switches-j2.md#press-widths) |
| **Whether the rule never to change what the machine does covers plumbing** | a decision | [hydraulics](reference/hydraulics.md#not-known), [safety](build/safety.md#water) |
| **Why the first fit of the display tap left the display blank** | not recorded; meter every cable before it is fitted | [display bus](reference/display-bus.md#tapping-it) |

Not yet checked in the stored data:

- Whether any shot recorded on firmware 0.9.8 or earlier carries a
  "setpoint touched" mark that steam caused
  ([record format](reference/record-format.md)).
- A deliberate setpoint edit during a pour has never been seen to set that
  mark in a stored record.
- Records in the oldest format (v1) are decoded in tests only; none has
  been replayed through the current server.
- A flush started inside the 5 s settling window after a shot has not been
  tried on the machine. The shot should stay held in RAM until the pump
  stops; nothing seen suggests it fails.
- The noise-floor figure predates the machine's own shot timer being
  stored. It has not been re-run on shots that carry it.

---

## What comes next

**1. Finish the move to the PCB.** In order: log shots on it and compare
them with the prototype's; make and meter the OUT cables; fit
the board with its own pass-through in place of the T-pieces; take the
measurements the guide lists as not done
([hardware guide](build/hardware.md#not-done)).

**2. The rest of the drive stage's self-test.** `drivetest 2cup` fires
each 2Cup relay alone inside a flush it starts and stops. It has passed
on the machine (neither relay found shorted); the first run ended NOT RUN, because the
machine ignored a start press the tap saw, which is put down to a loose
crimp in the old J2 branch cable
([drive](reference/drive.md#drivetest-on-the-machine)). Next: a bench
run with a relay bridged, which needs a stand-in for the machine's timer: the
test has never been seen to find a shorted relay. The
other things not built are listed in [drive](reference/drive.md#not-built),
a minimum gap between arm windows in hardware first among them. The gate
and the readback value are decided
([drive](reference/drive.md#the-gate-decided)).

**3. The flowmeter experiments**, the valve run first. Until then no
calibration is worth fitting.

**4. Stop at a target weight**, by pressing the lever a second time.
Built and in daily use (above, and
[drive](reference/drive.md#stopping-at-a-target-weight-target)): the
first stops on 2026-12-16, and since 2026-12-17 at the dose times the
loaded bag's brew ratio (firmware 0.22.0, flashed 2026-12-16). `press`
is tested on the machine on both lines
([drive](reference/drive.md#pressing-a-lever-press)). Skipped or
accepted before it, by decision:

- a run of the drive stage's self-test, `drivetest`, which is built since
  and has passed on the machine, never against a shorted relay
  ([drive](reference/drive.md#drivetest-on-the-machine));
- a bench test of a relay pair against a load like the machine's;
- the measurement of the shortest press the machine latches, and a warm
  bench run of the drive stage;
- the failures that nothing mitigates once the output jumpers are fitted,
  accepted knowingly ([drive](reference/drive.md#not-mitigated)).

**Further out, and only ideas:** pressing the front buttons to change the
brew temperature; advice or control based on the logged shots. The noise
floor above says how little room closed-loop control has: a controller
that resolves less than about 12 % of flow is chasing noise.

## Reports wanted

One machine has been measured. A second one is the most useful thing
anyone can add: the string the display shows at power-on (`U2.4` here, read on the
glass as `02.4`), a
capture that does not decode, a connector that differs
([contributing](../CONTRIBUTING.md)).
