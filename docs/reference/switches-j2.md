# The lever switches (J2)

The machine has two front levers. Their harness plugs into **J2** on the
machine's control board. The logger senses all four lever directions, which
gives it the moment the pump was started and which function ran. The
drive stage presses the brew lever electrically ([drive](drive.md)); the
part of its design that follows from how the levers behave is here too.

**What works:** sensing. All four lines are tapped, polled and logged, and
each shot stores which lever started the pump and how long before the first
drip.

**What to know before anything else:**

- **Holding a lever line high for about 2 s reprograms the machine.** The
  stored program for that direction is overwritten by the run made
  during the hold.
  Anything that can hold a line can do this silently.
- **J2 position 1 is +5 V.** It shares the plug with the four lever lines,
  2.5 mm from the nearest. A bridge from it to a line is a lever press.
- **The logger senses, and presses 2Cup to stop a shot.** Drive hardware
  is on the logger board behind jumpers in series with its outputs; the
  2Cup one stays fitted. Only `press` and `drivetest`, typed by a person at the machine,
  and the stop press of `target`, which stops a 2Cup shot a person started,
  drive a lever line (invariant 1 in [`CLAUDE.md`](../../CLAUDE.md);
  [drive](drive.md#pressing-a-lever-press)).

Grades used below: **measured**, **datasheet**, **observed** (seen, not
instrumented), **calculated**, **inferred**, **assumed**, **decided**,
**unresolved**.

Terms: **lever A** is the brew lever (up = 1Cup, down = 2Cup); **lever B**
is the hot-water (up) and steam (down) lever. "The machine board" is the
machine's own control board; "the logger board" is the perfboard or PCB.

Related: the divider arithmetic is in
[`taps-and-dividers.md`](taps-and-dividers.md).

---

## The connector

J2 (silkscreen `BOTONE`) is a 5-pin JST XH: `B5B-XH-A` header on the machine
board, `XHP-5` plug on the harness. Positions, counted on the harness
(measured 2026-10-04: unpowered continuity through the switches, then a
powered DC check):

| Position | Net | MCU pin | How it is known |
|---|---|---|---|
| **1** | **+5 V, switch common** | | in all four continuity pairs; reads 5.0 V |
| 2 | Steam | PA10 | lever B down logged `steam` through the tap, 2026-10-08 |
| 3 | 2Cup | PB6 | continuity with lever A down |
| 4 | 1Cup | PB5 | continuity with lever A up |
| 5 | Hot water | PB4 | lever B up logged `water` through the tap, 2026-10-08 |

- **2Cup comes before 1Cup.** Reading the functions in the order "Steam,
  1Cup, 2Cup, Water" swaps the shot with the cleaning flush.
- **J2 carries no ground.** The logger's ground reaches the machine only
  through J5 (`VSS`) or J4 (`T`). With both of those unplugged the lever
  taps have no reference: each input is held low by its own shunt and a
  press does not read.
- The MCU is an STM32F030R8T6 (read off the chip). The MCU pins are from the
  community schematic (`techdregs/Ascaso_Dream_PID_Electronics`), not traced
  on this board. That repository bundles the datasheet of a different
  package; use the F030x8 datasheet. The same schematic puts the pump
  control on PA15 (through an opto-triac driver to a triac), the solenoid
  on PB12, the heater on PB15 and the mains zero-cross sense on PA5. None
  of these is tapped or was checked on this board.

### Electrical

Measured 2026-10-04:

```
+5 V ── R45 (100 Ω) ── position 1 ── lever contact ── direction line ── MCU
```

- Position 1 reads 5.0 V against the machine's ground. All four direction
  lines read 0 V at rest. Across an open lever contact (position 1 to 4)
  the meter read 4.95 V, and zero with the lever held.
- A lever closes position 1 to its direction line. **Pressed is high, idle
  is low.** 5 V logic; nothing on J2 is mains.
- The 5 V rail comes from an isolated supply module (IRM-03-5, 3 W). The
  logger shares the machine's ground, which is safe as long as the logger's
  own supply is isolated. The realistic way to break that is a USB data
  cable to an earthed computer: reflash with the taps unplugged.
- **The machine board's pull-down on a direction line has not been
  measured, and no reading bounds it.** The one reading taken with a lever
  held was across the closed contact, which is zero whatever the pull-down
  is. If the line has only the MCU's internal pull-down, a few tens of kΩ
  (datasheet, about 40 kΩ typical), a press draws about 0.1 mA (calculated,
  not checked). To measure it, read position 1 against ground at the J2
  plug with the machine on, lever released (V0) and lever held (V), both to
  the millivolt: the difference is the drop across R45, and the pull-down
  is 100 Ω × V / (V0 − V), in parallel with the tap's 370 kΩ if the tap is
  fitted. A 40 kΩ pull-down drops only about 12 mV. Do not probe R45
  itself; it is on the powered
  machine board, which carries mains. R45 limits a dead short from
  position 1 to 50 mA.
- The sense tap draws 13.5 µA from a pressed line. If the pull-down is the
  weak internal one, that is about a tenth of the press current
  (calculated), so the tap is not negligible in the press loop.

### The two levers

Both are momentary ON-OFF-ON switches with spring return to centre (SCI
R13-29), and both use position 1 as their common.

| Lever | up | down | evidence |
|---|---|---|---|
| A | 1Cup | 2Cup | the lever was operated and continuity observed on its position |
| B | hot water | steam | each direction logged its own name through the fitted tap (2026-10-08); that the lines are hot water and steam rests on what the machine did (pump ran; boiler went to 165 °C) |

All four assignments are confirmed by function. Lever A's is a one-step
check. Lever B's is a longer chain (conductor, tap, GPIO, firmware name,
observed machine behaviour) and is sound, but it is not the same kind of
evidence.

---

## How the machine reacts

Observed behaviour, not a specification.

- **A short press starts the stored program for that direction, or stops
  one that is running.** The machine latches: the line is high only while
  the lever is held, so the line level never means "a shot is running".
- **A hold of about 2 s or more reprograms that direction**: the run
  made during the hold becomes the stored program
  ([what ends a cycle](#what-ends-a-cycle)).
- **The stored programs are settings, not constants.** Factory defaults
  are given as 15 s (1Cup) and 60 s (2Cup). Never treat a captured
  duration as a property of the model, or of the machine on another day.
- **There is no way to stop the machine by opening a lever line.** Stopping
  is another press. No fail-safe-open design exists on this path.
- **Lever B latches too** (observed 2026-10-19). A short press up starts
  the pump for hot water; it keeps running after release and a second press
  stops it. Left alone it runs "a couple of minutes" and then stops by
  itself; that time is a recollection, not a measurement. Steam behaves the
  same way.
- **Hot water runs the pump and moves the flowmeter** (observed). The
  machine's display does not run its shot timer during a hot-water draw.
- **Steam takes the boiler to about 165 °C.** The display shows it: `165`
  blinks while the boiler heats (inferred; 49 s in the 2026-10-05
  capture), stays
  steady for as long as steam holds temperature (about 2.7 min on
  2026-11-14), and afterwards `95` blinks while it cools. `95` is the brew
  setpoint on this machine; that the display shows the setpoint there is
  inferred. That makes the steam tap
  redundant for detecting steam; it is fitted because all four functions
  were wanted.

### What ends a cycle

**Very likely a count of flowmeter pulses, not a time** (inferred). A hold
then stores the count of the run it made, not its length, and a program
runs longer the more the puck or basket holds back.

The programs on the machine this project was built on:

| Direction | Program |
|---|---|
| 1Cup | set on 2026-12-09 by a hold of 12.6 s in free flow with pre-infusion off: 331 counts on this tap, 63.8 g |
| 2Cup | 60 s of free flow through an empty basket, the maximum the machine accepted; set by the owner 2026-12-15 for `target`. With a puck it ends well past 42 g (the owner's statement, not logged) |

On that machine 1Cup cycles in daily use run against the blind basket.

What bears on it, all with the 1Cup program above unless noted, each run
left alone and ending by itself by the operator's account:

| Run | Ended at | Count on this tap |
|---|---|---|
| free flush, pre-infusion on (shot 302) | 17.3 s on the machine's timer; "about 20 s" by eye | about 363 at the stop, 375 with the run-down |
| 1Cup against the blind basket | "25 seconds" by eye; not logged | not logged |
| 2Cup against the blind basket (2Cup program) | 81 s by eye; not logged | not logged |

- **The free flush overran both readings by about 15 %** (calculated). The
  pre-infusion pause is about 3 s (2.8 s in that run, a median of 3.1 s
  over 91 records). A stored time then predicts 12.5 s of pump and the
  pause, about 15.5 s; a stored count predicts about 16 s, where the run
  passed 331. It ran to 17.3 s. Why is not known, and by itself this run
  separates nothing.
- **The blind 1Cup run favours a count** (inferred from one run timed by
  eye, with the free flush as the yardstick). A time ends it where it
  ended the flush, at 17.3 s. A count ends it where a logged blind run
  that morning passed the flush's 375 counts, at 23.7 s on the timer. The
  eye read 20 s where the timer showed 17.3, so "25 seconds" is about
  22 s.
- **The blind 2Cup run fits a count but does not test it** (calculated
  from an eye timing). At the blind run's 15 pulses a second after the
  first pump run, 81 s is about 1230 counts, or about 1070 if the eye ran
  long as it did on the flush. In free flow that is 46 to 53 s on the
  timer. The 2Cup program on the day is not known.
- **Earlier signs** point the same way: a 1Cup flush on 2026-11-13 ended at
  11.7 s when the program was taken to be 10.5 s, and a flush during which
  the flowmeter signal was shorted overran to 13.6 s and faulted with
  `E01` ([`flowmeter-j4.md`](flowmeter-j4.md#e01-incidents)).

**What does not fit, or is not known:**

- Two runs of one program do not give one count on this tap: the hold
  counted 331 and the flush it programmed about 363. So either the
  machine's count differs from the tap's from run to run, or the program
  is not a plain count.
- 1Cup free flushes on 2026-12-09 before the program was set ran to 10.6,
  12, 15 and 20.2 s on the timer, with about 199, 226, 309 and 434 counts
  (shots 295, 291, 297, 298). How each ended was not noted, and the
  record does not say (`stopped_by` is empty on every shot before the
  logger's own stops, firmware 0.21.0). If they ended
  by themselves they fit neither a time nor a count.
- A flush five minutes after shot 302 ran 20.2 s with about 432 counts
  (shot 305) and ended by itself, by the operator's account. Which lever
  started it is not recorded. If it was 1Cup, the same program gave 17.3 s
  and 375 counts once and 20.2 s and 432 the next time, in free flow both
  times, which fits neither a time nor a plain count.
- The tap's count is not a fixed multiple of the sensor's pulses: it
  counts both edges and misses a share of them that varies from run to
  run, by up to about a fifth
  ([flowmeter](flowmeter-j4.md#which-edges-are-counted-2026-12-12)). If
  the machine counts one edge per period, differences of 10 to 15 %
  between two runs' counts on the tap, as in the two bullets above, do
  not by themselves speak against a stored count.
- A logged 1Cup run against the blind basket that morning was stopped by
  hand at 27.6 s and 439 counts, so it says nothing about the program then
  in force.

**The test that decides it:** the same program run twice with the serial
console logged, once in free flow and once against the blind basket, each
left alone. A count ends both at about the same count; a time ends both at
about the same timer value.

The rest of this document still says "stored time" where it describes what
a hold overwrites; read that as the stored program.

---

## The tap

Each direction line goes through **150 kΩ in series, then 220 kΩ to
ground, with the junction on a GPIO**:

| Line | GPIO |
|---|---|
| 1Cup | 7 |
| 2Cup | 15 |
| Steam | 16 |
| Hot water | 17 |

- A pressed line gives 2.89 V at the junction, 0 V at rest (measured
  2026-10-19 on 1Cup only; the other three lines are the same divider and
  were not measured; 2.97 V calculated). The arithmetic, the tolerance corner and the
  reasons for these values are in
  [`taps-and-dividers.md`](taps-and-dividers.md#j2-the-lever-lines).
- **Never 220 kΩ / 220 kΩ.** It leaves 25 mV of margin and a pressed lever
  reads as not pressed.
- The 150 kΩ sits on the logger board, between the GPIO and the machine
  line. It is what keeps the tap passive: these pins emit a low pulse of
  about 60 µs at power-up ([board](board.md), "Pins to leave alone"), and
  through 150 kΩ that can sink at most about 33 µA from a line the machine
  drives through 100 Ω.
- **Never enable an internal pull-up or pull-down on these pins.**
- Position 1 is not tapped for sensing. It comes to the logger board as
  the source for the drive stage and ends at open jumpers there. On the
  PCB the lever harness plugs into the board, so position 1 also passes
  through it to the machine.
- The pins are named in `firmware/src/app.h` (`SW_PINS`). The firmware's
  line order is 1Cup, 2Cup, steam, hot water, which is not J2's order.

### The +5 V conductor in the cable

Position 1 travels in the cable to the logger with the four lines. No
jumper on the logger board protects against a fault in that cable: a
whisker, a chafed wire or a solder bridge from position 1 to a line starts
a cycle, and reprograms that direction if it lasts 2 s. The protection is
physical: keep position 1 apart from the lines in the cable and at both
connectors. On the PCB the machine's J2 harness passes through the board,
so the same care applies to the board's J2 headers.

---

## How the firmware reads the levers

Source: `firmware/src/machine_io.{h,cpp}`, `firmware/src/main.cpp`,
`firmware/src/cli.cpp`, `firmware/src/selftest.cpp`.

- **The lines are polled** from `loop()`, nominally every 5 ms. They are not
  interrupt inputs: a press lasts tens to hundreds of milliseconds, and a
  polled input cannot be flooded by a floating line the way an edge
  interrupt can. Interrupts would sharpen the logged widths and catch a
  press shorter than the worst poll gap, which polling can miss (see the
  brew guard's gaps below). The lines stay polled (decided), and `status`
  prints the worst poll gap.
- **A level counts once two polls at least 20 ms apart agree**
  (`DEBOUNCE_MS`). A press seen high on one poll and low on the next is
  never reported.
- **An event is produced on release.** It carries the line, the time the
  press began (backdated to the first high poll) and the duration.
- **A line already high at the first poll after boot or `switches on` is
  adopted**: nobody saw it
  rise. Its release is logged and sent to the live stream, marked as
  synthetic. It never raises the reprogram warning, and the brew guard and
  the shot record ignore it.
- **A press of 2000 ms or more is flagged as a reprogram** (`REPROGRAM_MS`)
  and logged as a warning.
- **Durations are quantised by the poll.** A duration is the difference of
  two poll times, so both ends are late by up to one poll gap. `status`
  prints the worst poll gap since `switches on`. With a worst gap of 42 to
  57 ms, a logged 80 ms means a true width between about 23 and 137 ms.
  Below about 100 ms the log is not an instrument.
- **The log is biased long.** A press is missed whenever fewer than two
  polls at least 20 ms apart see it high, so short presses are
  under-represented.
- **`events dropped` counts only overflow of the 8-entry event queue.** A
  press the poller never confirmed is not counted anywhere. Zero dropped
  does not mean nothing was missed.
- **A missed press is not invisible for a brew**: the display's timer still
  shows the pump running. For a hot-water draw only the flowmeter does
  ([the brew guard](#the-brew-guard)).
- **`switches on` / `switches off`** enable the tap; the setting is stored.
  `switches on` also resets the debounce state and the worst-gap figure,
  and clears the presses remembered for the next shot. To
  attribute a gap figure to a run, issue `switches on` just before and read
  `status` just after. From firmware 0.23.1 both are refused while the
  pump may be running, which includes the 75 s after a hot-water press
  and, from 0.23.2, the 5 s after a flowmeter pulse
  ([commands](architecture.md#serial-commands)).
- **What is stored:** presses go to the serial log and the live stream.
  Each shot stores the lever that started its pump and the time from that
  press to the first drip (`pump_line`, `first_drip_ms`,
  `switch_direction`; see
  [shot detection](shot-detection.md)). Single presses are not stored: the
  `machine_event` table in the schema is unused, and its `direction` column
  could not tell lever A from lever B.

---

## Press widths

All by hand on the levers, as logged by the firmware.

| Date | Presses | Logged width | Worst poll gap |
|---|---|---|---|
| 2026-10-08 | ordinary, several | 345 to 480 ms | 10 ms |
| 2026-10-19 | ordinary 1Cup, ten | 195 to 295 ms | 42 to 57 ms |
| 2026-10-19 | 1Cup, as fast as possible, six | four logged: 90, 80, 85, 80 ms; two not logged | 42 to 57 ms |
| 2026-11-13 | ordinary, start and stop on each of the four lines | 287 to 469 ms | 75 ms |

- **All six fast presses started or stopped the pump** (observed). This is
  the only evidence of what width the machine latches: for the other rows
  nobody noted whether the machine reacted to each press.
- With the quantisation above, the fast presses were at most about 137 ms
  long, so **the machine latches a press somewhere below about 140 ms**
  (inferred). The weak link is the poll gap: 42 to 57 ms is the worst gap
  read in that session, and nothing ties it to these six presses. The
  shortest press the machine latches is not known.
- Two of the six fast presses were lost by the poller. The likely reason
  is that each was seen high by only one poll during a slow `loop()`
  (inferred): at the nominal 5 ms an 80 ms press spans many polls.
- No row is "the machine's press range". Each is one session.
- **The worst poll gap differs between sessions and the reason is not
  established.** The flow tap enabled with nothing plugged into J4 cost
  about 15 ms of it on 2026-10-19 (57 ms with the tap on, 42 ms after
  `flow off`): a floating input fires the flowmeter interrupt constantly.
  Nothing explains the rest of the step from 10 ms. All taps were live in
  the 10 ms session too, so the candidates are the work done at the start
  of a pour and serial traffic, neither tested. Read `worst poll gap` on
  every run that depends on a width.

---

## The brew guard

The firmware must not write flash while the pump runs (invariant 2 in
[`CLAUDE.md`](../../CLAUDE.md), "never write flash during a shot"). `firmware/src/brew_guard.{h,cpp}` decides whether the pump may
be running, from four things:

1. **A pump lever held right now** (1Cup, 2Cup, hot water), for at most
   `BREW_GUARD_MS`.
2. **A brew:** if the display is being decoded, its shot timer decides in
   both directions. Only without a usable display does a 1Cup or 2Cup press
   count as "pump running" for `BREW_GUARD_MS` after the press. "Usable"
   means the display tap is enabled and a frame arrived within the last
   2 s (`DISPLAY_FRESH_US` in `main.cpp`).
3. **Hot water:** the display does not time it, so a hot-water press always
   counts for `BREW_GUARD_MS` after the press.
4. **The flowmeter**, from firmware 0.23.2 and with `flow on`: a counted
   pulse within the last 5 s (`FLOW_RECENT_MS`) means the pump runs,
   whatever started it and however long it lasts. It only adds: a silent
   meter proves nothing. 5 s is sized to hold through the machine's pause
   in pre-infusion, about 3 s with hardly a count
   ([what ends a cycle](#what-ends-a-cycle)); while the pump moves water
   the counts come 40 to 70 ms apart, the blind basket included
   ([flowmeter](flowmeter-j4.md), measured). An unbroken run of pulses
   longer than 10 minutes (`FLOW_RUN_MAX_MS`, a guess) is not believed
   until the meter has paused for 5 s, because an input with nothing
   plugged into J4 counts for ever; `status` says when the meter holds the
   guard and when it is being ignored. Host-tested; not yet tried on the
   machine.

<!-- fact:brew-guard-ms@1 75 s -->
`BREW_GUARD_MS` is **75 s**: the 2Cup factory default of 60 s plus margin.
It is a guess, not a measurement. The guard runs from the start of the
press. Steam is left out on the assumption that steam does not run the
pump, which is not established (see the open questions).

While the guard reports the pump as running, routine flash writes and
uploads wait: held shots and weighings stay in RAM, uploads and the first
clock sync wait, and the live stream keeps running (the exceptions are in
[architecture](architecture.md#one-pass-of-loop)). A hot-water press
therefore holds all of that back for the full 75 s, however short the
draw.

**Known gaps without the flowmeter signal** (`flow off`, or firmware
before 0.23.2), all for hot water unless the display is missing too. With
it they are covered for as long as water moves through the meter; that
has not been checked on the machine, and the pulse rate of a hot-water
draw is not recorded:

- **A brew against a restriction can outlast 75 s.** If a cycle ends on
  a count ([what ends a cycle](#what-ends-a-cycle), inferred), its length
  grows with what holds the water back: a 2Cup run against the blind
  basket went on for about 81 s. With a usable display the machine's timer
  covers a brew; without one the guard drops while the pump runs. With
  2Cup at the maximum program (60 s of free flow) a puck shot that is not
  stopped very likely runs past 75 s (inferred), so the same holds for an
  ordinary 2Cup shot when the display is off or lost.
- **75 s is shorter than a hot-water draw left to run**, which goes on for
  "a couple of minutes". After 75 s the guard reports the pump as stopped
  while it runs.
- **The guard can fail to arm at all.** If the poller misses the hot-water
  press (see the debounce rule above), no event is produced and nothing
  else stands in for it. Flash writes then proceed for the whole draw. This
  is rare with an ordinary press and more likely whenever `loop()` is slow.
  A brew does not have this gap while the display is being decoded,
  because the display's timer covers it. Without a usable display, a
  missed 1Cup or 2Cup press fails to arm the guard in the same way.
- **With `switches off` a hot-water draw is never guarded**, and a brew is
  guarded only while the display is being decoded. In that state, if no
  frame decodes for more than 2 s during a brew, the guard reports "not
  running" until the next one. Before the cup scale sees the pour, during
  pre-infusion, that lets a weighing write or an upload through. A burst
  of about 6,000 dropped display edges at pump start, seen on two shots
  ([display bus](display-bus.md#dropped-edges)), is about 2 s of bus
  traffic (calculated), so this is close to something that has happened
  (inferred). With `switches on` the press itself still covers the brew.
- **Both taps are off until enabled** (`display on`, `switches on`; the
  settings are stored). With neither, the guard never reports the pump as
  running. Enable both on a board that is on the machine.

**Still open with the flowmeter signal:**

- With `flow off` nothing changed, and `flow off` now weakens the guard
  like `display off` and `switches off` do.
- A pump that runs without moving water counts too slowly (11 counts in
  16.7 s, [flowmeter](flowmeter-j4.md)): a dry draw past 75 s is not
  covered. Whether steam moves the meter is not established.
- A real draw longer than 10 minutes without a pause loses the signal.
- A draw that starts while `loop()` is blocked is seen when the block
  ends, not before.
- With nothing plugged into J4 and `flow on`, the input counts by itself
  and holds the guard for up to 10 minutes after each boot or `flow on`:
  uploads, the clock sync and the server's brew ratio wait, a ninth
  weighing in that time is dropped, and `ntc` and `target` settings are
  refused. `flow off force` ends it.

---

## Pressing a lever electrically

The drive stage is designed and the PCB carries it behind jumpers. One
board is built, bench-tested cold off the machine, and pressed both lines
on the machine on 2026-12-15 (`press`); its 2Cup jumper is fitted for good
since. The circuit (relays, one-shots, arm gate,
jumpers, how it can fail) is described in [drive](drive.md), and its bench
procedure in [`drive-bench.md`](../build/drive-bench.md). What follows is the
part that comes from the levers.

- **Only 1Cup and 2Cup are driven** (decided). The machine latches, so one
  pulse starts a brew and a second stops it; stopping at a target weight is
  a pulse on the same line. Hot water and steam gain nothing from a drive.
- **A press is a solid-state relay closing position 1 to the direction
  line**, which is what the lever does. Two relays in series per line, so a
  single shorted part does not press.
- **Firmware must be able to trigger a press but never to hold one.** A
  held line reprograms the machine after 2 s. So the pulse length is set in
  hardware, by a one-shot.
- **The one-shot is a 74HC221, never a 74HC123.** The '123 is
  retriggerable: a trigger input toggling faster than its pulse (a boot
  loop, a brown-out, a floating pin) holds its output high indefinitely.
  The '221 ignores its trigger until the pulse has ended (datasheet). A 555
  has the opposite trap: a trigger held low holds its output high.
<!-- fact:oneshot-target@1 250 ms -->
- **The pulse target is about 250 ms** (decided 2026-10-31). It is well
  above the roughly 137 ms upper bound on the presses known to latch, and
  far below the 2 s that reprograms.
<!-- fact:oneshot-rc@1 330 K / 1 µF|220 ms -->
- **The timing parts are 330 K / 1 µF, which measured 220 ms at 3.3 V**
  (2026-11-03: eight full pulses of one channel on a breadboard, 219.8 to
  221.0 ms). The datasheet formula (0.7 × R × C, given at 4.5 V) predicts
  231 ms; these parts came out at about 0.67. Of the resistors and
  capacitors bought for the build it is the pair closest to the target;
  the next, 470 K / 680 nF, is predicted at about 213 ms.
- **How that was measured, and what the capture also shows.** One
  CD74HC221E channel at 3.3 V with `B` and `R̅` tied high and the trigger
  wire touched to `A̅`; in the capture (`2026-11-03-oneshot-330k-1u.sr`,
  1 MHz, in the [captures archive](display-bus.md#captures)) D0 is `1Q`
  (pin 13) and D1 is `1A̅` (pin 1). **There are twice as many pulses as
  touches**. The wire was held longer than the pulse, and a second pulse
  followed each one; bounce at the wire's release is the likely cause
  (inferred: in some pairs the second pulse starts before any edge the
  capture shows on `A̅`). The companion capture with 470 K and the same 1 µF
  (`…-470k-1u.sr`: 13 pulses of 313.1 to 316.5 ms in 60 s) has two pulses
  back to back, the second fired by a falling edge on `A̅` 41 µs after the
  first ended.
- **The relays close the line for about 220 ms; the line reads high
  longer.** The two relays in series are fired by two separate one-shot
  channels and close the line only while both are closed: 219.4 to
  220.9 ms on the machine. The line then falls slowly, so the tap reads it
  high for 223.2 to 223.8 ms. Where the machine's input switches is not
  known ([drive](drive.md#pressing-a-lever-press)).
- **A pulse that is too short fails silently.** The machine does not react,
  but the sense tap still shows the pulse, so it looks as if it worked.
  Always check that the machine reacted.
- **The front buttons have a hold hazard as well.** Holding the display's
  right button alone for about 3 s gives `PrS`, a factory reset. A pulse
  sized for the levers is clear of it. It also rules out reaching the
  machine's set-up menu, which needs a 3 s hold, with the same circuit.
- This reasoning was worked out for one lever line at a time. It has not
  been walked through for two levers sharing one common.

---

## Open questions

- The shortest press the machine latches. A logic analyser on a tap
  junction would measure it.
- How long a hot-water or steam draw runs before the machine stops it.
- Whether the brew guard's flowmeter signal (firmware 0.23.2) covers a
  hot-water draw and a missed press on the machine: host-tested only.
- Whether a cycle ends on a count, and whether the machine's count is the
  tap's ([what ends a cycle](#what-ends-a-cycle)).
- The machine board's pull-down on the lever lines.
- Why the worst poll gap was 10 ms in one session and 42 to 75 ms in later
  ones.
- Whether steam runs the pump. The brew guard assumes it does not.
- What the four DIP switches on the machine board (SW1, on PB0 to PB3) do.
- Whether the one-shot reasoning holds unchanged for two levers on a shared
  common.
