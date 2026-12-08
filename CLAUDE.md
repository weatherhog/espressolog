# Espresso shot logger

Instrumentation for an Ascaso Dream PID + Eureka Mignon Single Dose.
Currently **Phase 0: logging only.**

---

## Where things are — look here before grepping

This file is auto-loaded into every session, so it carries **live
conclusions** and nothing else. The measurements, corner tables and
retraction histories that justify them moved out on 2026-10-19 to the files
below. **A fact is never only in a moved file**: if a number matters to a
decision, it is stated here too, and `tools/check-facts.py` fails CI when the
two copies disagree.

**Keyed by what you are about to do, not by filename** — the filenames are
the thing you do not know yet.

<!-- The index below restates numbers that are normative elsewhere, so it is
     tagged like any other site. Markers sit ABOVE the table: a marker between
     two GFM rows breaks the table, which is how this one was first written. -->
<!-- fact:divider-j2 150 K / 220 K -->
<!-- fact:divider-j4 100 K + 220 K -->
<!-- fact:divider-j5-shunt 16.4 K -->
<!-- fact:brew-guard-ms 75 s -->

| If you are about to… | read | live conclusion, in one line |
|---|---|---|
| **touch any machine signal at all** | the invariants, immediately below — nothing else first | Phase 0 never actuates; drive hardware may exist only behind an **open jumper in series with its OUTPUT** |
| **put anything on the J4 `+` conductor** | the `##` block directly under the invariants | **read-only, high-impedance meter, nothing else.** This rule has been lost three times |
| **choose or substitute a divider resistor** | `docs/reference/taps-and-dividers.md` | J2 **150 K / 220 K**, J4 **100 K + 220 K**, J5 **8.2 K / 16.4 K**, `Disp-P4` **no shunt ever** |
| **write actuation or one-shot code** | `docs/reference/switches-j2.md` | a hold **> ~2 s REPROGRAMS** the stored duration; use a **74HC221**, never a '123; the pulse target is **~250 ms** (decided 2026-10-31), the RC is **330 K / 1 µF, measured 220 ms at 3.3 V** (2026-11-03), and failing short is **silent** |
| **trust `BREW_GUARD_MS`** | `firmware/src/brew_guard.h`, then the **LEVER B LATCHES** bullet in *Machine: Ascaso Dream PID* | it is 75 s, it is too short for a lever-B draw, **and it can fail to ARM entirely** — an unguarded invariant-2 exposure |
| **parse or re-capture the display bus** | `docs/reference/display-bus.md` | 67/66 pair, **not** 133-bit frames; GPIO4 clock, GPIO5 data, and a swap is **silent** (`frames=0`, levels perfect) |
| **read `boiler_temp_start_c`** | `docs/reference/display-bus.md` | at ` 95` it is indistinguishable from the **setpoint**, and that is normally the only range it is sampled in; **during steam, for seconds after it, and after a setpoint change it is unreliable on any firmware**, and a single misread frame can be stored |
| **believe a flowmeter pulse count** | `docs/reference/flowmeter-j4.md` | counts are **~5× the datasheet and UNRESOLVED** — and the 5× itself divides by an **assumed** inlet |
| **plan a flowmeter experiment** | `docs/reference/flowmeter-j4.md` | **0d-i first** (weigh the split). And check whether the operator already does it every morning — three for three so far |
| **compare flow data across sessions** | `docs/reference/flowmeter-j4.md` | the **OPV is adjustable state and nothing records it** — invariant-5 class; and **bench and build glitch counts are not comparable**, since the build moved the 100 K off the cable (2026-11-05) |
| **pick a free GPIO, or drill the perfboard** | `docs/board-and-perfboard.md` | **GPIO48 is the LED, GPIO38 is the (proposed) gate enable, 39–42 are the triggers, 11, 2, 47, 21 and 9 are `Q` readbacks, 10 the (proposed) gate trigger and 1 the (proposed) J3 NTC — free: 12–14 and 18** *(since the PCB, 2026-11-24: GPIO1 was a readback and 11 free until then)*; GPIO33–37 unusable; 5Vin at position 21 beside GND at 22 is a **solder hazard** |
| **lay out the perfboard — what connects to what** | `docs/phase-0-plan.md` §*Topology, per actuated line* and §*Two things that bound the firmware-side failures*; then `docs/board-and-perfboard.md` for the header | sense: **seven shunts (nine resistors) plus all seven series legs, sixteen in all — every series leg is on the board and the T-pieces are plain wire** (J2's four since 2026-11-03, because the drive needs the raw lines; J4's and J5's since 2026-11-05, with the cable-fault risk accepted — *thirteen, with J4's and J5's in the T-pieces, until then*); drive (drawn in `docs/board-and-perfboard.md`, "Drive-side layout" — hole by hole where it touches machine voltage, netlist for the '221s — with J2 moved to the top-right corner): **2 × '221, plus a third for the PROPOSED arm-window gate (footprint reserved), 4 × AQY212EH (two series pairs), 4 × BC547, three OPEN jumpers** — pins, pulls and the arm gate are in the DRIVE table below; **J2 has no ground**; **keep the two jumper fields apart**; **AQY pin 1 = LED anode**, the only polarity to get wrong |
| **tee into the water circuit** | `docs/reference/hydraulics.md` | every fitting listed is 1/8 (one M6 end), the **gauge end cannot be teed**, there are **no spare ports**, and **whether invariant 1 covers plumbing is UNDECIDED** |
| **work out what has actually been built and bench-tested** | `docs/phase-0-status.md` | the bench record and the resume point |
| **change how the board, server and PWA talk, or look up a route, serial command or setting** | `docs/reference/architecture.md` | the board deletes a record only on a 2xx **with `X-Espressolog-Ingest`**; **deploy the server before flashing a format bump**; MQTT, OTA and auth are **not built** |
| **buy a part** | `docs/shopping-list.md` | supersedes the parts tables in `docs/phase-0-plan.md` |
| **build, meter, regenerate or order the PCB** | `hardware/pcb/README.md` | a 100 × 100 mm board replaces the perfboard (decided 2026-11-24; five bare boards ordered from JLCPCB 2026-11-25 and **received 2026-12-05, not built yet** — README "Before first fit: meter it" is for the BUILT board; bare, only its IN-to-OUT continuity and no-bridge checks apply): the T-pieces are ON it, so the machine's levers, display and flowmeter run through it; **J5 pads are numbered the other way round from this file**; J4 `+` is the MIDDLE pin; generated by scripts, never edited in the GUI |

**The rule for everything above: changing a number in one of those files
means grepping this file for it in the same commit.** This repo's
most-logged defect is a fact corrected in one place while a stale copy
survives in another; it has happened at least three times in the week to
2026-10-19, and `tools/check-facts.py` only covers the tagged facts.

---

## Hard invariants

Violating any of these is a bug, not a design choice.

1. **Phase 0 never actuates anything.** No machine signal is driven, and
   nothing we add joins two machine signals through a path the machine did
   not already have — **except a sense tap that is high-impedance or
   passive**, which is the threshold this rule has always carried and which
   applies to the "driven" clause as much as to the "joins" one. A pin that
   briefly sinks microamps through 150 K is passive in the sense meant
   here; a photoMOS closing a 5 V common onto a direction line is not.

   <!-- fact:j4-node-disturbance 134 mV|2.9 % -->
   **How high-impedance, honestly:** J4 disturbs its node by **134 mV
   (2.9 %)**, J2 by ~1 mV, but **J5 pulls its line from 5.0 V to 4.20 V —
   a 16.0 % disturbance at 171 µA**.

   **That J5 figure is CALCULATED, not measured, and this clause called it
   measured until 2026-10-19.** It entered at `7182c56` as *"4.7 K pull-ups,
   so a 23.2 K divider leaves them at 4.16 V"* — the "so" is a derivation —
   and no meter reading of that node exists. The current is the same
   arithmetic again (0.80 V / 4.7 K).

   **AND IT WAS PINNED TO A SHUNT THIS FILE TELLS YOU NOT TO FIT, until
   2026-10-19.** 4.16 V / 17 % / 179 µA is the **bench rig's 15 K** (8.2 + 15
   against the 4.7 K pull-up). The display-bus entry below, together with
   `docs/reference/taps-and-dividers.md` and `docs/shopping-list.md`, supersedes that
   in favour of **16.4 K**, which fails no tolerance corner — so the
   project's top-line invariant was quoting the value the build is meant to
   move away from. Both, for the record:

   | J5 shunt | line sits at | disturbance | current |
   |---|---|---|---|
   | 15 K — bench rig, superseded | 4.16 V | 16.8 % | 179 µA |
   | **16.4 K — specified, and built on the perfboard (live 2026-11-13)** | **4.20 V** | **16.0 %** | **171 µA** |

   Nothing in the clause turns on which: J5 is the large disturbance either
   way, and that is the whole reason it is named here. The headline figure is
   the specified build because that is what is soldered — the perfboard carries it.
   *(17 % was the 15 K number rounded; 16.8 % is what it actually is.)*

   J2's ~1 mV is
   likewise calculated; **J4's 2.9 % is the only one of the three whose model is
   checked by a meter**, and there the same model predicted 4.681 V against a measured
   4.69 V, which is the reason to trust the J5 number while still grading it
   honestly. An earlier draft of this clause said
   "microamps against the machine's own milliamps", which is false for J5.
   The threshold is *does the machine still read what it would have read*,
   not an absolute current.

   **2026-11-13: the J5 T-piece's first fit blanked the machine's display**
   (cause unrecorded — `docs/phase-0-status.md`). An invariant-1 incident if
   the branch or the board side caused it, a harness incident if the
   T-piece's pass-through did (the harness is the next paragraph's subject);
   nobody can now say which.

   **This rule is about our board. The harness is NOT covered and is now
   the larger risk** — see `docs/phase-0-plan.md`. **From PHASE 0 onward**
   J2 position 1 (+5 V common) rides in the loom; a bridge from it to
   a direction line actuates the machine and no jumper on the board is in
   that path. **And from 2026-11-05 the J4 and J5 branches carry raw `#`,
   `ESD1` and `ESD4`** — their series resistors moved onto the board, so a
   fault in those cables reaches the machine line unlimited; the operator
   accepted that risk (the GPIO15–18 bullet under "Two things worth knowing
   about the chosen pins"). Plumbing is likewise outside this invariant,
   for the same reason and recorded separately.

   **This clause said "from Phase 1 provisioning onward" until 2026-10-27,
   which contradicted the 0c section of this same file** (*"Position 1
   therefore rides in the Phase 0 harness"*) **and the decision it is
   derived from**: `docs/phase-0-plan.md` records *"SETTLED 2026-10-12:
   position 1 rides in the Phase 0 harness"* and sends the reader here
   "as amended" — an amendment that was never made, so the pointer resolved
   to the superseded wording. `docs/phase-0-status.md` had already flagged
   the disagreement and declined to resolve it. **The exposure starts two
   weeks earlier than this invariant said**, which is the direction that
   matters: it is live now, not at Phase 1.

   **Drive hardware may be PRESENT on the board** (designed for the
   perfboard and the PCB; populated on neither as of 2026-12-07). It is
   permitted only while an **open jumper in series with
   its OUTPUT** leaves it unable to conduct: not merely unpowered, not
   merely un-commanded. **A disable that only cuts a control input does not
   satisfy this**, because it does not survive the controlled part failing
   short, which is the characteristic MOSFET failure mode.

   **"Open jumper" is not "physically impossible", and an earlier draft of
   this clause said it was.** It makes conduction require a deliberate,
   visible mechanical act. A shunt fitted in error, a solder splash, swarf
   or a dropped washer closes it. Far stronger than firmware intent, weaker
   than an absent component — and **checking it means opening the box**,
   which the finished build is glanded and cable-tied shut.

   **How many jumpers, where, and in what order they are fitted is a build
   decision and lives in `docs/phase-0-plan.md`** — do not restate it here.
   This rule says only that at least one open jumper must sit in series with
   every drive output.

   **One pin is bounded operationally, not structurally, and the invariant
   should say so rather than imply otherwise.** `selftest` makes **GPIO8**
   an output. (It is not the only output in the firmware — `updateLed()`
   drives the onboard RGB LED, and from 0.13.0 the bench `drive` command
   drives the '221 triggers and GPIO38 — but those reach the machine only
   through a photoMOS behind the open drive-leg jumpers, the structural
   bound this clause is about; GPIO8 is the only output that can reach a
   machine-facing net without one, which is the claim that matters.) On the perfboard it
   lands on a header with no trace, so a path to the machine exists only
   while the operator has deliberately fitted the selftest jumper to GPIO6 —
   which is why "unplug J4 first" is an **operational** rule (on the PCB:
   the J24 OUT cable to the machine, not the harness plug — below). That is the
   weaker kind of guarantee and it is the one clause here not checkable by
   looking at the board.

   *Amended 2026-10-12, re-drafted the same day after two review rounds.*
   The original read "No writes to any machine signal. Every tap is
   high-impedance or passive. Read-only." That sentence did two jobs —
   **"never actuates" is the goal, "high-impedance or passive" is one
   implementation of it** — and the perfboard forces them apart, because a
   board can carry drive hardware and still be unable to drive.

   **The net is not simply "stricter", and a draft claimed it was.** On the
   drive path it is stricter: it names the one placement of the disable that
   survives a component failure. But it also **licenses the
   higher-residual-risk of the two builds considered** — parts fitted behind
   jumpers rather than footprints with nothing in them — trading residual
   risk for a verified layout, because unverified things being wrong is
   where this project's defects have actually come from.

2. **Never write flash during a shot.** An ESP32 flash write blocks for
   tens of ms, which stalls the BLE stack and puts gaps in the curve.
   Buffer in RAM, write once when the pump stops.
3. **Store raw sensor values, never derived ones.** Flowmeter pulses, not
   millilitres. The ml/pulse factor is calibrated and will be revised;
   baking it in makes old shots uninterpretable.
4. **Weights are integer milligrams.** Bookoo reports to 0.01 g, so mg is
   lossless and repeated arithmetic never drifts.
5. **Grind settings are meaningless without their epoch.** A setting is
   relative to a zero point that moves whenever the burrs come out.
   Never compare or fit across `grind_epoch` boundaries.
6. **Never lose a shot.** Spool to flash, upload, delete only on
   confirmed success.

---

## The J4 `+` rule — one hard safety rule, and it does not live in a table

<!-- fact:j4-plus-readonly read-only, through a high-impedance meter, and nothing else|nothing that sources or sinks current|never power the ESP32 from it|3 W IRM-03-5 -->
> **`+` is read-only, through a high-impedance meter, and nothing else.**
> Nothing with an input clamp — no analyser, no GPIO, no divider — **and
> nothing that sources or sinks current: never power the ESP32 from it,
> never feed it from another supply, never hang a pull-up on it.** It is
> the machine's own sensor rail off a 3 W IRM-03-5. A 20 MΩ DMM is fine,
> and is how its 5.0 V was read on 2026-10-04.

**Why it is HERE and not with the flowmeter, where it belongs topically.**
This block was inside milestone 0d, ~2300 lines below the invariants, and
`docs/phase-0-status.md` records that **the rule has been lost from
CLAUDE.md three times** — each time because it lived as a row in the J4
conditioning table, and the table was rewritten whenever the divider value
changed. It is deliberately **outside** that table, and now outside that
section. Rewrite the divider as often as you like; do not touch this.

`docs/phase-0-status.md` carries a **second statement of the same rule**,
marked as such. Duplication is wrong almost everywhere else in this repo;
for a rule with this loss record it is the point.

**It is not byte-identical and should not be described as verbatim** — a
draft of this paragraph did, and a review caught it. status.md's copy omits
the closing *"A 20 MΩ DMM is fine, and is how its 5.0 V was read on
2026-10-04"* because the sentence immediately above it there already says
exactly that. What has to match is the **rule**, and the four clauses that
carry it are fact-tagged on both sides: read-only through a high-impedance
meter and nothing else, nothing that sources or sinks current, never power
the ESP32 from it, and that it is the machine's own 3 W IRM-03-5 sensor
rail. CI fails if either side loses one.

---

## Hardware facts (verified, do not re-derive)

### Machine: Ascaso Dream PID

**The display shows a version string for ~3 s at power-on — the operator
reads `02.4`; the bus writes `U2.4`**, as the last transaction of the
mainboard's power-on initialisation of the display driver, so it is the
STM32 firmware's own string and `v2.4` is the natural reading *(until
2026-10-31: "probably a firmware version, but all anyone has seen is the
string")*. It matters as a provenance marker: **every decode in
`docs/reference/display-bus.md` came from this machine in this state**, so if
a future capture disagrees with the glyph table or the bit offsets, check
whether `U2.4` still shows before assuming the protocol changed.


Control board MCU is an **STM32F030R8T6** (LQFP64, 64 KB flash). Read off
the physical chip marking. Note: the community schematic repo
(`techdregs/Ascaso_Dream_PID_Electronics`) bundles the *wrong* datasheet —
`stm32f030f4.pdf` is the 20-pin TSSOP variant. Use the F030x8 datasheet
and RM0360.

Pin map, from the traced schematic:

| Net | Pin | Notes |
|---|---|---|
| 1Cup | PB5 | up direction of the switch. 15 s is the *default*; **this machine is set to ~10.5 s** — the operator reprogrammed it (2026-10-04). See below: these durations are user-modifiable state, not constants. **A clean 1Cup flush on 2026-11-13 ended at 11.7 s**, unexplained, and the same day's `E01` overrun hints the lever doses by volume — which would sit uneasily with the stored-timer model below that the one-shot and `BREW_GUARD_MS` reasoning use. Unreconciled; `docs/phase-0-status.md`. |
| 2Cup | PB6 | down direction. 60 s is the *default*; **this machine is set to 45 s** — operator, 2026-10-19, set deliberately. Recorded as UNKNOWN from 2026-10-03 until then, because that capture was stopped by hand at 21.0 s and says nothing about the stored duration. User-modifiable, like 1Cup. |
| Water | PB4 | **WIRED**, and the conductor mapping is **FUNCTIONAL since 2026-10-08**: with the 0c tap live, lever B **up** drove the line on J2 position 5 high and the firmware logged `water`. Lever B up also runs the pump — observed. Whether that water passes the flowmeter is still **unverified** — see 0d. |
| Steam | PA10 | **WIRED**, and the conductor mapping is **FUNCTIONAL since 2026-10-08**: lever B **down** drove J2 position 2 high and the firmware logged `steam`. Lever B down also drives the heater to 165 °C — observed. |
| DIP1–4 | PB0–PB3 | four config DIP switches (SW1), purpose unknown |
| Flow-P1 / P2 | PA8 / PA9 | flowmeter, conditioned to 3.3 V logic **at the MCU**. **J4 carries only ONE signal** — measured 2026-10-04 (ground + 5 V + one signal), so the two-net reading of this row is wrong for this connector. **Which** of these pins it reaches is untraced. The connector carries the sensor's own open-collector output, **measured 2026-10-04: a 10.04 kΩ pull-up returning to the `+` net (5 V) against a 147.4 kΩ pull-down, idling at 4.69 V.** It is *not* the conditioned 3.3 V logic that exists at PA8/PA9. See 0d for the divider. |
| AC_Sense | PA5 | mains zero-cross, via opto U27 |
| Pump_Ctrl | PA15 | → FODM3053 → BTA204S triac (random-phase) |
| Solenoid_CTRL | PB12 | |
| HTR_CTRL | PB15 | |
| display link | PB7/PB8 or PB8/PB9 | **UNRESOLVED, and nothing in this repo resolves it.** Checked 2026-10-19: `PB7`/`PB8`/`PB9` appear in exactly one other place, `docs/phase-0-plan.md`, which is where the ambiguity came from — *"either hardware I²C on PB8/PB9 or a bit-banged two-wire link on PB7/PB8"*. `docs/reference/display-bus.md` decodes the bus completely without ever establishing which MCU pins it lands on, and does not need to. The cell said "see below" until 2026-10-19, pointing at nothing. *(Since 2026-10-31 `docs/reference/display-bus.md` names the group too, so "exactly one other place" is dated.)* **The protocol on those pins is I²C (settled 2026-10-31, `docs/reference/display-bus.md`). That does not pick a pair: on the F030x8 both PB6/PB7 and PB8/PB9 carry I2C1 under AF1 — PB7 is `I2C1_SDA`, PB8 `I2C1_SCL` — so PB7/PB8 can be the hardware peripheral as well as PB8/PB9 provided PB8 is the SCL (`ESD4`) net, and a bit-bang looks the same at J5. Still untraced.** *(For part of 2026-10-31 this cell leaned to PB8/PB9 on the false premise that PB7/PB8 could only be a bit-bang.)* |

**Switch electrical — MEASURED 2026-10-04**, not taken from the schematic:
+5 V → R45 (100 R) → switch common. The common (J2 conductor 1) reads
**5.0 V** against board ground; all four direction lines read **0 V** at
rest. Combined with the continuity result below — a lever closes common to
its direction line — that establishes **pressing pulls the line high,
idle is low**, by measurement rather than inference. 5 V logic, *not*
mains. The 5 V rail comes
from an IRM-03-5 isolated module, so sharing ground with the ESP32 is safe
provided the ESP32 runs from an isolated supply.

**J2 pinout — MEASURED 2026-10-04**, unpowered continuity through the
switches plus a powered DC check. Positions counted on the harness:

| Position | Net | MCU pin | How |
|---|---|---|---|
| **1** | **+5 V, switch common** | — | in **all four** continuity pairs; reads 5.0 V |
| 2 | Steam | PA10 | **functional 2026-10-08** — lever B down, logged as `steam` through the live tap |
| 3 | 2Cup | PB6 | continuity on lever A **down** |
| 4 | 1Cup | PB5 | continuity on lever A **up** |
| 5 | Hot Water | PB4 | **functional 2026-10-08** — lever B up, logged as `water` through the live tap |

Note the order: **2Cup sits before 1Cup**. The list "+5 V, Steam, 1Cup,
2Cup, Water" that this file used to carry is not positional, and reading
it as positional swaps the shot with the clean cycle.

**THERE ARE TWO LEVERS, NOT ONE.** An earlier version of this section
described a single SCI R13-29 and called Steam/Water *"present on board,
likely unwired on a Dream"*. Both wrong:

| Lever | up | down | grade |
|---|---|---|---|
| A | 1Cup | 2Cup | **functional (1-link)** — lever operated, continuity observed |
| B | Hot Water | Steam | **functional (3-link)** — the directions were already observed (Water runs the pump, Steam drives the boiler to 165 °C), and **2026-10-08 closed the conductor→function mapping** by watching each direction drive its own J2 line through the fitted tap. |

All four are wired, and both levers share conductor 1 as their common.
**All four conductor→function assignments are functional** — but **lever A's
is a one-link claim and lever B's is a three-link one**, and
`docs/reference/switches-j2.md` keeps the difference. The conclusion is sound
either way; the grades are not interchangeable.

**Two consequences of lever B, found 2026-10-04 and not yet designed for:**

- **Steam drives the boiler to ~165 °C**, ~70 °C off setpoint. That lands
  directly on `boiler_temp_start_dc` (spool v2) and silently invalidates an
  0f run, exactly as `PrG` does. The blink signature catches only a *user*
  editing the setpoint, not the machine moving its own target. *(Until
  firmware 0.9.9 it fired on every steam cycle too — the blink paragraph in
  the display-bus entry says why.)*

  **The display DOES detect it** — it blinks `165` through the cycle then
  `95` while cooling, which is a better signal than a switch tap because it
  says how hot and when it came back. **So the J2 Steam tap is redundant for
  detecting steam.** Fit it because the operator asked for all four
  functions, not because `boiler_temp_start_dc` needs it.
- **LEVER B LATCHES — observed 2026-10-19, and it changes the brew guard.**
  A momentary press up starts the pump; it **keeps running after release**,
  and a **second press stops it** — the same latching behaviour as lever A.
  Left alone it runs for *"a couple of minutes"* (operator, approximate) and
  then returns to brewing mode on its own. Steam behaves the same way.

  <!-- fact:brew-guard-ms@1 75 s -->
  **So `BREW_GUARD_MS = 75 s` can expire while the pump is still running** —
  a draw of "a couple of minutes" outlasts it. Note the mechanism precisely:
  `onRelease()` stores a **backdated** `pressed_at_ms`, so the guard runs from
  the **press**, not the release. A draft said "from release, about 250 ms
  after the press"; that is wrong and it makes the guard marginally shorter,
  not longer.

  **A draft also wrote that 75 s "was sized from 2Cup's unknown stored
  duration, and that guess was low (2Cup is in fact 45 s)". That is
  incoherent** — 45 < 75, so if 2Cup were the basis the guess was *generous*.
  `brew_guard.h` cites 60 s default plus margin. **What makes the guard
  insufficient is the water draw running for minutes, which has nothing to do
  with 2Cup.** Two arguments were run together.

  **AND THERE IS A WORSE FAILURE THAN A SHORT GUARD: THE GUARD CAN FAIL TO
  ARM AT ALL. Found 2026-10-19 by review, unrecorded until then, and it is an
  invariant-2 exposure rather than a sizing complaint.**

  `SwitchBank` confirms a level only after **two consecutive polls agree**,
  `DEBOUNCE_MS` apart (`machine_io.cpp`, the `cand`/`cand_since` path). A
  press seen HIGH on **one** poll and LOW on the next never sets `stable` and
  never emits an `Event`. Both of hot water's guard paths then miss it:

  | path | why it misses |
  |---|---|
  | `busy()` branch 1 — a lever held right now | reads `in.pressed[]`, which is `stable`; never set |
  | `busy()` branch 3 — `pressGuard(HOT_WATER)` | armed by `onRelease()`, called only from the `Event`; never emitted |

  **So `busy()` returns false for the entire draw** — and lever B latches, so
  that draw runs for minutes while flash writes proceed. **That is the
  invariant-2 breach this class exists to prevent**, not a window that is
  merely too short.

  **It is specific to hot water.** 1Cup and 2Cup are covered by branch 2, the
  display's own `Mode::TIMER`; `CLAUDE.md` records that the display does
  **not** run its timer during a lever-B draw, which is exactly why branch 3
  exists and exactly why nothing backs it up.

  **How likely: this is the tail, not the typical case.** 2026-10-19 lost 2 of
  6 deliberately-fast presses (80-90 ms). An ordinary lever-B press spans many
  polls and confirms easily. But the exposure is real, silent, and currently
  unguarded, and it is **made more likely by anything that stretches
  `loop()`** — the same poll-gap excursions recorded in this session.

  **An edge-driven guard is the obvious fix and it is NOT sufficient on its
  own.** The second press is a real stop signal on a line already polled, so
  press N to press N+1 is the exact window — but **the machine self-terminates
  without any second press**, and then `busy()` never clears. That is the
  latched-busy-forever failure `brew_guard.cpp:24-30` already warns about
  (**not `brew_guard.h`** — a draft cited the header; the warning, and the
  account of the draft that latched busy forever, are in the .cpp), and it
  would block flash writes indefinitely: strictly worse than a guard that is
  sometimes short. **Any edge-driven design needs an upper bound as well**,
  and that bound needs the self-terminate period measured — "a couple of
  minutes" is recollection.

- **Hot Water runs the pump, and the flowmeter pulses during the draw**
  (observed), outside any shot. Where the draw branches off downstream of
  the pump is not traced. 0d scopes its counting to shot boundaries so tap
  water is not attributed to a shot.

**The display does NOT run its shot timer during a hot-water draw**
(observed 2026-10-04), so `machine_timer_dl` cannot pick up a tap draw's
own duration — **and up to firmware 0.16.0 a draw stored the previous
brew's timer instead** (the display-bus entry below says why and what
0.16.1 changed). The flowmeter **does** pulse
during one, so the timer and the flow counter disagree about what counts
as an event — which is why 0d scopes counting to shot boundaries.

**Switch semantics — important.** Each lever is a momentary ON-OFF-ON
(SCI R13-29), spring return to centre. The board *latches*:

- short pulse → start the stored timer, or stop a running shot
- **hold > ~2 s → reprograms that direction's timer to the hold duration**

**So the stored durations are user-modifiable state, not machine
constants.** The capture `2026-10-03-display-bus-1cup-clean.sr` runs
`001`→`105` — 10.5 s, not the 15 s default — because the operator had
reprogrammed it. Do not treat a captured duration as a property of the
model, and do not "correct" one against the other: record which machine
and when.

Consequences: there is no way to stop the machine by opening the switch
line, so no fail-safe-open design is possible on that path. And any future
actuator that can hold the line will silently reprogram the machine.

**SO PHASE 1 MUST USE A HARDWARE ONE-SHOT, so firmware can *trigger* but
never *hold*.** **Use the 74HC221, NOT the
74HC123**: the '123 is **retriggerable**, so a GPIO oscillating faster than
~8 Hz (a boot loop, a brown-out, a floating pin) holds its output high
indefinitely, which is exactly the failure the one-shot exists to prevent.
The NE555 has the mirror-image trap and needs an RC+diode differentiator
before it is safe here; the '221 avoids the question.

<!-- fact:oneshot-target@1 250 ms -->
**THE PULSE TARGET IS ~250 ms — DECIDED 2026-10-31.** Getting it wrong is
SILENT: a one-shot that is too short produces a drive path that does
nothing, while the sense tap still shows the pulse — so it looks like it
worked. The target is chosen to clear that without measuring the threshold
more finely. **Presses the poller measured at 80–90 ms latched**, and that
reading is quantised by a 42–57 ms poll gap, so the latching threshold is at
most ~137 ms; 250 ms sits above that and far below the ~2 s reprogram
threshold.

<!-- fact:oneshot-rc@1 330 K / 1 µF|220 ms -->
**THE RC IS 330 K / 1 µF, MEASURED 220 ms at 3.3 V — picked 2026-11-03.**
Eight pulses on one '221 channel on a breadboard read 219.8–221.0 ms
(`2026-11-03-oneshot-330k-1u.sr`), so the effective
coefficient for those parts is ~0.67, not the datasheet's 0.7 at 4.5 V. It
is the ordered pair closest to 250 ms; the next is 470 K / 680 nF at a
predicted ~213 ms. 220 ms is one channel's width, 1.6× the ~137 ms bound;
the press the machine sees is the overlap of two channels and is shorter.
The analyser capture on a J2 junction is no longer needed to choose the RC; it would only matter for a shorter press.
*(Until 2026-10-31 this read "THE RC IS NOT CHOSEN", with ~120 ms as the
working figure and the analyser capture as the blocker. Nothing recorded
why ~120 ms rather than anything else under 2 s, and 120 ms was not
cleared by the 137 ms bound.)*

**Do not quote 345–480 ms as "the machine's press range".** It is one
session's presses (2026-10-08), it is superseded by 2026-10-19's 195–295 ms
and 80–90 ms, and at least six places in this repo cite it. **`grep -rn
'345.480'` finds them; a prose list of citation sites cannot, and this file
has published a wrong one twice.**

**That whole one-shot argument predates the discovery of the second lever**
and nobody has walked it through a two-lever, shared-common topology. The
conclusions look unaffected; they were derived from a one-switch model.

**`docs/reference/switches-j2.md` is normative on the rest** — the
connector and its evidence, how the firmware reads the levers, the full
press-width record with the poll gap each session was measured at, the
brew guard's known gaps, and what a circuit that presses a lever
must do.

**Display bus — DECODED 2026-09-28 (0b done), and the decode lives in
`docs/reference/display-bus.md`.** The decoder is
`tools/decode-display-bus.py`. **The captures left the tree on 2026-12-07**:
they are a zip on the release `archive/pre-cleanup`, and the doc's
"Captures" section lists each file with its sample rate and channel order.
Read the doc before touching this again.

**Where to tap:** **J5**, 4 pins, **JST XH** (`XHP-4` plug,
`SXH-001T-P0.6` contacts, `B4B-XH-A` header). **Every connector on this board
is XH**, including J2 and J4 — and sellers calling them "XH2.54" are selling
the right part under a wrong name, while some print "JST EH" in spec tables
for parts that are plainly XH. **Verify by mating, not by reading.** The one
measurement that separates XH from EH is **depth** (plug 5.7 vs 3.8 mm).

| J5 pin | Net | What it is |
|---|---|---|
| 1 | `VSS` | ground — **the pad with thermal-relief spokes** |
| 2 | `ESD1` | **DATA** → GPIO5 |
| 3 | `ESD4` | **CLOCK** → GPIO4 |
| 4 | `Disp-P4` | bidirectional. **Never drive it, never load it.** Unterminated. |

**Ground is pin 1, the spoked pad — the square-pad-is-pin-1 convention does
NOT hold here. The square pad is pin 4**, the line that must never be driven.
Wire colours say nothing: the harness is red/black/red/black and ground lands
on a red one. **On the PCB (`hardware/pcb`) the J5 and J25 pads are numbered
the other way round, JST-style: pad 1 is `Disp-P4` (this table's pin 4),
pad 2 the clock, pad 3 the data and pad 4 `VSS`.** "J5 pin 1" is ground on the machine and in this table, and
`Disp-P4` on the PCB's silk and metering steps; never clip a ground there.

**`Disp-P4` MUST NOT BE LOADED — fit nothing on it, ever.** It is
**bidirectional**, it reaches the MCU through R32 = 100 K, and **its pull-up
strength is unrecorded**, so the consequence of loading it is unknown. That is
reason enough. **The build T-piece passes it straight through and does not
branch it** (decided 2026-11-05; the J5 box plug stays 4-pin with cavity 4
empty, so it cannot go into J4's 3-pin header). Never hang anything on it that
can source or sink current — in particular **not the shunt**. *(Until
2026-11-05: "Branch it through its 8.2 K for symmetry if you like, leave the
far end open" — which is how the bench T-piece is built.)*
`docs/shopping-list.md` §3 specifies it.

<!-- fact:divider-j5-shunt@1 16.4 K -->
**`ESD1` and `ESD4` are 8.2 K series + 16.4 K shunt.** The shunt is two
8.2 K in series (25 were in stock before the build). **The perfboard carries it, live on the
machine since 2026-11-13.** The **bench rig's 15 K is superseded** — it fails its
tolerance corner at −70 to −87 mV, worse than the −45 mV that got 150 K / 220 K
rejected at J4. 16.4 K comes out at **+18 mV**.

**`docs/reference/taps-and-dividers.md` is normative on the arithmetic** — the corner
table for five shunt values, the untested drive-type question and how to
meter it. The two values above are the live conclusion; everything that
justifies them is there.

**GPIO4 is the CLOCK and GPIO5 is the DATA, and getting it backwards is
silent** — both lines still idle high, `pins` looks perfect, and `frames=0`.
Zero frames with correct levels is the swapped-pair signature. It happened on
2026-10-09.

<!-- fact:display-bus-driver@1 AS1115|address 0x00 -->
**The bus IS I²C, to an AS1115 LED driver with keyscan at address 0x00** —
the I²C OBSERVED, the AS1115 INFERRED, both 2026-10-31 from the existing
captures, no new hardware contact. SCL
~9.9 kHz on `ESD4`, SDA on `ESD1`. The 66-bit frame is a write of the three
digit registers, the 67-bit frame a read of the two keyscan registers, each
preceded by two empty address-only writes, and every one of the 21,467
regular frames in the captures fits that anatomy edge for edge. sigrok's `i2c`
decoder reads it correctly. *(Until 2026-10-31 this said "The bus is not
I²C — plain synchronous serial … sigrok's `i2c` decoder will happily
'decode' it as endless writes to address 0x00; that output is the symptom
of a wrong guess, not a result." It was the result: the frame lengths that
seemed to rule I²C out include one set-up edge per STOP and one per
repeated START — three in the digit frame, four in the keyscan frame, 63
bit-clocks of real bytes in each. The protocol is OBSERVED; the chip identity is INFERRED from a
six-point datasheet match plus a repairer's chip read on another unit, and
no chip on this machine has been read. `docs/reference/display-bus.md` has
the anatomy, the grades and the datasheet cross-check.)* The firmware
decodes by offset and is unchanged.

**It sends a 67-bit frame every 41 or 34 ms and a 66-bit frame after about
four in five of them (25.4 and 19.9 per second, measured).** The 67
carries the button state, the 66 carries the digits. **A "133-bit frame" is a
merge artefact, not a frame** — the two usually arrive glued together.
**Parse the 67/66 pair directly rather than keying on 133 bits**, because the
pair splits more often when the machine is working (of all frames: 1.2 % idle, 6.5 %
while the boiler recovers after a flush, cause unresolved), so a 133-keyed parser throws away digit readings exactly
when it matters.

**What the bus gives you, and the firmware already reads all of it:**

- **a shot timer in tenths**, which is the machine's own measurement of the
  cycle from start to stop — it counts through the pre-infusion pause — but
  it does **NOT** say which direction ran, so J2 is still required to tell a
  shot from a clean cycle
- **bit 114 is the middle digit's DECIMAL POINT** — D7 of the AS1115's
  digit-1 byte — lit in exactly the brew-timer frames (the display reads
  `16.9`) and clear in every temperature frame, so `100` is never
  ambiguous *(called a "TIMER-MODE FLAG" until 2026-10-31; functionally it
  still is one)*. One idle frame on 2026-11-13 nonetheless decoded as TIMER
  `" 95"`, cause open (`docs/phase-0-status.md`).
- **the buttons**, as bits 49 (LEFT, enters `PrG` then decreases) and 58
  (RIGHT, increases) of the 67-bit frame — free, same two wires
- **`PrG` means the brew temperature is being changed**, which silently
  invalidates an 0f noise-floor run
- **a steam cycle**, which blinks `165` then `95` — which is what makes the
  J2 Steam tap redundant for detecting steam, stated with the lever-B
  consequences above rather than repeated here.

**THE DISPLAY BLINKS FOR TWO DIFFERENT REASONS AND THE PERIOD IS
LOAD-BEARING.** A setpoint edit blinks at **~410 ms**; steam and the cooldown
after it blink at **1.021–1.101 s**. `BLINK_WINDOW_US` is **600 ms**, sitting
in a 414→1020 ms guard band with 186 ms below and 420 ms above. **Use the
interval, never the blank duration** — steam's shortest blank is 0.156 s,
shorter than a setpoint blank, so duration would misfire. **The interval is
measured between blank ONSETS** — the first blank after a value shown for at
least 120 ms — and a number shown during the slow blink decodes as
`Mode::TARGET`, which is neither the boiler nor an edit. A blink is only
recognised at its SECOND onset, so the first blink cycle of an edit or a
steam cycle still decodes as TEMPERATURE; a SETPOINT or TARGET frame then
invalidates the boiler reading it left (`machine_context.h`).

**THAT IS TRUE FROM FIRMWARE 0.9.9, flashed 2026-11-14.** Shots logged on
0.9.8 or earlier can carry a steam-caused latch — seen live that morning on
0.9.8, decoded as `setpoint 165` (`docs/phase-0-status.md` has what the
board runs now). **BEFORE
0.9.9 THE CODE DID NOT IMPLEMENT THE DESIGN — found 2026-11-13.** `display.cpp` latched on two blank FRAMES
within 600 ms, and one blank lasts several frames 41 to 75 ms apart, so **every
steam cycle latched `setpoint_touched`**. Replayed through both decoders,
`2026-10-05-display-bus-steam.sr` latches on the old one and not the new;
the setpoint captures latch identically on both. **Shots from earlier
firmware may carry a steam-caused `setpoint_touched = 1`**, and
`server/internal/store/store.go` stops carrying `brew_temp_c` and
`preinfusion_s` forward from such a shot — and later shots carry only from
it onward — so those columns can be NULL for that reason. Whether any shot
actually picked one up is unchecked. Details in `docs/reference/display-bus.md`.

**WHAT `boiler_temp_start_c` MEANS IS NARROWER THAN MIGRATION 008 CLAIMS.**
Below ~88 °C the display tracks the real boiler and jitters ±1 °C. At ` 95` it
is **indistinguishable from the setpoint** — it holds ±0 °C for 57 s, which no
PID boiler does, and it blinks ` 95` post-steam while the boiler is
demonstrably hotter. The column is sampled immediately before a pour, i.e.
**normally in the ambiguous range**, so a ` 95` there means **"at setpoint"**,
not a verified temperature — and the exceptions below can store other
values (`165`, a misread `85`). Settling that needs a capture with the boiler pulled off
setpoint and allowed to recover.

**AND FOR A SHOT PULLED DURING STEAM, FOR SECONDS AFTER IT, OR AFTER A
SETPOINT CHANGE, `boiler_temp_start_c` IS UNRELIABLE ON ANY FIRMWARE.**
Replaying the steam and button captures through both decoders shows values
that are not a brew temperature decoding as TEMPERATURE — the first cooldown
blink cycles and a held-button ramp for seconds at a time, and steam's
steady `165` for **as long as steam holds temperature** (one example, not a
window: ~2.7 min on 0.9.8, live on 2026-11-14; probably the real boiler, but
not a brew temperature) — and on 0.9.8 nothing ever marks them stale. 0.9.9 invalidates the stored value at the next SETPOINT
or TARGET frame (`machine_context.h`), which shortens the exposure and does
not close it. **Exact windows are deliberately not stated**: they depend on
firmware and on when the next blink frame arrives, and three successive
reviews found each stated set wrong. Replay the captures if you need them.
**Making the column reliable is a design of its own** — e.g. a "display not
steady before the pour" flag on the record — and is not attempted.
*(A measured-windows table stood here for one commit on 2026-11-13, and
before it a claim that a 0.9.9 cooldown shot records no boiler temperature;
both withdrawn.)*

**Single-frame misreads reach it too:** the 2026-11-14 live journal shows
idle frames one segment off (`85` and `99` at 95, `185` and `765` at 165), a
few per hour, and each decodes as an ordinary TEMPERATURE. The tracker takes
any one TEMPERATURE frame, so a misread that is the last frame before a pour
is stored unflagged. A two-frames-in-a-row rule, like the TIMER path's, is
the obvious guard and is not built.

**The display does NOT run its shot timer during a hot-water draw**, so
`machine_timer_dl` cannot pick up a tap draw's own duration. The flowmeter
**does** pulse during one, which is why 0d scopes counting to shot
boundaries.

**`machine_timer_dl` IS THIS SHOT'S PUMP RUN OR 0 — FROM FIRMWARE 0.16.1
(2026-11-25), WITH TWO RARE EXCEPTIONS.** Up to 0.16.0 it could be
**another run's**: the previous brew's on a hot-water draw or with the
display tap off, and a flush's when pressed while SETTLING. From 0.16.1
(`machine_context.h`) a run is identified by its start date and taken only
while it counts up, pour start carries it only if it counted up within
0.5 s, and `onPourStop()` freezes it at the shot's stop. **The display holds
the final value ~5 s after pump-off**, which any timer logic must allow
for. **Exceptions:** a flush pressed after pump-off but BEFORE the scale's
stop is stored as the shot's, at its full length, which can be above or
below the shot's own (a 1Cup flush after a 2Cup shot reads shorter); and a pour with no timer of its own confirmed within 0.5 s of
another run's last count carries that run (physically unlikely). The
shot's own value can be up to ~0.5 s high (a misread repeated on two
frames; ~0.9 s after a blind spot at pump-off, and seconds if a second
misread follows there, which can also reach a draw in the hold -- rare,
two misreads) or short (rarely, a misread on a slow loop freezes it early; a blind spot at pump-off that outlasts the ~5 s hold
loses everything after the last frame seen, and a steady loop period of
~300 ms or more always misses the final value). **Records from 0.16.0 and
earlier keep the old behaviour**, so the PWA's trust rule
(`web/src/shotTime.js`) keeps a window for them — and for 0.16.1 records
too, because of the first exception.
**`docs/reference/display-bus.md`, "What the firmware stores as the shot
timer", is normative on the mechanism**, its limits and the capture replays
that tested it.

**`docs/reference/display-bus.md` is normative on everything else** — the JST
identification by measurement, what is and is not known about `Disp-P4` and
the meter check for it, the frame anatomy, the full glyph table, the exact
bit offsets, the power-on sequence, the warm-up jump from ` 88` to ` 95`,
the timer-agreement arithmetic, and the list of captures. Do not re-derive
any of it from the captures; it is all there.

### Hydraulics

**`docs/reference/hydraulics.md` is normative on it** (the inlet side and
the gauge branch; the over-pressure valve is in
`docs/reference/flowmeter-j4.md`). It is wanted by nobody who is not
standing in front of an open machine.

The live conclusions, which are the ones that change what you do:

- **Every fitting listed is 1/8**, including the solenoid; the one other
  thread is the M6 end of `I.4234`.
- **The thermoblock presents an M6 female gauge port** via `I.4234`
  (M6 at the block, G1/8 at the gauge). The G1/8 end is **measured**
  (9.55 mm); the M6 end is catalogue-plus-photo and `M6×1.0` in particular
  is **assumed, not established**.
- **THE GAUGE END CANNOT BE TEED.** Its rear stem is structural — a hex
  nut clamping it to the bracket — and pressure arrives through a soldered
  capillary. Anything wanting pressure has to go to `I.4234`.
- **The circuit is rigid tube with compression fittings**, so opening a
  joint means a fresh olive, and **there are no spare ports** anywhere
  photographed.
- **WHETHER INVARIANT 1 COVERS PLUMBING IS UNDECIDED.** The invariant was
  written about electrical taps and the 2026-10-12 amendment recast it
  around current paths, which is still an electrical notion. A tee, a leak
  or added dead volume all change what the machine does. Do not read
  "every sense tap is high-impedance or passive" as settling anything
  about water.
- **There is no plumbing census.** The connector census (J1–J5) has no
  hydraulic counterpart; `docs/reference/hydraulics.md` covers the inlet side and the
  gauge branch only, and building the rest is a next-time-in-there job. Several
  arguments in the 0d flowmeter entry lean on this, so do not treat the
  circuit as surveyed.

### Scales: 2 × Bookoo Themis (BLE)

Pair **both**: one under the cup, one for the grinder. That makes
`dose_in_g` and `dose_ground_g` self-logging, which is the difference
between a logger still in use in six months and one abandoned in week
three.

- `esp-arduino-ble-scales` lists Bookoo Themis as tested — use it rather
  than writing the protocol
- Bookoo publish their protocol at `github.com/BooKooCode/OpenSource`
- **The BLE connect runs off `loop()`, in its own task (0.11.1).** It
  blocked `loop()` until then, so with one scale gone the board froze
  ~1.8 s every few seconds retrying it: on 2026-11-15 both lever presses of
  a shot fell inside freezes and were missed, and the brew guard, which
  needs them, went blind with them (invariant 2). Why every few seconds is
  inferred: a scale that connects and goes straight silent reset the
  backoff to 1 s; it now grows to 30 s across links that delivered no
  weight, and only to 4 s across links that sent a real sample, so the
  retry after a hiccup just after a wake is at most 4 s away — though if
  that retry fails, failed connects still back off to 30 s.
- The scale sleeps after **~9 min idle — MEASURED**. Reconnect logic is
  mandatory. *(This said ~15 min until 2026-10-27, as did `scale.h`; the
  source of that figure was never recorded, and `docs/phase-0-status.md`
  already carried the measured 9. A reconnect budget sized on 15 would be
  late by two thirds of the real window.)*
- Timestamp samples on arrival with `millis()`. Don't trust device clocks.

### Board: ESP32-S3-DevKitC-1 clone, N16R8

16 MB quad flash + 8 MB octal PSRAM. Three consequences:

- PlatformIO needs `memory_type = qio_opi`. Getting this wrong boot-loops.
- **GPIO33–37 are unavailable** (octal PSRAM uses them internally). An
  earlier version of this line said 35/36/37 only — Espressif's own
  guidance is that **GPIO33–GPIO37 are connected to SPIIO4–SPIIO7 and
  SPIDQS** whenever octal flash or PSRAM is fitted, i.e. any `R8` or
  higher part. 33 and 34 are not broken out on WROOM-1 modules anyway, but
  touching them in software can lock up the PSRAM, so do not probe them
  either. Configuring any of the five typically crashes the firmware.
- **Partition table entries must stay below 0x800000.** The die is genuinely
  16 MB (esptool reads/writes distinct data above 8 MB, no address wrap), but
  any partition beyond 8 MB makes this clone's Macronix chip boot-loop
  silently (RTC_SW_SYS_RST before any output) on arduino-espressif32 2.0.17.
  Bisected empirically 2026-08-27; only the first 8 MB is usable by firmware.

PSRAM is used for one thing: two 20 KB held-shot buffers (from 0.16.0,
`handleShotComplete()`), so a finished shot can wait for a quiet machine
while the detector's own buffer takes the next one.
Without PSRAM a shot is written as it finishes. It's present because that's the cheap commodity
module, not because we need it.

---

## Architecture (decided — don't relitigate)

**`docs/reference/architecture.md` is normative on it** — firmware
structure and `loop()` order, serial commands, the upload contract, the
HTTP API, the live stream, the Home Assistant worker, the data model. The
live conclusions:

```
Bookoo ×2 ──BLE──► ESP32-S3 ──WebSocket──► Go service ──► SQLite
display bus ──────►  (buffer   (live)          │
lever lines ──────►   in RAM)                  ├─► serves PWA
flowmeter ────────►         ──HTTP POST──►     └◄─ Home Assistant
                              (shot complete)      (room temp, humidity)
```

**The tablet only ever talks to the Go service.** Web Bluetooth does not
exist on iPadOS in any browser, and a sleeping tablet must never be able
to lose a shot. The ESP32 owns the radio and the timing.

**Shot upload is HTTP POST.** Simpler, curl-able, and the flash spool
already handles retries. **The board deletes a record only on a 2xx that
carries `X-Espressolog-Ingest`**, and quarantines a record the server
answered only on a 422 that carries it; every other answer is retried. **Deploy the server before
flashing a record-format bump.**

**MQTT IS NOT BUILT.** Four or five summary entities for Home Assistant by
MQTT discovery, arriving with the Phase 1 command path, are a plan; nothing in `server/` or `firmware/` publishes anything. Home
Assistant would consume, never store: its entity model cannot hold a shot
with a curve and foreign keys.

**Room temperature and humidity are READ from Home Assistant**
(`internal/ambient`, migration 014) by a server worker, after ingest;
ingest never waits on it. `ambient_source` says where the value came from
(`ha_state`, `ha_hourly`, `none`, `no_clock`). Configured only by
environment variables on the server; the URL, token and entity ids are not
in this repo.

**No authentication anywhere**, and the WebSocket origin check is off: the
service assumes a trusted network.

**There is no OTA code** (the partition table only reserves the slots),
**and no code path creates a grind epoch** — after a burr clean the row is
inserted by hand.

**Go for the service, Python for the analysis, SQLite as the interface.**
Go: single static binary, frontend via `embed.FS`, `modernc.org/sqlite`
(no CGO). Neither side needs to know about the other.

---

## Repo layout

```
firmware/          PlatformIO, Arduino framework
  platformio.ini
  partitions.csv
  src/
    main.cpp
    scale.{h,cpp}           BLE clients, reconnect
    detector.{h,cpp}        shot state machine
    spool.{h,cpp}           one file per record on LittleFS (refuses above 90 % full)
    spool_pick.{h,cpp}      which record uploads next
    upload_policy.{h,cpp}   retry / quarantine / delete on each HTTP code
    net.{h,cpp}             WiFi, WebSocket, HTTP POST
    display.{h,cpp}         J5 bus decode, blink discrimination
    live_display.h          when the display goes out on the live stream (PWA only)
    pulse_log.h             recent flowmeter pulse times: the pre-infusion pulse train, and (v6) pump idle time
    machine_io.{h,cpp}      switch poller, debounce, event queue
    machine_context.h       per-shot machine facts for the spool header
    display_watch.h         power-up detection: whole-capture silence before first display activity
    brew_guard.{h,cpp}      invariant 2 — is the pump running?
    pump_run.h              the machine timer's run, handed to the detector's hold
    drive_bench.h           bench timing of the drive '221s (`drive` command)
  lib/remote_scales/        vendored esp-arduino-ble-scales (Bookoo only, unmodified)
  test/host/                host-compiled unit tests, no board needed
server/            Go
  cmd/espressolog/
  internal/{ambient,api,live,record,store,web}/
                   ambient = room temp/humidity from Home Assistant
                   record = on-flash wire format (v1-v6 decode)
                   web    = embed.FS for the built PWA
  migrations/0*.sql         17 migrations; 001_init.sql is the base
web/               Vite + React PWA
  src/
analysis/          a notebook and two scripts; read the SQLite file
docs/              overview · phase-0-status · phase-0-plan · shopping-list
                   board-and-perfboard · drive-bench
                   (the Reference section at the foot says what each is for)
docs/reference/    architecture · display-bus · flowmeter-j4 · hydraulics ·
                   switches-j2 · taps-and-dividers -- rewritten reference docs
hardware/pcb/      the PCB that replaces the perfboard: generator scripts
                   (gen_schematic · gen_pcb · route · finish), design rules,
                   README (pin map, metering, NTC tap), fab/ (Gerbers, BOM,
                   1:1 print)
hardware/case/     case.scad: a printed case for the PCB, DRAFT
```

---

## Phase 0 milestones

### 0a — scale logging

BLE, shot detection, spool, upload, UI. No machine
contact. Most of the work, none of the risk. *This is where to start.*

### 0b — display bus

Logic analyser on J5, offline reverse engineering.
Parallel track, no code yet.

### 0c — switch sensing

**ALL FOUR direction lines are tapped** — the
operator asked for all functions (2026-10-04), which is sufficient reason
on its own. Four dividers, four GPIOs; the common (position 1) is the supply and is
never tapped **for sensing**.

**Phase 1 changes that.** The actuation design (`docs/phase-0-plan.md`) needs
position 1 at the board as the switching source — a photoMOS closes it to a
direction line, which is what the lever does. That is a drive path, not a
tap. It is **bounded** at ≤50 mA by the machine's own R45 — but that bound is
not the operating point: a press pulls the line high through the board's
pull-down, which is **not measured and bounded by no reading** (about
0.1 mA if it is only the MCU's internal pull-down; the 2026-10-04 reading
across the closed contact is zero whatever the pull-down is;
`docs/reference/switches-j2.md`). Note this is **not
the J4 `+` net**, which the standalone read-only rule names and which remains
untouchable; they are different conductors on different connectors that
happen to share the IRM-03-5 rail.

**Position 1 therefore rides in the Phase 0 harness — and that BUYS a new
failure mode rather than merely being made safe.** An earlier draft of this
paragraph said the output jumper "makes that safe". It does not: the jumper
covers the *photoMOS path*, and nothing covers the *conductor*. Position 1 is
+5 V through R45 running down a cable into the box, 2.54 mm from four
direction lines; a whisker, a chafed gland, a solder bridge or swarf starts a
cycle and reprograms the stored timer within 2 s. **That path did not exist
while pos 1 stayed out of the harness.**

Net Phase-0 actuation risk goes **up** with this decision. It is still the
right call — see the build argument in `docs/phase-0-plan.md` — but it is a
trade, and the mitigation is physical — pos 1 segregated in the harness — not
textual. The pos-1-side jumper placement and the sense divider are **not**
bridge mitigations (the plan withdrew both as bridge mitigations — it keeps
the placement, so the photoMOS sees no voltage in Phase 0; see
`docs/phase-0-plan.md`, "Two things that bound the firmware-side failures" and
"The failure neither mechanism bounds"). See invariant 1 as amended
2026-10-12.

The supporting arguments, the first not settled: **Steam** drives the boiler to
165 °C, which would contaminate `boiler_temp_start_dc` — though the display
may already show that, see above. **Hot Water** runs the pump, and
the flowmeter pulses during a draw (observed). Both are
worth having; the Steam half should not be written up as a necessity
derived from behaviour nobody has watched.

**Positions 2 and 5 were plug inspection until 2026-10-08 — now closed.**
The risk was that a swap would make the firmware label a steam event as a
water draw, breaking exactly the two things the four-line tap is for. It was
settled not with the meter but with the tap itself: with all four dividers
fitted and `switches on`, lever B up logged `water` and lever B down logged
`steam`. It exercises more of the chain than the planned continuity check —
conductor, divider, GPIO, firmware name — but it is a *longer* evidential
chain for the identification itself; see the lever table above.

**GPIO budget — SENSE side: seven inputs.** *(This heading said "for the
whole board" until 2026-10-29. The drive side below had never been
allocated, and the heading hid that.)*

| Signal | GPIO | Note |
|---|---|---|
| `ESD4` clock | **4** | fixed by `main.cpp`; this is J5 **pin 3** |
| `ESD1` data | **5** | fixed by `main.cpp`; J5 **pin 2** |
| Flow `#` | **6** | fixed by `main.cpp` (0.9.0); FALLING-edge interrupt |
| 1Cup | **7** | fixed by `main.cpp` (0.9.0); polled |
| 2Cup | **15** | fixed by `main.cpp` (0.9.0); polled |
| Steam | **16** | fixed by `main.cpp` (0.9.0); polled |
| Hot Water | **17** | fixed by `main.cpp` (0.9.0); polled |

**All seven are now named in firmware 0.9.0, so none of them is a free
choice any more** — this table used to mark five of them "proposed" and they
were still unclaimed. Changing one now means changing `main.cpp`, not just
this row.

**THE BOARD CHECK IS DONE — 2026-10-12.** All seven GPIOs are confirmed
against the clone DevKitC-1 both ways round: **functionally** (the bus
decoded on 4/5, `selftest` counted 500/500 on 6, each lever logged its own
name on 7/15/16/17) **and visually** (the operator read the silkscreen
order). Neither alone would do it — the functional chain cannot tell wiring
by *label* from wiring by *position*, and the silkscreen read cannot tell
you the firmware agrees.

**DRIVE side — DECIDED 2026-10-29; in firmware only as the bench `drive` command (from 0.13.0).** **One channel
per photoMOS — four channels, two dual `CD74HC221E`, plus a third for the
arm-window gate, PROPOSED — footprint reserved** (ten bought). The
pins rest on one layout fact: **positions 4–10 of the OPPOSITE header column
are `GPIO1, 2, 42, 41, 40, 39, 38` — all free and none strapping when the
drive side was decided, directly across from the seven sense taps.** 38–42
are now drive, 2 a `Q` readback and 1 the (proposed) J3 NTC input
*("all free" until 2026-10-30; 1–2 the first two `Q` readbacks until the
PCB, 2026-11-24)*. Sense on one side of the devkit, drive on
the other — which separates logic nets from sense nets and **says nothing
about where pos 1 runs** *(a draft called it "the segregation the pos-1 rule
asks for"; that rule is about the +5 V conductor, which never reaches a
GPIO — `docs/phase-0-plan.md`, "keep pos 1 physically segregated")*.
`main.cpp` names all of them from 0.13.0, for the bench `drive` command
(`docs/drive-bench.md`) and nothing else *(until 0.13.0: "names none of
these yet")*; **changing one now means changing `main.cpp`, this table and
the plan together**, as with the sense pins.

| Signal | GPIO | Note |
|---|---|---|
| trigger — 1Cup, photoMOS 1 | **42** | one '221 channel each, on its `A` input. **`A` idles HIGH — external 10 K pull-up to 3V3**, pulse low to fire |
| trigger — 1Cup, photoMOS 2 | **41** | |
| trigger — 2Cup, photoMOS 1 | **40** | |
| trigger — 2Cup, photoMOS 2 | **39** | |
| **gate enable** *(PROPOSED)* | **38** | the **gate** '221 channel's `R̅`; external 10 K pull-down. The gate's `Q` drives the four drive channels' tied `R̅` (reset) net, which keeps its own 10 K pull-down; `B` tied to 3V3 on all five. No external AND. *(GPIO38 drove the tied `R̅` net directly until 2026-10-30; `B` until later on 2026-10-29.)* |
| **gate trigger** *(PROPOSED)* | **10** | the gate's `A̅`; **10 K pull-up**, pulse low to fire. 18 avoided as a precaution. *(Added 2026-10-30; "one of 9–14, 21, 47, chosen at layout" until the drive layout, 2026-11-04.)* |
| **`Q` readback ×5** | **11, 2** (1Cup) *(1, 2 until the PCB, 2026-11-24: GPIO1 went to the J3 NTC)* · **47, 21** (2Cup) · **9** (gate) *("three of 9–14, 18, 21, 47" until 2026-11-04)* | each drive channel's `Q` and the gate's, through a series resistor into an input — **1 K proposed, value OPEN** (with its '221 pulled, 1 K lets a mis-set readback pin drive the `Q` node). The pins are the layout part; the checks on them — the `Q` window and `drivetest` — are **PROPOSED, with known defects** (`docs/phase-0-plan.md`, "OPEN — the gate, readback and `drivetest`"). *(Added 2026-10-30.)* |

**The rules a layout acts on — DATASHEET grade since 2026-10-29
(TI SCHS166F; ESP32-S3 Series Datasheet v2.2) unless a bullet says
otherwise:**

- **`A` idles HIGH through external pull-ups, never firmware ones.** The
  '221 also fires on `R` rising with `A` low and `B` high, and the ESP32-S3
  holds none of 38–42 during reset (no pull, not even input-enabled; GPIO39
  gains a weak pull-up only after reset) — and the serial port resets the
  ESP32 without power-cycling the '221.
- **Arm on `R`, not `B`: `R` low ends a running pulse, `B` low does not.**
  Same zero parts. A `Q` stuck high by internal failure is bounded by
  neither and is on the plan's known-unmitigated list.
- *PROPOSED 2026-10-30, not decided.* **A third '221 channel, the gate,
  bounds each arm window in hardware at ≤ 500 ms**; reserve its DIP-16, <!-- fact:arm-window-cap@1 500 ms -->
  RC, pulls and two pins on the layout. Its RC candidate is <!-- fact:gate-rc-candidate@1 470 K / 1 µF|315 ms -->
  **470 K / 1 µF, measured 315 ms at 3.3 V** (2026-11-03). Dropping it later is a small,
  deliberate rework — one wire from GPIO38 to the tied `R̅` net — and no
  link position is reserved for it, because an unfitted link beside a
  socketed gate is a bridge hazard. **That rework also removes or
  repurposes the gate's `Q` readback**, which would otherwise tap the
  `R̅` net through its series resistor, so a readback pin mis-set as an
  output HIGH arms all four channels whenever GPIO38 is not holding the
  net low; **and re-fitting a gate chip later
  means removing the GPIO38 wire first**, or GPIO38 fights the gate's
  push-pull `Q`. It bounds each window, **not the gap between windows**, and a
  stuck-high gate `Q` would arm all four channels with no disarm — the
  main cost against keeping it. Its timing, the `Q` checks and
  `drivetest` are **OPEN** pending the bench sweep (`docs/phase-0-plan.md`,
  "OPEN — the gate, readback and `drivetest`"). **Never subscribe
  `loopTask` to the task watchdog**: permanently, uploads and `selftest`
  block `loop()` for seconds and it reboots the board; per arm window, a
  5 s timeout cannot enforce a ~2 s limit and the unsubscribe cannot be
  made from the ISR that ends the window. Both drafts were rejected.
- **Timing RC: 2-pin headers for the bench sweep, SOLDERED for the build,
  never a socket in service.** An intermittent `R_ext` is a **HOLD**, an
  open `C_ext` a pulse too short to latch; the pair is soldered **before any
  drive-leg jumper is ever fitted.**
- **39–42 are the JTAG pads (MTCK/MTDO/MTDI/MTMS) and are plain GPIO here**
  with the JTAG eFuses at default; nothing drives them at boot.
- **The press the machine sees is the OVERLAP of two pulses**, shorter than
  either; the bench sweep measures one channel, not the press.

**`docs/phase-0-plan.md` is normative on all of it, under *An arm gate* and
*Two things that bound the firmware-side failures*** — the '221 truth table
and PDIP-16 pinout, the three-way arm-gate comparison, the reset-pad facts,
the eFuse table behind the JTAG line, and the retractions: `CLR` rising
stated unqualified, `B` chosen before `R`, and this block's own first draft,
which carried sixty lines of that reasoning in a file that promises live
conclusions only *(trimmed later on 2026-10-29)*.

**THE ONBOARD RGB LED IS ON GPIO48, SO GPIO38 IS NOT THE LED** *("so GPIO38
is free" until 2026-10-29 — free of the LED, which it still is; the drive
table above has since spent it on the arm gate — since 2026-10-30 the proposed gate
*enable*, the gate '221's `R̅`, not the drive channels' reset)*. Espressif put it on
48 on v1.0 and 38 on v1.1 and both revisions are sold, so this had to be
measured; it was, 2026-10-15, by a two-point test against `status`. **This
fixes the LED net only — it does not make the board "v1.0"**: every other
position agrees with the published v1.1 layout.

**ESPRESSIF'S PUBLISHED v1.1 PINOUT IS CORRECT FOR THIS CLONE.** The full
44-position board read agrees with it at all 44 positions. A draft here once
told readers to stop citing it; the unreliable source was a recollection of
the document, not the document.

**Layout facts the perfboard turns on:**

- **The seven taps are contiguous at signal-column positions 4–10**, with
  **3V3 at position 1 and a GND at position 22 of that same column**, so no
  ground return has to cross the board. "Between" is not "adjacent" though —
  each divider's ground leg runs 12–18 pitches.
- **5Vin is at signal-column position 21, directly beside that GND at 22.**
  That is a **solder hazard, not a convenience**: one bridge shorts the
  devkit's USB 5 V to ground. Leave the gap or route the bus away.
- **NO TAP DRAWS FROM 3V3.** Every divider is fed from a *machine* signal and
  returns to GND. The rail is still needed — the 74HC221 and the photoMOS LED
  supply run from it.
- **Pitch is 2.54 mm and row-to-row is 10 pitches (25.4 mm)**, measured by
  seating the devkit in a breadboard: one header in column A, the other in I.
- **Perfboard footprint is 11 columns × 22 rows of PINS — but the body
  covers ~25 rows**, the PCB overhanging ~5 mm at each end, so budget
  against the outline. 9 free columns sit underneath the devkit if it is
  socketed high enough, which is why `docs/shopping-list.md` specifies
  female headers. <!-- fact:perfboard-grid@2 35 × 38 = 1330 -->
  **The board is 10 × 10 cm FR-4, RECEIVED by 2026-11-03, and its grid is
  COUNTED on the delivered board: 35 × 38 = 1330** — 35 along one axis,
  lettered A–Z then A–L (26 + 12 = 38) along the other. **Neither the
  vendor's 1295 nor the 35 × 37 photo count is the board in hand**: the
  photo had one letter fewer. **The free field beside the devkit depends on
  which way it is turned**: long side along the 38-hole axis leaves
  24 columns = 23 pitches = **58.4 mm**; turned 90°, long side along the
  35-hole axis (its ~25-row body still fits), it leaves 27 columns =
  26 pitches = **66.0 mm**, which is the most spacing pos 1 can be given.
  **Chosen 2026-11-03: long side along the 35-hole axis, 66.0 mm.** The
  sense side is drawn hole by hole in `docs/board-and-perfboard.md`,
  "Sense-side layout": shunts under the devkit (10 mm clearance, measured),
  harness headers on the top edge, and on the perfboard **J4's `+` never
  enters the box** — the T-piece's branch carries `T` and `#` only. **On the
  PCB (decided 2026-11-24, the T-pieces move onto the board) `+` crosses
  the board as an isolated pass-through trace: no pad but its two header
  pins, no test point, via stub or pour near it, 2 mm from everything of
  ours, and still read-only — nothing connects to it**
  (`hardware/pcb/README.md`). Its header neighbours `#` and `T` sit at the
  machine's own 2.5 mm pitch (0.8 mm between pads), as in the harness. *(58.4 mm was stated as the
  maximum until 2026-11-03; it was only ever one orientation.)* *(Until 2026-11-03 this read "NOT RECEIVED … PHOTO-COUNTED
  2026-10-29: 35 × 37 = 1295".)* `docs/board-and-perfboard.md` carries the derivation, the 7 × 9
  it supersedes and why, and the pitch-count correction — all moved out of
  this bullet on 2026-10-29, when it had grown to thirty lines of history in
  a file that promises live conclusions only. *(The grid read "INFERRED from
  a vendor hole count, not confirmed until counted" until the photo count,
  later the same day — then "COUNTED", and "in hand", for part of that day,
  while the pack was in transit.)* The rule "count the holes on the board
  you actually receive" was met on 2026-11-03.
- **GPIO33–37 are octal-PSRAM internal on this N16R8 module** — present on
  the header, unusable, do not even probe them.
- **J2 CARRIES NO GROUND, so the ground bus is anchored at J5 and J4 only.**
  J2's five positions are the +5 V common and four direction lines; its four
  220 K shunts return to a ground that arrives **only on J5 `VSS` or J4
  `T`**. With neither plugged, **the J2 dividers have no reference**: each
  switch GPIO is held low through its own 220 K to our ground, and the
  machine's 5 V common has no return to the board, so a lever press does
  not read. One ground bus, two machine-side anchors, nothing on the J2
  header to tie it to. *("the four switch GPIOs float" for part of
  2026-10-29 — a pin tied to ground through 220 K is not floating, and the
  fault presents as a line stuck low, not a drifting one. status.md's
  wording, "no reference", was right and the copy changed it.)*
  *(`docs/phase-0-status.md` has recorded this since 0c; it reached this
  file on 2026-10-29.)*
- **THE TWO JUMPER FIELDS MUST BE PHYSICALLY APART.** The two drive-leg
  jumpers sit on machine 5 V (pos 1); the LED-supply jumper sits on our 3V3.
  **One bridge spanning both fields puts machine 5 V onto the 3V3 rail** —
  the same class of hazard as 5Vin-beside-GND above. `docs/phase-0-plan.md`
  is normative on the count and placement; this is the layout consequence.

**`docs/board-and-perfboard.md` is normative on all of it** — the 44-position
enumeration in full, the per-GPIO evidence table and the two honest limits on
it, the GPIO48 two-point test and the three drafts that got it wrong, the GND
census, the footprint arithmetic, and the breadboard-column-versus-perfboard-
pitch counting trap that costs a dimension every time it is forgotten.

**GPIO8 is reserved and is the only pin this firmware ever drives ON A
MACHINE-FACING NET** — `updateLed()` drives the onboard RGB LED on GPIO48, so
"the only output" is false and `main.cpp` already says so. The
`selftest` command makes it an output to feed a known pulse train into
GPIO6, proving the ISR/ring/loop path counts exactly, which no real shot can
prove (there is nothing to check the count against). It returns to INPUT the
moment the run ends. **Unplug J4 before running it** — driving a pin that
reaches the machine is precisely what invariant 1 forbids. **On the PCB
(`hardware/pcb`) that means the J24 OUT cable to the machine**: pulling only
the flowmeter's harness plug from the IN header leaves GPIO8 on the
machine's `#` line through 100 K. Keep GPIO8 off
the perfboard's machine side and bring it to a header instead.

GPIO4/5 are **not** free choices — the firmware already names them, and
swapping clock for data decodes nothing. **Nor are the other five any
more** — 0.9.0 names all seven. They were chosen to avoid 0/3/45/46
(strapping; GPIO3 is JTAG source select), 19/20 (native USB), 26–32 (flash)
and **33–37 (octal PSRAM on this module)**, from the constraint list rather
than a pin-by-pin check of the board in hand.

Two things worth knowing about the chosen pins:

- **GPIO15–18 emit a brief (~60 µs) low pulse at power-up**, and three of
  the five switch/flow pins are in that range. Harmless here — through the 150 K
  series leg the pin can sink at most ~33 µA from a line driven through
  R45's 100 Ω — but invariant 1 says every *sense* tap is "high-impedance
  **or passive**", and a pin that briefly drives is not passive. (The
  2026-10-12 amendment keeps that phrase and keeps it applying here; it is
  quoted as current wording.) **The series
  resistor is what makes it so**, which is why it is not optional. **What
  matters is that it sits between the GPIO and the machine line, not that
  it sits in the T-piece**: from 2026-11-03 J2's four 150 K move onto the
  board, at the J2 header, so the photoMOS drive can reach the **raw**
  1Cup and 2Cup lines — through 150 K it could not pull them high. **From
  2026-11-05 J4's 100 K and J5's two 8.2 K are on the board too**, and the
  T-pieces carry no resistors. The bound above is unchanged. **What the
  move gives up is cable-fault protection**: a branch wire chafed to ground
  or to its neighbour now reaches the machine line with nothing in series —
  J4 `#` held low (the `E01` dose-control class), or a J5 bus line shorted.
  **The operator accepted that risk on 2026-11-05**; for J2 it was already
  gone, since its 150 K moved onto the board on 2026-11-03 so the drive
  reaches the raw lines. `docs/phase-0-status.md`
  keeps the original argument. *(Until 2026-11-03 this said the resistor
  "belongs at the machine end".)*
- **GPIO11–18 share ADC2, unusable while Wi-Fi is up**, and 15/16/17 are
  in that set. Fine as digital inputs. Both ADC1-capable pins in the budget
  (6, 7) are allocated, and GPIO8 — also ADC1 — is now claimed by `selftest`.
  **GPIO9 and 10 were the last ADC1 pins, and the drive layout spent them**
  on the gate's readback and trigger (2026-11-04) *(GPIO1 and 2 were on this list until
  2026-10-30, when they became `Q` readbacks)*, so **no ADC1 pin is left
  while the gate is kept**; dropping it frees 9 and 10 again. *(An earlier
  version said "there is no ADC1 pin left" when 9 and 10 were still free,
  and the next said an analog read was still possible; it became true on
  2026-11-04.)* **Since the PCB (2026-11-24) GPIO1 is the J3 NTC's ADC1
  pin (PROPOSED: buffered, footprints only until J3 is measured), and its
  `Q` readback moved to GPIO11**, a digital input, which ADC2 does not
  matter for. *(Until then: "It matters only if J3's NTC is ever wanted,
  since 0e takes temperature from the display bus instead." It is now
  wanted, because the display cannot tell ` 95` from the setpoint.)*

**The 5 V rail is MEASURED (2026-10-04)**, so this divider is sized against
a reading rather than the schematic — the step that was skipped at J4. The
switch is driven through R45's **100 Ω**, so a 370 K divider loads it by about
a millivolt and the unloaded arithmetic is valid here.

<!-- fact:divider-j2@1 150 K / 220 K -->
**150 K / 220 K** on all four J2 direction lines into GPIO: 5 V → 2.97 V
predicted, **2.89 V measured at the junction** (2026-10-19, lever held; 0 V at
rest), **+415 mV** over the ESP32-S3 VIH of 2.475 V. 13.5 µA, dropping 1.35 mV
across R45.

**Never 220 K / 220 K** — 2.50 V against that same 2.475 V VIH is 25 mV of
margin, which supply tolerance alone eats, and a pressed lever reads as not
pressed. **And do not "correct" this pair to J4's 100 K / 220 K**: 0d rejects
150 K / 220 K and 0c keeps it, and that is not a contradiction — J2's source is
100 Ω, J4's is 9.4 kΩ.

**`docs/reference/taps-and-dividers.md` is normative on the arithmetic** — both corners,
the 80 mV that is still unexplained between the predicted 2.97 V and the
measured 2.89 V, and the analyser-leakage question.

**Not an optocoupler either**: it needs around a milliamp from the lever
line, about 75 times what the divider draws, and gains nothing.

The switch harness is **J2** (silkscreen `BOTONE`), 5 pins — **POSITIONAL,
as a `B5B-XH-A` is wired: 1 = +5 V common · 2 = Steam · 3 = 2Cup · 4 = 1Cup
· 5 = Water.** *(Until 2026-10-29 this line read "+5 V, Steam, 1Cup, 2Cup,
Water" — the non-positional order the J2 table above warns "swaps the shot
with the clean cycle" if read as positions — re-armed 400 lines below the
warning, on the one line a builder reads with a header in hand.)* Gives real
shot boundaries, flush events, and a true `first_drip_ms`.

### 0d — flowmeter

**TWO FITS HAVE CAUSED AN INVARIANT-1 VIOLATION — 2026-10-03 and 2026-11-13
— read `docs/reference/flowmeter-j4.md`, "E01 incidents", before touching J4.** The second, a branch
plug with `#` on ground, is described there. **The first (2026-10-03):** a tap on
J4 made the machine fault with `E01` while a 2Cup cycle was running;
disconnecting it and power-cycling cleared the fault. **Nothing is known to have been
damaged — the analyser's D1 input has not been re-checked**, and the
leading hypothesis involves ~12 mA through a clamp meant for signal-level
currents. The machine's behaviour changed because of a Phase-0 tap, which
invariant 1 forbids.

**THE DATASHEET IS IN HAND — 2026-10-09.** `932-952x-Bxxx_GB_20V_V04.pdf`,
Digmesa AG, Ipsach. It names our exact variant: **`#932-9525-B` = FHKSC,
Ø 1.00 mm, 0°**. Three of these were read off the physical sensor the same
day (`DIGMESA IPSACH / 932-9525-B / 14/01/20 / 1.0mm`), so the part is
identified by label and by datasheet, not by inference.

That also closes the worn-label mystery: the marking first read as
"DIMASE PSACH" is **DIGMESA IPSACH**.

| | |
|---|---|
| **K-factor** | **2382 pulses/L**, 0.41 g/pulse <!-- fact:digmesa-k-factor 2382 pulses/L --> |
| Flow range | **0.033 – 0.40 L/min** (0.55 – 6.67 ml/s) |
| Pressure | **−1 to +0.3 bar** — a suction-side device |
| Supply | **+3.8 to +20 VDC**, <8 mA |
| Signal | open collector NPN, saturation <0.7 V, load max 20 mA, leakage max 10 µA |
| Output | **square wave, ~50 % duty** |
| Accuracy | ±2.0 %, repetition <±0.25 % |
| Temperature | −10 to +65 °C |
| Mounting | **horizontal, contacts facing up** — confirmed as installed, 2026-10-09 |

**Two hedges this file carried for weeks are resolved by it**: the "+2.8 V"
supply figure was a different Digmesa product, and the "2386 / 2476 / 2436
for 0° / 90° / 180°" note was four separate part numbers rather than one
part's mounting positions. Ours has no suffix, so 0°, so 2382.

**The datasheet also confirms the plumbing** — *"installed between the water
container and the vibratory pump (on the suction side)"* — which closes a
"whether that water passes the flowmeter is unverified" that this file
carried from 2026-10-04.

**Digmesa still say to calibrate**, and invariant 3 already requires it: log
raw pulses, never millilitres.

#### What the J4 counts are is UNRESOLVED

**The whole investigation is in `docs/reference/flowmeter-j4.md`, which is normative
on it.** It is the largest open question in the project and the least
useful thing to carry into a session that is not about it. What follows is
only what changes a decision.

**The counts are ~5× the datasheet and nobody knows why.** Shot 2: 736
pulses bracketed over 33.2 s sampled, 761 for the whole pump run, against a
~150 predicted from the datasheet at an assumed inlet. Two readings fit:

| reading | status |
|---|---|
| **pump electrical noise** | **DEAD.** Refuted at 34× — a pump-on run with no water drawn gave **11** counts where coupling predicts 370 over the same sampled window, and the glitch rate collapsed 25× alongside it. |
| **water, plus OPV recirculation** | **LIVE.** The meter is on the suction side and the relief leg returns upstream of it, so with the OPV open the meter sees throughput rather than delivered volume. |
| **water, plus a constant meter over-count** | **LIVE.** A single 2.483× over-count with ~30 % of inlet reaching the cup reproduces shot 2 exactly, with no relief at all. |

**THE 5× IS NOT MEASURED. It is shot counts divided by an ASSUMED inlet**,
using a 60 %-of-inlet-reaches-the-cup figure that `docs/reference/flowmeter-j4.md`
itself labels an assumption rather than a measurement. Vary that one number and the gap closes. Every
"~5×" in this repo inherits it.

**SO DO EXPERIMENT 0d-i FIRST — WEIGH THE SPLIT.** `inlet = yield + puck
retention + 3-way dump`, three weighings and a subtraction. Until it exists
the 5× is an assumption wearing a decimal point. 0d-ii (raise the OPV, pull
one shot, read the gauge during it) is second. Both are written up in full
in the doc, including the void conditions that make 0d-ii return a false
null if the gauge is not watched.

**The free-flush over-count does not depend on the valve at all** — no
basket, no pressure, nothing relieving, and the meter still read 5915–6508
pulses/L against the datasheet's 2382. **The meter over-counts regardless.**

**THE OPV IS 11 BAR — measured 2026-10-19 with a blind basket, and that is
the FULL-FLOW pressure, not the cracking pressure**, which sits below it
(spring valves typically show 10–25 % override at full flow). So a ~9 bar
shot is **not** cleanly below cracking. It was already 11 bar when the
2026-10-09 shots were measured, so the flow data is comparable across it.

**THE OPV SETTING IS ADJUSTABLE STATE AND NOTHING RECORDS IT.** That puts it
in the same class as `grind_epoch` (invariant 5): a number relative to a
zero point that moves, so **flow data taken either side of an adjustment is
not comparable**. If the schema ever grows a column for machine state, this
belongs in it.

**BOTH EXPERIMENTS NEED THE J4 TAP REFITTED**, which means going back behind
the 2026-10-03 `E01` incident. **It is refitted and live since 2026-11-13** —
after a **second** `E01` the same day, from a J4 branch plug with `#` on the
ground bus; fixed by swapping its contacts (`docs/phase-0-status.md`, top
section). **Meter the board doc's pre-power table before any T-piece touches
the machine, and note that `+` connects to nothing, ever.**

**And before adding any experiment to that list, check whether the operator
already does it every morning.** The repo has asked for "the cheapest thing
that would settle it" three times now — the gauge reading, the GPIO
silkscreen check and the `02.4` power-on string — and all three were already
being done and merely unrecorded.

#### J4 — the connector and its conditioning

**J4 pinout — roles MEASURED 2026-10-04**, with a DC pen meter, at the
window in the 2S T-piece lead, nothing attached:

<!-- fact:j4-conductor-map ground | yellow;;green | 5.0 V, steady through a flush;;black | 0.3 V parked;;continuity beep to J5 pin 1 -->

| Marking | Role | Lead | What was actually read |
|---|---|---|---|
| `T` | **ground** | yellow | continuity beep to J5 pin 1 `VSS`; **no resistance value recorded** |
| `+` | **+5 V** | green | 5.0 V, steady through a flush |
| `#` | **signal** | black | 0.3 V parked, **2.5 V averaged during flow** |

**Position on the connector (plug read 2026-11-24, Lucas): `+` (green) is
the MIDDLE conductor; `#` (black) and `T` (yellow) are the outer ones.**
`docs/phase-0-status.md` said "`T` (middle)" until that day, and the first
T-piece commit of the PCB (`ee2795e`) built from it and tied the machine's
`+` to ground. Positions come
from the physical plug.

The *roles* are measured. The conductor→**marking** mapping is corroborated
but still rests on re-reading the worn label that first read "DIMASE
PSACH"; `T` is anchored independently by the continuity test.

Note: probing the three **board header** pins against the J5 pin 1 pad
first gave **no beep at all**. Unexplained — plausibly the shrouded
`B3B-XH-A` pins or an occupied J5 pad, but that is a hypothesis. **The
T-piece window is where continuity is actually obtainable**, which matters
because the retry plan prefers back-probing.

So J4 carries ground, supply and **one** signal — the Flow-P1/P2 row above
is wrong to claim both reach this connector, and **"quadrature, or two
independent meters?" is closed: neither.** Which MCU pin the signal reaches,
and whether the schematic's second net exists elsewhere or is commoned at
the pin, is **untraced**.

**`#` does NOT reliably idle high.** An open collector at rest is on or off
depending on where the turbine parked; this one parked at 0.3 V, i.e. LOW.
Below 0.7 V is *consistent with* saturation, but a shorted conductor or a
stuck output reads the same — it does not establish health.

**The high level was unknown until 2026-10-04 and is now measured** — see
below. An earlier draft derived it from a duty-cycle figure taken off the
wrong model's datasheet, which left it underdetermined (3.3 V and 5 V both
fitted the single 2.5 V reading). Superseded by direct measurement.

**The J4 `#` node is a 10.04 kΩ pull-up to 5 V against a 147.4 kΩ pull-down**
— both measured unpowered in Ω mode, 2026-10-04. Source impedance **9.4 kΩ**;
`#` swings **0.3 V → 4.69 V**, both measured.

<!-- fact:divider-j4 100 K + 220 K -->
**The ESP32 divider is 100 K + 220 K** (100 K series, 220 K shunt) **→
3.13 V**, fitted since 2026-10-08. **Never 150 K**: it is in the drawer, it looks fine nominally, and
it fails its corner at −45 mV.
<!-- fact:j4-node-disturbance@1 134 mV|2.9 % -->
The chosen divider disturbs the node by **134 mV (2.9 %)**, which leaves the
machine's own reading unambiguously high — and which is the figure hard
invariant 1 cites as the only one of its three whose model is checked by a meter. *(The exact
figures are **133.4 mV** and **2.851 %** — 4.681 V unloaded against
**4.5476 V** loaded, the divider's 320 K sitting across the node's 147.4 K
pull-down. This repo renders them **134 mV** and **2.9 %** everywhere, and
those are the tagged values. A draft of this parenthetical wrote "134 mV is
the exact figure, 4.681 against 4.548" — which subtracts to 133, in the one
sentence telling readers to quote the mV when precision matters.)*

**`docs/reference/taps-and-dividers.md` is normative on the arithmetic** — the four-way
divider comparison, the full tolerance corner, the low side, the over-rail
corner and drift on the machine board's own resistors.

**The `+` conductor's read-only rule is NOT here.** It lives with the
invariants at the top of this file, deliberately, because it has been lost
from this spot three times — each time because it sat in or beside the
conditioning table and the table was rewritten when the divider changed.

**Conditioning, for the other two conductors:**

| Use | Conditioning |
|---|---|
| Analyser at J4 | **8.2 K series alone**, one channel, `#` only, ground to `T` |
| ESP32 at J4 | **100 K + 220 K.** A 10 nF across the shunt is a **candidate, untested** — see the 0d entry; nothing has been fitted and it may raise the glitch count by slowing the edge. It does not threaten invariant 1 (DC blocked, ~30 µA worst transient). **Never 150 K** — it looks fine nominally and fails at −45 mV. |
| At PA8/PA9 instead | **1 K series** — that is the *board* side, after its own conditioning. At J4 it would feed the raw sensor output into a 3.3 V GPIO. |

<!-- fact:divider-j4 100 K + 220 K -->

---

**`E01` is the dose-control fault**, from Ascaso's `MAN.29-V10` alarm table
("Dose control fault" / "Fallo control volumétrico"); `E02` is the probe.

**Calibration against weighed water waits for experiment 0d-i**: a K-factor
fitted to counts whose meaning is unresolved would not transfer from a
flush to a shot. Invariant 3 means the K-factor is never baked in, and
Digmesa's own datasheet recommends calibrating it.

### 0e — temperature

**PATH DONE 2026-10-07** (shot 109); **what the number means is OPEN.** The J5 tap is
wired to the ESP32 and `boiler_temp_start_c` / `machine_timer_s` land in
the database off the machine's own display. Conditioning (as built on the bench): 8.2 K series at
the T-piece — **on the board for the build, from 2026-11-05** — 15 K shunt at the board
(**16.4 K on the perfboard, live on the machine since 2026-11-13**), `ESD4`→GPIO4, `ESD1`→GPIO5, `VSS`
ground direct, `Disp-P4` unterminated.

**The bench rig's 15 K shunt decoded and FAILS its tolerance corner**, and the
specified value — what the perfboard carries — is above, in the display-bus entry — stated once, not twice.
The corner tables are in `docs/reference/taps-and-dividers.md` and
`docs/phase-0-status.md`.

**NEVER 10 nF ON `ESD1`/`ESD4`.** It is a ~70 µs time constant against 36 µs
clock highs — the clock never settles and **the bus stops decoding**, which
presents as a wiring fault rather than a filter error. A 2026-10-09 edit
specified it and was corrected to **~470 pF** the same day. The 470 pF is
still only a **candidate**: the drops it was meant to fix are **not** pump
coupling, their cause is unidentified, and `worst poll gap` is the
discriminator — record it on the next capture before fitting anything.
**`docs/reference/taps-and-dividers.md` is normative on that arithmetic**,
re-sized for the 16.4 K shunt: the source is 5.5 kΩ while the line is driven
and 7.2 kΩ while it is pulled up, both calculated.

**The GPIO4/5 swap signature and what `boiler_temp_start_c` means are both
in the display-bus entry above.** The latter is the open half of this
milestone: the path works, the number's meaning does not follow from it.


### 0f — sit still

30 shots changing nothing, then compute the standard
deviation of shot time and mean flow. That number is the noise floor, the
Phase 3 deadband, and the honest go/no-go on closed-loop control. Do not
skip this to get to the fun part.

**MEASURED 2026-09-28** (`analysis/0f-noise-floor.ipynb`, n=46):
**σ = 0.21 g/s on mean flow (12.2 %)**, σ = 3.43 s on shot time (14.2 %).
Stratify before trusting any re-run — one bean, one grind epoch, one
`detector_version`; pooling detector versions inflates σ for no physical
reason. The figure bundles puck prep with the machine, so it is an upper
bound on what control could fix, not a machine spec.

**THE FIRST SHOT OF A SESSION FLOWS SLOWER — stratify by it too.**
Found 2026-11-20 by `analysis/session_warmup.py` **against the live server**
— not the 2026-09-29 snapshot that "80" means below: on the live server
the 0f stratum held 80 clean shots in 39 sessions, 69 in 32 once sessions opened by any
record that is not a clean shot in the stratum — mostly drips, one
discarded dial-in — are set aside (a session is records at most 60 min
apart; 120 and 240 merge one pair and reach the same conclusion). Mean flow by position:
**1st 1.66 g/s, 2nd 1.80, 3rd 1.89**. Paired within session, later shots
ran faster in 23 of 30 sessions, **+0.15 g/s (~9 %), p ~0.0075**. On those
rows the split explains **12 % of the variance; separating first from
later shots would cut σ by ~6 %** (the script prints both) — real, but a
small part of the spread. **It says nothing about the 0.21 g/s
above**: on that snapshot the script finds no significant effect
(+0.06 g/s, p ~0.39, 17 sessions — weak evidence, not a shown absence).
**It is concentrated after 2026-09-30**: `--split 2026-09-30` gives
+0.07 g/s before, not significant, and +0.27 g/s in 11 of 12 sessions from
that date — but a test of one period against the other gives only
p ~0.05 (~0.067 on the 2026-11-22 re-run), on a split date chosen after looking, so **"it grew" is a
candidate, not a finding**. **Cause unknown** — grinder
first grind and machine warm-up both fit, and first shots also carry 0.2 g
more dose, untested. Separating grinder from machine needs an intervention
(a blank flush before the first shot on some days, a dumped dose on others),
not more of the same data. **The zero-waste test is the warm-up time**: the
machine is switched off between sessions and normally warmed up a couple of
minutes, so first shots after ~2 min on some mornings and after 10 min or
more on others test the machine directly (one blank flush is weaker: a slow
shot after it does not rule the machine out). The dumped dose is the only
direct grinder test, and the operator declined it as wasteful.
**Re-run 2026-11-22 with 0a.7 pooled** (disturbed shots out; one 0a.7 shot
in the pool so far): 67 shots, 32 sessions, later faster in 22 of 28,
**+0.15 g/s, p ~0.01** — the finding stands, a little weaker (was 23 of 30,
p ~0.0075); periods differ now p ~0.067, so "it grew" is weaker still.
**Pooling is not exact**: 0a.7 also keeps a grip out of the yield of
unflagged lift-terminated shots, which moves their mean flow (shot 62:
1.932 → 1.888 g/s); 0a.6 alone and the pool without the four affected
shots give the same answer (+0.153 and +0.158 g/s). Re-check as 0a.7
shots accumulate.

---

## Weighing attribution

The workflow weighs **once**, after grinding — freezer doses are
pre-portioned, so there is no pre-grind weighing. `dose_ground_g` is
measured; `dose_in_g` is usually `bean.portion_target_g`, and
`shot.dose_source` records which.

**Never ask the UI to declare intent before a weighing.** No "arm dose
capture" button. Every required tap before coffee is a tax paid while
holding a portafilter, and it is how logging habits die.

Instead, record every stable reading as an anonymous `weighing` row and
attribute it **retroactively** when a shot closes:

> the last unattributed weighing before this shot started is its dose

Stable event definition:

```
per-sample |delta| <= STEP_MG  (250 mg)   -- Bookoo jitter flips +/-0.1 g
  AND span (max-min) <= RANGE_MG (300 mg) -- over the whole hold
  AND sustained >= STABLE_HOLD_MS (1 s)
  AND weight > MIN_WEIGHT_MG (5 g)
  AND no shot in progress
```

**The 12–24 g plausibility window is applied at ATTRIBUTION, not here** —
the schema wants everything the scale actually saw.

**This block said "`|dw/dt| < 0.05 g/s` sustained ≥ 1.5 s" and listed the
plausibility window as part of the stable test, until 2026-10-27.** Both
were stale against `firmware/src/detector.h`, which is normative. The
step-plus-span rule replaced the flow-window one because a cup landing
should cost no settle window: the old rule needed 2.2 s and Lucas's dose
cup sits for ~2.0 s, so shot 20's dose was missed by 0.2 s.

Re-placing or nudging the cup yields several events — the last wins,
earlier ones stay with `superseded = 1`. Keep them: when a dose looks
wrong you want to see what the scale actually saw.

**A fragment hands the dose on (server, 2026-12-03).** The lever press
can jolt the scale into a ~5 g record, and a shot can be split during
pre-infusion; either way the small record took the dose. When a doseless
shot with a lever-A press arrives, a record under 15 g that holds a
measured dose gives it to the shot and is excluded as a fragment, if it
is **a knock** (stopped within 3 s, started 7 s before to 2 s after the
press) or **a split piece** (same lever, same press within 2 s). A split
remainder keeps the dose but is excluded too: its yield misses the piece.
Both records need device time, and only an untouched fragment moves: one
saved on Capture (every save posts a tasting) or typed on is left alone
(one only discarded there still moves: Discard posts no tasting).
`reclaimDoseFromFragment()` in `store.go` is normative, with the evidence.
Not covered: a shot that uploads before its fragment, and a weighing that
arrives after its fragment.

This works identically with one scale or two, so `role_hint` on a scale
is a hint and never a requirement. A flat battery must degrade the data,
not break the workflow.

**Show the inferred dose on the capture screen with a stepper to correct
it.** Not a required input — a correctable default. That's how you get
zero-friction and correctness at once. A user correction sets
`shot.dose_source = 'manual'`; nothing writes `weighing.attributed_by =
'user'`.

---

## Shot detection (0a, scale only)

State machine `IDLE → ARMED → POURING → SETTLING → DONE`:

- **ARMED** — **stable at ANY value for 1 s.** `ARM_BAND_MG` (0.5 g) is a
  **flatness** band measured against the current reading, not a band around
  zero: the mean over that second becomes the baseline the curve is measured
  against, because a tare is just a baseline the scale applied for you. The
  un-tared cup-swap workflow depends on this.

  **This line said "weight within ±0.5 g of zero (i.e. tared with the cup
  on)" until 2026-10-12**, which is stale against detector 0a.6 — and it was
  load-bearing: it is where the false premise came from that wrongly withdrew
  a real invariant-2 finding in `main.cpp`. An un-tared cup of any mass can be
  ARMED, so a 5 g-threshold weighing episode CAN complete in that state.
- **POURING** — `dw/dt > 0.3 g/s` sustained 300 ms. Backdate `t=0` to the
  crossing.
- **stop** — **the weight is FLAT: ≤ `STOP_DELTA_MG` (0.3 g) net over the
  last `STOP_WINDOW_MS` (2 s)**, and only checked once the shot has
  substance (`running_max ≥ REJECT_MIN_MG`, 5 g) so a pre-infusion soak is
  not a stop. **On that path `stop_ms` is where the window OPENED, not where
  it closed** — `detector.cpp` hands the ring entry from `t − STOP_WINDOW_MS`
  to `enterSettling()`, so the recorded stop is backdated ~2 s from the
  sample that confirmed it (*"the plateau began at `t_then`; that's the
  stop"*), and `yield_at_stop_g` is read at that same instant.

  **THE BACKDATING IS NOT UNIVERSAL — two other paths finalize a shot and
  neither backdates.** `firmware/src/detector.h` is normative; the live
  conclusion is that a query cannot assume the ~2 s:

  | path | `stop_ms` | `yield_at_stop_g` |
  |---|---|---|
  | flat stop — the normal one | backdated `STOP_WINDOW_MS` | the weight at that instant |
  | `truncated = 1` (`MAX_SHOT_MS`, 60 s) | the confirming sample, **not** backdated | that same instant |
  | **cup lifted during the pour** (`finalizeLifted`) | the last retained sample | `running_max`, which may be earlier |
  | **cup lifted while settling**, from 0a.8 (`finishLiftedSettling`) | row 1's or row 2's, kept | row 1's or row 2's, kept |

  <!-- fact:stop-ms-backdating backdated STOP_WINDOW_MS -->
  <!-- fact:stop-ms-row-mapping | flat stop — the normal one | backdated `STOP_WINDOW_MS` | the weight at that instant |;;| `truncated = 1` (`MAX_SHOT_MS`, 60 s) | the confirming sample, **not** backdated | that same instant |;;| **cup lifted during the pour** (`finalizeLifted`) | the last retained sample | `running_max`, which may be earlier |;;| **cup lifted while settling**, from 0a.8 (`finishLiftedSettling`) | row 1's or row 2's, kept | row 1's or row 2's, kept | -->

  **FROM DETECTOR 0a.8 (firmware 0.16.0, 2026-11-23) A LIFT WHILE SETTLING
  KEEPS THE STOP** (row 4): it only ends settling early, `yield_final_g` is
  the peak and `settle_offset_g` the drips the peak followed before the
  lift — no longer 0, but **not a lower bound on a full settle**: the peak
  follows any reading under 0.5 g above it, so jitter and the start of a
  grip can read a few tenths high, and it covers only the time settled. After a
  forced stop it is 0 (nothing settled; `final − at_stop` does not hold
  there). Like the pour, settling now takes a lift only after a drop held
  `LIFT_HOLD_MS` (2 s), so one dropped sample — a bump, a reconnect's 0 g —
  no longer ends it; and because a hold needs time, **`loop()` calls
  `ShotDetector::tick()`**, which ends a shot on the clock once the yield
  scale has been quiet for 3 s (the scale manager's own `STALE_MS`, so a
  routine BLE gap never counts): a pending lift past its hold, a settle
  past its window, or a pour 65 s on — when the shot would have
  force-stopped and settled by now, so a reconnect mid-pour cannot split
  it. A quiet pour under 5 g is a reject; **any other quiet pour is
  spooled as a FAULT**, which the server excludes as `'fault: yield scale
  lost mid-pour'` but which keeps its dose — un-exclude a good one by hand
  (the serial log and the PWA say so when one happens).
  **It is not classified further, on purpose**: the second before the
  scale vanished cannot tell jitter, drips, a lift and a reconnect's 0 g
  apart, and the rules tried (a pending drop as a lift, a flat tail as a
  stop) each misfiled the neighbouring case across four review rounds on
  2026-11-23. A short pending drop is trimmed off the curve. Without it a scale switched
  off with the cup, or one whose battery died mid-pour, held the shot open
  and blocked every spool write (invariant 6). `tick()` is never gated.
  **What waits is the spool write:** a finished shot — any path, the forced
  stop included — is copied into one of two PSRAM hold slots (samples and
  machine context as they stood) and written by `serviceHeldShots()`, which
  runs after the machine polls: **in the same `loop()` pass if the machine
  is quiet** (the `IDLE`/`ARMED` + `!machineBusy()` test that gates
  weighings), else at the first quiet pass, oldest first. Deciding at
  completion read the previous pass's switches, since completions happen in
  the sample drain before the polls. Past 5 min with the detector IDLE, or
  30 min with it ARMED (ARMED with a busy guard may be a running pump, but
  a cup left on the scale keeps it ARMED most of the day), a held shot is
  written regardless, so a stuck guard cannot keep it for ever; with both
  slots full the oldest goes at once. A slot is freed only when its write
  succeeded; a failed one is retried every 30 s and logged once
  (`handleShotComplete()`, invariants 2 and 6). Until 0.16.0 a flush
  started in the 5 s settle window got a flash write mid-pump. A held shot
  is lost if the board loses power before it is written; `reboot` writes
  them first and refuses while any is still held (`reboot force` loses
  them).
  `replay` ticks too and skips
  the dose scale's lines, so it reproduces the quiet-scale endings a
  capture shows — not one the board made on its own clock (a stalled
  `loop()` overflowing the sample queue). The forced stop at
  60 s waits while a drop is pending, so a lift across it is an ordinary
  pour lift rather than a stop taken mid-dip. Found on shot 212: stored 30.5 s
  for a stop at ~25.3 s (replayed through 0a.8: 25.0 s).

  **NO FIELD FLAGS A LIFT, ON ANY VERSION — `v_shot_end` (migration 016)
  DERIVES IT** from the samples: a settle that ran its course ends ≥ 7 s
  after `stop_ms` (≥ 5 s after a forced stop, `stop_ms` ≥ 60000), capped
  below the `t_ms` ceiling of 65535, and a lift sooner. It judges only
  detectors 0a.5–0a.9 (0a.9 from migration 017; anything else is NULL). It reads 1 on an 0a.8
  curve the quiet-scale tick ended -- a pour 65 s on (a reject or a
  scale-lost fault), or a settle, including one that then closed on time
  with a full settle's yield (shot 214) -- except near the `t_ms` ceiling;
  the migration lists that and its other misses. Use it rather than
  `settle_offset_g = 0`, which a 0a.8 lift no longer reads.

  **The next two paragraphs are about records from 0a.7 and earlier**,
  which are stored as they were — most of the archive. What follows them
  (the denominators, shot 37, the sub-5 g abort, which still assigns none
  of these fields) holds on 0a.8 too, and so does row 3: a lift during the
  pour is unchanged.

  **UP TO 0a.7 THE ROWS ARE NOT MUTUALLY EXCLUSIVE.** `finalizeLifted()` never clears
  `res.truncated`, so a shot force-stopped at 60 s and *then* lifted during
  settling reads `truncated = 1` with lift-derived values. **A query that
  branches on `truncated` alone picks row 2 and gets row 3.** (From 0a.8
  that shot takes row 4 and keeps row 2's values.)

  **UP TO 0a.7 THE LIFT PATH IS NOT AN EDGE CASE AND NOTHING FLAGS IT.** A lift during
  SETTLING — stop the shot, pick the cup up — *overwrites* the backdated
  `stop_ms` that `enterSettling()` had already stored correctly. That check
  runs before the settle window expires, so the lift lands as late as the
  confirming sample + `SETTLE_MS` — and because the value it overwrites was
  that sample − `STOP_WINDOW_MS`, **`stop_ms` ends up to
  `STOP_WINDOW_MS + SETTLE_MS`, ~7 s, after the real stop, not 5 s.** <!-- fact:stop-ms-lift-bound@1 STOP_WINDOW_MS + SETTLE_MS|~7 s -->
  (Off the `truncated` entry there is no backdating to undo, so that one
  really is bounded by `SETTLE_MS`.) It also zeroes `settle_offset_g`.
  `valid`/`fault`/`truncated` read exactly as a normal stop;
  `settle_offset_g = 0` is the nearest field tell
  and a flat stop can hit 0 by coincidence. **`analysis/overshoot.py`
  records seven lift-terminated shots**, found by the curve's tail rather
  than the field (≥ 4 s until 2026-11-23; now `v_shot_end`'s test, which
  separates the same 0a.6 shots and is what keeps a 0a.8 lift out).

  **THAT SEVEN HAS NO ARCHIVE-WIDE DENOMINATOR, AND THIS FILE GAVE IT ONE
  UNTIL 2026-10-27.** It read *"seven of the first 46 logged shots"* and
  turned that into *"~15 % of the archive"*. Both are wrong. There is no
  chronological "first 46", and **46 is not the archive**: it is what
  survives five filters (`yield ≥ 15 g`, `excluded = 0`, one bean, one dial,
  one `detector_version`), and `overshoot.py` drops ids 25, 26 and 37 — net
  effect shot 37, since 25/26 are already `excluded` — so **the set it counts
  seven out of is 45**: 45 − 7 = 38, the `n=38` its own docstring reports.

  **"THE ARCHIVE" IS TWO DIFFERENT NUMBERS AND THE SCOPE IS THE WHOLE
  POINT.** **80 is the 2026-09-29 ANALYSIS SNAPSHOT** — measured, and
  `server/migrations/009_unwrite_unconfirmed_recipe.sql` already says it in
  as many words: *"VERIFIED ON 80 ROWS, RUNS AGAINST MORE. The snapshot is
  2026-09-29"*. **Production is larger and was counted at 137**
  (`docs/phase-0-status.md`, 2026-10-13, `user_version = 8`, counted twice —
  live and in an `integrity_check ok` backup). **009 also carries a
  production ESTIMATE that the count supersedes** — *"production is at 8
  with ~30 more shots"*, i.e. ~110, written the day before the 137 was
  counted. Take the count, not the estimate.

  Neither `v_shot` definition **filters**, so neither drops a shot — but
  only `005`'s picks a single tasting, and `001`'s `LEFT JOIN tasting`
  multiplies a twice-tasted shot into two rows, which is why `005` exists.
  The snapshot ran at `user_version 6`, so `005` was in force and its
  `SELECT * FROM v_shot` is one row per shot. 80 → 137 is growth, not view
  scope.

  **Both numbers are MEASURED; what was wrong was stating one of them
  unscoped.** Five files outside this one state a total —
  `analysis/0f-noise-floor.ipynb`, `009_unwrite_unconfirmed_recipe.sql`
  (twice), `server/internal/store/store.go` and `web/src/Capture.jsx`, all
  **80 for the snapshot**; and `docs/phase-0-status.md`, which states
  **137** at **three** sites (the live count, its backup copy, and the
  post-migration simulation) and **78** once. That 78 is a transcription
  slip, not a
  rival count: every other figure in its paragraph (σ 0.21 / 3.43,
  12.2 % / 14.2 %, n=46, corr +0.13) matches the notebook's 80-shot run
  exactly. **A different 80 appears from 2026-11-20**: `analysis/session_warmup.py`
  and the 0f paragraph count 80 clean shots in one stratum **on the live
  server**, not the snapshot, and both say so where they state it. *(Two drafts of this sentence miscounted: "six files", copied
  from a review without recounting, and "137 twice" when the commit message
  that shipped it had already said three. Both in the paragraph about not
  copying denominators — which is the argument for `grep` over any prose
  census, this one included.)*

  **Two drafts of this passage got it wrong in the same way**, which is why
  the scope is stated before the number now. The first called it a two-way
  standoff, having missed `store.go`. The second said *"the archive is 80"*
  and *"nobody has recounted it"* — missing three more sites, including the
  137 **in a file that same commit edited**, and contradicted by `009`'s
  recount of 80 and status.md's recount of 137. A commit correcting an
  under-surveyed denominator under-surveyed it twice.

  The lift **rate** is unknown against either number, and 7/45 does not
  approximate it: the filter strips low-yield and `excluded` shots, which
  are the ones most likely to BE lifts — `finalizeLifted()` sets
  `valid = running_max >= REJECT_MIN_MG`, so a sub-5 g lift becomes
  `excluded = 1` and `CLEAN` drops it by rule.

  **It was a `check-facts` fact for one commit on 2026-10-27**, which froze
  the wrong denominator into CI, and the tag was **withdrawn rather than
  corrected**. Note what is and is not defensible: **45 is** — it is
  reproducible from the notebook funnel plus `CLEAN`, and 45 − 7 = 38
  matches the docstring. What is not is the **rate**, which is the only
  thing worth pinning, so no tag was re-added. A correct future tag would
  pin "seven over the 45 rows `overshoot.py` admits" and claim nothing
  about the archive.

  **Shot 37 is not on this path** either way: its decline never crossed
  `LIFT_DROP_MG`, so `finalizeLifted()` never ran for it — and the query
  removes it by id regardless.
  So "subtract 2 s" is right for the common case and wrong on **every**
  lift, at a rate this repo cannot state.

  **A FOURTH PATH ASSIGNS NONE OF THESE FIELDS**, so it is not in the table
  and `settle_offset = final − at_stop` does not hold there: the sub-5 g
  flat abort (in `feed()`'s POURING case) leaves `stop_ms`, `yield_at_stop_g`
  and `settle_offset_g` at zero while `yield_final_g` is `running_max`. It
  is spooled and ingested like any other record and `store.go` marks it
  `excluded = 1` — **but neither `v_shot` definition filters on `excluded`**
  (`v_dialin` does), so a query must do it, as `analysis/overshoot.py` does.

  **This line said "`dw/dt < 0.1 g/s` for 1.5 s" until 2026-10-27, and
  `firmware/src/detector.h` had already rejected that rule in writing.**
  The Bookoo's ±0.1 g jitter reads as ±0.2–0.8 g/s across the 700 ms flow
  window while the cup sits dead still, so an instantaneous-flow stop
  almost never confirmed — shot 19, 2026-09-04: 13 s of flat weight and
  stop never fired. A 2 s net delta averages the jitter out. **The header
  is normative and carries the evidence**; this file carried the rule the
  code was written to replace, which is the worst place for it, because
  CLAUDE.md is auto-loaded and `detector.h` is not.

  **That rewrite then got `stop_ms` backwards in the same breath — it said
  "where that window closed" — and a pre-push review caught it the same
  day.** Worth recording because it is the over-correction this repo's
  retraction convention exists to catch: the sentence being replaced
  (*"`stop_ms` = when it first dropped below"*) was describing the right
  *instant* under the wrong *rule*, and rewriting the rule moved a correct
  detail to an incorrect one. **`detector.h`'s own field comment was stale
  too** — *"t of first sample below the stop threshold"*, left over from
  the withdrawn `dw/dt` rule, when there is no stop threshold any more. So
  "the header is normative" was true of the rule and not of that line.
  Both corrected 2026-10-27.

  **AND THAT CORRECTION OVER-REACHED IN ITS TURN — a second pre-push review
  caught it the same day.** It asserted the backdating, and the "same
  instant" pairing, unconditionally and in all three sites at once, when
  only the flat-stop path does either; the exceptions above were already
  sitting in `detector.cpp` and in this repo's own shot archive. Twice in
  one day the same sentence went from a wrong statement to a confident one
  that was wrong somewhere else — which is the argument for reading
  `detector.cpp` rather than whichever sentence most recently replaced it.

  **AND A THIRD REVIEW, THE SAME DAY AGAIN, FOUND FOUR THINGS WRONG WITH
  THAT FIX.** It put the SETTLING overwrite at `SETTLE_MS` when it is
  `STOP_WINDOW_MS + SETTLE_MS` — **understating it by exactly the 2 s the
  paragraph exists to explain** — described `finalizeLifted()` with only
  its POURING call site's hold-and-trim, presented `truncated` as exclusive
  of the lift path, and called the `settle_offset` identity universal.
  Three rounds on one sentence, and each round was right about the thing it
  replaced and wrong about something adjacent to it.
- **NO STOP WHILE THE PUMP RUNS — detector 0a.9, firmware 0.17.0
  (2026-12-03).** `firmware/src/detector.h` (`PumpRun`) is normative. Each
  pass, `main.cpp` hands the detector the machine timer's run as the
  tracker last read it — its start, its last rise, its last decoded display frame
  (`MachineContextTracker::runFacts()`, `DisplayBus::reading()`) — and every sample is
  judged against its own time. A pour whose flow crossing came at least
  `PUMP_LEAD_MIN_MS` (1 s) after the run started is **held** while that
  run runs: no flat stop, no sub-5 g abort, and no lift while the weight is
  at least half its peak. The pump counts as stopped 1.5 s after the last
  rise, and only once 1 s of display frames from after that has been
  decoded with no rise, so neither a stalled `loop()` nor dropped frames
  read as pump-off — **up to 2 s**: a display silent for over 2 s falls
  back to 0a.8, and so does a `loop()` stalled that long (the display ring
  keeps ~80 ms of the oldest edges), which releases the hold for the rest
  of the shot, so it can split as on 0a.8. Accepted as rare.
  **The price: an ordinary shot's flat stop is stored up to ~0.7 s after
  pump-off** (0.70 s in `firmware/test/host/pump_run_test.cpp`, which runs
  real frames through the real tracker and `makePumpRun()`,
  `firmware/src/pump_run.h`). The hold lets go **for good** at
  pump-off, when another run counts (a flush), at `MAX_SHOT_MS`, or when
  the curve rises like a placement (a cup set down); the ordinary rules
  then apply to what has accumulated. A held drop starts no lift: a lift
  counts from when the hold lets go and is trimmed back no further, so
  what poured under the hold stays in the record — **known gap, not
  handled:** a drop still there when the hold lets go ends the shot as a
  lift with the peak, jump included, as its yield, though the cup never
  left, and a `stop_ms` ~2.6 s after pump-off, which can push the PWA's
  3 s timer-under-`p` window (`web/src/shotTime.js`) into rejecting the
  right timer (it needs the sink to outlast the pump); a flat stop is not
  taken before the hold lets go either. A lift, swap or tare
  (below half the peak) ends the shot as on 0a.8.
  **A hold that prevented an ending sets `disturbed`** — a flat stop, a
  sub-5 g abort or a lift, at a sample where the timer was visibly counting
  (one inside a frame gap or the 1.5 s bridge is not flagged) — because the merged
  shot keeps the jump and sink in its curve, with t0 at the jump, so its
  `mean_flow_gps` (about half the pour's) and `first_drip_ms` are not the
  pour's. A choked shot that sits flat while the pump runs is flagged too.
  **Why:** shots 228/229 and 242/243 (and probably 201) — ~8 s into a 2Cup
  brew the cup weight jumped 12–16 g at ~10 g/s and sank 2–5 g, never below
  6.9 g; the sink read as a flat stop or a lift, and the real pour became a
  second record under the same press (the server's fragment rule,
  *Weighing attribution*, repairs the dose on those, not the curve).
  **Why the lead, from the run's own start:** a knock — the lever press
  jolting the scale (232, 257) — crosses as the run starts; held, its
  ~5 g would land in the shot's yield, so it ends as on 0a.8. **The display
  timer counts straight through the pre-infusion pause** (operator,
  2026-12-05) — the pump stops, the timer does not — so the hold follows
  the TIMER: "pump" and "pump-off" in this entry mean the timer's run, and
  a held pour stays held across the pause. That reaches the ~8 s jump,
  about where the resume falls at Pr = 5 s (shot 179) — an inference, since
  228/242 recorded no Pr — except on a pour that crossed within the 1 s
  lead, or on a stale display. **Falls back
  to 0a.8** with the display tap off or stale and on a hot-water draw (not
  timed). What the jump is (a hand, the cup shifting, a gush) is unknown.
  `replay` does not set `PumpRun`, so it replays 0a.8's endings.
- **SETTLING** — keep sampling 5 s more → `yield_final_g`.
  `settle_offset_g = final − at_stop`. **Not on a disturbed settle**
  (0a.7, the **disturbed** entry below): there `yield_final_g` is the peak
  frozen when something landed, without the drips after it.
- **reject** — final yield < 5 g (a drip or a knock, not a shot)
- **placement** — the curve rose >20 g ABOVE ITS EARLIER PEAK within 1 s:
  a cup set down, not espresso (the steepest of 75 real shots rose 7.7 g in
  1 s). Measured against the earlier peak, not the window's low, so a real
  shot recovering from a dip — a lift, a bump, the 0 g sample a cup-scale
  reconnect injects — is not flagged. For 1 s after a gap in the samples
  (a scale reconnect) nothing is judged, because the rise across the gap is
  unknown; a placement there goes unflagged. **No record excluded at ingest
  — placement, reject or fault — takes a dose** (`store.go`); a knock must
  not take the real shot's. The one exception is 0a.8's scale-lost fault
  (the `fault` bullet below), and not when it is also a placement. (A
  split remainder, excluded after ingest by the fragment rule under
  *Weighing attribution*, keeps its dose too.)
  Kept, flagged (`SPOOL_FLAG_PLACEMENT`, firmware 0.11.1) and excluded at
  ingest. Added after shot 180 (2026-11-15): a cup put back on an un-tared
  scale landed slowly enough, 3–4 g per sample, to pass the per-sample
  step guard into POURING.
- **fault** — up to 0a.3, weight drops > 5 g mid-pour (cup removed); from
  0a.4 a lift ends the shot instead and nothing set it. **From 0a.8 it
  means the yield scale went quiet mid-pour** (`tick()`, 65 s on, 5 g or
  more): spooled at the peak, excluded at ingest as
  `'fault: yield scale lost mid-pour'`, and — unlike every other ingest
  exclusion — it keeps its dose: the coffee was used
- **disturbed** (detector **0a.7**, firmware 0.14.0) — something set on
  the scale once the shot has 5 g. **What it does depends on when:**
  - **while settling after a confirmed stop** (2 s flat, so the true weight
    is the peak plus drips): the peak follows a reading only when it is
    **less than 0.5 g above the peak** (`DRIP_STEP_MG`), so nothing whose
    first reading lands 0.5 g or more above it joins it, and the weight
    ending up **more than 5 g above it, in one step or several**, is an
    object (something that *creeps* on in steps under 0.5 g is followed
    like drips — see the limits). That
    **freezes the peak for the rest of settling**: a lift or the end of
    settling reads it, so the object — wobbling, pressed and released,
    partly left behind — stays out of the yield, and the placement scan
    stops where it landed, so a portafilter set down does not exclude the
    shot. Never unfrozen (a draft that did let a pressing hand pass for
    drips); the drips after the landing are lost;
  - **during the pour, and after a forced stop at 60 s** (the pour may
    still run): **flagged only**, when one sample lands more than 5 g above
    the peak **and** rose faster than 10 g/s (`MAX_POUR_MGPS`; the steepest
    real shot rose 7.7 g in 1 s), not within 1 s after a sample gap longer
    than 1 s. The
    yield logic is 0a.6's, so a jump mid-pour can still reach the yield or
    the mean-flow window. Taking an object out under a moving weight was
    built twice on 2026-11-21 and both reviews broke it. **Distrust the
    yield and `mean_flow_gps` of a disturbed shot** unless its curve shows
    the jump after the stop.

  Kept and flagged (`SPOOL_FLAG_DISTURBED` 0x80, `shot.disturbed`,
  migration 013 — NULL before 0a.7). **From 0a.9 it is also set when the
  pump hold prevented an ending** (the entry above), with nothing set on
  the scale. **The flag alone never excludes**; a
  disturbed record that is also a placement (more than 20 g above its
  earlier peak within 1 s, during the pour or after a forced stop) is
  still excluded as one.
  **Up to 0a.6 an object set down while settling entered the peak and the
  yield** — at the end of settling, or at a lift: shot 205 (2026-11-21)
  stored 37.8 g as 49.41 g, shot 81 37.4 as 43.5 — both excluded by hand
  that day (200/201 the day before). **Replaying every stored shot through 0a.7**
  flags 17 records — 16 already excluded, plus shot 65, excluded the same
  day — and changes ten yields (12, 17, 62, 65, 81, 106, 167, 192, 197,
  205); every one of the clean shots among them moves toward the flat
  weight before the end, and 205 replays as 37.9 g (flat 37.8). **It also found
  a bias nobody had seen: picking the cup up presses it down first.** Shots
  62, 65, 192 and 197 sit flat, then rise 0.7–7.6 g in the last one or two
  samples before the lift, and 0a.6 stored that press as the yield (62:
  41.0 g for a flat 37.4; 65: 31.6 for 23.9). 0a.7's drip band keeps it
  out. **Stored lift-terminated yields from 0a.6 can read high** by the
  grip; nothing marks which. **Known limits, while settling:** an object
  under 5 g is not flagged and the end of settling counts it (a lift does
  not, if its first reading lands 0.5 g or more above the peak); anything
  that **creeps on in steps under 0.5 g** (a hand leaning in at ~3 g/s) is
  followed into the peak like drips, unflagged — it cannot be told from a
  resumed pour; and **if the pour resumes after a confirmed stop**, the
  peak stops following it for good at the first step of 0.5 g or more
  (flow × sample interval: one 240 ms BLE gap at 2.5 g/s is enough, and
  the SHOT_205 curve has gaps like that every second or two) and freezes
  it low, flagged — main took the last weight. **During the pour,** an object that creeps on or lands in steps of
  5 g or less is not seen; and in 0a.7 **the lift paths are unchanged** —
  a lift during settling still overwrites `stop_ms`, which 0a.8 fixed (the
  table above, row 4). **0a.7 is its own stratum unless a script says otherwise**:
  `analysis/overshoot.py` and the 0f notebook filter on
  `detector_version = '0a.6'`; `analysis/session_warmup.py` pools 0a.6 and
  0a.7 from 2026-11-22, and 0a.8 from 2026-11-23 for mean flow (the same
  except after a dip that recovered while settling, or a scale gone quiet
  while settling, where 0a.8 reads the last weight and 0a.7 the peak —
  rare, re-check as 0a.8 shots accumulate; a pour whose scale was lost is
  a fault on 0a.8 and excluded, where 0a.7 stored a shot; **not 0a.9**
  yet — its merged split shots read a wrong mean flow and are flagged
  `disturbed`, except one held inside a display frame gap — the hold
  entry above) — but **not for shot time**: `total_s` is `stop_ms / 1000`, which 0a.8 stores
  up to ~7 s earlier on a lift while settling, so it pairs `total_s` only
  within sessions on one side of 0a.8 and tabulates it for 0a.6/0a.7
  only — and leaves disturbed shots out — not because the
  two compute mean flow identically (a grip kept out of an unflagged
  lift-terminated yield moves it), but because the result does not move
  either way; its docstring has the check. **Deploy the server before flashing 0.14.0**: the format
  is unchanged, so an older server accepts the record and silently drops
  the bit.

Flow rate: central difference over a 700 ms window. `mean_flow_gps` over
from 5 g out to 80 % of final, skipping the first-drop lag.

`first_drip_ms` was **null until firmware 0.10.0** — without switch sensing
there was no pump-start reference. **From 0.10.0 (spool v3) it is the lead
of the lever press that started the pump over the detector's t=0**, and
`switch_direction` records lever A's direction ('up' = 1Cup, 'down' = 2Cup;
NULL for a hot-water draw), with the raw byte in `pump_line`. The press is
chosen **at pour start** — the latest witnessed pump press at or before
t=0, within 60 s — so presses during the shot cannot displace it; if none
was confirmed yet (a drip within ~300 ms of the press), the shot's
completion looks once more.
**`stop_ms` still counts from first drip, not from pump-on**, so in
`v_shot` (migration 010) `pour_s` = `stop_ms` where the press was seen
(NULL otherwise, so `pour_s IS NOT NULL` still means "switch-sensed"),
`total_s` is unchanged, and the new `pump_to_stop_s` = `first_drip_ms +
stop_ms`. *(001 and 005 defined `pour_s` as `stop_ms - first_drip_ms`,
which assumed a pump-on time base that never existed and was harmless only
while `first_drip_ms` was always NULL.)* **Known limits**
(`machine_context.h`, `resolvePump()`): a start press missed by the
poller's debounce gets an earlier flush's stop press within 60 s instead; a
manual stop-and-restart before first drip attributes the restart; and t=0
is the scale sample's BLE arrival, so the lead includes an unmeasured
~100–200 ms of link delay.

`settle_offset_g` matters more than it looks: today you stop the shot by
hand when the scale reads target, so the overshoot distribution *is* the
calibration data Phase 1 needs. Phase 0 measures it before any wire is cut.

---

## On-flash format

Packed binary, never JSON — same data as JSON is 20 KB instead of 3.5 KB
and slower to write.

```c
typedef struct __attribute__((packed)) {
  uint16_t t_ms;         // offset from shot start
  int32_t  weight_mg;    // signed; tare drift goes negative
  uint16_t inlet_pulses; // cumulative
  int16_t  temp_dc;      // decidegrees C; INT16_MIN = no reading
} sample_t;              // 10 bytes
```

**Header format v2** (2026-10-03) added three machine-sourced facts, the
first data in this system that neither a scale measured nor a human typed:
`boiler_temp_start_dc`, `machine_timer_dl`, and a `SETPOINT_TOUCHED` flag
bit. Header 109 → 113 bytes. **Header format v3** (firmware 0.10.0,
2026-11-14) added `pump_line` and `pump_lead_ms` after `machine_timer_dl`,
113 → 118 bytes. **Header format v4** (firmware 0.11.0, 2026-11-15) added
the flowmeter pulse train from that press to pour confirmation (where
`inlet_pulses` starts, so the two meet): `pre_pulse_total`, a completeness
flag and a count in the header (118 → 123 bytes), and up to 256 offsets in
ms after the press as a **tail after the samples**, padded with 0xFFFF to a
multiple of 10 bytes so every format still ends on a 10-byte boundary after
its header. *(A fixed 512-byte array in the header was tried first; it
would have pushed every weighing record out of LittleFS's inline storage.)*
The server stores the offsets raw in `shot_pre_pulse` (migration 011), with
`shot.pre_pulse_total` NULL for "not captured" — only for a record that
claims a live flow tap. **Header format v5** (firmware 0.12.0) added
`setpoint_dc` after the pulse block (123 → 125 bytes): the brew setpoint
last dialled in on the front panel — a value that BLINKED as `SETPOINT`
twice in a row, 80–130 °C, as it stood at pour start; kept across shots,
forgotten on a reboot or when the display tap is switched, and not stamped
while the display is not decoding (`machine_context.h`). An edit under
way — two blinks in a row that differ from it and from each other, or the
pump's timer cutting off a different blink (the lever pressed mid-edit) —
makes the setpoint unknown until the next confirmed edit, and marks the
NEXT shot with `SETPOINT_PENDING` (bit 6, its own — not `SETPOINT_TOUCHED`,
which would also stop the pre-infusion carry). The server stores no brew
temperature on that shot and carries none across it
(`shot.setpoint_pending`), so later shots get what was typed on it or on
a later shot, or nothing. The timer rule needs two TIMER frames in a row
and judges the value that blinked, not the steady tail after a confirmed
edit. **Known limits:** a lone different blink ended by an ordinary
temperature frame is ignored (it is how a misread looks); a lever pressed
before the new value has shown as `SETPOINT` once (~1 s after the last
press — an edit's first two blinks decode as TEMPERATURE) still gets the
old value stamped as `'display'`, on that shot and later ones until the
next edit, and so does one pressed while a re-edit's first new value
shows during the confirmed value's own blinking, or with one misdecoded
frame between the pump's first two TIMER frames (the decoded button bits
would settle both); pending survives a tap switch but not a reboot; an edit made
while the bus was unplugged but `display` stayed on is not seen (forgetting on a quiet bus would also
forget at every machine power-off); a re-derived run does not reach shots
that already carried the old value; and a run no `Pr` matches empties
pre-infusion on that shot only, so the next shot carries the earlier value
across it. The server stores the confirmed setpoint as `brew_temp_c` with `brew_temp_source = 'display'`, and measures the
pump-on run from the pulse train into `preinfusion_run_s`
(`server/internal/store/preinfusion.go`: the dense run before the first
≥ 1 s pause, its coasting tail stripped — shot 179 at Pr = 5 s measures
5.1 s), with `preinfusion_s` the whole-second `Pr` it corresponds to
(`'flow'`). Anything copied from an earlier shot is `'carried'`, anything
typed or cleared `'user'` (migration 012). **A shot that recorded an edit
is not a carry source** unless a human typed its value: its display value
and run predate the edit. The run is re-derived at every server start. **Header format v6** (firmware 0.15.0, 2026-11-22) added, after
`setpoint_dc`, `machine_on_ms`, `machine_on_flags` and `pump_idle_ms`
(125 → 134 bytes): how long the machine had been on (from its first counted
display frame, see below), and the pump idle, at this shot's pump press — for the first-shot warm-up question (0f). On-time
comes from the display bus: after power-on it is frame-silent until +4.1 s
(init burst, then `U2.4` on the glass), while a running machine sends a
frame every 34 to 41 ms. So the first display activity (any frame of a
recognised length) after ≥ 0.5 s of whole capture, judged on the frame's
own timestamp, is a power-up — including
board and machine on one switched strip, where the board misses the burst
(operator, 2026-11-22; firmware 0.15.1 switches the tap on first thing in
`setup()` and logs the silence it saw) — and a later frame after > 10 s of
watched silence is a power cycle; flag bit 0 marks a lower bound when
frames came sooner. Silence counts only from when capture was whole — the
tap's enable, or the drain that emptied the display ring after its latest
drop — so a drop during the init burst does not hide the silence after it,
and a frame drained from a full ring is not taken for the first; setup()
drains the ring, and the boot log line reports the whole-capture silence it
judged. **Stored raw**
(invariant 3): from the first counted frame, so the machine had been on
**~4.1 s longer** (±0.1 s on the first-frame path; a later power cycle is
stamped at poll time, so a loop stall across it shortens it unflagged) — add it in analysis;
0.15.0 and 0.15.1 values are on the same footing. A running bus that drops
frames for ≥ 0.5 s right at watch start would read as a power-up (such
dropouts are known, their cause is not). Idle time is the
gap to the last flowmeter pulse before the press, so it needs the flow tap.
Stored as `machine_on_s`, `machine_on_lower_bound` and the long-empty
`s_since_flush` (migration 015) — which now means time since the last
COUNTED flowmeter pulse: any pump run (a shot, a flush, a hot-water draw,
steam if it pumps -- not established), and any noise the glitch filter
lets through, not just a flush. **Known limits:** on
0.15.0 a shared power-up was flagged a lower bound (it judged watched silence
at poll time, after a ~2 s setup); a J5 plugged into a running machine for
the first time ≥ 0.5 s after watching began reads as a power-up at plug
time; a power cycle counts only if the board's
polls WATCHED the bus stay silent for over 10 s, so an off period polls did
not witness -- e.g. switched off just before a long upload or selftest and
back on during it -- keeps the older on-time; unplugging and
re-plugging J5 without a `display` command is not seen (a re-plug into a
running machine after 10 s reads as an exact power-on); an idle under 1 s
is reported unknown (a stall across the press can put the run's own
pulses before it); `selftest` clears the pulse log, so idle after it is
unknown until the next pump run; and under the pump-press limits below
(a missed start press, a manual stop-and-restart) both fields describe
the press that was attributed -- after a stop-and-restart the idle time
is the pre-infusion pause, not the real idle. **The server decodes v1 to v6** — older records
exist spooled and as fixtures, and losing one to a format bump would violate
invariant 6. An older record reports the newer fields as "the machine did
not say", which is the same thing a current record written with the display
bus or the switches off reports, so nothing downstream needs a version
check. **Deploy the server before flashing a format bump**: an older server
cannot decode a newer record. **From this change on, breaking that rule no
longer loses shots**: a server answers a newer-format record whose CRC
verifies with a retryable 503 instead of the 422 the device quarantines, so
the board keeps it until the server is deployed. A newer-looking record
whose CRC fails is corruption and still gets 422 — otherwise one flipped
version bit would stall the oldest-first upload queue for ever. A server older than that
still answers 422 — the rule stands.

**`shot_sample.temp_dc` will be NULL for most of a shot and that is
correct.** The machine takes the display over for its timer the moment the
pump runs, so there is no boiler temperature to read during a brew. The
useful value is the one from just before the pump started, which is why
`boiler_temp_start_c` is a per-shot column rather than something derived
from the samples.

**`inlet_pulses` needs a flag, not a format version — bit 4,
`SPOOL_FLAG_FLOW_TAP` (0.9.0).** The field has sat in `sample_t` since 0a
holding a placeholder 0, which is exactly why the flash layout did not have
to change when 0d arrived. But that also means **a stored 0 cannot be read
as a measurement**: it is indistinguishable from "nothing was counting".
The flag says the tap was live for that shot; without it the server stores
NULL, the same way `INT16_MIN` means "no reading" for temperature.

The server previously bound a literal `NULL` for *every* record while its
comment claimed it was only doing so for v1 — so counted pulses would have
been dropped at ingest with a green test suite. Fixed 2026-10-07, with a
test that fails against the old behaviour.

**Pulses are windowed, not free-running**, so the number shares the sample's
time base and a hot-water draw pulled beforehand cannot be attributed to the
brew. Backdated replay samples store 0 — their true counts are not
recoverable, the detector's ring holds weights rather than pulses, and 0 is
the one answer that cannot over-attribute.

**The window opens at POUR CONFIRMATION, and that is two gaps, not one.** An
earlier version of this paragraph said "windowed at the shot's own `t=0`",
which is not what the code does:

| gap | size | why |
|---|---|---|
| `t0` → confirmation | ~300 ms (`POUR_HOLD_MS`) | `t0` is backdated to the flow crossing, but `pulse_base` is captured in `beginPour()`, which runs after the hold |
| pump-on → first drip | seconds | the window opens at first drip; every pre-infusion pulse is outside it |

**Both gaps are covered from firmware 0.11.0, separately** — the
per-sample window itself is unchanged and still opens at pour confirmation.
The shot carries every counted pulse from the press (the pump-start edge 0c
supplies, `first_drip_ms`) to pour confirmation, as ms after the press
(`shot_pre_pulse`, `shot.pre_pulse_total`), so the two windows meet:
`pre_pulse_total` plus the last `inlet_pulses` counts every pulse from the
press to the stop, and pump-on, pause and resume can be derived in
analysis. Before 0.11.0 neither gap was covered — closing 300 ms while
seconds went uncounted was polish on the wrong axis.

350 samples ≈ 3.5 KB per shot. One file per shot: header + samples, and
from v4 the pre-infusion pulse tail (10 bytes per 5 pulses).
Config in NVS, not the filesystem: WiFi, endpoint, the two scale
bindings and the three tap switches. The current bean and the grind
epoch are server state.

---

## Reference

**Every document in this repo, and what each one is for.** Before
2026-10-19 this section was three bullets: `docs/phase-0-status.md` was
cited inline a dozen times across the file and introduced nowhere, and
`README.md` and `docs/overview.md` appeared nowhere in 2653 lines.

| File | What it is | When to open it |
|---|---|---|
| **this file** | live conclusions, invariants, architecture | every session, automatically |
| `README.md` | the public front page | writing about the project |
| `docs/getting-started.md` | **prerequisites and the clone-to-running sequence for all four components**, plus what CI checks | anyone who has to *build* something, and the first thing to hand an outside contributor |
| `CONTRIBUTING.md` | what to run before a pull request, and the rules a change must keep | sending or reviewing a change |
| `docs/overview.md` | a visual tour of the PWA | explaining what it looks like |
| `docs/phase-0-status.md` | **the bench record and the resume point** | before continuing any hardware work. Every bare "see `docs/phase-0-status.md`" above points here |
| `docs/phase-0-plan.md` | the build plan, stage by stage | planning the next stage |
| `docs/shopping-list.md` | what to buy; **supersedes** the plan's parts tables | before ordering anything |
| `docs/reference/architecture.md` | what runs where, firmware structure and `loop()` order, serial commands, upload contract, HTTP API, live stream, data model | changing how the parts talk to each other, or looking for a route, command or setting |
| `docs/reference/display-bus.md` | the J5 connector, the I²C decode, what the display shows, what the firmware stores from it, where the captures are | opening a capture, or changing `display.cpp` |
| `docs/reference/switches-j2.md` | the press-width record, the one-shot derivation | designing anything that presses a lever |
| `docs/reference/flowmeter-j4.md` | the sensor, the J4 connector and tap, how the firmware counts, the counts investigation, the OPV, the experiments, the `E01` incidents | anything to do with J4 or `inlet_pulses` |
| `docs/reference/taps-and-dividers.md` | every corner table, in one place | choosing or substituting a resistor |
| `docs/board-and-perfboard.md` | the pin enumeration and the mechanics | laying out or drilling the board |
| `docs/reference/hydraulics.md` | the inlet side and the gauge branch | with the case open |
| `docs/drive-bench.md` | the drive block's bench bring-up and the gate sweep (`drive` command) — DRAFT | bringing up or measuring the drive side |
| `hardware/pcb/README.md` | the PCB: pin map, what it carries, the J3 NTC tap, pre-power metering, how to regenerate it, the rules and gaps | building, metering, regenerating or ordering the PCB |

**Code that wins over all of it**, because a document cannot be executed:

- **Schema:** `server/migrations/001_init.sql` — read it before touching
  the data model. The comments explain why, not what.
- **GPIO assignments:** `firmware/src/main.cpp` (0.9.0 names all seven).
- **`BREW_GUARD_MS`:** `firmware/src/brew_guard.h`.
- **The display decode as implemented:** `firmware/src/display.cpp` and
  `tools/decode-display-bus.py`.

**The fact check:** `tools/check-facts.py`, run by the `facts` CI job. It
asserts that every `<!-- fact:… -->` marker agrees across files and is
anchored to the prose beside it. `<!-- fact:<id>@1 … -->` tightens that one
marker's window to the adjacent line, which is what a headline site needs
when the paragraph around it legitimately repeats the value. The script also
reports **weak anchors** — a needle satisfied by more than one line in its
window — as a warning rather than a failure.

It does **not** see untagged sites, and **it pins literals, not
relationships**: `BREW_GUARD_MS = 75000` and "75 s" are two separate facts,
so nothing stops them being changed apart. Only a human reading
`brew_guard.h`'s "75000 ms = 75 s" ties them.

**Outside this repo:**

- **GaggiMate** (`jniebuhr/gaggimate`) — ESP32, BLE scales, shot logging,
  web UI. Read its scale abstraction and shot lifecycle first.
- **Gaggiuino** — pressure/flow profiling, relevant from Phase 5.
