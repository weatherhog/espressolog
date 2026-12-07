# The flowmeter (J4)

The machine has one flowmeter, on the suction side between the tank and the
pump. Its three-wire harness plugs into **J4** on the control board. The
logger taps the signal conductor and counts pulses.

**What works:** the path from the sensor to the database. Pulses are counted,
stored raw per sample and uploaded with the shot.

**What is unresolved:** what the counts mean. In circuit, the tap counts
about 2.5 times the datasheet rate on a free flush, and a shot counts about
5 times what the datasheet predicts for an *assumed* inlet volume. Pump
electrical noise is ruled out as the cause. Two readings remain and the
measurement that separates them has not been taken. **Until it has, a pulse
count is not a volume.** Read [What the counts are](#what-the-counts-are)
before using `inlet_pulses` for anything.

Grades used below: **measured** (an instrument reading, with its date),
**datasheet**, **observed** (seen, not instrumented), **calculated**,
**inferred**, **assumed**, **unresolved**.

Related: the divider arithmetic and tolerance corners are in
[`taps-and-dividers.md`](../taps-and-dividers.md); the water circuit is in
[`hydraulics.md`](hydraulics.md).

---

## Before touching J4

- **The `+` conductor has a rule of its own.** It is stated once, in
  [`CLAUDE.md`](../../CLAUDE.md) under "The J4 `+` rule", and it is not
  repeated here. Read it first. Nothing in this document connects anything
  to `+`.
- **Two fits of a J4 tap have faulted the machine with `E01`.** Both are
  described under [E01 incidents](#e01-incidents). Meter the tap before it
  touches the machine and record how it is built.

---

## The sensor

Digmesa `#932-9525-B`: an FHKSC with a 1.00 mm orifice in the 0° variant.
Identified twice: by the label on the part (`DIGMESA IPSACH / 932-9525-B /
14/01/20 / 1.0mm`, read 2026-10-09) and by the datasheet that names that part
number (`932-952x-Bxxx_GB_20V_V04.pdf`, Digmesa AG). Ascaso's part number for
it is `I.2560`.

| | | grade |
|---|---|---|
| K-factor | **2382 pulses/L**; the datasheet prints 0.41 g/pulse (1000/2382 is 0.42) | datasheet |
| Flow range | 0.033 to 0.40 L/min (0.55 to 6.67 ml/s) | datasheet |
| Pressure | −1 to +0.3 bar: a suction-side device | datasheet |
| Supply | +3.8 to +20 VDC, under 8 mA | datasheet |
| Signal | open-collector NPN; saturation under 0.7 V, load max 20 mA, leakage max 10 µA | datasheet |
| Output | square wave, about 50 % duty | datasheet |
| Accuracy | ±2.0 %, repeatability under ±0.25 % | datasheet |
| Temperature | −10 to +65 °C | datasheet |
| Mounting | horizontal, contacts facing up | datasheet; confirmed as installed 2026-10-09 |

Notes on the table:

- **The flow range is where K is specified, not a hydraulic limit.** A rate
  above it does not show a fault; it shows that 2382 may not apply.
- **3.3 V is below the supply minimum.** A "+2.8 V" figure found in other
  Digmesa material belongs to a different product.
- **The four mounting variants are four part numbers** (`-B`, `-B90`, `-B180`,
  `-B270`), each with its own K. Figures such as 2386, 2476 and 2436 belong
  to the family, not to mounting positions of this part.
- **Digmesa recommend calibrating in the installation**: the pulses per litre
  depend on medium and installation. The logger stores raw pulses and never
  millilitres, so a calibration can be applied or revised later.
- The datasheet describes the sensor as made for vibratory-pump coffee
  machines, installed between the water container and the pump. That matches
  the plumbing found in this machine ([`hydraulics.md`](hydraulics.md)).

At the datasheet K an espresso inlet flow of about 2 ml/s is about 4.8 Hz,
and the top of the rated range is 15.9 Hz (calculated). At 50 % duty and
16 Hz the half-period is about 31 ms.

---

## The connector

J4 is a 3-pin JST XH (`XHP-3` plug on the harness, `B3B-XH-A` header on the
board). It carries ground, the sensor supply and **one** signal. The
community schematic shows two flow nets (`Flow-P1`, `Flow-P2` on PA8 and
PA9); only one signal reaches this connector. Which MCU pin it lands on is
untraced.

| Marking | Role | Lead colour | Reading (measured 2026-10-04) |
|---|---|---|---|
| `T` | ground | yellow | continuity to J5 pin 1 (`VSS`) |
| `+` | +5 V sensor supply | green | 5.0 V, steady through a flush |
| `#` | signal | black | 0.3 V parked; 2.5 V averaged during flow |

- **`+` is the middle conductor**; `#` and `T` are the outer ones (read off
  the plug, 2026-11-24). On the PCB, which outer pad is which is set by
  `J4_T_PIN` in `hardware/pcb/gen_schematic.py`; see
  [`hardware/pcb/README.md`](../../hardware/pcb/README.md).
- The roles are measured. That the roles belong to the markings `T`, `+`, `#`
  rests on a worn label on the sensor; `T` is confirmed independently by the
  continuity test.
- **Positions come from the physical plug, never from a list in prose.** A
  mirrored plug puts `#` on ground and faults the machine (incident 2 below).
- Continuity from the board header's pins to the J5 ground pad gave no beep;
  the same test in the harness lead worked. The cause is not known. If you
  need continuity to J4, probe the harness.

### The `#` node

Measured unpowered in resistance mode, 2026-10-04:

| | |
|---|---|
| pull-up, `#` to `+` | 10.04 kΩ |
| pull-down, `#` to `T` | 147.4 kΩ |
| source impedance (the two in parallel) | 9.4 kΩ (calculated) |
| idle-high level | 4.69 V measured; 4.681 V calculated from the two resistors |
| low level | 0.3 V measured |

- **`#` pulses low.** The high level comes from the board's pull-up.
- **`#` does not reliably idle high.** At rest the output is on or off
  depending on where the turbine stopped. A parked 0.3 V is normal. It is
  also what a shorted conductor reads, so a low reading does not show that
  the sensor is healthy.
- What reaches the MCU pins is conditioned to 3.3 V logic on the board. J4
  carries the raw 5 V open-collector output.

### The tap

**100 kΩ series, 220 kΩ shunt to ground, junction to GPIO6.** That gives
3.13 V at the pin for a high (calculated from the measured node) and
disturbs the node by 134 mV, 2.9 % (calculated; the unloaded level it is
calculated from is measured).

- **Never 150 kΩ in the series leg.** It looks fine nominally and fails its
  tolerance corner by 45 mV. The corner arithmetic is in
  [`taps-and-dividers.md`](../taps-and-dividers.md).
- **The series resistor sits between the GPIO and the machine line.** That is
  what keeps the tap passive. It is on the board, so the cable from the
  machine carries the raw `#` line: a cable fault to ground holds `#` low,
  which the machine reports as `E01`.
- **Never enable an internal pull-up or pull-down on the pin.** About 45 kΩ
  across the shunt collapses the level.
- **`+` is not tapped.** On the PCB it crosses the board as an isolated
  pass-through track with nothing connected to it.
- **An unplugged J4 cable counts mains hum.** With the cable out and counting
  on, the pin is a 220 kΩ node on an open lead: 546 counts and 9416 rejected
  edges in one case, 78,488 and 1,450,274 in another (measured). Switch
  counting off (`flow off`) whenever J4 is unplugged, and do not read a count
  taken in that state.
- **The record cannot tell an unplugged tap from a live one.** The flag
  stored with a shot says counting was enabled, not that the sensor was
  connected. A shot pulled with `flow on` and J4 unplugged is stored as a
  measurement of noise. Nothing in firmware guards against this.
- Other conditioning, for reference: a logic analyser on `#` needs 8.2 kΩ in
  series (about 146 µA into its clamp, calculated) and has not been tried
  again since incident 1. A tap at the MCU pins instead of J4 would need
  1 kΩ; that is a different point in the circuit and is not built.

**Counts taken on the bench rig and on the built board are separate
series.** For the 2026-10-09 measurements below the 100 kΩ sat at the
machine end of the cable; on the built board it is at the board end, so the
cable carries a different node and picks up differently. Do not compare
rejected-edge counts across the two.

---

## How the firmware counts

Source: `firmware/src/machine_io.{h,cpp}`, `firmware/src/main.cpp`,
`firmware/src/pulse_log.h`.

- **GPIO6, falling-edge interrupt.** The interrupt stamps the edge into a
  64-entry ring; `loop()` drains it. A ring overflow is counted
  (`dropped`), and means the line carried something faster than flow.
- **Glitch filter: 2 ms minimum period** (`MIN_PERIOD_US = 2000`). An edge
  closer than that to the last counted one is rejected and counted as a
  glitch. The filter limits the *rate* of false counts, not their number:
  sustained hash still counts once every 2 ms. `status` warns when rejected
  edges exceed a quarter of the counts.
- **`flow on` / `flow off`** enable and disable counting. `flow on` resets
  the glitch and drop counters but **not** `pulses=`, so read the count
  before and after a run and subtract.
- **`flow filter <µs>`** changes the filter width for a bench run (0 to
  100000; 0 disables filtering). It is refused during a shot and is not
  persisted: a reboot restores 2 ms.
- **`selftest`** proves the counting path with a known pulse train. Jumper
  GPIO8 to GPIO6, `flow on`, then `selftest`: it drives 500 pulses at
  100 Hz (arguments: count 1 to 5000, rate 1 to 400 Hz) and must report
  500 counted, 0 glitches, 0 ring drops (measured pass, 2026-10-08). It is
  the only command that makes a pin an output on a net that can reach the
  machine. **Disconnect the machine from J4 first.** On the PCB that means
  the OUT cable (J24) to the machine: pulling only the flowmeter's plug
  leaves GPIO8 on the machine's `#` line through 100 kΩ. It is refused
  during a shot and clears the recent-pulse log.
- **Per shot**, each sample stores the pulses counted since the pour was
  confirmed (`inlet_pulses`, cumulative). The pulses between the lever press
  and that point are stored separately, as times after the press (up to 256,
  from firmware 0.11.0), with their total in `pre_pulse_total`. The two
  together count every pulse from the press to the stop.
- **A flag says the tap was enabled** (`SPOOL_FLAG_FLOW_TAP`, latched at pour
  start). Without it the server stores NULL instead of 0, because a 0 from a
  board that was not counting is not a measurement.
- **No field marks a bad count.** Ring overflows and rejected edges are
  serial-console counters only. A shot whose ring overflowed is stored like
  any other.
- **Pump idle time** (`pump_idle_ms`, from firmware 0.15.0) is the gap from
  the last counted pulse to the lever press. Any counted pulse resets it: a
  shot, a flush, a hot-water draw, or noise that passes the filter.

The record layout is described in [`CLAUDE.md`](../../CLAUDE.md), "On-flash
format".

---

## What moves the meter

- **A brew or a flush** (1Cup, 2Cup): yes.
- **A hot-water draw** (lever B up): yes (observed). The machine's display
  timer does not run during one, so the timer and the flow count disagree
  about what happened. Per-shot counting starts at the shot, so a draw taken
  beforehand is not attributed to it.
- **Steam**: not established.
- **A pump that runs without drawing water**: almost nothing; 11 counts in
  one run (measured, below). This is the flowmeter's use as a diagnostic: on
  that run the lever, the timer and the pump all looked like a brew, and
  only the flow count showed that no water moved.

---

## Measurements

All of 2026-10-09 unless dated, on the bench rig, counters polled every 3 s.

### Shots

| run | yield | counted | rejected : counted |
|---|---|---|---|
| shot 1 (machine failed to prime; air in the line) | 36.5 g | 752 | 5.6 |
| shot 2 (primed, clean) | 37.9 g | 736 | 5.8 |
| pump ran, no water drawn | 0 g | 11 | 7.8 |

Shot 2 in detail:

| | pulses | rejected edges | ring drops |
|---|---|---|---|
| idle before (7 samples) | 967 → 967 | 4988 → 4988 | 0 |
| pump running, 33.2 s sampled | 981 → 1717 (**736**) | 5123 → 9371 (4248) | 0 → 629 |
| idle after (6 samples) | 1728 → 1728 | 9371 → 9371 | 629 |

- Not one count and not one rejected edge in either idle stretch.
- 25 more counts fall in the unsampled gaps at pump start and stop, so the
  total for the pump run is **761**; 736 is what the samples bracket.
- Rate over the sampled window: 736 / 33.2 s = **22.2 Hz**.
- The two shots agree to about 6 % per gram of yield.
- In the same capture the display-bus tap's edge ring dropped 6086 edges at
  pump start and 164 more during the run, and none in either idle stretch.
  The cause is not identified.
- The bracket separates pump-running from idle and nothing finer. The pump
  and the 3-way solenoid are on for the same window.

The run without water: the machine's timer ran 19.3 s; the first sample came
2.6 s in and no value was recorded before the run, so the 11 counts and 86
rejected edges were observed over **16.7 s**. The 11 is therefore a lower
bound for the whole run.

### Free flushes

Water collected in a jug on the scale, no portafilter:

| counted | collected | pulses per litre |
|---|---|---|
| 164 | 25.2 g | 6508 |
| 1209 | 204.4 g | 5915 |

Durations were not recorded. **Neither figure is a usable K-factor**: they
are 2.5 to 2.7 times the datasheet value and the cause is not known. The two
runs differ by about 10 %, so a smaller effect cannot be seen in single runs.

### On the built board

Dated counts with the tap live in the machine, for scale only:

- 2026-11-13, 1Cup flush: 257 pulses.
- 2026-11-14, two 2Cup shots stopped by hand: 288 and 371 pulses, 7.46 and
  7.56 per gram of yield.
- 2026-11-15, shot 179 (pre-infusion set to 5 s): the pulse times show the
  pump running from 0.1 to 5.1 s after the press at about 25 pulses/s, a
  trickle to 6.3 s, nothing until 8.2 s, then the pump again; first drip at
  9.86 s.

---

## What the counts are

### The size of the excess

- **Free flush: 2.48 to 2.73 times the datasheet** (5915 and 6508 against
  2382). Measured against collected water, with no portafilter, no pressure
  and nothing relieving. Whatever else is true, **the tap over-counts on a
  free flush**.
- **Shot: about 5 times, and that figure is not measured.** A shot's inlet
  volume is not its yield: the water splits between the cup, the wet puck
  and the 3-way valve's dump. Assuming 60 % of the inlet reaches the cup,
  shot 2's inlet is about 63 ml, the datasheet predicts about 150 pulses,
  and 761 / 150 is 5.1. **The 60 % is an assumption.** Every "5×" inherits
  it.

Put as volume: 761 pulses at the datasheet K is 319 ml. With about 63 ml of
inlet assumed, about 256 ml over 33 s is unaccounted for. Either that water
moved through the meter, or the counts are not volume.

### Ruled out

- **Pump electrical noise.** If the 22.2 Hz were coupling from the pump, the
  run without water would have counted 22.2 × 16.7 = 370 over its sampled
  window. It counted 11: out by a factor of 34. About 360 counts would have
  to hide in the unsampled 2.6 s to change that. The rejected-edge rate
  shows the same thing more directly: 128.0 per second with water (4248 /
  33.2 s) against 5.15 per second without (86 / 16.7 s), a factor of 24.9.
  One caution on the argument: a pump that cannot draw water is a different
  electrical load, so coupling need not be identical in the two runs. A
  factor of 25 to 34 is too large for that to explain.
- **One count per pump stroke (50 Hz).** It fitted the two flushes; the
  shots came in at 22 Hz.
- **The rejected-to-counted ratio as a signature of anything.** It was the
  same (3.32 and 3.34) on the two flushes, which ran at the same flow rate,
  and moved to 5.8 on the shots.
- **Air in the line.** Shot 1 followed a priming failure; shot 2 was clean
  and agreed to 6 %.

Always divide by the **sampled** window, not the pump-on time, when checking
these figures.

### Still possible

**(a) Water, with the over-pressure valve recirculating.** The meter is on
the suction side, and the over-pressure valve's relief returns to the inlet
upstream of the meter (inlet side traced 2026-10-09,
[`hydraulics.md`](hydraulics.md)). With the valve open, the meter sees pump
throughput, not delivered volume. At the datasheet K, 22.2 Hz is 9.3 ml/s
through the meter against 1.14 g/s into the cup. That is above the rated
range, which is no objection: the range is where K is specified, and if the
flow is really there, 2382 is not the K that applies.

**(b) Water, with a constant over-count.** Apply the free-flush factor
(5915 / 2382 = 2.483) to shot 2: 761 / 2.483 = 306 true pulses = 128.7 ml of
inlet, of which the 37.9 g yield is 29.5 %. So one constant factor, with the
valve never opening, fits shot 2 exactly, provided about 30 % of the inlet
reaches the cup instead of the assumed 60 %.

**The two differ in one number: the share of the inlet that reaches the
cup.** That number has not been measured. Experiment 1 below measures it.

Reading (a) does not explain the free-flush over-count, where nothing
relieves. If (a) holds for shots, something else still over-counts on a
flush.

**If the meter over-counts, the mechanism is not identified.** Electrical
coupling is ruled out. One candidate, from reasoning only: the turbine sits
on the suction side of a vibratory pump, and flutter or cavitation would
produce extra real optical edges that an electrical glitch filter passes.
Against it: the run without water should be its best case and gave 11
counts (unless nothing moved through the meter at all in that run, which
the record does not settle). A capture of the waveform on `#` would decide
it: the datasheet promises a square wave near 50 % duty.

Also unexplained: the rejected edges and ring overflows (128 per second,
629 overflows on shot 2) appear only when water moves with the pump.

**What the data does not show:** that counts scale with water. Shot 1 gave
752 counts for 36.5 g and shot 2 gave 736 for 37.9 g. The data supports
"water moving or not", nothing finer.

### The over-pressure valve

- **11 bar at full flow** (measured 2026-10-19): blind basket, pump on, read
  off the machine's own gauge. A blind basket passes nothing, so all pump
  output goes through the valve and the gauge reads the valve.
- **That is not the cracking pressure.** A spring relief valve opens below
  its full-flow pressure; 10 to 25 % override is typical, which would put
  cracking between about 9 and 10 bar. That range is general valve
  behaviour, not a measurement of this valve.
- So a shot at about 9 bar is **not clearly below cracking**. Whether a
  normal shot opens the valve is unresolved.
- The valve was at 11 bar when the 2026-10-09 measurements were taken
  (observed; the screw was turned on 2026-10-19 only to confirm it acts, and
  turned back). The return to 11 bar was not re-read on the gauge.
- **The valve setting is adjustable state and nothing records it.** Flow
  data taken either side of an adjustment is not comparable. It is the same
  kind of thing as the grind epoch.
- The gauge during ordinary shots reads about 9 bar, barely rises on a
  coarse grind, and goes above 9 but not far above on a very fine grind
  (observed at every shot by eye; no value recorded, never read together
  with the flow counter). **This is not evidence for or against
  recirculation.** A valve clamping at about 9 bar would look like that; so
  would a grind dialled in by someone aiming for 9 bar.

---

## Experiments that would settle it

In this order. Both need the J4 tap live.

### 1. Weigh the split

`inlet = yield + puck retention + 3-way dump`.

Weigh the loaded portafilter dry. Pull a normal shot with the cup on the
scale. Weigh the portafilter again (wet minus dry is the retention). Catch
and weigh what the 3-way valve dumps into the drip tray. Record the pulse
count for the same shot.

That gives counts per litre of measured inlet, which can be compared with
the free-flush 5915 to 6508. Near that range supports (b); far above it
supports (a).

### 2. Raise the over-pressure valve and pull one shot

Set the valve to about 14 bar (blind basket, gauge), pull one otherwise
normal shot, set it back to 11 and re-read it with the blind basket.

This moves fewer things than changing the grind, but not one thing: a
higher limit raises brew pressure, which moves flow and contact time.

**Watch the gauge during the shot.** Without it the result cannot be read:

- gauge well below about 11 bar: the valve stayed shut; the run is valid.
- gauge near 14 bar: it relieved anyway; the run is void.
- gauge between about 11 and 14 bar: void as well. A 14 bar full-flow
  setting puts cracking at 11.2 to 12.7 bar, so the valve may have been
  partly open. Lower the setting or coarsen the grind and repeat.

Compare in the same units. Counts per litre of *yield* (shot 2: 761 /
0.0379 L = 20,079) is a different quantity from the flushes' counts per
litre of collected water. With experiment 1 done, compare counts per litre
of measured inlet. Without it, compare this shot's counts per gram of yield
with a normal shot's, same grind, same session.

Record counts, yield, duration and the gauge reading. The shot is a
throwaway.

### Further runs

None of these decides the question alone.

- **Repeat the run without water, sampled over the whole pump run**
  (baseline before the lever, first sample at the lever). Coupling predicts
  about 428 counts over 19.3 s. Under about 50 confirms that counts follow
  water; over about 300 reopens coupling; in between needs thought. These
  thresholds are judgement, not derived.
- **One shot and one free flush with durations recorded**, counts read
  before and after. The existing data has a single rate point for shots and
  none for flushes.
- **Filter-width runs** (`flow filter 2000` against `10000`, one flush each
  with weight and duration, at least two runs per width). If 2 ms and 10 ms
  agree, ringing inside a few milliseconds is not being counted. A plateau
  does not prove the counts are water: any periodic source slower than every
  width tried looks the same. Do not use 20 ms; it starts rejecting real
  pulses at flush flow rates.
- **The waveform on `#`**, with a logic analyser through 8.2 kΩ, ground to
  `T`, one channel. Irregular widths or a duty cycle far from 50 % point to
  flutter. This arrangement has not been used since incident 1; build it,
  record it and watch for `E01` on first contact.

**Calibration against weighed water waits for experiment 1.** A K-factor
fitted to counts whose meaning is unknown would not transfer from a flush
to a shot.

---

## E01 incidents

`E01` is the machine's dose-control fault (Ascaso manual `MAN.29-V10`:
"Dose control fault"); `E02` is the probe fault. `E01` is what the machine
shows when the volumetric path does not behave: for instance when no pulses
arrive during a cycle. Disconnecting the tap and power-cycling cleared it
both times, and nothing is known to have been damaged.

### Incident 1, 2026-10-03: logic analyser on J4

A logic analyser was attached at J4 on two channels and a 2Cup cycle was
run. The machine showed `E01`. With J4 disconnected and the machine
power-cycled, the next 2Cup ran clean.

- **Which conductors the probes were on, and what series resistance was
  fitted, was not recorded.** The mechanism is therefore not established.
- The two captures (`2026-10-03-flowmeter-j4-idle.sr`, `…-null.sr`) show no
  edges on either channel, one steady low and one steady high. Unconnected
  channels in the same captures look the same, so the captures cannot show
  which nets were probed.
- Leading hypothesis (inferred): one probe was on `+`. The analyser's inputs
  are not 5 V tolerant, and its clamp would pull the sensor's supply toward
  3.3 V, below the 3.8 V minimum, at up to about 12 mA with no series
  resistor. The sensor then stops pulsing. Other explanations fit the same
  data.
- The analyser input used has not been re-checked.

### Incident 2, 2026-11-13: mirrored branch plug

The first fit of the J4 branch on the built board. On a 1Cup flush the
display timer ran to 13.6 s and the machine showed `E01`. The logger counted
no pulses.

- Cause (measured by meter): the plug on the board side had `#` and `T`
  swapped, which put `#` on the board's ground and held the flowmeter
  output at 0 V. The machine saw no pulses.
- The current through the short was about 0.5 mA, the sensor's own "on"
  current through its 10 kΩ pull-up (calculated).
- Fixed by swapping the two contacts; the next flush counted 257 pulses and
  the machine ended the cycle itself.
- It got through because the plug was checked by wire colour instead of by
  meter. **The correct plug looks mirrored next to the machine-side plug**,
  because the board header faces the other way.

That flush ended at 11.7 s, although this machine's 1Cup is set to about
10.5 s, and the faulted cycle ran to 13.6 s. That suggests the machine uses
the pulse count during a cycle, not only its stored time. How is not
established.

### What to take from them

- **Meter a tap before it touches the machine**, pin by pin, against the
  table in [`hardware/pcb/README.md`](../../hardware/pcb/README.md). `#` to
  board ground must read about 320 kΩ, not 0.
- **Record the tap as built before powering it**: series value, shunt, which
  conductor each wire is on. Incident 1 cannot be diagnosed because this was
  not done.
- **Watch the first cycle after any change at J4.**

A tap on J4 that changes what the machine does breaks the project's first
invariant (Phase 0 never actuates). Both incidents were that.

---

## A filter capacitor: not fitted

10 nF across the shunt has been considered and never tried. Calculated: the
divider's source impedance at the pin is 73.1 kΩ, so 10 nF gives a 218 Hz
corner and a 1.6 ms rise against a 31 ms half-period.

- It would barely touch anything near 150 Hz (−1.7 dB).
- It would remove bursts fast enough to overflow the ring, if that is what
  the overflows are.
- It may make things worse: the falling edge becomes a ramp of about 1 ms
  through the noise band, and a slow edge in noise can fire the interrupt
  several times.
- It would not load the machine: the capacitor blocks DC, and the worst
  transient into the `#` node is about 30 µA (43 µA when connected
  uncharged).

Do not fit it without a before-and-after count on the same rig.

---

## Open questions

- What the counts are: reading (a), reading (b), or something else.
- The share of the inlet that reaches the cup (experiment 1).
- Whether a normal shot opens the over-pressure valve; the valve's cracking
  pressure.
- Whether the valve really is back at 11 bar.
- What produces the rejected edges and ring overflows when water moves.
- The mechanism of incident 1.
- How the machine uses the pulse count within a cycle (the 11.7 s flush).
- Which MCU pin `#` reaches; whether the schematic's second flow net exists.
- Why continuity cannot be measured at the J4 board header.
- Whether steam moves the meter.
- A Digmesa FHK family table gives 2223 pulses/L for a 1.00 mm orifice. It
  has not been reconciled with the 2382 the datasheet gives for this part
  number.
- Not built: a record flag for a bad pulse count; a check that the sensor
  is connected when counting is on; a place to record the valve setting.
