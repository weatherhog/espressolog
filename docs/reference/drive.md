# The drive stage

The circuit that lets the logger press the 1Cup or 2Cup lever
electrically: what it consists of, why each part is there, how it is kept
from acting, and how it can fail. It is the hardware for stopping a shot
at a target weight. [Pressing a lever](#pressing-a-lever-press) by
command is built and tested on the machine;
[stopping at a target weight](#stopping-at-a-target-weight-target)
stops 2Cup shots there in daily use.

The PCB carries the circuit
([`hardware/pcb/README.md`](../../hardware/pcb/README.md)). One board has
all of it fitted, gate included; it was bench-tested cold off the machine
([the gate](#the-gate-decided)) and passed the `press` test on the
machine on 2026-12-15 ([below](#pressing-a-lever-press)). On the machine
its 2Cup output jumper (JP2) and LED jumper (JP3) are fitted for good
since that test, so it can press 2Cup, the lever every shot is pulled on;
its 1Cup output jumper (JP1), used for backflush cleaning only, is open
([jumpers](#jumpers), invariant 1). The bench procedure for a built board is
[`drive-bench.md`](../build/drive-bench.md). What a press has to look like, seen
from the machine, is in [switches](switches-j2.md), "Pressing a lever
electrically"; the pins are in [board](board.md).

In this doc **decided** means the design is settled and on the PCB,
and **not built** means no hardware or firmware exists. The board's silk,
the schematic's notes and the parts list still call the gate "proposed"
and its readback value open; both are decided, below.

## What it does

A lever closes the machine's +5 V switch common (J2 position 1, fed
through the machine's 100 Ω R45) to a direction line. The drive stage does
the same with two solid-state relays in series:

```
J2 pos 1 ── jumper (a) ── photoMOS 1 ── photoMOS 2 ── direction line (raw, at J2)
                                                            │
                                                         150 K
                                                            ├──── GPIO (sense tap)
                                                         220 K
                                                            │
                                                           GND
```

- **Nothing on the drive path touches ground.** A relay from the direction
  line to ground would do the opposite of a press, and one from the common
  to ground would load R45 with 50 mA continuously.
- The relay output joins the direction line on the machine side of the
  150 kΩ sense resistor. Through 150 kΩ it could not pull the line high.
- Only 1Cup and 2Cup are driven: two lines, four relays.
- Each relay has its own one-shot channel and its own LED driver, so each
  can be fired alone.

A press pulls the line high against the machine board's pull-down, whose
value is not measured and which no reading bounds: about 0.1 mA if it is
only the microcontroller's internal pull-down, more if the board has a
resistor there ([switches](switches-j2.md)). The 50 mA that R45 would
allow needs the line shorted to ground, which no press does. The sense tap
adds 13.5 µA.

## Parts

### PhotoMOS relay: AQY212EH (decided)

Four, two in series per driven line. A photoMOS is a true contact
replacement: it conducts both ways, has no saturation voltage, and is
optically isolated from the logic. Its on-resistance (0.85 Ω typical,
2.5 Ω maximum) does not matter against a loop of kilohms.

| | |
|---|---|
| Pin 1 | LED anode |
| Pin 2 | LED cathode |
| Pins 3, 4 | the output; interchangeable |
| Load rating | 60 V, 0.55 A |
| Off-state leakage | 1 µA maximum, at 25 °C |
| LED operate current | 1.2 mA typical, 3.0 mA maximum, at 25 °C |
| LED current recommended | 5 to 30 mA (5 to 10 mA in older editions of the datasheet) |
| LED forward voltage | 1.14 V typical at 5 mA, 1.5 V maximum (at 50 mA) |
| LED turn-off current | 0.4 mA minimum: below that the relay is guaranteed open |
| Turn-on / turn-off | 1 ms / 0.05 ms typical |

(Panasonic "PhotoMOS GE DIP4 1 Form A" catalogue. The family sheet's
feature text describes the AQY210EH and AQY211EH; take figures from the
table row for the AQY212EH only.)

- **The LED is the only polarity to get wrong.** A reversed LED is not
  damaged; the relay just never closes.
- The pin-1 dimple is shown in the datasheet drawing and not stated in
  words. The printed marking reads `212EH`.
- **Buy the bare `AQY212EH`**, the through-hole part. `AQY212EHA`,
  `AQY212EHAX` and `AQY212EHAZ` are surface-mount.
- 1 µA of leakage into a pull-down of 5 to 50 kΩ is 5 to 50 mV on the
  direction line, far below a logic high. Leakage rises with temperature
  and no document gives the slope.
- On the PCB each sits at the pin-1 end of a DIP-8 footprint, so the
  relay's pins 3 and 4 land on **pads 7 and 8**; pads 3 to 6 connect to
  nothing.

### LED driver (decided)

One per relay: the one-shot's `Q` drives a **BC547B** through 8.2 kΩ, with
100 kΩ from base to emitter; the collector sinks the relay's LED, which is
fed from the LED rail (3V3 behind jumper (b)) through 330 Ω.
<!-- fact:led-drive-resistor 330 Ω, 1 % -->
<!-- fact:photomos-guarantee-25c 3.0 mA at 25 °C -->

- **The resistor is 330 Ω, 1 %**: about 6.2 mA nominal and about 4.3 mA at
  the worst corner at 25 °C (supply 5 % low, LED at 1.5 V). The relay is
  guaranteed to operate at 3.0 mA at 25 °C only; the typical 1.2 mA is not
  a design figure.
- **Never 1 kΩ.** It gives about 2 mA, which is above the typical operate
  current and below the guaranteed one: it works on the bench and fails
  later.
- **Hot, the margin is thinner and not fully known.** The datasheet's
  curve for one sample needs about 3.1 mA at 85 °C; 330 Ω gives 5.75 mA
  there (supply 5 % low, LED at 1.02 V, resistor 1 % high). Scaling the
  25 °C worst case by the same factor would ask for about 7.8 mA, which
  needs 220 Ω (8.6 mA). That scaling is an
  extrapolation, not a datasheet figure, and the temperature inside the
  logger's case has not been measured.
- The transistor is there for margin. The one-shot could source about
  4.5 mA into the LED directly at 3.3 V, which is under the recommended
  5 mA.
- Not a 2N7000: its gate threshold can be as high as 3.0 V, which leaves
  about 0.2 V of drive from a logic high of about 3.2 V.
- The 100 kΩ holds each base low when the one-shot chip is pulled from its
  socket, as long as the readback pin stays an input. With the chip out, a
  readback pin wrongly set as an output HIGH drives that base through its
  series resistor: a relay LED lit with no pulse limit.
- **A BC547 is C-B-E; a 2N3904 is E-B-C** and would go in reversed.
- **Take `Q`, never `Q̄`.** On the complement the LED is on whenever the
  channel is idle or disarmed.

### One-shot: CD74HC221E (decided)

Firmware may trigger a press and must never be able to hold one, because a
line held for 2 s reprograms the machine. So the pulse length is set by a
resistor and a capacitor. Why a '221 and not a '123 or a 555, and the
measured pulse width, are in [switches](switches-j2.md).

Two dual chips give four channels, one per relay. **On the PCB they are
crossed**: U1 fires relay 1 of both lines and U2 relay 2 of both, so a
fault in one package closes at most one relay per line.

| Pin | Channel 1 | Pin | Channel 2 |
|---|---|---|---|
| 1 | `A̅` (trigger) | 9 | `A̅` |
| 2 | `B` | 10 | `B` |
| 3 | `R̅` (reset) | 11 | `R̅` |
| 13 | `Q` | 5 | `Q` |
| 4 | `Q̄` | 12 | `Q̄` |
| 14 | `Cx` | 6 | `Cx` |
| 15 | `RxCx` | 7 | `RxCx` |

Pin 8 is ground, pin 16 the supply. (TI datasheet SCHS166F.)

A channel fires one pulse on any of three edges:

| `A̅` | `B` | `R̅` | |
|---|---|---|---|
| falls | high | high | pulse |
| low | rises | high | pulse |
| low | high | rises | pulse |
| any | any | low | no pulse; a running pulse ends at once |

- Once fired, a channel ignores its trigger inputs until the pulse ends.
- `B` has a Schmitt-trigger input; `A̅` does not.
- The pulse is 0.7 × R × C by the datasheet, given at 4.5 V. At 3.3 V the
  measured factor was about 0.67.
- **The chips run from 3.3 V.** An HC input needs 0.7 × its supply for a
  high, which at 5 V is 3.5 V, more than the ESP32 delivers.
- 100 nF from pin 16 to ground at each chip.

How the inputs are wired:

| Input | Wired to |
|---|---|
| `B`, the four drive channels and the gate | 3V3 |
| `A̅`, each channel | its trigger GPIO, with 10 kΩ up to 3V3 |
| `R̅`, the four drive channels | tied together: the **arm net**, with 10 kΩ down |
| `RxCx`, `Cx` | 330 kΩ to 3V3 and 1 µF; soldered |

**`A̅` must idle high, including while the ESP32 is in reset**, because
with `B` high a rising `R̅` fires any channel whose `A̅` is low. The ESP32
does not hold its pins during reset, and a reset from the serial port does
not power-cycle the one-shots. Hence the external pull-ups, and 10 kΩ
(not 100 kΩ) because `A̅` has no Schmitt input.

**The timing parts are soldered, never socketed, before any output jumper
is fitted.** A resistor that loses contact leaves `Q` high: a hold. A
capacitor that loses contact gives a pulse too short to register.

## Arming

### The arm net (decided)

The drive channels are armed through `R̅`: low, no channel can fire and a
running pulse ends; high, a trigger fires it. The pull-down keeps the net
low at power-on, during a reset, and with the devkit out of its headers.
One exception matters if the gate is ever dropped and GPIO38 drives this
net directly: a restart after a firmware panic resets the CPU only and can
leave the pin driven high, which no pull-down overrides.

`R̅` was chosen over `B` because a low `R̅` also ends a pulse the timing
parts have failed to end, at no extra parts. It works only if firmware
disarms every time: arm, trigger, wait, drop the arm net.

It does not bound a `Q` that is stuck high inside the chip.

### The gate (decided)

A stuck or crashed firmware could leave the arm net high. The gate is
a third '221 whose `Q` drives the arm net, so that each arm window ends by
itself:

| Gate pin | Wired to |
|---|---|
| `A̅` | gate trigger, GPIO10, 10 kΩ up |
| `B` | 3V3 |
| `R̅` | gate enable, GPIO38, 10 kΩ down |
| `Q` | the arm net |
| timing | 470 kΩ and 1 µF |

The unused second channel is held in reset (pins 9, 10 and 11 to ground).

To press: check the gate trigger is high, raise the gate enable, check
all four drive triggers are high, pulse the gate trigger, fire **the two
triggers of the one line to press**, wait at least the longest drive pulse
plus a margin, then drop the gate enable. Dropping it sooner cuts the
press short, and a press that is too short fails silently. **Never let a
reset input rise without first reading every trigger it releases as
high.**

- The gate pulse must be at most 500 ms at its worst tolerance corner, and
  longer than the drive pulses. <!-- fact:arm-window-cap 500 ms -->
- 470 K / 1 µF measured 315 ms at 3.3 V on a breadboard. <!-- fact:gate-rc-candidate 470 K / 1 µF|315 ms --> It is the
  pair fitted. Both measured pairs used the same 1 µF capacitor, so the 0.67
  factor may belong to that capacitor as much as to the chip.
- **The gate bounds each window, not the gap between windows.** Firmware
  that re-fires the gate the moment it ends produces back-to-back windows
  the machine may read as one long press. Nothing is designed against
  that.
- **A gate `Q` stuck high arms all four channels with nothing left to
  disarm them.** This is the main argument against the gate.
- An open timing resistor on the gate holds the arm net high until the
  gate enable drops, which is a firmware bound again. That takes two
  faults at once. Such a fault would also stay hidden in normal use,
  because every normal press ends the gate pulse early.

**The gate stays, with 470 kΩ and 1 µF** (decided 2026-12-22). The rule
it was held to: its shortest pulse clearly longer than every drive
channel's longest, and its longest at most 500 ms. The 20 cold runs
below meet it on the one board built. Daily use adds nothing to that:
firmware ends every normal arm window early, so the gate's own width is
never exercised (above).

**The warm bench run was dropped, by decision, and the widths are known
cold only.** What that leaves, from the table below (calculated):

- The ordering holds unless the gate shortens by 29 % against the drive
  pulses, or lengthens by 53 % to pass 500 ms. All five timing capacitors
  are the same film type, so gate and drive should drift together
  (inferred). `press` on the machine, 2026-12-15, with the machine warm
  and the board's temperature not recorded, read the drive pulses at
  219.4 to 227.4 ms, 0.4 ms past the bench maximum on two channels.
- **The check that drift can defeat is the 2Cup shorted-relay check**
  ([below](#pressing-a-lever-press)): it needs the two pulses of the pair
  to end more than about 1.5 ms apart, and a relative drift of about
  0.5 % between the two channels can remove that. A warm run would have
  measured it. Metering the relay outputs open at rest stays the check
  that settles a 2Cup relay.
- The decision also accepts that a gate `Q` stuck high arms all four
  channels (above).

This is a decision for the board built. Another board needs at least the
cold sweep before a jumper is fitted, wherever it stands: the 500 ms
bound is for the worst tolerance corner, and the measured widths are one
set of parts ([`drive-bench.md`](../build/drive-bench.md)).

**On the PCB, measured cold** (20 runs each, firmware 0.17.1, 3.3 V, every
run "ok", no channel moved during another's run):

| Channel | Timing | Min | Mean | Max |
|---|---|---|---|---|
| gate (U3) | 470 K / 1 µF | 320.9 ms | 325.1 ms | 326.0 ms |
| 1Cup photoMOS 1 (U1 ch 1, relay U4) | 330 K / 1 µF | 219.0 ms | 219.6 ms | 219.8 ms |
| 1Cup photoMOS 2 (U2 ch 1, relay U5) | 330 K / 1 µF | 226.0 ms | 226.8 ms | 227.0 ms |
| 2Cup photoMOS 1 (U1 ch 2, relay U6) | 330 K / 1 µF | 219.2 ms | 220.3 ms | 221.0 ms |
| 2Cup photoMOS 2 (U2 ch 2, relay U7) | 330 K / 1 µF | 222.0 ms | 222.8 ms | 223.0 ms |

The gate's shortest pulse is 94 ms longer than the longest drive pulse.
With JP3 fitted each relay's output read open at rest and closed once for
each of five pulses, on a meter's continuity beep.

**The gate chip and its readback resistor (R36) go in or come out
together**: with the resistor fitted and the chip out, the readback pin,
if firmware ever set it as an output, would hold the arm net high through
1 kΩ. On the machine either pair is allowed; `press` and `target` need
both in. What each costs:

- **Both out** (the silk's `U3 + R36 OUT`): the arm net's 10 kΩ holds all
  four drive channels in reset. That is a barrier in hardware that holds
  whatever the firmware does and whatever is fitted on JP1 to JP3.
- **Both in**: the gate's `Q` holds the arm net low, and the gate itself
  sits in reset through GPIO38's 10 kΩ until firmware raises it. A firmware
  fault or a gate stuck high arms the channels, and on 2Cup, with JP2
  fitted for good, nothing is left but the relays. The one board built
  runs this way.

Dropping the gate for good means a wire from GPIO38 to the arm net, a
firmware change, and removing the gate's readback resistor. Fitting a
gate chip again later means removing that wire first, or GPIO38 fights
the gate's output.

### Readback (decided)

Each `Q`, and the gate's, goes back to a GPIO through a series resistor so
firmware can see every pulse. Each channel needs its own, because the
machine sees only the overlap of a pair's two pulses, which hides one
channel's pulse running long. **The value is 1 kΩ** (decided 2026-12-22),
as built and as every width measured on the PCB was read through. A larger one would
limit what a readback pin wrongly set as an output could do, but 10 kΩ
against the pin's internal pull-down gives about 2.7 V, only 0.2 V above
the input threshold (calculated); it was not tried.

## Jumpers

| Jumper | Where | On the machine |
|---|---|---|
| (a1), JP1 | between J2 position 1 and the 1Cup relay pair | **open** for now: 1Cup is used for backflush cleaning only. The owner intends to fit it later, as a step of its own (it adds the 1Cup line's exposure below) |
| (a2), JP2 | between J2 position 1 and the 2Cup relay pair | **fitted for good** since the `press` test passed on the machine (owner's decision, 2026-12-15), so `target` can stop 2Cup shots |
| (b), JP3 | the LED supply, shared | fitted with JP2 |

**What JP2 fitted for good means.** The board can press 2Cup whenever the
machine is on, nobody there included. Two relays in series, the gate, the
hardware timer and the firmware's checks stand between a fault and a
press. LINE HELD on a 2Cup press catches a short of U6, the relay whose
pulse ends first, only when the two pulses end far enough apart
([pressing a lever](#pressing-a-lever-press): about 1.5 ms; 2.2 to 2.7 ms
on the machine); a shorted U7 lets the line fall with U6 and goes unseen,
and LINE EARLY cannot catch either (the line rose 0.3 to 0.7 ms after the
triggers on the machine; the triggers fire microseconds apart). So at
least half the first failures stay hidden in service; the next failure
then holds 2Cup high with no press at all. Metering U6's and U7's outputs
open at rest, machine off, finds them; a test that fires each relay alone
is [`drivetest`](#testing-the-relays-drivetest), passed on the machine
(neither relay found shorted) and never tried against a shorted one. What nothing stops: both relays
shorted, or a solder bridge across the pair, holds the 2Cup line high.
The machine then starts a cycle and, after 2 s, **reprograms the 2Cup
volume** without telling anyone.

**In daily use nobody watches the serial console.** LINE HELD and its
"turn the machine off" go there only (the live `target` event carries
the verdict, and the web app does not show it yet), and the fault latch
lives in RAM: a reboot clears it and presses resume. So in service the
press check is a record, not a guard; the guard is metering U6 and U7
open at rest, machine off and JP2 off. There is no schedule for that; it
was last done on 2026-12-15. With JP3
fitted, a bridge at R7 pad 1 to R40 pad 2 is a Steam press. The machine's
power switch off ends all of it.

- **Only a jumper in series with the output survives a relay failing
  short.** Cutting the LED supply or the trigger does not.
- The output jumpers sit on the position-1 side of the relays, so that
  with them open the relays have no voltage across them.
- Bare pins, no switches: an open jumper can be seen. Only the shunts of
  JP2 and JP3 are in the case, fitted; no spare is kept there.
- **Order:** (b) goes on first, on the bench, off the machine, with the
  one-shot outputs being watched. It comes off again before the board
  returns to the machine: with (b) fitted, one solder bridge on the PCB
  (R7 pad 1 to R40 pad 2) puts 3V3 on the Steam line, past both output
  jumpers. The output jumpers go on last, at the machine, one at a time, for a
  supervised `press` test ([testing it](#testing-it-on-the-machine)); after
  it JP2 and (b) stay on. A real press needs (b) fitted at the machine as
  well.
- Putting the output jumpers on the position-1 side has a cost: the
  machine's live 5 V then reaches a bare header pin on the board.
- (b) open proves nothing about firmware: a fault that would fire a
  channel is as invisible with the supply open as closed. Its value is
  the order in which risk is taken on.
- Keep the two jumper fields apart. One bridge across both puts the
  machine's 5 V on the 3V3 rail.

An open jumper is not an absent part. A shunt fitted by mistake, a solder
splash or a loose washer closes it.

## Firmware rules

The bench `drive` command and `press` follow these, and so must anything
that comes after them:

- Write a trigger HIGH before making the pin an output. `pinMode` sets the
  direction, not the level, so the other order can drive `A̅` low for an
  instant.
- The first thing `setup()` does is write the gate enable's output latch
  LOW and leave the pin an input on its pull-down, so a latch that a CPU
  reset left high can never be driven out.
- No flash write while armed (invariant 2, for the arm window).
- Disarm at the end of every run, whatever happened.
- **Never subscribe the main loop to the task watchdog** to bound an arm
  window. Uploads and `selftest` block the loop for seconds and it would
  reboot the board; and a 5 s watchdog cannot enforce a 2 s limit.
- Every test of a relay goes through its one-shot. A relay LED driven from
  a bare GPIO has no pulse limit.

## How it can fail

### Not mitigated

These are known and nothing in the design stops them once the output
jumpers are fitted:

- **A relay output fails short.** The usual way a MOSFET fails. With both
  relays of a pair shorted, the line is held: the pump does not stop and
  that direction is reprogrammed within 2 s. There is no way to stop the
  machine by opening the lever line.
- **A one-shot `Q` stuck high** inside the chip. An AND gate after each
  `Q` was considered and declined: it moves the same failure to another
  chip.
- **A gate `Q` stuck high**, above.
- **A bridge from J2 position 1 to a direction line** in the cable or on
  the board. No jumper is in that path. It exists from the moment position
  1 is in the cable, drive stage or not ([switches](switches-j2.md)).

### Two relays in series

A single shorted relay does not press: the other still blocks. How much
safer that is has not been quantified, and it is not "the failure rate
squared": the two parts come from one reel, sit at one temperature and
see the same surges.

Each relay is two MOSFETs back to back. If only the FET on the +5 V side
of each relay shorts, the other FETs' body diodes conduct and the line
sits at about 3.6 to 4.2 V at 25 °C, a little higher when hot (an
estimate; the datasheet does not characterise the diodes). The machine would read that as a press. If the
other FET shorts, the relay still blocks.

That is one way a relay fails conducting, not the only one. Others: a
gate-to-drain fault on the +5 V-side FET, a short across the whole device,
or a fault in the gate drive that leaves the gate charged. These are
examples, not a complete list.

**The pair hides its first failure.** One relay shorts, nothing changes,
and the pair is now a single relay. Finding it takes a test of each relay
alone: fire relay 1 only and the line must stay low, then relay 2 only.
That test has a price: if the partner has already failed, firing one relay
alone is a press, and a cycle starts. That cycle is the alarm.

A bench test before fitting does not replace this. The failure builds up
in service.

### Things that do not help

- **A fuse or resettable fuse in the drive path.** A press and a permanent
  short draw the same current, a fraction of a milliamp, and nothing
  trips at that level. A
  resettable fuse would also reset and press again.
- **The sense tap as a fault detector.** The operator presses these lines
  for every shot, so a high line is not a fault. Firmware flags only a
  high of 2 s or more, on release; a line already high at the first poll
  is adopted and never raises that flag, and a permanent bridge never
  releases at all ([switches](switches-j2.md)). And a half-failed pair
  puts 2.1 to 2.5 V on the sense pin (at 25 °C; somewhat more when hot),
  at its 2.475 V threshold: a digital read cannot tell. What could work is
  a check tied to the one-shot: a high outside the window after a
  commanded trigger, and not on a logged lever event. It is not built.
- **A watchdog relay in the LED supply.** It is on the control side and
  does not bound a shorted output.

### Solder bridges

Bridges between neighbouring pins of the chip sockets and transistor
legs. With the output jumpers open none of these reaches the machine;
with JP2 fitted the 2Cup channel's do, on a press. Most
cannot be seen by a static check: an armed board and a held one-shot
look normal while nothing fires. Inspect under a loupe. The bridge-prone
pairs of the PCB's routing, some of which do matter with jumpers fitted,
are listed in [`hardware/pcb/README.md`](../../hardware/pcb/README.md).

| Bridge | Effect |
|---|---|
| U1 or U2 pins 2–3 or 10–11 (`B` to `R̅`) | arm net held high: all four channels armed |
| U1 or U2 pins 3–4 or 11–12 (`R̅` to `Q̄`) | `Q̄` is high while disarmed and holds the arm net high |
| U1 or U2 pins 4–5 or 12–13 (one channel's `Q̄` to the other's `Q`) | the LED of the relay on that `Q` lit while idle; its readback sits near mid-rail and may read either way |
| U1 or U2 pins 7–8 (timing node to ground) | that one-shot holds |
| gate chip pins 2–3 or 3–4 | gate enable held high |
| gate chip pins 12–13 | arm net held high |
| BC547 collector to base | that relay's LED lit whenever (b) is fitted; the readback does not show it |

BC547 bridges that fail safe: collector to the LED rail, base to emitter,
`Q` to emitter.

One static check exists: with (b) fitted, J2 unplugged and every trigger
idle, each relay's own pins 3 and 4 (pads 7 and 8 of its footprint) read
open. A closed one is an LED lit by a fault. **It finds only the
`Q̄`-to-`Q` bridge and the BC547 collector-to-base bridge.** It does not
find an armed net or a one-shot that would hold.

## Pressing a lever (`press`)

`press 1cup` and `press 2cup` (firmware 0.18.0) press one lever line once.
They are typed on the serial console by a person at the machine. Nothing
calls them by itself: no schedule, nothing at boot. The callers
besides the person are the stop press of [`target`](#stopping-at-a-target-weight-target)
and the two presses of [`drivetest`](#testing-the-relays-drivetest), itself typed by a person. A press
reaches the machine only with that line's output jumper (JP1 for 1Cup, JP2
for 2Cup) and JP3 fitted; with them open the command runs the same and
reports NOT SEEN. `press status` runs the same refusal checks as the
command and says whether a press may go ahead.

**It refuses**, before anything is driven: with a fault latched; under
3 s after the last press started; with the switch or display tap off; with
no display frames (machine off); with any lever line already high; and
when the hardware timer below cannot be set up. A lever line high at a
refusal is named, with: if no hand is on a lever, the machine off at its
power switch, not the lever. A drive side not idle (an `A̅` low, a `Q`
high, the arm net high) is a fault, NOT IDLE, read last, just before the
gate enable rises; no relay is driven.

**One press:** raise the gate enable (GPIO38), fire the gate, check its
`Q` high, fire both triggers of the line, then sample all four `Q`
readbacks, the gate's `Q` and all four lever lines every few µs. The gate
enable drops 20 ms after both drive pulses have ended, and at once on a
fault the samples already show: a channel of the other line moving, a
channel not started within 2 ms, the lever line up before both relays, or
another lever line high. The lever line is then watched for another
20 ms. The switch bank is fed during the press, so the press is logged as
`# switch 1cup …`, and the brew guard and the shot record see it like a
press by hand.

The press blocks the main loop for about 300 ms. The display edges of that
time overflow their buffer and are dropped (counted in `dbus_dropped`), so
for 2 s after a press the brew guard counts the machine busy whatever the
display last showed: no flash write or upload starts as the pump starts.

**What bounds the arm window**, innermost first:

| Bound | Ends it at | Holds when |
|---|---|---|
| firmware | both drive pulses ended, at most 400 ms | the firmware runs |
| the gate (U3) | its own RC, 321 to 326 ms measured cold | U3 and its timing parts are intact, whatever the firmware does |
| a hardware timer | 600 ms, from an interrupt in RAM | the firmware hangs or flash is being written |

All three sit well under the 2 s hold that reprograms the machine. A
restart after a panic does not reset GPIO38's output latch; the gate still
ends the window, and `setup()` writes the latch low first thing. `press`
needs U3 fitted: without it the gate's `Q` never rises and every press
ends GATE NOT FIRED. A board without the gate would need `press` reworked.

**What it reports:** PRESSED (both pulses in the window and the lever line
read high), NOT SEEN (pulses in the window, the line never read high), or
a fault: the gate did not fire, a drive pulse did not start within 2 ms,
was held, pulsed twice, ended outside 180 to 300 ms or after the gate, a
channel of the other line moved, another lever line went high, or the
timer fired. A fault is latched in RAM, refuses every further press until
a reboot, and is never written to flash. **Never reboot the board to clear
a fault while the machine is brewing**: opening the serial port resets it.

**Two faults mean a relay is shorted**, and they are checked before any
other except the backstop: the lever line rose before both relays were driven (LINE EARLY), or
it did not fall in time after the first relay to open (LINE HELD): within
8 ms on 1Cup, 4.5 ms on 2Cup (firmware 0.19.1). The relays are in series,
so the line must follow the first one to open. A shorted relay pair
reprograms the machine if the line stays up 2 s: **on LINE HELD turn the
machine off at once**. After a fault past the gate the firmware also
reads all four lever lines. On LINE HELD, LINE EARLY, or any line high
then (a backstop or another lever's verdict can hide a held line), it
names the lines high, or says a relay may be shorted, and says: machine
off at its power switch, not the lever; with it off, JP1, JP2 and JP3
off (JP3 carries the R7/R40 Steam-bridge path), meter the relays and the
J2 cable (no jumper isolates a bridge there); with the jumpers still off,
set back the program of any line high over 2 s; refit JP2 and JP3 only
by repeating the press test, JP1 stays open. Other faults on a typed
`press` give the stop-by-hand rule for a running cycle (on 2Cup: `target`
will not stop it); NOT IDLE and GATE NOT FIRED say no relay was driven.
On `target`'s stop press they print the stop-by-hand rule.

Each line falls a few ms after its relay opens (measured below; why is
inferred: the machine's input discharging, since the photoMOS turns off
in about 0.05 ms). A shorted first relay makes the line fall that delay
after the *second* relay opens. So the check catches it only when the gap
between the two pulses' ends, plus the delay, exceeds the limit:

- **1Cup:** gap 7.3 to 7.9 ms on the machine, 6.2 ms at worst from the
  bench spread; delay 4.2 to 4.4 ms. A short shows at 10.4 ms or later,
  well over 8 ms: always caught.
- **2Cup:** gap 2.2 to 2.7 ms on the machine, so a short shows at about
  5.4 to 6.2 ms (calculated), over 4.5 ms. But by the bench spread the gap can be
  about 1.0 ms, and under about 1.5 ms a short stays under the limit and is
  **not caught**. 2Cup is the line pressed every day (JP2 fitted for
  good), so metering U6's and U7's outputs open at rest, machine off and
  JP2 off, is the check that settles a 2Cup relay (both read open on
  2026-12-15); a deliberate gap in hardware would
  make the press check reliable (below).
- Every press prints its gap and delay. It flags "check inconclusive" when
  the gap is too small for a short to cross the limit, judged on the
  shortest delay a sound line has shown (4.0 ms on 1Cup, 3.0 ms on 2Cup),
  not on that press's own delay, which a short lengthens. It also flags a
  dip while the line was high, and a delay outside the measured range.
  All of it goes to the serial console only.
- The gaps come from the timing parts' tolerance on this board, not from
  design: another board, or a replaced part, changes them. A larger
  timing resistor on one channel of each pair would make the gap
  deliberate; it is not done.
- A stall of the sampling loop (a flash write elsewhere, a Wi-Fi
  reconnect) adds to or takes from the measured delay. On 2Cup a stall of
  about 1.0 to 1.3 ms at the wrong moment gives a false LINE HELD, or hides a
  short.

**Tested on the machine, 2026-12-15** (firmware 0.19.0, one board, machine
warm). With the jumpers open both lines reported NOT SEEN and the machine
did nothing. With JP1 and JP3 fitted, three `press 1cup`: the first
started a 1Cup cycle, which ran its program out; the second started one,
the third stopped it. With JP2 and JP3, two `press 2cup`: start, then
stop. Every press reported PRESSED. Measured from the tap:

| Line | Relay pulses | Lever line high | Line falls after the first relay opens |
|---|---|---|---|
| 1Cup | 219.4–219.6 / 226.6–227.4 ms | 223.2–223.6 ms | 4.2–4.4 ms (3 presses) |
| 2Cup | 220.6–220.9 / 223.3–223.4 ms | 223.3–223.8 ms | 3.2 ms (2 presses) |

So the machine latches these presses, start and stop. The relays overlap
for about 219.4 to 220.9 ms; the line reads high 3 to 4 ms longer at the
tap because it falls slowly, and where the machine's own input switches
is not known.

The first relay to open ends the press: **on 1Cup measured** (the line fell
3.0 to 3.4 ms before relay 2 opened); **on 2Cup inferred** from a meter
reading. There
the relays open only 2.5 to 2.7 ms apart, so the line's fall (3.2 ms after
relay 1, 0.5 to 0.8 ms after relay 2) cannot say on its own which ended
it. After the test U6 and U7 each read open across their outputs at rest
(machine off, JP2 off, 2026-12-15), so neither is shorted and relay 1
ended it (U4 and U5, the 1Cup pair, read open too, with JP1 off); the fall also moved with relay 1's between the two presses.

The line chatters after it falls (24 to 48 edges); only its first rise
and fall are judged. **A dip while the line is high would set the fall
early and hide a short**; none showed in the five presses of 2026-12-15,
one did on a `drivetest` start press
([below](#drivetest-on-the-machine)), and recording the last high sample
would close it (not built).


- **PRESSED says the relays closed the line to +5 V, not that the machine
  accepted the press.** A 223 ms press latched every time in the test of
  2026-12-15 (above). Three presses were ignored between 2026-12-23 and
  2026-12-28, one of them 220.7 ms at the tap, which is put down to a
  loose crimp in the J2 branch cable and not to their width
  ([below](#drivetest-on-the-machine)); the shortest press
  it latches is not measured, and a press that is too short fails
  silently.
- The window's low bound, 180 ms, sits under the measured spread of the
  drive pulses and above the ~140 ms under which the machine is inferred
  to latch ([switches](switches-j2.md)). The relays' overlap measured
  about 219.4 to 220.9 ms on the machine (above).
- **The minimum gap is firmware only.** The board has no hardware bound on
  the time between two arm windows ([below](#not-built)).
- A press while a cycle runs stops it, for a relay press as for a press by
  hand (observed on both lines).
- With an output jumper and JP3 fitted, the bench `drive fire` and `drive
  direct` fire relays too, and their check for "on the machine" is a
  guess from the taps. They are not for a board on the machine.
- Nothing in the firmware checks that a person typed `press`: anything
  holding the serial port can send it. An agent never does, and never
  opens the port.
- Not done before it was built, by decision: the measurement of the
  shortest press the machine latches, the loaded bench test of a relay
  pair, the warm bench run, and a self-test (`drivetest`, built since).

### Testing it on the machine

1. Firmware 0.20.0 or later, flashed by the person at the machine. Laptop on
   battery. Machine on, `display on` and `switches on`; `press status`
   reads ready. Through every step, if the machine starts something it
   should not, or the log shows `HELD PAST 2 s` or LINE HELD: machine
   power switch off.
2. **JP1, JP2 and JP3 open.** `press 1cup`, then after 3 s `press 2cup`.
   Each reports NOT SEEN with both pulses near 220 ms, and the machine does
   nothing.
3. **Machine off. Fit JP3 and JP1 only.** Look at R7 pad 1 and R40 pad 2
   under the loupe first: with JP3 fitted a bridge there is a Steam press
   past both output jumpers. Meter JP1's board-side post to J2 position 4
   (1Cup): it must read open, else a relay pair is shorted and the machine
   would start and reprogram at power-on. Machine on, a cup under the
   group.
   `press 1cup`: it reports PRESSED and the machine starts a 1Cup cycle. At
   least 3 s later, `press 1cup` again: the cycle stops. If the cycle does
   not start, the press did not reach the machine or was too short for it:
   stop there and record it. Record the gap and delay line each press
   prints.
4. **Machine off. JP1 off, JP2 on**; meter JP2's board-side post to J2
   position 3 (2Cup) open, and the same with `press 2cup`.
5. **Machine off.** JP1 is off from step 4. If steps 3 and 4 passed, JP2
   stays fitted with JP3 for good (the 2Cup lever is the one in daily
   use): take JP2 off, meter U6's and U7's outputs open at rest (the two
   legs opposite each chip's pin-1 dot), meter JP2's relay-side post to J2
   position 3 open, and refit JP2. Otherwise JP2 and JP3 come off too.

## Stopping at a target weight (`target`)

`target 36` (firmware 0.20.1) makes the logger stop **2Cup** shots, the
lever every shot is pulled on, at about 36 g in the cup, by pressing the
2Cup lever again. The person still starts every shot at the lever; the
logger only stops it. 1Cup is never pressed: it is used for backflush
cleaning, JP1 is open, and a fault on that line would latch and disable
the 2Cup stop. (Firmware 0.19.0 and 0.19.1 stopped 1Cup instead.) `target
off` turns it off; `target drip <g>` and `target lag <ms>` tune it;
`target ratio <r>` takes the target from a brew ratio (below, "A target
from a brew ratio"); `target` and `status` show it, with whether a press could go ahead now.
The settings are saved, and refused while a shot or the pump runs (a
flash write, invariant 2). **A saved target presses 2Cup on every 2Cup
shot, for anyone who uses the machine.** The stop press is a `press`: the
same refusals, bounds and fault latch.

**When it presses**, on a yield-scale sample, all of these:

- a target is set, and the detector is in a pour;
- the pour is pinned to a 2Cup press the switch tap saw, at most 25 s
  before the first drip and within 1.5 s of the start of the display run
  that is counting: an older press, such as a flush's stop press, is not
  this shot's and is never pressed again;
- no lever was pressed after the first drip, and no lever line is high:
  a person stopping the shot by hand ends it for this shot;
- at least 5 s since the first drip;
- the flow is between 0.2 and 7 g/s. Shots run 1.4 to 2.3 g/s. With no
  puck the pump ran 4.3 to 6.25 g/s on the detector's 700 ms flow (shot
  346, an empty basket), and flushes run 4.8 to 5.5 g/s
  ([flowmeter](flowmeter-j4.md)), both calculated from measured weights.
  Over 7 g/s is taken for a jump on the scale, a knock or a cup set down
  (inferred: a real pour can briefly run faster, a shot rose 7.7 g in 1 s
  once, [shot detection](shot-detection.md); it is then not pressed, the
  safe side), and no sample within 1.5 s after one counts. That keeps out
  the jump of 12 to 16 g some 2Cup brews show on the scale about 8 s in:
  the flow falls back while the weight still sits at the jump's top. On
  the jump's rising edge the flow stays in the band for about three
  samples, so a target low enough to be reached mid-jump could still fire
  (inferred; a 36 g target is far above where the jump happens);
- the sample is at most 300 ms old;
- the weight is at or over the threshold on two fresh samples, the
  second within 600 ms of the last sample below it, where threshold =
  target − (flow × lag) − drip;
- **the crossing is caught in time: the last sample below the threshold
  was at most 300 ms before the first sample over it.** It is judged by
  time, not weight, because the threshold moves with the flow. A longer
  gap (Bluetooth, a jump hold, a crossing before 5 s) means the pump may
  be near its own end: two such samples in a row end the watch with no
  press (`late`); one alone is a spike and only resets. A stale sample
  over the threshold is skipped; one below it still counts as below.
  Replayed with the detector's flow over shots 205 and 81 (targets 14 to
  36.5 g) and the empty basket 346 (30 to 60 g), at lag 500 to 2000 ms,
  every target is pressed, within 360 ms of the last sample below. In one
  seeded run with 5 % of samples dropped at random, up to 1.5 % end
  `late`; with 10 %, up to 4.7 % (host test; real Bluetooth loss is not
  measured). A target crossed more than 300 ms before the 5 s mark, or
  carried past by the 2Cup jump, gives no stop that shot (`late`, or
  `passed` below);
- **every sample 3 g or more past the target for 1.5 s, after 5 s, with
  nothing pending: `passed`** (`not_pinned` if the start was not this
  shot's 2Cup press), no press and nothing more that shot. A fresh sample
  in the band over the threshold is decided within two samples, so in
  practice this takes what the gates hold off: flow out of the band, only
  stale samples, also after a caught crossing (its confirm window has
  closed by then). It ends the watch before it advises a hand stop, so
  that advice is never followed by a press of the logger's. The 1.5 s, as
  long as the jump hold, lets a knock that falls back under target + 3 g
  within 1.5 s go: a 14 g knock at 25 g still ends in a stop press on the
  real crossing (calculated, host test). A knock that stays, or two
  samples 1.5 s apart across a Bluetooth gap, ends it;
- **the pump is still running on two signals: the display's shot timer
  rose within 300 ms, and a flowmeter edge was stamped within 250 ms.**

It acts at most once per shot, and logs each outcome on the serial
console and as a `target` event on the live stream (a press fault with its
verdict). Every outcome without a press but `hand` prints the
stop-by-hand rule below, and so do a press fault and a refused press,
unless a lever line is high: then the advice under "Pressing a lever"
instead (the live `fault` event carries `held`; a refusal with a line
high is `refused_line_high`). A 1Cup, 2Cup or Water line held by a
shorted relay or a cable bridge during the pour reads as a hand press
(`hand`), with no held-line advice; a Steam line held refuses the stop
press, and the line is named with the power-switch advice. Silent: a yield scale lost
mid-pour, the detector ending the pour before a decision (a lift, a
choked puck ended as flat), and a shot past the target by less than 3 g,
or for less than 1.5 s, when it ends. If a check fails at the threshold it does not press. **When
anything is missing it does nothing, and the machine's own program ends
the shot**, on this machine at the maximum program: any outcome but a
stop press gives such a shot.

**What can still go wrong: a press just after the machine stopped by
itself starts a new cycle.** The two pump signals trail pump-off by up to
about 0.3 s, so a threshold reached in that time still presses an idle
machine, and the cup gets a second full program. Nothing detects that
afterwards. Only margin prevents it: **set the 2Cup program to end at
least 6 g above the target** <!-- fact:target-margin@1 6 g --> (inferred, for shots).
The press is safe if it lands before pump-off. It lands at most 600 ms
of pour after the last sample below the threshold, plus the sample's
age, up to 300 ms more; the pump then stops `lag` later.
The program must end that far past the target, plus what `lag` set below
the true scale lag adds, plus the drip error. At 2.3 g/s, a shot's
highest flow: 0.9 s × 2.3 ≈ 2.1 g, plus 0.4 g of drip error, about 2.5 g.
That holds with `lag` at 950 ms, where shots 354 to 377 show no
shortfall. At the default 500 ms, about 450 ms short by shots 347 and
349, add about 1 g: 3.5 g. The 6 g covers either, plus the two terms the
derivation leaves out: the flow rising after the 700 ms flow estimate,
and `lag` set further below the true lag (each 100 ms short adds 0.23 g
at 2.3 g/s). Near
7 g/s (an empty basket, a flush) the same terms give about 6.7 g plus a
drip of 2 to 3 g beyond the lag term (shot 346 gained about 6 g after its
hand stop), so 6 g is not enough there. On this machine the 2Cup program
is 60 s of free flow through an empty basket, the maximum it accepted
(set by the owner, 2026-12-15, [switches](switches-j2.md)); with a puck
it ends well past 42 g (the owner's statement, not logged).

**With the program at the maximum, a shot the logger does not stop runs
on.** Any outcome but a stop press leaves the pump running, and so does
a stop press the machine ignores (twice,
[below](#drivetest-on-the-machine)). **Judge by
the display's shot timer, never by the weight: if its tenths are still
changing 3 s after the cup passed the target, stop it at the lever.** A
number that stays put is not counting: the display keeps the final value
for about 5 s after the pump stops, decimal point lit
([display bus](display-bus.md)). Water keeps reaching the cup for seconds
after the pump stops (shot 346 gained about 6 g after its hand stop;
[flowmeter](flowmeter-j4.md) saw 17 s of it after a flush), so a cup
still filling does not mean the pump still runs, and a press on a stopped
pump starts a new cycle. "Passed the target" is the scale's own reading
with the cup tared on it.

**Otherwise, do not stop a 2Cup shot at the lever while a target is
set.** If the logger has already stopped it, the press starts a new
cycle. If the person presses first, the logger sees it and does not
press. A hand on the lever during the ~225 ms stop press keeps the line
high past the limit and reads as LINE HELD: a false shorted-relay fault,
latched until reboot.

- **drip**, default 0.4 g: `yield_final_g − yield_at_stop_g` on 23 2Cup
  shots stopped by the machine's own program, 2026-12-08 to 12-15, read
  from the server: 0.2 to 0.8 g, median 0.4. Those shots ended at 36.9 to
  40.3 g, median 38.2. Both are measured from the detector's flat stop,
  not from pump-off, which comes earlier; what reaches the cup between
  pump-off and the flat stop falls to **lag**. [Shot
  detection](shot-detection.md#overshoot-after-the-stop) gives +0.20 g two
  seconds after the flat stop, on another set of shots; the 0.4 g reads
  later and includes the load cell's drift.
- **lag**, default 500 ms: from the scale reading to the pump stopping
  (Bluetooth, the scale's filter, the loop, the press). The default is
  assumed. This board runs at 950 ms since 2026-12-17: 500 ms plus the
  0.45 s of flow that shots 347 to 352 ran over (calculated; results
  below). A longer `lag` also lowers the threshold further when
  the flow jumps (lag × the rise), so a knock or nudge that raises the
  flow can stop a shot early: at lag 1000, target 36, a +3 g nudge at 28 g
  fires at about 31 g (simulated; the pump is running, so it only stops
  the shot early). Settings where the threshold could fall under 5 g at
  7 g/s are refused, at `target` and again at boot (a setting saved by
  older firmware that fails is turned off in RAM).
- From firmware 0.21.0 (record format v7) the shot record says what
  `target` was set to (`lag` and `drip` too), what the watch decided and
  when the stop press fired; the server sets `stopped_by = 'auto_weight'`
  on a shot the logger stopped ([record format](record-format.md), "Stop
  at a target weight"). Yields and stop times with a target on and off
  are not comparable. Records from 0.20.x say none of this: of those, only
  the firmware version (0.20.0 or later) hints at a target.
- Showing the `target` event in the web app is not built.
- **On the machine, firmware 0.20.0, `target 36`, coffee, lag 500 ms
  (2026-12-16): shots 347 and 349 stopped by the logger**, 36.6 and
  36.3 g at the stop, 36.9 and 36.8 g final, at 1.8 and 1.9 g/s. Both
  about 0.85 g over: about 0.45 s of flow. On 0.22.0 at lag 500 ms,
  shots 351 and 352 (ratio target 36.0 g) ended 0.8 and 1.0 g over, so
  `lag` was set to 950 ms (2026-12-17).
- **On the machine, firmware 0.22.0, ratio target 35.85 to 36.43 g,
  coffee, lag 950 ms, drip 0.4 g (shots 354 to 377, 2026-12-18 to
  12-21): every 2Cup shot, 11 of 11, stopped by the logger.** The other
  records in that range are two steam draws and pours with no lever
  press matched (rinses, scale fragments); none pressed. Final weight
  minus target: −0.44 to +0.68 g, mean −0.02 g, σ about 0.36 g, at a
  mean flow of 1.7 to 2.3 g/s (measured, from the server). The error
  barely follows the mean flow (r = 0.22 on 11 shots, calculated), so
  the spread is not a `lag` mismatch; its cause is unresolved. With the
  mean this close to zero, `lag` stays at 950 ms (the owner's
  decision).
- An empty basket (shot 346), on firmware whose flow ceiling was 5 g/s:
  no press; stopped by hand at about 14 s and 65 g, ended at 70.7 g. On
  the same curve 0.20.1 presses at 33.9 g in the host test.
- **On the machine, firmware 0.20.1, `target 36`, empty basket, lag
  500 ms, drip 0.4 g (shot 350, 2026-12-16): stopped by the logger.** No
  hand touched the lever (the owner's statement); no fault latched; the
  console was not logged. Replayed from the record with the detector's
  flow (calculated, samples about 90 ms apart): the last sample below
  the threshold 32.3 g at 7.83 s, the crossing caught at 7.92 s (33.0 g,
  6.4 g/s, threshold 32.4 g), confirmed at 8.04 s (33.5 g), the press
  there. The flowmeter stopped counting at 8.34 s; the machine timer
  read 10.4 s of a 60 s program. 40.0 g final: 4.0 g over the target,
  6.5 g into the cup after the press weight (shot 346 gained about 5.7 g
  after its hand stop at a similar flow).

### A target from a brew ratio

From firmware 0.22.0 a shot's target can be the dose times the bag's
brew ratio: 18.2 g in at 1:2 stops at 36.4 g. The code is
`saw::resolve` in `firmware/src/stop_at_weight.h`.

- **The ratio belongs to the bag.** `bean.ratio` (yield over dose,
  1 to 4) <!-- fact:ratio-bounds 1 to 4 --> is set in the web app. The server sends the loaded bag's ratio to
  the board on the live socket, `{"ev":"config","ratio_pm":2000}`, when
  the board connects, when a bag is loaded and when the loaded bag's ratio
  is edited; 0 means the loaded bag has none. The board saves it like `target` (a flash write,
  so only when no shot or pump runs) and keeps using it while the server
  is away. `target ratio <r>` and `target ratio off` set it by hand, until
  the server next sends one.
- **The dose is the board's own reading.** The latest weighing on the
  dose scale (the scale bound to the dose role) of 12 to 24 g, completed
  at most 10 min before first drip (chosen: weigh, grind and pull in one
  go; a dose weighed before a long warm-up falls back). The first real
  shot after it uses it up (valid, not a placement, at least 15 g final,
  the server's fragment rule), so a knock at the lever press or a piece
  split off in pre-infusion that reaches the pour first does not take it.
  A weighing on the cup scale never counts, so a cup set down is not
  taken for a dose. The server still attributes the shot's dose itself
  afterwards.
- **The board computes the target at first drip,** so the stop never
  waits on the network. The product must lie from 25 to 42 g
  <!-- fact:ratio-target-range 25 to 42 g -->
  (1:2 covers doses up to 21 g); every product in that range passes the
  `target` checks with any `drip` and `lag` they allow. **The upper end
  is the margin rule above:** the 2Cup program must end at least 6 g
  above the target, and with a puck its end is known only as "well past
  42 g" (the owner's statement, not logged). 42 g is the owner's cap
  until a full 2Cup program run with a puck is logged; a higher limit
  needs that run's end yield minus 6 g.
- **The saved `target` is the fallback:** with a ratio saved and no
  usable dose, or a product out of range, the shot stops at the saved
  `target`, and the serial log says why. With the 2Cup program at the machine's maximum, a shot the
  logger does not stop runs on, which is why there is always a fallback.
- **A ratio never turns the stop on.** With `target off` it does nothing,
  and it changes only the weight the stop press aims at, never whether
  the press may fire (the rules above all still apply).
- The record says which it was, with the ratio and the dose (format v8,
  [record format](record-format.md), "Stop at a target weight"). Records
  before 0.22.0 do not.
- A ratio pushed from the server is an input from the network to the
  board's stop weight, within 25 to 42 g. The service assumes a trusted
  network ([architecture](architecture.md)).

### Testing it on the machine

After the `press` test has passed and JP2 and JP3 are fitted:

0. Firmware 0.20.1 or later.
1. Reprogram 2Cup to end well above the target (at least 6 g; the
   machine's maximum is fine, but then a shot the logger does not stop
   runs on until a person does). Test with coffee: an empty basket runs
   near the 7 g/s ceiling, where the margin is not enough, and its lead
   and flow are not a shot's. Mark empty-basket records excluded.
2. `target 36`; `target` shows the setting and `press now: ready`.
3. Pull a 2Cup shot with coffee and stand at the lever. Do not stop it by
   hand unless the display's shot timer is still running, its tenths
   changing, 3 s after the cup passed the target: never by weight alone,
   the cup keeps filling after the pump stops.
4. Record the yield the shot ends at and the `# target` and `# press`
   lines. A consistent error is `lag`: raise it if shots end above the
   target.

## Testing the relays (`drivetest`)

`drivetest 2cup` (firmware 0.24.0) answers one question: is a relay of
the 2Cup pair shorted? The two are in series, so one that has failed
short leaves every press working and its partner as the only barrier,
and the press check finds only some of those
([above](#two-relays-in-series)). **Built, host-tested, and passed on
the machine; never run against a shorted relay**
([below](#drivetest-on-the-machine)). It does not time the gate.

It is typed by a person standing at the machine, and nothing calls it by
itself: no schedule, nothing at boot, no first-press hook. It actuates
the machine: it starts a 2Cup flush and stops it, about 10 s of water
(calculated: three gaps of 3.2 s and four windows). A jug goes under the
group, **not standing on the cup scale**: a flush that the scale sees is
recorded as a 2Cup shot like any other and can use up a weighed dose.
An agent never sends it.

**What it does**, 3.2 s apart from the end of one arm window to the start
of the next (the press guard's 3 s gap holds between any two):

1. **A normal press starts the flush.** The lever line must read high and
   the machine's shot timer must be seen counting within 4 s. This is the
   positive control: no verdict on the relays without a press seen on
   the tap and a cycle seen on the display.
2. **Relay 1 fired alone**, through the same arm window, bounds and µs
   sampling as a press. With a sound partner the line stays open. With
   relay 2 shorted the lone fire closes the line: the window is disarmed
   once the line has read high for 300 µs without a break, so the press
   is as short as it can be made. Whether the machine takes so short a press, and so whether
   the flush stops, is not known.
3. **Relay 2 fired alone**, the same for relay 1.
4. **A normal press stops the flush**, and the timer must stop counting
   within 4 s.

A lone fire or the stop press is only ever sent on a pass of `loop()`
that reads the timer counting. Into an idle machine a lone fire through
a shorted partner would start a cycle, and a stop press would start one
that nobody stops. The timer reads "counting" for up to 0.5 s after it
stopped, so a cycle that ends by itself in that half second is not
covered; with the 2Cup program at its maximum that does not arise.

**PASS** needs both lone fires quiet on the line, the timer counting
after each, and the timer stopped after the stop press. The timer counts
through the pre-infusion pause, so the pause is not taken for a stop
(observed by the operator on the glass, not captured:
[display bus](display-bus.md)).

**A finding** names the *other* relay of the pair. It is one of:

- the lever line read high for 300 µs without a break, over at least
  three samples, starting within 20 ms of the fired channel's rise, with
  the partner's channel not fired. In a press the line rose 0.3 to
  0.7 ms after the triggers (measured, [above](#two-relays-in-series));
  the 20 ms is wide on purpose. A rise later in the window is taken for
  a hand on the lever and is no finding; shorter blips are not either,
  and they do not end the window, so a contact that chatters as it
  closes is still seen;
- the line read low, but the timer stopped right after the lone fire and
  never counted again: the machine as detector. A relay that conducts
  only partly could press while the tap reads low (inferred; never
  seen). A cycle seen counting again after the fire and stopping later
  has ended by itself and is no finding.

A finding latches a drive fault (no `press`, no `target` stop until a
reboot) and prints: machine off at its power switch, JP1 to JP3 off,
meter the relay outputs open at rest.

**"Stopped" and "counting" come from the display**, and the display can
drop out: frames are lost during each arm window, and bursts of dropped
edges at pump start have cost about 2 s of traffic
([display bus](display-bus.md)). So the test reads three states. A reading
counts only with a frame decoded in the last 300 ms, which is less than
the 0.5 s a silent timer takes to read "not counting": a dropout reads
as nothing, not as stopped. With no such frame the test concludes
nothing and fires nothing; after 3 s of that it ends as INCONCLUSIVE.
"Stopped" is believed only when read without a break for 0.7 s by
passes of `loop()` no more than 250 ms apart, and never inside the
1.2 s after an arm window. A pass of `loop()` more than 1 s after the
last ends the test (a network connect that blocks can take 5 s:
nothing was watched meanwhile), and so does 30 s in all.

**No verdict** (NOT RUN or INCONCLUSIVE) when: the start press never
showed on the line; the timer never counted; the cycle ended by itself;
a lone fire went wrong (latched too); the stop press did not show, or
the timer went on; the display stopped decoding; `loop()` stalled; the
30 s ran out; or `drivetest stop`.
The test also ends when a lever line reads high, twice 0.5 ms apart,
outside its own windows. That is a hand on a lever, whose press would
read as a finding, or a line held high: the output says to switch off at
the power switch unless a hand was on the lever.

**An ending without a verdict, once the start press has gone out, says
the flush may still be running**: stop it at the lever if the shot timer
is counting. Where a lever line is or was held high it says the power
switch instead, and never both. A finding says the power switch.

**While it runs** every other serial command is refused (a blocking
`selftest`, a tap switched off or a `reboot` would each read as a
finding or leave the flush running), and `target` does not press. The
hold on `target` lasts past the end of the test, whatever ended it,
until the timer has stopped, the brew guard is clear and the pour has
left the detector: the flush is not a shot a person started at the
lever. That takes about 5 s after the flush (the flowmeter's window).
**A 2Cup shot started inside that time is not stopped by the logger**:
the hold lasts through it. The console says when `target` is held, when
it is free again, and warns once when a pour starts under the hold
(from firmware 0.24.1 not for the test's own flush, below);
`drivetest` shows it. The result is printed where the test was started.

It refuses to start with a drive fault latched, the display or switch
tap off, no display frames, a lever line high, a shot pouring or
settling on the cup scale, or the brew guard saying the pump may run.
The same is checked again on the pass that sends the start press.

Limits:

- **2Cup only.** JP1 is open, and the test needs a program longer than
  itself: the 1Cup program here was set by a 12.6 s hold
  ([switches](switches-j2.md)).
- **Whether the machine takes a press during the pre-infusion pause is
  not known.** The first lone fire comes about 3.5 s after the start
  press and may fall in the pause. If the machine ignores presses there,
  the machine-as-detector check sees nothing for that relay, and a
  partly conducting partner passes.
- A short that shows only at another temperature is not found.
- A press by hand shorter than one pass of `loop()`, between windows, is
  not seen. Its stop reads as a finding. So does a hand that lands on
  the lever in the first 20 ms of a lone fire's window.
- The stop press goes on the display's word alone, up to 0.5 s old;
  `target` asks for the flowmeter too. A program ending in that half
  second gets a press that starts a new cycle; the result is then "the
  timer went on counting".
- A stop that is not a press, within 1.9 s of a quiet lone fire, reads
  as a finding: a program that ends just then, or the machine switched
  off.
- Both relays shorted is not a case for this test: the line is high at
  rest and every press is refused.
- It is as periodic as the person running it. Nothing records a run; the
  result goes to the console, and `drivetest` shows the last one since
  boot.
- A flush seen by the cup scale is recorded as a shot with nothing
  marking it as a test: exclude it by hand.
- The logic is host-tested (`firmware/test/host/drivetest_test.cpp`). A
  run on the bench with one relay bridged needs a stand-in for the
  machine's timer and has not been done, so the test has never been seen
  to report a finding on hardware.

### `drivetest` on the machine

Four runs, three of them passed, typed by the operator, the machine
idle, the first three on firmware 0.24.0 and the fourth on 0.24.1. The
times are measured (the console's lines); water, pump and display are
what the operator saw. Between the second and the third the operator
remade the cables; the J2 branch cable, from the T-piece to the board,
had a loose crimp.

- **2026-12-23: NOT RUN, the machine ignored the start press.** The
  press read as pressed at the tap (relays 220.8 and 223.2 ms, the lever
  line high for 220.7 ms), but no water ran, the display stayed at 95 and
  the timer never counted. No relay was fired alone and no fault latched.
  The lever line fell 0.1 ms after the first relay opened, not 3.2 ms.
  That fits a 2Cup line open between the board and the machine (inferred:
  the slow fall is taken to be the machine's input discharging), with the
  +5 V common still reaching the board, since the tap read high. The last
  shot before it, on firmware 0.23.0, had been stopped by `target`;
  between the two the board was handled (its USB cable replugged, 0.24.0
  flashed). Whether a cable was touched between this run and the next is
  not recorded.
- **2026-12-24: PASS.** The start press started the flush. Relay 1 fired
  alone for 220.6 ms and relay 2 for 222.9 ms; the lever line stayed low
  both times and the cycle ran on. The stop press ended it: the line fell
  3.3 ms after the first relay opened, as in the `press` test of
  2026-12-15 (3.2 ms), and the pump stopped. On the start press the line
  dipped 3 µs after it first rose (40 edges), so that press's own
  shorted-relay check says nothing; the stop press read cleanly (44
  edges). Whether the dip has to do with the ignored press of the day
  before is not known. The two 2Cup shots pulled after the run were
  stopped by `target`.
- **2026-12-29: PASS, on a new J2 cable.** Both presses landed: the line
  fell 3.5 ms after the first relay opened on the start press and 3.4 ms
  on the stop press (30 and 48 edges), with no dip flagged on either.
  Relay 1 alone read quiet for 220.6 ms and relay 2 for 222.9 ms. The
  flush started, and the water stopped by itself on the stop press.
- **2027-01-01: PASS, firmware 0.24.1.** Both presses landed: the line
  fell 3.3 ms after the first relay opened on the start press and 3.2 ms
  on the stop press (38 and 36 edges), with no dip flagged on either.
  Relay 1 alone read quiet for 219.7 ms and relay 2 for 222.8 ms. The
  water stopped by itself.

**The ignored presses are put down to a loose crimp in the J2 branch
cable** (inferred). The operator found the crimp (stated, not metered;
which conductor is not recorded), and no press has been ignored since the
cables were remade. Whether the new cables were metered before power is
not recorded. Besides the run of 2026-12-23, the machine ignored the stop
press of `target` on two shots, on 2026-12-27 and 2026-12-28, each the
second shot of its day, 2 to 3 minutes after a first that was stopped
(the server had excluded the first of the two as a cup placement). After
the press the flowmeter counted at least 55 more (still counting at the
last sample) and 57 more (until the machine was switched off at its power
switch), where five stopped shots counted 4 to 6; the cups ended at
63.6 g and 45.1 g against targets near 36 g. On the new cable the machine
took eight relay presses on record: the two of each run of 2026-12-29
and 2027-01-01, and, on 2026-12-29, the stop press of four shots in a
row, 2 to 4 minutes apart. Four hand presses (two 2Cup,
two 1Cup) read at the tap, which shows those two line conductors carry;
they do not test the drive path. The fault was intermittent, so a handful
of presses does not show it is gone.

What a PASS shows: on that day neither 2Cup relay closed the line with
its partner fired alone. It does not show that the test finds a short.

**The machine can ignore a stop press of `target`, and the logger
reports it as done.** Seen on the two shots above: the record says
`pressed`, which the server stores as `stopped_by = 'auto_weight'`, while
the flowmeter counted on. By the code, no stop-by-hand advice is printed,
there is no second press and no fault latches. That the two failed like
the first run's press is inferred: their fall delay is not recorded. Only
the person watching the display's timer catches it ([above](#stopping-at-a-target-weight-target)).

In the first two passing runs the cup stood on the scale, against
[the rule above](#testing-the-relays-drivetest): each flush was recorded
as a shot and excluded by hand. On firmware 0.24.0 the console then
warned both times that the shot is not stopped by the logger and to stop
it at the lever, although the pump had already stopped. **After a PASS
the pump has stopped: do not press**, a press would start a new cycle.
From firmware 0.24.1 a PASS prints that the flush has stopped and not to
press, and the warning is kept for a pour that begins under the hold: it
is not printed for a flush whose pour the detector had seen while the
test ran. Two cases are not told apart: a flush whose pour is seen only
after the test ended is warned about like a new shot, and a cycle started
before the flush's pour has left the detector is not warned about. So the
warning now says to stop at the lever only if the shot timer is counting,
and it is left out after advice to use the power switch. In the run of
2027-01-01 the PASS line and the do-not-press line were printed and no
warning followed. That does not show the warning is left out for the
test's own flush: the cup did not stand on the scale, so the detector
saw no pour and no shot was recorded, and 0.24.0 would not have warned
either. That decision is host-tested only.

## Not built

- **A check of each pulse as a window, in service**: built into `press`,
  180 to 300 ms ([above](#pressing-a-lever-press)). What it is for: `Q` high shortly after the trigger and
  low after the longest allowed width. This would catch an
  open capacitor (pulse too short) and an open resistor (pulse held).
- **A timer interrupt that drops the gate enable**: built into `press`, at
  600 ms ([above](#pressing-a-lever-press)). What it had to meet: The limit has to sit after the point where the gate's
  own pulse is checked as ended (above 500 ms) and well below 2 s. The
  interrupt must run from RAM or a flash write holds it off: that means
  allocating it as a RAM interrupt and calling only RAM-safe functions
  from it, which the Arduino timer helpers are not by default. Read on
  arduino-espressif32 2.0.17, the core `platformio.ini` pins:
  - `timerAttachInterrupt()` passes flags 0 and is held off while the
    flash cache is disabled; attach with
    `timerAttachInterruptFlag(…, ESP_INTR_FLAG_IRAM)`.
  - The handler clears GPIO38 by writing `GPIO_OUT1_W1TC_REG` bit 6.
  - If the same interrupt takes the pulse samples it re-arms its own
    alarm, with `timer_group_set_alarm_value_in_isr()`;
    `timerAlarmWrite()` is not in RAM.
  - That core's defaults: the task watchdog is 5 s, panics, and watches
    only CPU0's idle task (the main loop is not subscribed); the
    interrupt watchdog is 300 ms; every panic writes a core dump to
    flash, which bears on invariant 2; a panic restart is a CPU reset
    (`RTC_SW_CPU_RST`), which does not reset the pins' output latches.
- **What a failed pulse check does**: `press` drops the gate enable,
  latches the fault in RAM and refuses to arm until a reboot. Not built:
  writing the fault to flash once the machine is quiet, so that a reboot
  does not clear it.
- **A minimum gap between arm windows, in hardware.** `press` refuses
  under 3 s after the last press, in firmware only. Each window is
  bounded; in hardware the gap between them is not, so runaway firmware could chain windows into one
  press longer than 2 s. Candidates: a second one-shot stage or an RC
  lockout on the gate trigger. The gate chip's spare channel is the
  obvious part; on the PCB its inputs are tied off, so using it is a
  rework.
- **Re-timing the gate while idle.** Every normal arm ends the gate early,
  so a gate timing resistor that fails in service stays hidden;
  `drivetest` does not time the gate either. Timing the gate alone on a schedule, with the machine
  idle, would find it.
- **A loaded bench test of the output**: 5 V through 100 Ω and the relay
  pair into a resistor to ground standing in for the pull-down (50 kΩ, and
  a few kΩ for the unfavourable case), measuring whether the node reaches
  a logic high. A relay into a short proves only that it closes.

## Open questions

- The firmware does not act on a stop press the machine ignores
  ([`drivetest` on the machine](#drivetest-on-the-machine)): the verdict
  stays PRESSED and the record says `pressed`. The one ignored press with
  a measured fall delay fell after 0.1 ms; presses that landed fall after
  3.2 to 3.5 ms. The serial console flags a delay under 3.0 ms ("delay
  outside the measured range"), which nobody watches in service and no
  record keeps. A flowmeter that counts on after the press is not checked
  at all.
- Why each lever line takes 3 to 4 ms to fall after its relay opens, and
  how that changes cold, hot and from board to board. The shorted-relay
  limits rest on it.
- The one-shot argument was derived for one lever. Nobody has walked it
  through two levers on a shared common. The conclusions look unaffected.
- The widths warm: not measured, the run dropped by decision
  ([the gate](#the-gate-decided)). The order the built limits keep: longest drive pulse,
  then shortest gate pulse, then longest gate pulse (at most 500 ms), then
  the firmware limit, then 2 s.
- The shortest press the machine latches ([switches](switches-j2.md)). A
  lower limit for a pulse check has to sit above it.
- The machine board's pull-down on the lever lines, and the input
  threshold of its microcontroller. No figure for the threshold has been
  checked against the STM32F030 datasheet.
- The relay's leakage and operate current at the temperature inside the
  case, and that temperature.
- Whether pressing the display's two buttons the same way is worth
  building. It would need four more relays, four more one-shot channels
  and up to eight pins against four free. Its attraction is that the
  display would confirm every step. Which end of the display link sends
  the button frame is not recorded.
- Whether a controller beyond stopping at a weight gains anything. The
  noise-floor result ([shot detection](shot-detection.md)) leaves it open.
