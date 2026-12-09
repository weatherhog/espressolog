# Status

What is built, what has been tested and how, what is open, and what comes
next. As of 2026-12-08.

The project logs; it does not control. The logger records each shot of one
Ascaso Dream PID: the weight curve from a scale under the cup, the dose from
a second scale, and what the machine itself reports. It is designed never to
change what the machine does: every tap is read-only. Fitting it has
nonetheless disturbed the machine three times, and its cables are not
protected against a fault ([safety](build/safety.md)).

---

## What works

In daily use on one machine:

| Part | State | Tested by |
|---|---|---|
| Two Bluetooth scales, shot detection from the weight curve (helped by the machine's timer when the display is tapped), dose attribution | in use; detector version 0a.9 | daily shots; host tests replay stored curves ([shot detection](reference/shot-detection.md)) |
| Flash spool and upload, nothing lost across a server outage or a reboot between shots | in use; record format v6 | daily shots; [architecture](reference/architecture.md) lists the ways a shot can still be lost |
| Server, database (17 migrations), web app with a live view | in use | Go tests, and tests of the web app's time rule and API client; daily use ([overview](overview.md)) |
| Display bus: boiler temperature before the pour, the machine's own shot timer, setpoint edits | in use | decoded on captures and on the machine ([display bus](reference/display-bus.md)) |
| Lever switches: which lever started the pump, time from press to first drip | in use | each direction logged its own name on the machine ([lever switches](reference/switches-j2.md)) |
| Flowmeter pulses | counted and stored | the counting path counts a known pulse train exactly (`selftest`); a real count can miss pulses when the buffer overflows, unflagged, or include edges that are not flow; **what it measures is unresolved**, below |
| Room temperature and humidity from Home Assistant | in use | Go tests |

The firmware is 0.17.0.

**The hardware it runs on is a hand-wired prototype**, on the machine since
2026-11-13. It carries the sense circuit only. This repository does not describe it;
its record is at the tag `archive/pre-cleanup`.

## What is designed and not validated

- **The PCB** ([hardware guide](build/hardware.md)). Bare boards have been
  made and passed the bare-board checks. None is populated. The sense
  circuit has the prototype's values; the pass-through of the machine's own
  signals across the board is new and untried.
- **The drive stage** ([drive](reference/drive.md)), which could press the
  1Cup and 2Cup levers. On the PCB, behind open jumpers. Only its one-shot
  timing has been measured, on a breadboard. Its bench test
  ([`drive-bench.md`](build/drive-bench.md)) has not been run.
- **The boiler-sensor tap** on the PCB: footprints only, values not final.
- **The case**: a draft; only its rail clip has been printed.

## What does not exist

- Anything that presses a lever in service. The firmware has a bench
  command for the drive stage and nothing else.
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
  at a target weight is a threshold problem and looks feasible.
- **Any lever press longer than about 140 ms latches**, and a hold of
  about 2 s reprograms the stored duration. The threshold is somewhere
  below 140 ms; the shortest press that latches is not measured.

## Open questions

The largest, with where each is written up. Most reference docs end with
their own list (open questions, known limits or not known).

| Question | What would settle it | Where |
|---|---|---|
| **What the flowmeter counts are.** On a free flush they are 2.5 to 2.7 times the datasheet figure on the bench rig and about 2.0 to 2.1 times on the perfboard (six flushes, steady at 4700 to 5000 pulses per litre); against a blind basket, with nothing delivered, the meter still runs at about 15 Hz, a shot's rate. The pulses are evenly spaced, not tied to the pump's 20 ms strokes, and about one in nine is missed (measured). Over 63 stored shots the count follows pump time and not yield (calculated). Shots at 5.5 to 6 bar count what a flush counts per gram and shots at 9 bar count 7 to 9, which favours the over-pressure valve recirculating over a meter that over-counts whenever the pump runs (inferred) | one shot with the over-pressure valve raised, watching the gauge | [flowmeter](reference/flowmeter-j4.md#experiments-that-would-settle-it) |
| **What the stored boiler temperature means.** At ` 95` the displayed temperature cannot be told from the setpoint, and during steam, just after it, or after a setpoint change the stored value is unreliable | a capture with the boiler pulled off setpoint and left to recover | [display bus](reference/display-bus.md#what-the-stored-boiler-temperature-means) |
| **Whether the machine doses by time, by flow count, or both** | no experiment designed yet | [lever switches](reference/switches-j2.md#open-questions) |
| **A brew guard that covers a hot-water draw and cannot fail to arm.** Today the firmware can write to flash during one | the time after which the machine stops a draw by itself, then a design | [lever switches](reference/switches-j2.md#the-brew-guard) |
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

**1. Build the PCB and move to it.** In order: populate one board; meter
it; bench-test the drive stage off the machine with its output jumpers
(JP1, JP2) open; fit it in place of
the prototype; take the measurements the guide lists as not done
([hardware guide](build/hardware.md#not-done)). The prototype keeps logging
until the PCB has passed its bench test.

**2. Settle the drive stage's open design points on the bench**: keep or
drop the gate, the gate's timing, the readback resistor value
([`drive-bench.md`](build/drive-bench.md), [drive](reference/drive.md#open-questions)).

**3. The flowmeter experiments**, the valve run first. Until then no
calibration is worth fitting.

**4. Stop at a target weight**, by pressing the lever a second time. This
is the first thing that would actuate, and it is a separate decision that
nothing has yet justified. Before it:

- an on-machine self-test of the drive stage, which is not built and whose
  present design has known defects ([drive](reference/drive.md#not-built));
- a bench test of a relay pair against a load like the machine's;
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
