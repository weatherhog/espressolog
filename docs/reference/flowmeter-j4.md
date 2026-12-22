# The flowmeter (J4)

The machine has one flowmeter, on the suction side between the tank and the
pump. Its three-wire harness plugs into **J4** on the control board. The
logger taps the signal conductor and counts pulses.

**What works:** the path from the sensor to the database. Pulses are counted,
stored raw per sample and uploaded with the shot.

**What a count is:** an edge of the sensor's signal. On the perfboard the
tap counts both edges of each sensor period
([which edges are counted](#which-edges-are-counted-2026-12-12)), so a
count is about 1.8 per sensor pulse, and a free flush comes out within
about a quarter of the datasheet's pulses per litre. Rates and per-litre
figures in this document are in counts unless marked as sensor pulses.

**What is unresolved:** what the counts mean in a shot. A shot at about
9 bar counts 7 to 9 per gram in the cup and a shot at 5.5 to 6 bar about
what a flush counts, 5.2 to 5.6; against a blind basket the meter still
runs with nothing delivered. That favours the over-pressure valve
recirculating during a shot (inferred); the run with the valve raised has
not been made. Pump electrical noise is ruled out as the cause. **A pulse
count is not a volume, and during a shot it is not the water in the cup.**
Read [What the counts are](#what-the-counts-are)
before using `inlet_pulses` for anything.

Grades used below: **measured** (an instrument reading, with its date),
**datasheet**, **observed** (seen, not instrumented), **calculated**,
**inferred**, **assumed**, **unresolved**.

The meter is there to measure what goes *into* the machine, against the
scale's measure of what comes out.

Terms: **1Cup** and **2Cup** are the two directions of the brew lever
(lever A); **lever B** is the hot-water (up) and steam (down) lever. The
**bench rig** is the breadboard tap that was on the machine from
2026-10-08 until the perfboard replaced it. The **perfboard** is the
soldered board that was in the machine from 2026-11-13 to 2026-12-14; the
**PCB** (`hardware/pcb`) has been in its place since, on the same
branches. A **branch** is
the cable from the machine's harness to the logger. "The machine board" is
the machine's own control board; "the logger board" is the perfboard or
PCB.

Related: the divider arithmetic and tolerance corners are in
[`taps-and-dividers.md`](taps-and-dividers.md); the water circuit is in
[`hydraulics.md`](hydraulics.md).

---

## Before touching J4

- **The `+` conductor has a rule of its own.** It is stated in
  [`CLAUDE.md`](../../CLAUDE.md) under "The J4 `+` rule" (with a deliberate
  second copy in [safety](../build/safety.md)), and it is not repeated here. Read it first. Nothing in this document connects anything
  to `+`.
- **Three fits of a J4 tap have faulted the machine with `E01`.** They are
  described under [E01 incidents](#e01-incidents). Meter the tap before it
  touches the machine and record how it is built.

---

## The sensor

Digmesa `#932-9525-B`: an FHKSC with a 1.00 mm orifice in the 0° variant.
Identified twice: by the label on the part (`DIGMESA IPSACH / 932-9525-B /
14/01/20 / 1.0mm`, read 2026-10-09) and by the datasheet that names that part
number (`932-952x-Bxxx_GB_20V_V04.pdf`, Digmesa AG). Ascaso's part number for
it is `I.2560`, and its ports are 5 mm barbs (both from vendor listings).

| | | grade |
|---|---|---|
| K-factor <!-- fact:digmesa-k-factor 2382 pulses/L --> | **2382 pulses/L**; the datasheet prints 0.41 g/pulse (1000/2382 is 0.42) | datasheet |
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

If the over-pressure valve stays shut, the meter sees the water that
enters, not the water in the cup: yield plus what the puck keeps plus what
the 3-way valve dumps. For a 36 g shot that is perhaps 55 to 75 ml
(estimated, not weighed), or about 130 to 180 sensor pulses at the
datasheet K, about 230 to 360 counts.
What share really reaches the cup is part of the open question in
[What the counts are](#what-the-counts-are).

---

## The connector

J4 is a 3-pin JST XH (`XHP-3` plug on the harness, `B3B-XH-A` header on the
machine board). It carries ground, the sensor supply and **one** signal. The
community schematic shows two flow nets (`Flow-P1`, `Flow-P2` on PA8 and
PA9); only one signal reaches this connector. Which MCU pin it lands on is
untraced.

| Marking | Role | Lead colour | Reading (measured 2026-10-04) |
|---|---|---|---|
| `T` | ground | yellow | continuity beep to the machine's J5 ground (`VSS`); no resistance value recorded |
| `+` | +5 V sensor supply | green | 5.0 V, steady through a flush |
| `#` | signal | black | 0.3 V parked; 2.5 V averaged during flow |

<!-- fact:j4-conductor-map ground | yellow;;green | 5.0 V, steady through a flush;;black | 0.3 V parked;;continuity beep to -->

- **`+` is the middle conductor**; `#` and `T` are the outer ones (read off
  the plug, 2026-11-24). On the PCB, which outer pad is which is set by
  `J4_T_PIN` in `hardware/pcb/gen_schematic.py`; see
  [`hardware/pcb/README.md`](../../hardware/pcb/README.md).
- The roles are measured. That the roles belong to the markings `T`, `+`, `#`
  rests on a worn label on the sensor; `T` is confirmed independently by the
  continuity test.
- **Positions come from the physical plug, never from a list in prose.** A
  mirrored plug puts `#` on ground and faults the machine (incident 2 below).
- **J5's ground is the pad with thermal-relief spokes**: pin 1 in the
  machine's numbering, pad 4 on the PCB, whose pad 1 is a line that must
  never be loaded. Never clip a ground by pin number alone.
- J4's `T` is one of the logger's two ground connections to the machine
  (the other is J5's ground). The lever connector J2 carries no ground, so
  with both unplugged the lever taps have no reference.
- J4's header is 3-pin, so the 4-pin J5 and 5-pin J2 plugs cannot enter
  it. Whether the 3-pin J4 plug can be forced, offset, into one of the
  larger headers is untested; if it can, machine lines land on the wrong
  nets.
- Continuity from the machine board header's pins to the J5 ground pad gave no beep;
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

- **`#` pulses low.** The high level comes from the machine board's pull-up.
- **`#` does not reliably idle high.** At rest the output is on or off
  depending on where the turbine stopped. A parked 0.3 V is normal. It is
  also what a shorted conductor reads, so a low reading does not show that
  the sensor is healthy.
- What reaches the MCU pins is conditioned to 3.3 V logic on the machine
  board. J4
  carries the raw 5 V open-collector output.

### The tap

**100 kΩ series, 220 kΩ shunt to ground, junction to GPIO6.** That gives
3.13 V at the pin for a high (calculated from the measured node) and
disturbs the node by 134 mV, 2.9 % (calculated; the unloaded level it is
calculated from is measured).

- **Never 150 kΩ in the series leg.** It looks fine nominally and fails its
  tolerance corner by 45 mV. The corner arithmetic is in
  [`taps-and-dividers.md`](taps-and-dividers.md).
- **The series resistor sits between the GPIO and the machine line.** That is
  what keeps the tap passive. It is on the logger board, so the cable from the
  machine carries the raw `#` line with nothing in series: a cable fault
  from `#` to ground or to its neighbour stops the pulses, which the machine
  reports as `E01`. On the PCB that cable also carries `+`, so a fault from
  `+` to `T` would short the machine's sensor supply.
- **Never enable an internal pull-up or pull-down on the pin.** They are
  about 45 kΩ: a pull-down collapses the high level, a pull-up lifts the
  low level above the logic threshold.
- **`+` is not tapped.** On the perfboard it never reaches the logger: the
  branch carries `T` and `#` only. On the PCB it crosses the board as an
  isolated pass-through track with nothing connected to it.
- **An unplugged J4 cable counts mains hum.** With the cable out and counting
  on, the pin is a 220 kΩ node on an open lead: 546 counts and 9416 rejected
  edges in one case, 78,488 and 1,450,274 with 834 ring drops in another
  (measured, both on the bench rig). It also costs interrupt time: the worst gap between lever
  polls was 57 ms in that state and 42 ms after `flow off`. Switch counting
  off (`flow off`) whenever J4 is unplugged, and do not read a count taken
  in that state. The setting is stored, so a reboot does not switch it off.
- **The record cannot tell an unplugged tap from a live one.** The flag
  stored with a shot says counting was enabled, not that the sensor was
  connected. A shot pulled with `flow on` and J4 unplugged is stored as a
  measurement of noise. Nothing in firmware guards against this.
- Other conditioning, for reference: a logic analyser on `#` needs 8.2 kΩ in
  series (about 146 µA into its clamp, calculated); that arrangement has
  never been tested. A tap at the MCU pins instead of J4 would need
  1 kΩ; that is a different point in the circuit and is not built.

**Counts taken on the bench rig and on the perfboard or PCB are separate
series.** For the 2026-10-09 measurements below the 100 kΩ sat at the
machine end of the cable; on the perfboard and the PCB it is at the board
end, so the cable carries a different node and picks up differently. Do not compare
rejected-edge counts across the two.

---

## How the firmware counts

Source: `firmware/src/machine_io.{h,cpp}`, `firmware/src/main.cpp`,
`firmware/src/cli.cpp`, `firmware/src/selftest.cpp`,
`firmware/src/pulse_log.h`.

- **GPIO6, falling-edge interrupt, which in the machine fires on both
  edges of the sensor signal**
  ([which edges are counted](#which-edges-are-counted-2026-12-12)), so
  a count is not a sensor pulse. The interrupt stamps the edge into a
  64-entry ring; `loop()` drains it. A ring overflow is counted
  (`dropped`), and means the line carried something faster than flow, or
  that `loop()` stalled for seconds.
- **Glitch filter: 2 ms minimum period** (`MIN_PERIOD_US = 2000`). An edge
  closer than that to the last counted one is rejected and counted as a
  glitch. The filter limits the *rate* of false counts, not their number:
  sustained hash still counts once every 2 ms. `status` warns when rejected
  edges exceed a quarter of the counts (and number more than 20). On the
  measurements below that is every pump run, so the warning is routine
  while the cause of the rejected edges is unknown.
- **`flow on` / `flow off`** enable and disable counting; the setting is
  stored and survives a reboot. `flow on` resets the glitch and drop
  counters, the edge-level counts and the recent-pulse log but **not** `pulses=`, so read the count
  before and after a run and subtract. Both are refused during a shot and, from firmware 0.23.1, while the pump may be running ([commands](architecture.md#serial-commands)).
- **`flow filter <µs>`** changes the filter width for a bench run (0 to
  100000; 0 disables filtering). It is refused during a shot and is not
  persisted: a reboot restores 2 ms.
- **`selftest`** proves the counting path with a known pulse train. It is
  the only command that drives a pin which can reach a machine line with no
  open jumper in between (the bench `drive` command also drives pins, but
  those reach the machine only through the drive stage behind its open
  jumpers). In this order:
  1. **Disconnect the machine from J4.** On the PCB that means the OUT
     cable (J24) to the machine: pulling only the flowmeter's plug leaves
     GPIO8 on the machine's `#` line through 100 kΩ.
  2. Jumper GPIO8 to GPIO6, nothing else connected.
  3. `flow on`, then `selftest`.

  It drives 500 pulses at 100 Hz and must report 500 counted, 0 glitches,
  0 ring drops (measured pass, 2026-10-08). Arguments: count 1 to 5000,
  rate 1 to 400 Hz; a value outside those is replaced by the default (the
  run prints the values it used). It is refused
  unless counting is on, refused unless the shot detector is idle (so also
  with a cup waiting on the scale), and refused if the run would block for
  more than 30 s. It clears the recent-pulse log.
- **Per shot**, each sample stores the pulses counted since the pour was
  confirmed (`inlet_pulses`, cumulative). Confirmation comes about 300 ms
  after the shot's t=0, so the first samples of every shot store 0. The
  pulses between the lever press and confirmation are stored separately, as
  times after the press (up to 256, from firmware 0.11.0), with their total
  in `pre_pulse_total`. The two together cover the press to the stop. The
  server derives the pre-infusion run from the pre-pour times. Records from
  before 0.11.0 have no pre-pour pulses and they cannot be recovered.
- **A flag says the tap was enabled** (`SPOOL_FLAG_FLOW_TAP`, latched at pour
  start). Without it the server stores NULL instead of 0, because a 0 from a
  board that was not counting is not a measurement.
- **No field marks a bad per-sample count.** Ring overflows and rejected
  edges are serial-console counters only, and a shot whose ring overflowed
  during the pour is stored like any other, with those pulses missing. Only
  the pre-pour pulses have a quality bit. `pre_pulse_complete` is 0 when the
  firmware cannot vouch for the whole window: a ring overflow, a `flow on`
  or a `selftest` in or just after it, a window longer than the 512-pulse
  log holds, or a press that was only matched to the shot at its end.
- **Pump idle time** (`pump_idle_ms`, from firmware 0.15.0) is the gap from
  the last counted pulse to the lever press; the server stores it as
  `s_since_flush`. Any counted pulse resets it: a shot, a flush, a hot-water
  draw, or noise that passes the filter. It is reported unknown when under
  1 s, with counting off, when no lever press was matched to the shot, after
  a ring overflow since the last pulse, and after `selftest` or `flow on`
  until the pump has run again.

The record layout is described in [record format](record-format.md).

---

## What moves the meter

- **A brew or a flush** (1Cup, 2Cup): yes.
- **A hot-water draw** (lever B up): yes (observed; recorded 2026-12-07). The pump runs and the
  water leaves at the steam valve. The machine's display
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

On the bench rig unless stated. Counts are differences of the serial
console's `pulses=`; each table says over which window.

**The time windows below come from the machine's display timer and from
3 s polling.** The timer keeps counting through a pre-infusion pause, and
whether pre-infusion was set for these runs is not recorded. If it was, each
window includes a few seconds without the pump, and the rates are averages
that understate the pump-on rate (shot 179 below shows about 25 pulses/s
with the pump on). The conclusions drawn from the rates hold either way.

### Shots

2026-10-09, counters polled every 3 s.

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
  and the 3-way solenoid are on for the same window (inferred), and whether
  the heater fired during the idle stretches was not established.

The run without water: the machine's timer ran 19.3 s; the first sample came
2.6 s in and no value was recorded before the run, so the 11 counts and 86
rejected edges were observed over **16.7 s**. The 11 is therefore a lower
bound for the whole run.

### Free flushes

Water collected in a jug on the scale, no portafilter. The 1209-count run
is from 2026-10-08:

| counted | collected | pulses per litre |
|---|---|---|
| 164 | 25.2 g | 6508 |
| 1209 | 204.4 g | 5915 |

Durations were not recorded, so neither flush has a measured rate. Of the
1209 counts, 1027 fell inside the stored shot windows. **Neither figure is a usable K-factor**: they
are 2.5 to 2.7 times the datasheet value. On the perfboard about twice
is the two edges
([which edges are counted](#which-edges-are-counted-2026-12-12)); whether
the bench rig counted both is not known. The two
runs differ by about 10 %, so a smaller effect cannot be seen in single runs.

### On the perfboard

Counts with the tap live in the machine. **These first three are not
comparable with the bench totals above, or with each other**: they count
different windows.

- 2026-11-13, 1Cup flush: 257 pulses (serial count, whole run).
- 2026-11-14, two 2Cup shots stopped by hand: 288 and 371 pulses, 7.46 and
  7.56 per gram of yield. These are taken to be the stored `inlet_pulses`
  (inferred; the record says only "flow"), which start at pour
  confirmation; the firmware of that day did not yet store the
  pulses before it, so pre-infusion is missing from them.
- 2026-11-15, shot 179 (pre-infusion set to 5 s): the pulse times show the
  pump running from 0.1 to 5.1 s after the press at about 25 pulses/s, a
  trickle to 6.3 s, nothing until 8.2 s, then the pump again; first drip at
  9.86 s.

### Stored shots, 2026-11-16 to 2026-12-09

Calculated from the stored records, read from the database on 2026-12-09:
every 2Cup shot that is not excluded or disturbed, yields at least 15 g
and whose pulses before the pour are complete (`pre_pulse_complete`; a ring
overflow during the pour is not flagged). **63 shots**, ids 183 to 293,
firmware 0.12.0 to 0.17.0, the perfboard throughout, one bean and one grind
epoch. "Total pulses" is `pre_pulse_total` plus the last sample's
`inlet_pulses`. Two measures of how long the pump ran: `machine_timer_s`,
the machine's own timer, which includes the pre-infusion pause; and
`pump_to_stop_s`, from the lever press to the detector's stop, which also
includes the drip after the pump stops (2.1 s on average, up to 8.1 s). The
valve setting over these weeks is not recorded, like everywhere else.

| | mean | sd | range |
|---|---|---|---|
| total pulses | 535 | 61 | 421 to 720 |
| `pump_to_stop_s` | 36.1 s | 4.9 s | 26.3 to 47.1 s |
| yield | 37.6 g | 2.6 g | 19.5 to 43.0 g |
| pulses per second of `machine_timer_s` | 15.7 | 0.8 (4.9 %) | |
| pulses per second of `pump_to_stop_s` | 14.9 | 1.0 (6.9 %) | 11.9 to 17.3 |
| pulses per gram of yield | 14.4 | 2.4 (17 %) | 11.1 to 27.3 |

| correlation of total pulses with | r |
|---|---|
| `machine_timer_s` | +0.92 |
| `pump_to_stop_s` | +0.84 |
| yield | −0.10 |

The yield hardly varies (the operator stops near a target), so the −0.10
says little by itself: its 95 % interval is −0.34 to +0.15, and shot 186
(19.5 g) is most of the spread in pulses per gram. What discriminates is
that at near-constant yield the count rises with pump time. A fit of both
gives an intercept of 30, 10.9 pulses per second of `pump_to_stop_s` and
2.9 ± 1.6 per gram of yield, residual 32 pulses; pump time alone leaves 33.

Within the pour, between 20 % and 80 % of the final yield:

| | mean | sd | range |
|---|---|---|---|
| pulse rate | 15.7 Hz | 0.9 Hz | 14.0 to 18.2 Hz |
| flow into the cup | 1.89 g/s | 0.27 g/s | 0.99 to 2.64 g/s |

Across the shots the two correlate at +0.40, with a slope of 1.3 Hz per
g/s. A count proportional to the water in the cup would give about 8.3 Hz
per g/s (15.7 / 1.89). Within a shot the pulse rate moves little while the
cup flow more than doubles: over the first 4 s after counting starts the
mean is 14.7 Hz at 0.86 g/s, and over the 4 s that end 1 s before the pump
stops (by the machine's timer) 16.2 Hz (sd 1.1) at 2.19 g/s.

The rate is not steady over the weeks: 14.8 Hz on the 18 shots of firmware
0.12.0 (16 to 21 November) and 16.2 to 16.3 Hz on the 32 shots of 0.16.1
and 0.17.0 (from 27 November), at nearly the same cup flow (1.80 against
1.9 g/s). The counting code did not change in between; the grind setting
did, and the valve may have. The cause is not known.

### Flushes on the yield scale, 2026-12-09

1Cup runs with the portafilter fitted and no coffee in it, the water
caught on the yield scale and each stored as a shot: 291, 295 to 298, 300,
302 and 305. Pre-infusion was on except for 300, which is one unbroken
pump run of 12.5 s; with it on the pump runs twice with a pause of about
3 s between (296 is a single short run). All are excluded.

**What a flush counts per litre depends on which part of it is taken**
(calculated from measured weights and counts; a gram taken as a
millilitre):

| What | Pulses per litre |
|---|---|
| a steady stretch of pump running, four runs (table below) | about 4650 to 5000 |
| the second pump run of 302 and 305, by the same measure | 5700 to 6600 |
| a whole flush: 291, 295, 300, 305, 302 | 4575, 4903, 5188, about 5170, 5490 |

| Shot | Stretch of the run | Water | Pulses | Per litre | Rate | Flow |
|---|---|---|---|---|---|---|
| 295 | 1 to 3 s | 10.1 g | 48 | 4757 | 23.9 Hz | 5.0 g/s |
| 297 | 9 to 14 s | 23.6 g | 118 | 5000 | 23.8 Hz | 4.8 g/s |
| 298 | 9 to 20 s | 55.5 g | 269 | 4847 | 24.3 Hz | 5.0 g/s |
| 300 | 2 to 10 s | 44.0 g | 206 | 4682 | 25.6 Hz | 5.5 g/s |

So a flush counts **about twice the datasheet, between 1.9 and 2.8 times
depending on the stretch**. The pulse rate is the steadier figure: 24 to
26 Hz whenever the pump runs freely.

Why the stretches differ: the scale does not see the water when the meter
does. In 302 the flow onto the scale sags from about 5 to about 2.5 g/s
while the pulse rate holds at about 25 Hz, and water goes on arriving for
17 s after the pump stops. The basket and the group hold water back and
let it go later. A whole flush avoids that but misses what stays in the
group or leaves through the 3-way valve, so per litre of inlet the
whole-flush figures are upper bounds.

- 297 and 298 have no usable total. They were started 26 s and 8 s after
  the flush before, and `pre_pulse_total` (141 and 326) and
  `pump_to_stop_s` then take in the earlier run. **Leave a minute between
  flushes when the total matters.**
- 296 is flagged disturbed and its weight falls 5.5 g at the end; it is
  not used.
- The 1Cup flush of 2026-11-13 counted 257 and 291 counted 226; whether
  the 1Cup program was the same on the two days is not known.
- The records carry a dose and a ratio. That is a weighing the server
  attributed to them; there was no coffee.
- For 300 the 1Cup lever was held for the whole run, which set the 1Cup
  program ([lever switches](switches-j2.md#what-ends-a-cycle)).

The October flushes on the bench rig gave 5915 and 6508 per litre, with no
portafilter. They are a different series; they fall inside the spread
above, so the two boards need not differ. A shot's whole-run rate was
22.2 Hz over bench shot 2's sampled window against 15.7 Hz per second of
`machine_timer_s` now. Whether that is the board, the valve or the
machine's settings is not known.

### Against the blind basket, 2026-12-09

Two runs with the blind basket, pre-infusion on, the count read over the
serial port every 2 s. Nothing can leave through the group, so everything
the pump moves goes through the over-pressure valve.

| | 1Cup | 2Cup |
|---|---|---|
| first pump run, before the pressure builds | 23 to 25 Hz | 25 to 26 Hz |
| counts during the pre-infusion pause | 3 | 1 |
| steady against the basket | 14.7 to 15.1 Hz over 16 s | 14.2 to 15.8 Hz over 32 s |
| counted, to the stop by hand | 439 in 27.6 s | 609 in 39.4 s |
| gauge, read by eye | a little over 10 bar | a little over 10 bar |

- **With nothing delivered the meter runs at about 15 Hz** (measured). A
  stored shot runs at about 16 Hz with 1.9 g/s in the cup, a free flush at
  24 to 26 Hz.
- So **the rate goes with the pressure the pump works against, not with
  what reaches the cup** (inferred from three operating points: none, a
  shot's 9 bar, a little over 10 bar).
- 1381 edges were rejected against 1048 counted over the two runs, and none
  was lost to the ring.

### Shots at lower pressure, 2026-12-09

Six 2Cup shots of 18 g with the grind changed, the gauge read by eye and
not logged. Pulses and grams are taken between 20 % and 80 % of the yield,
which lies wholly in the main pump run, 10 s or more after the press. The
last two rows are that morning's shots at the usual grind, with no gauge
reading.

| Shot | Gauge | Cup flow | Pulse rate | Pulses per gram |
|---|---|---|---|---|
| 310 | about 5.5 bar | 3.63 g/s | 18.8 Hz | 5.2 |
| 311 | about 5.5 bar | 3.38 g/s | 18.9 Hz | 5.6 |
| 308 | just below 6 bar | 3.31 g/s | 17.1 Hz | 5.2 |
| 309 | about 6 bar | 3.36 g/s | 18.2 Hz | 5.4 |
| 312 | 9 bar | 2.30 g/s | 16.3 Hz | 7.1 |
| 313 | 9.5 bar | 2.12 g/s | 15.6 Hz | 7.4 |
| 293 | not read | 1.92 g/s | 15.7 Hz | 8.2 |
| 292 | not read | 1.56 g/s | 14.6 Hz | 9.3 |

- **At 5.5 to 6 bar a shot counts 5.2 to 5.6 per gram, close to a
  flush's steady 4.7 to 5.0** (calculated from measured weights and
  counts, four shots).
- **At 9 and 9.5 bar it counts 7.1 and 7.4; the usual shots count 8.2 and
  9.3**, more the slower the cup fills (calculated).
- So **the excess appears between about 6 and 9 bar and grows as the puck
  lets less through** (inferred). No shot between 6 and 9 bar was taken.
- The share of doubled intervals
  ([the time between pulses](#the-time-between-pulses)) is the same in
  the pump run at pressure as before it, so the excess is not that effect.

308 to 311 are excluded. The grind was changed for these shots, and a new
grind epoch starts at 308.

### The time between pulses

`shot_pre_pulse` holds the time of every pulse from the lever press to the
confirmed pour, to the millisecond: 16 290 pulses over 101 records.

- **The pulses are evenly spaced** (measured). In a flush's first pump run
  four intervals in five are 34 to 38 ms. In a shot the interval starts
  there and lengthens smoothly, towards 53 to 60 ms, as the pressure
  builds. Averaged over the first pump run of each stored shot, the evenly
  spaced part runs at 26.5 Hz (23.6 to 28.9).
- **About one interval in eight is twice as long** (measured): 12.2 % of
  9865 intervals in the shots' first pump runs lie at 66 to 84 ms, about
  11 % in the flushes at 70 to 77 ms, and 12.3 % in the pump run after the
  pause. A doubled interval is 2.00 times its neighbours. The share
  varies from 5 to 17 % between flushes.
- **The doubles are not random: the pulses are two interleaved trains, and
  the missing one is always from the same train** (calculated). The number
  of intervals from one double to the next is odd in about 97 % of more
  than 1100 cases, and ordinary intervals alternate between two lengths that average
  38.4 and 37.5 ms. That rules out random loss, in the filter, the ring or
  anywhere else.
- **The missing train is one of the sensor's two edges**
  ([which edges are counted](#which-edges-are-counted-2026-12-12),
  measured). A doubled interval is a period in which only one edge was
  counted.
- **The counts are not one per two pump strokes** (calculated). The pump
  strokes at mains frequency, every 20 ms, and the intervals peak at 37 to
  39 ms, not at 40. Folded onto a 20 ms period, each run's pulse times give
  a mean resultant of about 0.1, which is the noise floor for runs of
  about a hundred pulses (0.08): no strong lock, and a weak one cannot be
  excluded.

Only the pulses before the confirmed pour carry times. Inside a shot they
are counted per sample, about ten times a second, which is too coarse for
any of this.

### Which edges are counted, 2026-12-12

**Between two counts the pin stays at one level, alternately high and
low** (measured, firmware 0.17.1, the perfboard). The sensor's output is a
square wave of about 50 % duty (datasheet), so **the tap counts both edges
of each period**: the falling edge, and the rising edge, which fires the
falling-edge interrupt too.
<!-- fact:j4-counts-per-pulse both edges -->

`status` reports, for each interval between two counted pulses, the share
of the loop's samples in which the pin read low:

```
# flow edges: at edge low=… high=… | low share per interval: 0-10%=… 10-40%=… 40-60%=… 60-90%=… 90-100%=… unusable=…
```

The samples are taken 3 ms or more after the first pulse of the interval;
`unusable` had under 3 samples or a stalled loop. `flow on` clears the
line, not `pulses=`. One count per sensor period would gather the
intervals in one bin, the one for the signal's duty; both edges counted
fills the first and the last bin alike. `at edge` is the level the
interrupt read just after each counted edge and is a hint only: a dip on a
rising edge reads low too.

| Run | Counts | Pin high throughout | Pin low throughout | 40 to 60 % low | Unusable |
|---|---|---|---|---|---|
| 1Cup flush through an empty basket, stopped at 5.8 s | 138 | 65 | 66 | 3 | 0 |
| 1Cup against the blind basket, stopped at 24.1 s | 389 | 186 | 189 | 3 | 5 |

- The two end groups stayed within 3 of each other at every reading of
  both runs, also in the steady stretch against the basket at about 15
  counts a second.
- The six intervals in the middle bin are probably periods in which one
  edge went uncounted, the doubled intervals of
  [the time between pulses](#the-time-between-pulses) (inferred: the line
  carries no durations). Their share was about 2 % and 1 % here against
  about 12 % in the stored shots.
- The two interval lengths that alternate in the stored pulse times, 38.4
  and 37.5 ms, are then the two phases of the signal: a duty of about
  51 %, as the datasheet gives (calculated).
- At the edge the interrupt read low in 119 of 138 and 348 of 389 counts.

**What follows:**

- **A count is between about 1.65 and 2 per sensor pulse, typically about
  1.8** (calculated): two edges per period, less the edges that go
  uncounted, one per doubled interval. Sensor pulses are
  counts × (1 + d) / 2, with d the share of doubled intervals, which runs
  from about 1 % to about a fifth between records. Without pulse times,
  halving a count understates the sensor pulses by up to about a fifth.
- **This holds for every count taken on the perfboard** (inferred: the
  stored pulse times show the same two interleaved trains throughout).
  Whether the bench rig's tap counted both edges is not known.
- In sensor pulses a free flush runs at about 13 to 14.5 Hz, a shot at
  about 9 Hz and the blind basket at about 7.5 Hz (calculated).
- **A flush comes out 5 to 25 % above the datasheet figure**: 2500 to 2930
  sensor pulses per litre in the three steady stretches that have pulse
  times, against 2382 (calculated from each flush's share of doubles;
  assumed: the datasheet's pulse is one period of its square wave).
- **The excess in a shot is not this.** It shows between runs counted the
  same way: 7 to 9 counts per gram at 9 bar against about 5 at 6 bar and
  in a flush, and counts against a blind basket where nothing is
  delivered.
- **Why a rising edge fires a falling-edge interrupt is not shown.** The
  interrupt itself is edge-selective: `selftest` feeds the pin a clean
  100 Hz square wave and counts exactly one per period. So the cause is in
  the signal: a slow, ringing or dipping rising edge at a pin without
  hysteresis (inferred). Rejected edges come with the pulses, 1.3 and 1.5
  per count in these two runs and almost none while the line was still
  (measured); whether they sit at the rising edge is not shown.
- The firmware counts both edges. Counting one would change what is
  stored and needs a marker in the record that readers can gate on, a new
  detector or format version; `firmware_version` alone is not one. Until
  then never apply the datasheet's 2382 to a raw count.

### On the PCB, 2026-12-14

The first populated PCB in place of the perfboard, on the same T-pieces
and branch wires, firmware 0.17.1. Two sessions, each one 1Cup flush
through an empty basket that ended by itself, then a start and stop of a
second or two on 2Cup, hot water and steam: the first with the drive
stage's sockets empty, the second with its timer chips and relays fitted.
The perfboard column is a 1Cup flush through an empty basket that ended by
itself on 2026-12-12, on the same firmware; its interval line was not
kept.

| | Perfboard | PCB, sockets empty | PCB, chips fitted |
|---|---|---|---|
| counts in the 1Cup flush | 443 | 477 | 465 |
| rejected edges per count, in the flush | 1.4 | 3.9 | 2.0 |
| intervals of the whole session: pin high / low / 40 to 60 % low / unusable | not kept | 303 / 307 / 2 / 0 | 279 / 277 / 11 / 0 |
| edges lost to the ring, whole session | 0 | 0 | 0 |

- **The PCB counts both edges as well** (measured), so that is not a
  property of the perfboard itself. The cables, the divider values and
  the sensor are shared, so the cause can still lie there.
- **The PCB rejected more edges per count than the perfboard did in any
  run** (1.3, 1.4 and 1.5 over three perfboard runs), **and its two
  sessions differ from each other.** Two sessions do not show whether the
  board, the chips or the run makes the difference.
- The three flushes differ by under 8 %, which is inside what single
  flushes do. Whether a shot's count on the PCB matches the perfboard's
  is not yet known.

---

## What the counts are

### The size of the excess

- **Free flush: 2.48 to 2.73 times the datasheet on the bench rig** (5915
  and 6508 against 2382), measured against collected water, with no
  portafilter, no pressure and nothing relieving; **1.9 to 2.8 times on
  the perfboard**, through an empty portafilter, depending on the stretch
  taken ([flushes on the yield scale](#flushes-on-the-yield-scale-2026-12-09)).
  On the perfboard that is the tap counting both edges
  ([which edges are counted](#which-edges-are-counted-2026-12-12)), and
  in sensor pulses a flush comes out 5 to 25 % above the datasheet.
  If the bench rig counted both edges as well, its flushes are 1.24 to
  1.37 times the datasheet in sensor pulses. Why the figure spreads so
  much with the stretch taken is probably a matter of when the water
  reaches the scale (inferred).
- **Shot: about 5 times in counts, and that figure is not measured.** A shot's inlet
  volume is not its yield: the water splits between the cup, the wet puck
  and the 3-way valve's dump. Assuming 60 % of the inlet reaches the cup,
  shot 2's inlet is about 63 ml, the datasheet predicts about 150 pulses,
  and 761 / 150 is 5.1. **The 60 % is an assumption.** Every "5×" inherits
  it.

Put as volume, for a bench-rig shot: if that tap also counted both edges,
761 counts are about 380 sensor pulses, 160 ml at the datasheet K. With
about 63 ml of inlet assumed, about 97 ml over 33 s is unaccounted for.
Either that water moved through the meter, or the counts are not volume.

### Ruled out

- **Pump electrical noise.** If the 22.2 Hz were coupling from the pump, the
  run without water would have counted 22.2 × 16.7 = 370 over its sampled
  window. It counted 11: out by a factor of 34. About 360 counts would have
  to hide in the unsampled 2.6 s to change that. The rejected-edge rate
  shows the same thing more directly: 128.0 per second with water (4248 /
  33.2 s) against 5.15 per second without (86 / 16.7 s), a factor of 24.9.
  One caution on the argument: a pump that cannot draw water is a different
  electrical load, so coupling need not be identical in the two runs. A
  factor of 25 to 34 is almost certainly too large for that to explain.
- **One count per pump stroke (50 Hz), or per two or three strokes.** At
  50 Hz the two flushes would have lasted 24.2 s and 3.3 s, which gives
  both the same flow of about 8 ml/s; that consistency was its only
  support. The shots came in at 22 Hz, and the stored pulse times show no
  tie to a 20 ms period
  ([the time between pulses](#the-time-between-pulses)).
- **The rejected-to-counted ratio as a signature of anything.** It was the
  same (3.32 and 3.34) on the two flushes, which were both unrestricted and
  so presumably ran at the same flow rate, and moved to 5.8 on the shots.
- **Air in the line.** Shot 1 followed a priming failure; shot 2 was clean
  and agreed to 6 %.

Always divide by the **sampled** window, not the pump-on time, when checking
these figures.

### Still possible

**(a) Water, with the over-pressure valve recirculating.** The meter is on
the suction side, and the over-pressure valve's relief returns to the inlet
upstream of the meter (inlet side traced 2026-10-09,
[`hydraulics.md`](hydraulics.md)). With the valve open, the meter sees pump
throughput, not delivered volume. If the bench rig counted both edges,
22.2 counts a second is about 4.7 ml/s through the meter at the datasheet
K, inside the rated range, against 1.14 g/s into the cup.

**(b) Water, with a constant over-count.** Apply the free-flush factor
(5915 / 2382 = 2.483) to shot 2: 761 / 2.483 = 306 true pulses = 128.7 ml of
inlet, of which the 37.9 g yield is 29.5 %. So one constant factor, with the
valve never opening, fits shot 2 exactly, provided about 30 % of the inlet
reaches the cup instead of the assumed 60 %.

**The two differ in the share of the inlet that reaches the cup**, and so
in whether the pulse rate follows the cup flow. The share has not been
measured (experiment 1 below measures it); the rate against the cup flow
has.

**The stored shots rule out (b) (calculated).** Once the puck is wet and
the valve is shut, what enters is what reaches the cup, so under (b) the
pulse rate has to follow the cup flow. It does not
([Stored shots](#stored-shots-2026-11-16-to-2026-12-09)): the cup flow
more than doubles within a shot and ranges from 0.99 to 2.64 g/s between
shots, and the pulse rate stays near 16 Hz, rising 1.3 Hz per g/s where a
constant factor needs about 8.3.

**They do not single out (a) (inferred).** Two readings fit a rate that
depends on the pump running and little on the cup flow, and the stored
shots do not separate them:

- **(a)**: a pump held at the valve's pressure moves about the same amount
  whatever the puck lets through, and the rest goes round.
- **(c) An over-count tied to the pump running**, not to the volume: the
  flutter or cavitation below, or the pump's pulsation moving water back
  and forth through the turbine, which the sensor cannot tell from forward
  flow. The run without water does not exclude it, because no water moved.

**The shots at lower pressure favour (a) (inferred).** At 5.5 to 6 bar,
with the pump running as in any shot, the count per gram is close to the
flush's ([shots at lower pressure](#shots-at-lower-pressure-2026-12-09)).
An over-count that came with the pump running would be there too. It
appears only towards 9 bar, where a valve that passes everything at a
little over 10 bar would be opening, and it is largest against the blind
basket. What (c) can still claim is an over-count that depends on pressure
and not on the pump as such; nobody has seen the valve open. If (a) holds
and the flush's 5 pulses per gram still applies at 9 bar, about 30 % of
what passes the meter goes back round in the two shots with a gauge
reading (312, 313), and up to about 45 % in the slowest shot, which has
none (calculated).

What else the stored shots are not:

- They are not a measurement of the valve. No gauge reading goes with any
  of them. Experiment 2 is the direct test of the valve.
- Early in the pour the puck may still be taking up water, so the
  within-shot comparison is weaker than it looks. The comparison between
  shots, mid-pour, does not have that problem.
- They do not give a recirculated share by themselves: that needs the
  factor that applies in a shot, and a flush gives anything from 4575 to
  6600 pulses per litre depending on how it is measured.

A free flush counting twice the datasheet figure, where nothing relieves,
does not argue against (a): about twice is the two edges
([which edges are counted](#which-edges-are-counted-2026-12-12)).

**If a shot counts more than the two edges account for, the mechanism is
not identified.** Coupling from the pump is ruled out. Two candidates
remain:

- **Ringing on real edges**, counted past the 2 ms filter. On the bench
  rig it would have to explain at most the 1.24 to 1.37 left after two
  edges. The run without water cannot rule it out: no real edges, no
  ringing. The filter-width runs below test it. On the perfboard nothing
  is left for it (inferred): extra counts from ringing would come shortly
  after real ones, and the stored intervals are even at about 36 ms with
  none short
  ([the time between pulses](#the-time-between-pulses)).
- **Flutter or cavitation**, from reasoning only: the turbine sits
  on the suction side of a vibratory pump, and flutter or cavitation would
  produce extra real optical edges that an electrical glitch filter passes.
  Against it: the run without water should be its best case and gave 11
  counts (unless nothing moved through the meter at all in that run, which
  the record does not settle). A capture of the waveform on `#` would decide
  it: the datasheet promises a square wave near 50 % duty. The even
  intervals speak against irregular extra edges (inferred); they do not
  speak against a wheel that the pulsation simply turns faster.

Also unexplained: the rejected edges (128 per second with water against 5
without) and the 629 ring overflows on shot 2.

**What the shot data does not show:** that counts scale with the water in
the cup. On the bench, shot 1 gave 752 counts for 36.5 g and shot 2 gave
736 for 37.9 g; over the 63 stored shots the count rises with pump time at
near-constant yield, and the yield adds nothing measurable to it. **Do not use `inlet_pulses` as a measure of what
went through the puck.** (The two October flushes do scale with volume, but
if they ran at the same flow rate they scale with time just as well.)

### The over-pressure valve

- **11 bar at full flow** (measured 2026-10-19): blind basket, pump on, read
  off the machine's own gauge. A blind basket passes nothing, so all pump
  output goes through the valve and the gauge reads the valve.
- **That is not the cracking pressure.** A spring relief valve opens below
  its full-flow pressure; 10 to 25 % override is typical, which would put
  cracking between about 8.8 and 10 bar. That range is general valve
  behaviour, not a measurement of this valve.
- So a shot at about 9 bar is **not clearly below cracking**. Whether a
  normal shot opens the valve is unresolved.
- With the 2026-12-09 reading below, the same rule of thumb puts cracking
  between about 8.2 and 9.3 bar, which a shot at 9 bar reaches.
- The valve was at 11 bar when the 2026-10-09 measurements were taken
  (the owner's account, not a reading; the screw was turned on 2026-10-19 only to confirm it acts, and
  turned back).
- **A little over 10 bar on 2026-12-09** (read by eye, blind basket, two
  runs). So the valve is about a bar below the 2026-10-19 reading, or the
  two readings differ by that much; which is not known.
- **The valve setting is adjustable state and nothing records it.** Flow
  data taken either side of an adjustment is not comparable. It is the same
  kind of thing as the grind epoch.
- The pump's deadhead pressure is taken to be about 15 bar (assumed).
- The gauge during ordinary shots reads about 9 bar, barely rises on a
  coarse grind, and goes above 9 but not far above on a very fine grind
  (observed at every shot by eye; no value recorded, never read together
  with the flow counter). **This is not evidence for or against
  recirculation.** A valve clamping at about 9 bar would look like that; so
  would a grind dialled in by someone aiming for 9 bar.

---

## Experiments that would settle it

Both need the J4 tap live. **Do experiment 2 first**: the stored shots already suggest what
weighing the split was meant to find out, that a shot's count is not set
by the water that goes through the puck (inferred), and the valve run
tests directly what the shots at lower pressure suggest. A flush onto the
yield scale costs nothing and is stored like a shot
([flushes on the yield scale](#flushes-on-the-yield-scale-2026-12-09)).
Exclude each afterwards, with a reason, so that no analysis takes it for a
shot.

### 1. Weigh the split

`inlet = yield + puck retention + 3-way dump`.

Weigh the loaded portafilter dry. Pull a normal shot with the cup on the
scale. Weigh the portafilter again (wet minus dry is the retention). Catch
and weigh what the 3-way valve dumps into the drip tray. Record the pulse
count for the whole cycle: the serial `pulses=` read before the lever press
and after the dump, or `pre_pulse_total` plus the last `inlet_pulses` of
the stored shot if `pre_pulse_complete` is 1.

That gives counts per litre of measured inlet, to compare with the flushes
taken on the same board
([flushes on the yield scale](#flushes-on-the-yield-scale-2026-12-09)).
Use whole flushes for this, since the count here is a whole cycle's. Far above the flush figure means the meter turned for more
than entered the group: (a) or (c).

### 2. Raise the over-pressure valve and pull one shot

Set the valve to about 14 bar (blind basket, gauge), pull one otherwise
normal shot, set it back to where it was (a little over 10 bar on
2026-12-09) and re-read it with the blind basket.

This moves fewer things than changing the grind, but not one thing: a
higher limit raises brew pressure, which moves flow and contact time.

**Watch the gauge during the shot.** Without it the result cannot be read:

- gauge well below about 11 bar: the valve stayed shut; the run is valid.
- gauge near 14 bar: it relieved anyway; the run is void.
- gauge between about 11 and 14 bar: void as well. A 14 bar full-flow
  setting puts cracking at 11.2 to 12.7 bar, so the valve may have been
  partly open. Lower the setting or coarsen the grind and repeat.

**What to compare: the pulse rate against the cup flow between 20 % and
80 % of the yield**, with the stored shots as the baseline (16.2 Hz, sd
about 1, on the current firmware; pull a normal shot in the same session
as well). With the valve shut, (a) predicts a rate that falls and follows
the cup flow; (c) predicts it stays near 16 Hz. Counts per gram of yield
is no use here: it follows pump time, and a higher limit changes the pump
time.

Record counts, yield, duration and the gauge reading. The shot is a
throwaway.

### Further runs

None of these decides the question alone.

- **Repeat the run without water, sampled over the whole pump run**
  (baseline before the lever, first sample at the lever). Coupling predicts
  about 428 counts over 19.3 s. Under about 50 confirms that counts follow
  water; over about 300 reopens coupling; in between needs thought. These
  thresholds are judgement, not derived.
- **More flushes with pre-infusion off**, each a minute after the run
  before it, so that the whole-flush total is clean. So far there is one
  (shot 300). Use a short press: a held lever reprograms that direction.
- **Filter-width runs** (`flow filter 2000` against `10000`, one flush each
  with weight and duration, at least two runs per width). If 2 ms and 10 ms
  agree, ringing between 2 and 10 ms after an edge is not being counted
  (anything faster is already rejected). A plateau does not prove the
  counts are water: any periodic source slower than every width tried looks
  the same. Do not go as far as 20 ms: if the flush counts are real pulses,
  a flush already runs at 23 to 26 Hz (shot 291), a period of about 40 ms,
  and 20 ms leaves too little margin.
- **The waveform on `#`**, with a logic analyser through 8.2 kΩ, ground to
  `T`, one channel. Irregular widths or a duty cycle far from 50 % point to
  flutter. It would also show why the rising edge fires the falling-edge
  interrupt: a slow edge, ringing or a dip. It is last on this list on purpose: the logger's own tap is
  proven and the analyser is not. This arrangement has never been tested, and an analyser on J4
  is what incident 1 was; build it, record it and watch for `E01` on first
  contact.

**Calibration against weighed water waits for experiment 2.** A K-factor
fitted to counts whose meaning is unknown would not transfer from a flush
to a shot.

---

## E01 incidents

`E01` is the machine's dose-control fault (Ascaso manual `MAN.29-V10`:
"Dose control fault"); `E02` is the probe fault. `E01` is what the machine
shows when the volumetric path does not behave: for instance when no pulses
arrive during a cycle. Incident 1 cleared after disconnecting the tap and
power-cycling, incidents 2 and 3 after the plug was corrected. Nothing is known to
have been damaged.

### Incident 1, 2026-10-03: logic analyser on J4

A logic analyser was attached at J4 on two channels and a 2Cup cycle was
run. The machine showed `E01`. With J4 disconnected and the machine
power-cycled, the next 2Cup ran clean.

- **Which conductors the probes were on, and what series resistance was
  fitted, was not recorded.** The mechanism is therefore not established.
- The two captures in the captures archive
  ([`display-bus.md`](display-bus.md#captures))
  (`2026-10-03-flowmeter-j4-idle.sr`, 2 s, and `…-null.sr`, 90 s across the
  cycle) show no edges on either channel, one steady low and one steady high. Unconnected
  channels in the same captures look the same, so the captures cannot show
  which nets were probed.
- Leading hypothesis (inferred): one probe was on `+`. The analyser's inputs
  (a 74HC245 on 3.3 V behind 100 Ω) are not 5 V tolerant, and the input
  clamp would pull the sensor's supply toward 3.3 V, below the 3.8 V
  minimum, at up to about 12 mA with no series resistor (about 1.1 mA
  through 1 kΩ). The sensor then stops pulsing. The hypothesis has a gap:
  12 mA should not pull down a 3 W supply unless something limits the
  current into `+`, and nothing is known that does. The other probe may
  have been on `T` or on `#`; if on `#`, the flat channel is a direct
  record that no pulses came during the cycle.
- Other explanations fit the same data: the probes were on nets that never
  pulse; a conductor was shorted; or fitting the tap disturbed the
  connector itself. "Fault with the tap, none without" does not separate
  loading a net from opening the connector.
- The analyser input used has not been re-checked.
- What this incident leaves as a rule: before a tap is powered, write down
  what is fitted, which conductor each wire is on and every series and
  shunt value.

### Incident 2, 2026-11-13: mirrored branch plug

The first fit of the J4 branch on the perfboard. On a 1Cup flush the
display timer ran to 13.6 s and the machine showed `E01`. The logger counted
no pulses, which says nothing by itself: with the plug mirrored its input
sat on ground.

- Cause (measured by meter): the plug on the logger side had `#` and `T`
  swapped, which put `#` on the logger's ground and held the flowmeter
  output at 0 V. The machine saw no pulses.
- The current through the short was about 0.5 mA, the sensor's own "on"
  current through its 10 kΩ pull-up (calculated).
- Fixed by swapping the two contacts; the next flush counted 257 pulses and
  the machine ended the cycle itself.
- It got through because the plug was checked by wire colour instead of by
  meter. **On the perfboard the correct plug looks mirrored next to the
  machine-side plug**, because that board's header faces the other way. On
  the PCB it looks like the machine-side plug. Either way the meter
  decides.

That flush ended at 11.7 s, when this machine's 1Cup program was taken to
be about 10.5 s, and the faulted cycle ran to 13.6 s. Both fit a cycle
that ends on a count of pulses
([lever switches](switches-j2.md#what-ends-a-cycle), inferred).

### Incident 3, 2026-12-14: the same plug on the PCB

The perfboard's J4 branch plug, unchanged, on the PCB's J4/J24 header pair
(silk `FLOW`). On the first flush the machine showed `E01`.

- Cause (inferred from the fix and the resting level, not metered): the
  plug that was right on the perfboard is mirrored on the PCB, whose
  headers take the machine's own plug orientation. `#` sat on the board's
  ground again. Before the flush the logger's flow input read low at
  rest, which a parked sensor does as well.
- Fixed, with the machine off, by swapping the plug's `#` and `T`
  contacts. At the next power-up the `E01` was gone, the flow input read
  high at rest, and the next flush counted 477.
- It got through because the plug was not metered on the new board before
  the machine was switched on.

### What to take from them

- **Meter a tap before it touches the machine**, pin by pin, against the
  steps in [the build guide](../build/hardware.md#metering-before-the-first-fit). `#` to
  board ground must read about 320 kΩ, not 0.
- **Record the tap as built before powering it**: series value, shunt, which
  conductor each wire is on. Incident 1 cannot be diagnosed because this was
  not done.
- **Watch the first cycle after any change at J4.**
- **A plug is right for one header, not for a board family.** Meter every
  branch plug again, seated, on every board it is moved to
  ([build guide](../build/hardware.md#fitted-as-a-branch-board)). The
  display and lever plugs moved with this one and happened to be right.

A tap on J4 that changes what the machine does breaks the project's first
invariant (nothing actuates the machine but `press`). All three incidents were that.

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

- What the counts are in a shot. A constant over-count (b) is ruled out;
  shots at 5.5 to 6 bar favour recirculation (a) over an over-count tied
  to the pump running (c), and the valve run would confirm it.
- A shot between 6 and 9 bar, to see where the excess starts.
- Why the rising edge of the sensor signal fires the falling-edge
  interrupt.
- Why the share of doubled intervals varies from about 1 % to about a
  fifth between runs, and whether the 1 to 2 % of the two runs on
  firmware 0.17.1 is chance.
- Whether the bench rig counted both edges.
- Whether to count one edge per period in the firmware, and how a reader
  would tell the two kinds of count apart.
- Why the flushes on the perfboard came out 15 to 30 % below the two on
  the bench rig.
- Why a flush's figure per litre depends so much on the stretch taken.
- Why the in-shot pulse rate rose from 14.8 to 16.2 Hz in late November.
- The share of the inlet that reaches the cup (experiment 1).
- Whether a normal shot opens the over-pressure valve; the valve's cracking
  pressure.
- Whether the valve moved between 11 bar (2026-10-19) and a little over
  10 bar (2026-12-09), or the readings differ.
- What produces the rejected edges and ring overflows when water moves.
- The mechanism of incident 1.
- How the machine uses the pulse count within a cycle. One blind-basket
  run timed by eye favours a cycle that ends on a count, not a time
  (inferred, [lever switches](switches-j2.md#what-ends-a-cycle)); the
  count at the stop has not been logged.
- Which MCU pin `#` reaches; whether the schematic's second flow net exists.
- Why continuity cannot be measured at the J4 board header.
- Whether steam moves the meter.
- A Digmesa FHK family table gives 2223 pulses/L for a 1.00 mm orifice. It
  has not been reconciled with the 2382 the datasheet gives for this part
  number.
- Not built: a record flag for a bad pulse count; a check that the sensor
  is connected when counting is on; a place to record the valve setting.
