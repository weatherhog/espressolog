# Taps and dividers

Every connection the logger makes to sense a machine signal is a resistive
divider: a series resistor from the machine line, a shunt resistor to
ground, and the junction on an ESP32 input. This document gives the values,
what each is sized against, and the margins. Grounds are joined directly.
The planned drive stage's connection to J2 is not a tap and is in
[`switches-j2.md`](switches-j2.md).

## The fitted values

| Tap | Series | Shunt | At the pin (high) | Worst-case margin |
|---|---|---|---|---|
| **J2**, four lever lines | **150 kΩ** | **220 kΩ** | 2.89 V measured (on 1Cup) | +203 mV |
| **J4**, flowmeter `#` | **100 kΩ** | **220 kΩ** | 3.13 V calculated | +348 mV |
| **J5**, `ESD1` and `ESD4` | **8.2 kΩ** | **16.4 kΩ** (two 8.2 kΩ in series) | 2.80 V or 3.33 V calculated, by drive type | +18 mV |

<!-- fact:divider-j2 150 K / 220 K -->
<!-- fact:divider-j4 100 K + 220 K -->
<!-- fact:divider-j5-shunt@2 16.4 K -->
In the short form used elsewhere in this repo: J2 is 150 K / 220 K, J4 is
100 K + 220 K, and the J5 shunt is 16.4 K.

**Three lines get no tap at all:**

- **J4 `+`**, the flowmeter's supply. It has a rule of its own, stated in
  [`CLAUDE.md`](../../CLAUDE.md) under "The J4 `+` rule".
- **J5 `Disp-P4`.** Never loaded, never driven; see
  [J5](#j5-the-display-bus).
- **J2 position 1**, the levers' +5 V common. Not sensed; see
  [`switches-j2.md`](switches-j2.md).

**Do not substitute values between taps.** Each pair is sized against the
impedance of its own source, and a pair that is right at one connector
fails at another.

Grades used below: **measured**, **datasheet**, **calculated**,
**inferred**, **assumed**, **unresolved**. Terms: "the machine board" is
the machine's control board; "the logger board" is the perfboard or PCB;
the **bench rig** is the breadboard tap used on the machine from 2026-10-07
(the display tap; the lever and flowmeter taps followed on 2026-10-08)
until the perfboard replaced it on 2026-11-13.

---

## Rules common to all taps

- **Logic thresholds used here.** ESP32-S3 input high threshold: 0.75 × VDD,
  which is **2.475 V** at 3.3 V and **2.60 V** with the rail 5 % high. Input
  low threshold: 0.25 × VDD, **0.784 V** with the rail 5 % low. (Not 2.31 V;
  that is the 0.7 × VDD of 74HC logic.)
- **"Worst case" means a full corner**: the machine's 5 V rail 5 % low, the
  ESP32's 3.3 V rail 5 % high, and 1 % resistors all leaning the wrong way.
- **The series resistor sits between the GPIO and the machine line.** It is
  what makes a tap passive: whatever the pin does (a start-up glitch, a
  clamp diode, a firmware mistake), the current into the machine line is
  limited by it. All series resistors are on the logger board, so the cable
  from the machine carries the raw machine lines, and a cable fault reaches
  them with nothing in series.
- **Never enable an internal pull-up or pull-down on a tap pin.** They are
  about 45 kΩ and change the divider. On J5 an internal pull-down takes
  the open-drain high level from 2.80 V to 2.41 V, under the threshold
  (calculated).
- **Use 1 % resistors for every tap.** The corners here assume them, and
  the PCB's parts list does not state a tolerance for the tap parts. With
  5 % parts the J4 and J2 dividers still clear their corners (about
  +270 mV and +110 mV, calculated); the J5 shunt fails its corner (about
  −60 mV, calculated).
- **Ground takes no series resistor.** 8.2 kΩ in the ground wire would lift
  the logger's ground by about 1.8 to 2.0 V and couple the two bus lines together
  (calculated).
- **The absolute maximum on a pin is VDD + 0.3 V**, but through a series
  resistor this is a current limit on the pin's clamp diode, not a hard
  voltage limit. The clamp does not conduct meaningfully below about 0.4 V.
- **With the logger unpowered and the machine on**, each tap feeds a small
  current into the dead 3.3 V rail through the clamp: about 35 µA at J4,
  about 0.5 to 0.6 mA at most per J5 line (calculated). Nothing is actuated by it.
- **How much each tap disturbs the machine:**

  | Tap | Effect on the machine's line | Grade |
  |---|---|---|
  | J2 | about 1 mV (13.5 µA through the machine's 100 Ω) | calculated |
  | J4 | 134 mV, 2.9 % | calculated from a measured node; the node model is checked by a meter |
  | J5 | line high drops from 5.0 V to 4.20 V: 16.0 %, 171 µA | calculated from an unmeasured pull-up |

  J5 is the large one. The test for a tap is whether the machine still
  reads what it would have read, not an absolute current.

---

## J2: the lever lines

**Source:** the machine drives a pressed line from 5.0 V through 100 Ω
(measured 2026-10-04). Against that, a 370 kΩ divider is no load, so the
plain ratio holds.

<!-- fact:divider-j2 150 K / 220 K -->
**150 K / 220 K** on each of the four lines:

| | |
|---|---|
| calculated at the junction | 5 V × 220 / 370 = 2.97 V |
| **measured at the junction** (2026-10-19, 1Cup, lever held) | **2.89 V**; 0 V at rest. The other three lines are the same divider and were not measured |
| margin over 2.475 V | +415 mV (from the measured value) |
| worst-case margin | +203 mV |
| current from the machine | 13.5 µA, 1.35 mV across the 100 Ω |

- **Never 220 kΩ / 220 kΩ.** That gives 2.50 V, 25 mV over the threshold
  nominally and about 250 mV under it at the corner. A pressed lever reads
  as not pressed.
- **Do not "correct" this pair to J4's 100 kΩ.** 150 kΩ fails at J4 and is
  fine here; the difference is the source impedance (100 Ω here, 9.4 kΩ
  there).
- **Not an optocoupler.** It needs around a milliamp from the lever line,
  about 75 times what the divider draws, and gains nothing here.
- **The measured 2.89 V is 80 mV below the calculated 2.97 V, and that is
  not explained.** Candidates, none checked:
  - Resistor tolerance: at most about 24 mV.
  - Meter loading on this 89 kΩ node: about 13 mV with a 20 MΩ meter,
    26 mV with a 10 MΩ one. Which meter was used is not recorded.
  - The lever line sitting below 5.0 V during a press. The 5.0 V was read
    at rest; with a lever held, the machine's own pull-down draws current
    through R45. A line at 4.86 V would explain the whole gap, but needs
    about 1.4 mA, a pull-down near 3.5 kΩ. A 40 kΩ internal pull-down
    gives about 7 mV at the junction. The pull-down is not measured.

  Nothing depends on it at +415 mV of margin. To settle it, read
  position 1 and the junction together with the lever held.
- **A logic analyser on a junction** changed the reading by less than the
  meter could show (under about 10 mV; 2.89 V with and without, on the
  bench rig at room temperature). The junction's source impedance is 89 kΩ, so the datasheet
  worst-case input leakage of the analyser (1 µA over its temperature
  range) could cost up to 89 mV. One reading at room temperature does not
  retire that worst case. Put an analyser on a junction, never on a raw
  5 V line.
- J2 has no ground conductor; see [`switches-j2.md`](switches-j2.md).

---

## J4: the flowmeter signal

**Source** (measured 2026-10-04, unpowered, in resistance mode): `#` has a
10.04 kΩ pull-up to the 5 V supply and a 147.4 kΩ pull-down to ground. The
source impedance is the two in parallel, 9.4 kΩ. The model predicts an idle
high of 5 × 147.4 / 157.44 = 4.681 V; 4.69 V was measured. The low level is
0.3 V (measured).

That agreement confirms the model, a resistive divider from the 5 V rail.
It does not confirm the two resistances to better than the meter, so the
corner below includes ±1 % on each.

Because the source is 9.4 kΩ, the divider loads it, and the plain ratio is
not the answer:

| Series + shunt | At the pin | Nominal margin | Worst-case margin | Pin against VDD, over-rail corner |
|---|---|---|---|---|
| 8.2 kΩ + 15 kΩ | 2.15 V | −321 mV | fails | |
| 150 kΩ + 220 kΩ | 2.71 V | +239 mV | **−45 mV, fails** | |
| 120 kΩ + 220 kΩ | 2.95 V | +472 mV | +177 mV | 13 mV below |
| **100 kΩ + 220 kΩ** | **3.13 V** | **+651 mV** | **+348 mV** | 174 mV above |

All calculated. The worst case is the common corner plus ±1 % on the two
measured resistances.

<!-- fact:divider-j4@1 100 K + 220 K -->
- **The fitted pair is 100 K + 220 K. Never 150 kΩ**: it is a common
  value, it looks fine nominally, and it fails the corner.
- A smaller series resistor gives more margin here, because it stiffens the
  divider against the 9.4 kΩ source.
- **The over-rail corner** (machine rail 5 % high, ESP32 rail 5 % low,
  tolerances aligned) puts the pin 174 mV above VDD. That is inside the
  VDD + 0.3 V limit with 126 mV to spare and below where the clamp
  conducts. It is the one respect in which 100 kΩ is worse than 120 kΩ.
- **Low side:** the pin sits at 0.21 V against the 0.784 V threshold,
  +578 mV. Even at the sensor's datasheet maximum saturation of 0.7 V the
  pin is at 0.48 V, +303 mV (calculated).
<!-- fact:j4-node-disturbance 134 mV|2.9 % -->
- **Effect on the machine:** the divider's 320 kΩ across the pull-down
  lowers the idle-high level from 4.681 V to 4.548 V, **134 mV (2.9 %)**
  (exactly 133.4 mV, 2.851 %). The machine still reads an unambiguous high.
- **Drift of the machine's two resistors** with temperature should not
  matter: they move together and the divider is much larger than 10 kΩ.
  The margin under ±5, ±10 and ±15 % drift has not been calculated for
  this divider.

The connector, the sensor and what the counts mean are in
[`flowmeter-j4.md`](flowmeter-j4.md), including a filter capacitor that has
been considered for this tap and not fitted.

---

## J5: the display bus

J5 carries ground, two bus lines and `Disp-P4`. The pin numbering differs
between the machine and the PCB, so lines are named here, not numbered:

| Line | What it is | Tap |
|---|---|---|
| `VSS` | ground (the pad with thermal-relief spokes) | direct, no resistor |
| `ESD1` | data | 8.2 kΩ series, 16.4 kΩ shunt, to GPIO5 |
| `ESD4` | clock | 8.2 kΩ series, 16.4 kΩ shunt, to GPIO4 |
| `Disp-P4` | bidirectional, purpose unknown | **none** |

### `Disp-P4` is never loaded

It is bidirectional and reaches the MCU through 100 kΩ (R32, schematic).
Its pull-up strength is not known, so what a load would do to it is not
known. In 344 s of captured bus it moved only in the first 0.2 s after
power-up, and it is not the button line. Fit nothing to it: no divider, no
shunt, no pull. On the perfboard build the cable to the logger does not
carry it. On the PCB the display harness plugs into the board, and it
crosses the board to the machine as an isolated track connected to nothing
else.

### Sizing

**Source:** the bus lines are taken to have 4.7 kΩ pull-ups to 5 V. That
value is from the community schematic and has **not been measured**, and
every J5 figure below scales with it. Whether the lines are driven
open-drain (high through the pull-up) or push-pull (driven high) is also
**untested**, so the shunt has to work for both:

- **Open-drain sets the floor.** The high level at the pin comes through
  4.7 kΩ + 8.2 kΩ, and too small a shunt leaves it under the threshold.
- **Push-pull sets the ceiling.** The line is driven to the full rail, and
  too large a shunt leaves the pin above VDD.

All calculated:

| Shunt | Open-drain worst-case margin (pull-up ±1 % / ±5 %) | Push-pull worst-case pin | Line disturbance |
|---|---|---|---|
| 15 kΩ | −70 / −87 mV, **fails** | 3.418 V | 16.8 % |
| **16.4 kΩ** | **+35 / +18 mV** | **3.523 V** | **16.0 %** |
| 17.4 kΩ | +104 / +88 mV | 3.591 V | 15.5 % |
| 18 kΩ | +144 / +127 mV | 3.629 V | 15.2 % |
| 23.2 kΩ | +431 / +415 mV | 3.899 V | 13.0 % |

<!-- fact:divider-j5-shunt@1 16.4 K -->
**The shunt is 16.4 K**: two 8.2 kΩ in series.

- At nominal values it gives 2.80 V at the pin if the lines are open-drain
  (+324 mV) and 3.33 V if push-pull. The machine's line sits at 4.20 V when
  high.
- Its worst-case margin is small, **+18 mV**. It is the only value in the
  table that clears the floor and also stays below the point where the
  clamp conducts at the ceiling (the clamp starts at about 3.53 V with the
  rail 5 % low). The ceiling is a gradient, not a wall: 17.4 and 18 kΩ put
  10 to 17 µA through the clamp, which is tolerable; 23.2 kΩ puts 33 to
  60 µA through it continuously.
- **Never 15 kΩ.** It decodes on the bench rig and fails its corner by more
  than the pair rejected at J4.
- **Never 23.2 kΩ, and never no shunt.**
- **Build errors to check for by meter:**
  - A shunt made of one 8.2 kΩ puts the junction at 1.94 V if the lines
    are open-drain and 2.50 V if push-pull: under the threshold, or level
    with it. The bus then reads nothing or intermittently (`frames=0`).
  - A shunt with one half missing is no shunt. The pin is pushed into its
    clamp whenever the line is high, with about 0.1 mA if the lines are
    open-drain and about 0.16 mA if push-pull (calculated), and the bus
    probably still decodes (inferred, not tried). Nothing shows it but a
    meter.
  - On the logger board the 8.2 kΩ, 100 kΩ and 220 kΩ parts sit close
    together. Check each value before soldering: a swapped part changes a
    divider.
- **16.4 kΩ is safe to fit before the pull-up is measured.** If the lines
  are push-pull the pull-up does not enter. If they turn out to be
  open-drain, a pull-up above about 5.1 kΩ would fail the floor at
  16.4 kΩ (calculated), and the next bullet applies.
- **If the lines turn out to be open-drain**, the ceiling no longer applies
  and a larger shunt gives more room: the worst-case margin is +127 mV at
  18 kΩ and about +356 mV at 22 kΩ, against +18 mV. The upper end is then
  about 26 kΩ, where the pin reaches the clamp in the worst corner
  (calculated). This is what the pull-up measurement below is worth.

### Two measurements worth taking

- **The pull-up value, and with it the drive type.** Machine off and
  unplugged from the mains. Unplug J5 and J2 from the machine board and
  measure resistance from J5's data or clock pin to
  **J2 position 1**, which is the 5 V rail. About 4.7 kΩ confirms the
  pull-up. J5 has no 5 V pin of its own, so a measurement "against 5 V" on
  J5 alone finds nothing and looks like push-pull. A DC voltage reading on
  the live line is no use either: the lines switch constantly. Never use
  J4's `+` as the reference.
- **The high level of a line with the tap fitted.** It would check the
  calculated 4.20 V; no such reading exists. It needs the machine on and
  an oscilloscope, because the lines switch constantly and a logic
  analyser shows only logic levels.

### Cable

- A J5 cable fault to ground is a short on a bus line: the display stops
  until it is removed.
- Route the cable away from the mains wiring in the machine, and twist each
  signal with a ground. The open-drain margin is small, and a spike coupled
  from the heater or pump switching could corrupt frames.
- The first fit of the J5 cable blanked the machine's display; see
  [`display-bus.md`](display-bus.md#tapping-it).

### Filter capacitors on J5

None is fitted and none is justified at present.

- **Never 10 nF.** The source impedance at the pin is about 7 kΩ, so 10 nF
  gives a time constant of about 70 µs against clock highs of 36 µs. The
  clock never settles and the bus stops decoding, which looks like a wiring
  fault.
- **470 pF per line is a candidate only.** The impedance the capacitor sees
  is 5.5 kΩ while the line is driven and 7.2 kΩ while it is pulled up
  (calculated for the 16.4 kΩ shunt), so the time constant is 2.6 to
  3.4 µs, a tenth of a clock high.
- **A capacitor also slows the machine's own line** if the lines are
  open-drain. Each rising edge then starts at 3.18 V (the 4.7 kΩ pull-up
  against the 8.2 kΩ into the empty capacitor), below the 3.5 V the
  display driver needs for a high (0.7 × 5 V; the driver chip is itself
  inferred). The line crosses 3.5 V after about 1.3 µs with 470 pF and
  2.7 µs with 1 nF (calculated). That is small against a 36 µs clock high,
  but it changes what the machine sees, which a plain divider does not.
- **Not above 1 nF.** There the pin needs the whole clock high to settle
  (five time constants of 7.2 µs).
- **What it would be for is not established.** The firmware's display edge
  ring dropped 6086 edges in one burst at pump start on one shot, then 164
  over the following 30 s, and a similar burst on another shot. That is not
  pump coupling: it does not scale with pump time, and the display's timer
  decoded cleanly throughout. It looks like one stall of about 2 s around
  the start of a pour. The cause is not identified; the work done at pour
  start and serial traffic are both candidates. Periodic polling over the
  serial console does not explain it by itself: it would drop edges
  periodically, not in one burst, and idle stretches polled at the same
  rate dropped none. Record `worst poll gap` from `status` on such a run,
  with the serial console detached, before fitting anything.

---

## Open questions

- The J5 pull-up value and the drive type of the bus lines (one resistance
  measurement).
- The real level of a J5 line with the tap fitted.
- What loading `Disp-P4` would do; its pull-up strength.
- The 80 mV between the calculated and measured J2 junction voltage.
- The J4 margin under drift of the machine's own resistors.
- How much an analyser on a J2 junction shifts its level at machine
  temperature (up to 89 mV worst case).
- The cause of the display edge-ring burst at pump start.
