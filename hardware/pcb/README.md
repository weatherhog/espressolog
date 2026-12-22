# espressolog board: PCB (sense and drive)

A 100 × 100 mm two-layer board. The devkit sits in sockets, the sense
dividers and the drive stage are on it, and the machine's own harnesses
plug into it and pass through to the machine.

**To build, meter and fit a board, read
[`docs/build/hardware.md`](../../docs/build/hardware.md) and
[`docs/build/safety.md`](../../docs/build/safety.md).** This file is about
the design files: what is on the board, how it is generated, the layout
rules, and the pad pairs to inspect on this routing.

**Status:** bare boards have been made from `fab/` and passed the
bare-board checks. One is populated and reads the machine as a branch
board, the boiler sensor through its pass-through; what is and is not tested on it is in
[the build guide](../../docs/build/hardware.md).

**The source is `gen_schematic.py`, not the drawing.** The schematic is
label-based: every pin has a short stub and a net label, so the connectivity is
exactly the `part(...)` calls in the script. Edit the script and regenerate.
Do not edit the `.kicad_sch` by hand.

```bash
python3 gen_schematic.py --check
```

That writes `espressolog-board.kicad_sch` and the symbol library, then runs ERC
and exports the netlist from KiCad. It fails if any net differs from the script.
That proves the drawing matches the script. **It does not prove the script
matches the design**: that needs a review against
[`docs/reference/board.md`](../../docs/reference/board.md),
[`docs/reference/taps-and-dividers.md`](../../docs/reference/taps-and-dividers.md),
[`docs/reference/drive.md`](../../docs/reference/drive.md) and
`firmware/src/app.h` and `firmware/src/drive_cmd.cpp`.

Needs KiCad 10. Outputs go to `build/`, which is not committed.

## The pass-throughs

Each machine connector has two headers on the top edge: **IN** (J5, J4, J3,
J2; side-entry, for the machine's own harness plug) and **OUT** (J25, J24,
J23, J22; vertical, for a cable to the machine board's header). The pin map
is in the [build guide](../../docs/build/hardware.md#connector-pin-map),
with what the arrangement means for the machine.

- **IN pin k is joined to OUT pin k by one straight track, for every
  line.** The taps branch off the OUT pins. IN and OUT of one connector are
  electrically interchangeable.
- **J4 `+` and J5 `Disp-P4` cross the board as isolated pass-through
  tracks.** They have no pad but their own header pins, no test point, no
  via, no pour nearby, and keep 2 mm from everything of ours. Their own
  header's neighbouring pins sit at the machine's 2.5 mm pitch (0.8 mm gap,
  as in the machine's harness), and the pass-through tracks of those
  neighbours run 1.45 mm from their pads (for `+` that includes J4's own
  ground, `T`). Nothing connects to them.
- **The machine's ground (J5 `VSS`, J4 `T`) is the board's ground.** It
  passes straight through IN to OUT. J4 `T` ties to the devkit GND (J12
  pin 1) by a hand-laid track, and J5 `VSS` joins that track through a via.
  The J2 dividers' only reference is this ground. Signal-column GND (J11
  pin 22, beside 5Vin) is deliberately left unused.
- **J4's pinout is two constants**, `J4_T_PIN` and `J4_FLOW_PIN` in
  `gen_schematic.py`: `+` is the middle pin, `#` is pad 1 and `T` pad 3,
  read off the machine-side plug. `finish.py` checks the pads against them,
  so changing one stops the build until R3's position and the check are
  changed with it. A board that ties `+` to ground shorts the machine's
  sensor supply.
- **J5 and J25 are numbered JST-style**, the other way round from the
  reference docs: pad 1 is `Disp-P4`, pad 4 is `VSS`.

## What the board carries

| Part | Note |
|---|---|
| J11 / J12 | devkit signal column (A) and opposite column (K), 1×22 female headers 25.4 mm apart, pin 1 (3V3) at the top. **Nothing on 5Vin.** Outline on the silkscreen |
| J2–J5 / J22–J25 | IN / OUT, above |
| R1–R16, C1–C3 | sense series legs and shunts. C1–C3 are unfitted footprints for candidate filter capacitors (470 pF / 470 pF / 10 nF; **never 10 nF on the display bus**) |
| R60–R68, C20–C22, U8 | the J3 NTC tap (below). On the one board built: R60, R63, R64, C20 to C22 and U8 fitted, R66 a link, R61, R62, R67 and R68 empty |
| U1, U2 | drive '221s, in sockets. **Crossed: U1 drives relay 1 of each chain (U4, U6), U2 drives relay 2 of each (U5, U7)**, so a fault in one package closes at most one relay per chain |
| U3 | the proposed gate '221, in a socket. **Chip and R36 in or out together**; the silk says out, both are allowed on the machine ([drive](../../docs/reference/drive.md#the-gate-proposed)) |
| U4–U7 | AQY212EH in a DIP-8 footprint, with the chip at the pin-1 end of an uncut DIP-8 socket (or soldered straight in). Pads 3–6 are not connected, so a chip pushed in at the wrong end lands on dead pads |
| Q1–Q4 + R40–R51 | LED-driver cells: 330 Ω, BC547B, 100 K, 8.2 K. Footprint `TO-92_Inline_Wide`, legs 2.54 mm apart; pad 1 is the collector, so a 2N3904 would go in reversed |
| JP1 (a1), JP2 (a2) | in series with the relay outputs. JP1 **open on the machine**; JP2 fitted after the `press` test ([drive](../../docs/reference/drive.md#jumpers)); the schematic note and silk say "OPEN in Phase 0" |
| JP3 (b) | LED supply. Fitted with JP2, and for the drive bench test (the schematic value and the silkscreen say "OPEN until bench") |
| JP4 | selftest GPIO8–GPIO6. **Never fitted in service** |
| TP1 / TP2 | GND and 3V3 test loops |

- The capacitor footprints are 5.0 mm pitch.
- The readback resistors (1 K proposed), the gate's timing resistor (470 K
  candidate) and whether the gate stays are open
  ([drive](../../docs/reference/drive.md)). They are ordinary footprints,
  so the values are chosen at soldering time. Dropping the gate is a bodge
  wire from GPIO38 to the arm net. U3's second channel is tied off.
- The parts list in `fab/` has only the schematic's parts; the
  [build guide](../../docs/build/hardware.md#parts) lists the rest.
- The unfitted parts carry no mark on the silk, and `board-render.png`
  shows them fitted.

## The J3 NTC tap

The machine's PID regulates on this NTC, so any load shifts the brew
temperature, and a fault that reads cold keeps the heater on: with J3 open
the machine reports no fault and heats until its thermal cutout opens
([safety](../../docs/build/safety.md#the-boiler-sensor)). **Running J3
through the board is itself the risk this section is about.** Wash the flux
off this area: leakage matters at 11.2 MΩ.

On the one board built the tap is **fitted**, and J3 runs through the
board: the NTC plug on J3 IN, a 2-conductor cable from J23 to the
machine's J3. The schematic, `gen_schematic.py` and the parts list in
`fab/` give the tap as fitted. **The board file, the Gerbers, the 1:1
print and `board-render.png` do not:** they are the files this board was
made from and were left as they are, because a regeneration runs the
autorouter and gives different copper. So in `espressolog-board.kicad_pcb`
the tap's parts still carry their old values (4.7 MΩ, DNP), and the silk
on the board reads `tap: all DNP`. The next regeneration takes both from
the scripts. The parts list does not have U8's socket; the
[build guide](../../docs/build/hardware.md#parts) does.

**Whenever the board comes off the machine, or the J23 cable or the NTC
plug comes off the board, the NTC plug goes back on the machine's own J3
before the machine is switched on.**

### Measured

On one machine, 2026-12-22 unless a line says otherwise. Resistances with
the machine unplugged.

- J3 is a 2-pin JST XH.
- **On the machine's board pin 2 is ground and pin 1, the square pad, is
  the divider node.** Back-probed in the NTC plug seated on the machine's
  header, against `T` in J4's harness plug: pin 2 reads about 0 Ω, pin 1
  27 kΩ, and pin 1 to pin 2 26.8 kΩ.
- **The machine's side alone is 35.8 kΩ** from the node to ground (through
  this board, NTC off), most likely its pull-up read through the unpowered
  supply (inferred).
- **The NTC alone** read 109 kΩ on an earlier day, at what was presumably
  room temperature, and 57.4 kΩ shortly before the 26.8 kΩ reading, its
  temperature not recorded. 26.8 kΩ beside 35.8 kΩ needs an NTC of about
  107 kΩ, and 57.4 kΩ would have given 22 kΩ (calculated). So the 57.4 kΩ
  and the 26.8 kΩ were not taken at one temperature, or one of them is
  wrong (unresolved).
- **On this board the node is J3 pin 1**, the square pad: with the J23
  cable on the machine and the J4 and J5 branch cables on, pin 1 reads
  35.8 kΩ to TP1 and pin 2 about 0 Ω. So R60 is fitted and R61 is empty,
  for this board with this cable. On the bare board neither J3 pin is on
  ground: pin 2 reaches it only through the J23 cable and the machine.
- **The node voltage**, on a meter against TP1 before the tap was fitted:
  pin 2 reads 0 V; the node reads 3.18 V shortly after switching on
  (display not noted), 2.5 V at a display of 70, 1.94 V at 85 and 1.86 to
  1.9 V at 95. It drifts with the temperature and is not pulsed.
- **The fitted tap** on the bench: 3.3 V on J3 pin 1 gave 3.28 V at R63,
  ground gave 4 mV. On the machine: R63 read 1.925 V and the node 1.93 V
  on a meter while `ntc` printed 1924 to 1932 mV, at a display of 95, and
  the machine heated to setpoint as usual.
- **`ntc` against the display**, one heat-up from cold (firmware 0.22.1):

  | Display, °C | 34 | 54 | 67 | 79 | 88 | 95 |
  |---|---|---|---|---|---|---|
  | `ntc`, mV | 3137, above the ADC's range | 2953 | 2722 | 2348 | 2072 | 1847 to 1932 |

  At a display of 25 it reads 3176 mV, the ADC's ceiling. At setpoint it
  moves over about 90 mV as the heater cycles while the display stays at
  95. The boiler rose by up to 1 °C per second, and how far the display
  and the tap lag each other is not known. The meter readings above are
  130 to 220 mV lower at 70 and 85 than this table interpolated
  (calculated); neither series was taken at rest, and the difference is
  unresolved.

### Calculated from it

All of this assumes the 35.8 kΩ is a pull-up to 5 V. The rail is not
measured, and the voltages do not test it: any rail above 3.18 V can be
made to agree with them.

- The NTC is about 36 kΩ at a display of 70 and 21 kΩ at 95. A 100 kΩ part
  with B ≈ 3950 would be 8 kΩ at 95; the readings at 70 and 95 give B of
  about 2600. The NTC's type is unresolved.
- Between 70 and 95 the node moves 25 mV per °C on average.

### The circuit, as fitted

| Part | Fitted | What it does |
|---|---|---|
| R60 **or** R61 | R60, 5.6 MΩ; R61 empty. **Fit ONE** | from the divider-node pin (R60 = pin 1, R61 = pin 2) to `NTC_MID`. Both fitted put 11.2 MΩ across the NTC |
| R64 | 5.6 MΩ | `NTC_MID` → `NTC_TAP`. Two parts in series, so one bridged or failed part still leaves 5.6 MΩ on the line. J3 pin 1 to U8 pin 3 measures 11.28 MΩ |
| R62 | empty | shunt to GND, to scale the node down. Not needed: at setpoint the node is at 1.9 V. Without it the reading leaves the ADC's range (3100 mV) on a cold boiler, somewhere below a display of 54 (the table) |
| C20 | 10 nF | at the op-amp input |
| U8 half A | MCP6002, in a socket | unity follower (CMOS input, ~1 pA) |
| U8 half B, R66, R67 | R66 a link, R67 empty: unity | follows half A. R66/R67 fitted = gain 1 + R66/R67, for a node that sits low when hot. **Whenever U8 is fitted, R66 is fitted** (link or Rf): without it half B runs open-loop |
| R63 **or** R68 | R63, 1 kΩ; R68 empty. **Fit ONE** | R63 from the follower, R68 from the gain stage, into `NTC_ADC` |
| C21, C22 | 100 nF | on `NTC_ADC` (GPIO1, ADC1), and U8's supply |

A meter on the tap's side of R60 loads it: 10 MΩ behind 5.6 MΩ reads about
0.64 of the node, and `ntc` drops with it. Measure the node on R60's J3
side.

**What it costs the machine.** In normal running the follower draws
nothing, so the load is leakage only; on a cold boiler the node can sit
above U8's 3.3 V supply, where its input clamp may conduct through the
11.2 MΩ. The worst case is the tap's end held at a rail, and that is also
the everyday case of **machine on, logger off**: U8's input clamps to its
dead supply, near ground, and 11.2 MΩ sits from the node to ground. At
setpoint the node's source resistance is about 13 kΩ (35.8 kΩ beside
21 kΩ), so that is 0.12 % of the node voltage, about 2 mV or under 0.1 °C;
with the NTC at 109 kΩ it is 0.24 % (calculated). The NTC is the leg to
ground (pin 2, measured), so a tap held near ground makes the machine read
slightly hot, the direction that heats less; held at 3.3 V it would read
slightly cold by a similar amount.

### Before J3 runs through another board

Machine unplugged for every step but the last, tap parts not yet fitted.

1. **The bare board and the cable.** J3 pin 1 to pin 2 open, each pin open
   to TP1, IN to OUT about 0 Ω. The J23 cable conductor by conductor, like
   [the OUT cables](../../docs/build/hardware.md#the-out-cables).
2. **Which pin of the board is the node.** The J5 or J4 cable on the
   machine (TP1 is the machine's ground only through one of those), the
   J23 cable on the machine's J3, the NTC plug off the board. Meter each
   J3 IN pin to TP1. The one near 0 Ω is ground, the other is the node
   (35.8 kΩ here): R60 if that is pin 1, R61 if pin 2.
3. **The closed loop, before power.** Now the NTC plug into J3 IN. The
   node pin to TP1 must read clearly less than in step 2: here about 27 kΩ
   at room temperature against 35.8 kΩ. The same value as in step 2 means
   the NTC is not connected; open means the J23 cable is not. Do not
   switch on until it is right, and **repeat this step whenever a J3 plug
   was moved**.
4. **The node voltage.** Machine on; stay with it and watch the display
   climb as usual. Meter the node pin against TP1 in DC volts, cold and at
   setpoint, and note whether the reading is steady (a pulsed excitation
   would not be). It chooses whether R62 is needed, and the gain: the
   largest that keeps the hot-end voltage under about 2.5 V at GPIO1.

To test a fitted tap on the bench, put 3.3 V (TP2) and then ground (TP1)
on J3 pin 1 and read R63: it follows within a second. Bridging pin 1 to
pin 2 tests nothing off the machine, because pin 2 floats there.

`ntc` (from firmware 0.22.1) prints GPIO1 in the millivolts the ADC driver
reports, which the chip's eFuse values calibrate, and stores nothing.
With `ntc on` (from firmware 0.23.0, saved, off by default) every shot's
record carries those millivolts, not the ADC's count
([record format](../../docs/reference/record-format.md#boiler-sensor-ntc_start_mv-ntc_mv)
has the reason).

## Generating the board

Placement, routing and finishing are scripts too. Each runs with KiCad's
Python (`KPY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3`):

```bash
python3 gen_schematic.py --check   # schematic, ERC, netlist round-trip
$KPY gen_pcb.py                    # placement + the machine nets as locked tracks
$KPY route.py                      # Freerouting the rest, headless (Java 21+, jar in ~/.local/share/freerouting)
$KPY route.py --keep               # second pass: keeps the routes, completes what is still open
$KPY finish.py                     # GND pours (both layers), keep-outs, labels, refs
```

`route.py` can be re-run on a routed board. It strips everything except the
locked tracks in a separate process, then routes. **One pass does not always
finish**: with the tight rules the router can leave a connection open, and
the result varies from run to run. `route.py --keep` routes again on top of
what is there. Repeat it until DRC after `finish.py` shows 0 unconnected.
While routing, the router is kept out of the J5/J4 header block, out of the
corridor between the J3 rows, 1 mm off every board edge (0.8 mm on the right), and **out from
under every hand-laid machine track** (a strip on the opposite layer: no
clearance rule sees opposite layers, and without it the router has taken a
drive net between the J2 rows under all five J2 pass-throughs).

**A router run is not reproducible, and it can leave connections open.**
`route.py` prints `open connections: N`; run `route.py --keep` until it is 0,
and if two or three passes do not close it, start again from `gen_pcb.py`
(the next fresh run usually does). The pipeline does not finish a bad
board quietly:
- `route.py` deletes `build/routed.kicad_pcb` and the old router session
  before it starts, and stops if Freerouting fails;
- `finish.py` starts from `build/routed.kicad_pcb` and **stops before
  saving** unless: every pad is on the net `gen_schematic.py` gives it; the
  J4, J5 and J2 pinouts are the confirmed ones; `+` and `Disp-P4` are two
  pads and one track each; the locked copper is exactly `gen_pcb.py`'s;
  nothing of ours runs under a machine track or within 1 mm of one through
  the board; the routed copy has the placement `gen_pcb.py` last wrote
  (`gen_pcb.py` also deletes the routed copy); no connection is open; the
  machine nets are exactly the nets in netclass `Machine`; and **DRC with
  the project's rules reports no error** (run on a copy in `build/`, report
  in `build/drc.rpt`).

**Never use the GUI's "Update PCB from Schematic":** it renames every net to
`/NAME`. The rule file survives that, `route.py` does not. Regenerate with
`gen_pcb.py`. The tool paths are macOS defaults; override them with
`KICAD_CLI`, `KICAD10_FOOTPRINT_DIR`, `FREEROUTING_JAR`, `JAVA` and
`FREEROUTING_ARGS`.

Then export with `kicad-cli`. The current board: **DRC 0 errors,
0 unconnected** (8 silk warnings). The `fab/` folder holds the Gerber + drill zip (2 layers, 1.6 mm FR-4, 100 × 100 mm), the BOM and
`espressolog-board-1to1-print.pdf` (black and white: pads with their holes,
the part outlines and labels, the board edge; no tracks or pour. Made with
`kicad-cli pcb export pdf --layers F.Mask,F.Silkscreen,Edge.Cuts
--mode-single --black-and-white`).

**The machine nets are hand-laid, not autorouted** (`MACHINE_TRACKS` in
`gen_pcb.py`). That covers every
pass-through, the fans to the taps, pos 1, the drive chains, the returns and
the two ground anchors. An autorouter treats a netclass as a clearance and
nothing more: left to it, the raw 1Cup/2Cup returns ran past LED anode pads,
so one short plus (b) fitted was a held press that no (a) jumper blocks, and
the (a2) feed ran past U5's raw-1Cup pin and along raw 2Cup, so one short
with (a2) fitted got around both series relays. The layout:
- **Everything machine-side stays on the output side of the photoMOS.**
  - Pos 1 runs along the top edge to (a1)/(a2).
  - A1_LEG (F.Cu) drops in a lane at x 88.5, above the stack.
  - A2_LEG (F.Cu) runs in a lane at x 96.4.
  - The MID links jog round the empty socket pads.
  - The returns run on B.Cu: 1Cup in lane x 94.7, 2Cup in lane x 98.6.
    Each comes in from the right at its own resistor row. 2Cup's row is above
    1Cup's, so the two lanes never cross.
  - J2's 150 K lie flat in staggered rows. Water's raw pad sits 3 mm left of
    its pin and 2Cup's 1.5 mm right of its pin, and the Steam fan runs down
    its own lane at x 82.6. Below the header, no lever's copper comes within
    2 mm of another lever's.
- **Legs and returns are on opposite layers where they cross** (A1_LEG over
  both returns, A2_LEG over the 2Cup return at one point, the Steam fan over
  both returns). A2_LEG also runs 1.8 mm beside its own return's lane for
  36 mm, and 1.3 mm beside the 1Cup return's lane (x 96.4 over x 94.7) for
  22 mm, both through the board. No clearance rule sees opposite layers;
  this list is the check.
- **Two nets of ours are hand-laid too** (`OUR_FIXED_TRACKS`):
  - **The +3V3 trunk** leaves J11 under the devkit and ends on R20. The router
    is kept out of the J5/J4 header block and out of the corridor between
    the J3 rows (`add_route_keepout` in route.py), so nothing of ours runs
    between the IN and OUT rows of J5, J4 or J3.
  - **LED_RAIL** is a trunk left of the cells with a stub per cell. It reaches
    JP3 pin 2 from below, 1.5 mm from JP3 pin 1.

**Rules on the board** (`espressolog-board.kicad_dru` with the netclasses):
- **`Machine` nets keep 2 mm from everything of ours** and 1 mm from each
  other. That covers every `*_RAW` net (incl. J4 `+`, J5 `Disp-P4`, the J3
  NTC), pos 1 and the drive chains. The exceptions:
  - a machine track may pass an XH header's or (a) jumper's pins at 1.2 mm
    (the machine's own pitch). The rule is written for tracks leaving that
    part, but its condition covers ANY machine track beside ANY of those
    pins, so DRC does not hold a foreign machine track to 2 mm there;
  - the hand-laid (locked) ground tracks may pass their connector's machine
    pins at 1.2 mm (J4/J24 and J5/J25 only). The router's GND gets no
    exception;
  - pads of one connector, jumper or AQY may sit at their own pitch;
  - the empty half of each photoMOS socket (U4–U7 pads 3–6) needs 0.6 mm.
    Every other pad with no net counts as live: devkit pins, the '221s' `Q̄`
    outputs.
- **Machine nets keep 3 mm from the edge of a mounting hole** (its own
  `hole_clearance` rule: the holes are unplated, so no copper clearance rule
  sees them).
- **The 1Cup and 2Cup chains keep 2.5 mm apart** (`1CUP_RAW`/`MID_1CUP`/
  `A1_LEG` against `2CUP_RAW`/`MID_2CUP`/`A2_LEG`). The exemptions are the
  J2/J22 pins and the tracks touching the "J2 fan zone" rule area (finish.py,
  y < 23.0): the first mm leaving the 2.5 mm header pitch. The fans are cut
  at the zone edge so the exemption ends there.
- **A leg keeps 2.5 mm from its own return, and pos 1 from the 1Cup, 2Cup
  and Water lines** (track to track; pads are not covered). A short there
  bypasses both photoMOS, or the jumper too. **Pos 1 keeps 2.0 mm from
  Steam** (its own rule: the J2 pass-throughs themselves sit 2.10 apart).
- **Not enforced, only measured:** lever against lever outside 1Cup/2Cup
  (Steam, Water) is held to 1.0 mm by DRC; the 2 mm below the header is this
  layout, re-measure it after any change to the fans. Net names in the rule
  file are written `'*NAME'`, so the rules survive KiCad renaming nets to
  `/NAME`.
- **Drive-side nets keep 0.45 mm from everything** (netclass `Drive`:
  LED_RAIL, the LED, base, `Q`, trigger, timing and arm nets). With that,
  nothing can be routed between two pads at 2.54 mm pitch, such as a TO-92's
  legs. At 0.6 mm the router left connections open.
- **KiCad 10 accepts only some condition syntax.** `A.NetClass == '…'` matches
  nothing, so use `hasNetclass()`. `Parent.Reference` doesn't exist, so use
  `memberOfFootprint()`. One condition KiCad can't parse disables the whole
  file and DRC falls back to the netclasses. After editing the file, check
  that a DRC report names the custom rules.
- Netclass track widths: signals and `Drive` 0.3 mm, `Power` (+3V3) and
  `Ground` 0.5 mm, `Machine` 0.4 mm (its clearance is the 2 mm above). The
  netclass patterns start with `*`, so they still match if KiCad renames the
  nets to `/NAME`.
- Freerouting may narrow signal tracks, down to 0.15 mm (the board minimum;
  fabs commonly make 0.127). On the current routing the narrowest is 0.225 mm.
- **No ground pour** in:
  - the machine corner (J2, its 150 K, pos 1, (a1)/(a2), the returns);
  - the photoMOS output column and its lanes;
  - the J5/J4/J3 pass-through block, down to the J3 tap's raw pads;
  - under the antenna;
  - within 2 mm of the devkit's 5Vin (J11 pins 20–22);
  - within 4 mm of mounting holes H1, H3 and H4 (H2 is in the machine corner).

  GND is routed, and poured on both layers everywhere else.
- **Silk:** all of it is ≥ 1.0 mm high with a 0.15 mm stroke (a common fab
  minimum). Labels:
  - pin names at the top edge;
  - `a1` / `a2` `OPEN in Phase 0`, `(b) OPEN until bench`;
  - `J3 = PID sensor`, `tap: all DNP` (`finish.py` now writes `tap: see README`, for the next regeneration);
  - `SELFTEST: never fit`, `U3 + R36 OUT while gate PROPOSED`;
  - the devkit outline, plus `USB end … ANTENNA end`;
  - socket positions 1/5/10/15/20 on J11 and J12, and `5V` at J11 pin 21;
  - `DISPLAY`, `FLOW`, `NTC`, `LEVERS` on the left of each IN header and
    again on the left of each OUT header;
  - `fit ONE` between R61 and R60;
  - `GND` / `3V3` on the test loops, `<=470p` by C1/C2, `AQY` at each DIP-8's
    pin-1 end.

  JP1's reference is on the fab layer only (the `a1` label names it). R27
  and the tap's R60, R63, R64, R66, R67 and R68 are labelled by hand. The references of C15, C20, C22, J2 and J4 sit on
  their own outlines, which leaves 8 silk warnings in DRC.

**Every machine-copper gap under 2 mm**, measured on the routed board. All of
them are inside one part, or a part's own fan:

| Pair | Gap | Why |
|---|---|---|
| neighbouring pins of an XH header (incl. J5 `ESD1`–`VSS`, J4 `T`/`#`–`+`) | 0.80 mm | the 2.5 mm XH pitch: the machine's own connectors |
| pos 1 – A1_LEG / A2_LEG | 0.84 mm | the (a1)/(a2) jumper pins |
| each AQY's two outputs, and the MID/return pad beside it | 0.94 mm | across ONE photoMOS of a chain: the second one still holds |
| tracks leaving a header or jumper pin, beside its next pin | 1.45–1.49 mm | pass-throughs, and the fans inside the J2 fan zone |
| MID / leg tracks beside the next pad of the same chain | 1.54 mm | within one photoMOS, as above |

What the measurement found outside those:
- **Nothing crosses chains.** No 2Cup copper is within 2.5 mm of the 1Cup
  chain, or the reverse, apart from the J2 header and its fan zone. This is
  DRC-enforced (above).
- **No machine net comes within 2 mm of our copper** (GND, +3V3, LED_RAIL,
  an LED pad, a tap node), apart from the connectors' own ground pins.
- **No pour comes within 2 mm of a machine net.**
- **The returns run 3.2 mm apart on B.Cu** where they turn toward J2.
- **Nothing of ours runs between the IN and OUT header rows** of J5, J4, J3
  or J2, **and nothing of ours crosses under a machine track** on the other
  layer or runs within 1 mm of one through the board. `finish.py` checks
  that on every build.

**Bridge-prone bare pad pairs to inspect under the loupe** (besides the
'221 sockets and BC547 legs in
[`docs/reference/drive.md`](../../docs/reference/drive.md#solder-bridges)):
- **R60.1 – R61.1** (`NTC_P1_RAW` – `NTC_P2_RAW`, bare on a part left empty, 1.9 mm).
  A bridge shorts the PID's NTC, so it reads hot and the heater goes off.
  That is the fail-safe direction.
- **R7.1 (`STEAM_RAW`) – R40.2 (`LED_A1`), 2.13 mm.** With (b) fitted, a
  bridge puts 3V3 through 330 Ω on the Steam line, which is a phantom steam
  press and bypasses the (a) jumpers. Inspect it.
- **C16.1 / C17.1 (+3V3) – U1.9 / U2.9 (`A̅`, 1.8 mm).** A bridge holds `A̅`
  at its idle level. Safe.
- **R20.1 / R21.1 (trigger) – R34.2 / R35.2 (readback), 1.9 mm.** A bridge
  ties a 10 K-pulled `A̅` to an idle-low Q through 1 K, so `A̅` sits at
  ~0.3 V. The '221 also fires on `R̅` rising with `A̅` low, so that one
  channel would pulse on every arm: one photoMOS for 220 ms, not a press,
  but not nothing.
- **R27.1 – R28.1 and R29.1 – R30.1 (the two timing nodes of one '221),
  1.9 mm.** These belong to different chains.
- **R4.2 (`WATER` tap) – C15.2 (GND), 1.0 mm.** A bridge holds the Water
  reading low; it does not reach the machine past the 150 K.
- **R6.2 (`2CUP` tap, GPIO15) – R4.1 (`WATER_RAW`), 2.11 mm.** A bridge
  puts the raw Water line (5 V behind 100 Ω) straight onto GPIO15 and joins
  Water to 2Cup through 150 K.
- **The LED_RAIL trunk passes R48.2–R51.2 (the four BASE pads) and R33.1
  (`Q_1CUP_2`) at 0.75 mm**, on the solder side. With (b) fitted a bridge
  lights that cell: one photoMOS closed.
- **JP4 pin 1 (`SELFTEST_IO8`, GPIO8) – the `FLOW` track, 0.26 mm**, on the
  top face beside the pin. A bridge **is the selftest jumper, fitted
  invisibly**: GPIO8 on the `#` sense node. Metering step 0 in the build guide ("JP4 reads open")
  catches it; look at it again after any rework near JP4.
- **C16.1 (+3V3) – the STEAM sense track, 0.27 mm** (top face, y 50.2). A
  bridge holds GPIO16 high (a phantom steam in the log) and feeds ~22 µA
  through 150 K into the machine's Steam line.
- **The two 2Cup triggers (`TRIG_2CUP_1` – `TRIG_2CUP_2`), 0.6 mm** on the
  solder side near U2. A bridge fires both 2Cup channels from one: with (a2)
  and (b) fitted on the bench that is a 2Cup press.
- **Cross-chain drive pairs at 0.59–0.65 mm:** `TRIG_1CUP_2` – `TRIG_2CUP_2`
  at U2.1; `Q_2CUP_1` beside `TRIG_1CUP_1`, `U1_RC1` and the two `CX1`
  tracks; `Q_1CUP_1` – `U1_RC2`. A bridge fires or disturbs one device of
  the other chain: not a press. (`Q_1CUP_2` – `Q_2CUP_1` is 0.82 mm.)
- **Readback pairs at 0.25–0.27 mm** (`RB_1CUP_1`/`RB_1CUP_2`/`RB_2CUP_1`):
  a bridge ties two readbacks, which only confuses the bench `drive` trace.
- **`NTC_TAP` – R62.2 (GND), 0.27 mm.** Harmless to the machine (it is
  behind 11.2 MΩ as fitted); flux left there is a measurement error on a
  fitted tap.

These are measured on THIS routing. **After any re-route the router's pairs
move: re-measure them** (the placement pairs above them do not).

R36–R25 (gate readback – `ARM`) and JP4–R26 (selftest – GND) are
≥ 2.8 mm.

## Mechanical

- **The `2CUP_RAW` lane runs 1.2 mm from the right edge, with A2_LEG above
  it on the other face.** Keep conductive standoffs, rails and box walls
  off that edge, on both faces. Mounting hole H2 is about 2 mm (with a wide
  washer) from the pos 1 jumper pin: nylon hardware there.
- Mounting holes: 3.2 mm, 3.5 mm in from each corner.
- The OUT headers are vertical. A plug and its cable bend need 20 to 25 mm
  above the board.
- Plug clearances: about 1.2 mm between an OUT plug's body and the IN
  header in front of it, about 2 mm between adjacent OUT plugs.
- **Antenna:** the J5 `VSS` ground anchor, R1 and the hand-laid 3V3 trunk
  (y 33.3) sit under the devkit's module end, about 10 mm below it.
- The board fits a devkit with its RGB LED on GPIO48. A DevKitC-1 v1.1 has
  the LED on GPIO38, which here is `GATE_EN`.
- A draft case is in `hardware/case/case.scad`.
