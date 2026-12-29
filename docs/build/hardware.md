# Building the logger board

How to build the board in [`hardware/pcb`](../../hardware/pcb/README.md),
check it with a meter and fit it to an Ascaso Dream PID. Read
[safety](safety.md) first: it is short, and four fits of a tap have
disturbed the machine.

**Status: one board is built, and its sense side reads the machine; the
rest is not validated.** One board was populated from the files in
`hardware/pcb/fab/` following "Soldering" below, and passed steps 0 and 2
to 5 of the metering; J3's rows are not in that record. On the machine it
read the display, the four lever directions
and the flowmeter, connected as a branch through T-pieces in the harness
and not through its own pass-through, first without and then with the
timer chips (U1, U2) and relays (U4 to U7) fitted. It hung once
([status](../status.md)). Only J3, the boiler sensor, runs through the
board's pass-through, with its tap fitted
([PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)). For J5, J4
and J2 the pass-through (the machine's own
signals running through the board), the OUT cables and steps 1, 6 and 7 of
the metering are untried. The drive stage passed its bench test once, cold, off the machine
([drive](../reference/drive.md#the-gate-decided)); on the machine it sits
with JP1 open and JP2 and JP3 fitted for good, since the `press` test passed
on the machine ([drive](../reference/drive.md#jumpers)). Soldering,
inspection and metering steps 0 and 2 to 5 have been done once; treat
every other step below as untested.

The firmware, server and web app are in
[the software guide](software.md).

---

## What the board does

The logger listens to three of the machine's low-voltage connectors (and to a fourth, J3, where its tap is fitted: below):

| Machine connector | Carries | Reference |
|---|---|---|
| J5, 4 pins | the display bus (temperature, shot timer, buttons) | [display bus](../reference/display-bus.md) |
| J4, 3 pins | the flowmeter | [flowmeter](../reference/flowmeter-j4.md) |
| J2, 5 pins | the two lever switches | [lever switches](../reference/switches-j2.md) |

Each signal goes through a resistor divider to an ESP32-S3 input
([taps and dividers](../reference/taps-and-dividers.md),
[board and pins](../reference/board.md)). The board also carries the
[drive stage](../reference/drive.md), which could press the 1Cup and 2Cup
levers electrically. JP2 (2Cup) and JP3 are fitted, so it presses 2Cup;
JP1 (1Cup) stays open ([drive](../reference/drive.md#jumpers)).

**Nothing is soldered to the machine.** Each machine connector gets two
headers on the board's top edge:

- **IN** (J5, J4, J3, J2): side-entry, opening at the edge. The machine's
  own harness plug goes here.
- **OUT** (J25, J24, J23, J22): vertical, right behind its IN. A cable you
  make runs from here to the header on the machine's board that the harness
  plug came off.

IN pin k is joined to OUT pin k by one straight track, for every line, and
the taps branch off the OUT pins. What follows from that:

- **The machine's levers, display and flowmeter run through this board**, and the boiler sensor where J3 is run through it.
  Without the board, the machine runs only with its original plugs back on
  its own headers. Putting them back restores the machine's own wiring. It
  does not undo a reprogrammed lever.
- **The taps load the machine even when the ESP32 has no power**, and they
  cannot be unplugged separately. With the devkit in its sockets but
  unpowered, its input protection diodes clamp the tap nodes, and the
  display bus's high level is calculated to drop from 4.20 V to about 3.5
  to 3.8 V. That is at the 3.5 V the display driver needs for a high (the
  driver chip is itself inferred).
  Nobody has measured it or seen what the display does in that state. If it
  misreads, pull the devkit or go back to the original plugs.
- **J3, the boiler's temperature sensor, has headers and a tap too. Its
  plug leaves the machine's own header only by the procedure in the
  [PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap).** The
  machine regulates the boiler on that sensor, and an open joint in the
  pass-through heats the boiler without regulation
  ([safety](safety.md#the-boiler-sensor)). On the one board built, J3 runs
  through the board and the tap is fitted.

### Connector pin map

By JST pin number. Pad 1 is the right-hand pin seen from the component
side with the connector edge at the top, and the silk at the top edge names each column. IN and OUT have the
same pin in the same column.

| Connector | Pin 1 | Pin 2 | Pin 3 | Pin 4 | Pin 5 |
|---|---|---|---|---|---|
| J5 / J25 | `Disp-P4` (P4) | clock `ESD4` (CK) | data `ESD1` (DA) | ground `VSS` (0V) | |
| J4 / J24 | signal `#` | **`+`** (green) | ground `T` | | |
| J3 / J23 | NTC, the divider node on the one board built | NTC, ground through the machine | | | |
| J2 / J22 | +5 V common | steam | 2Cup | 1Cup | hot water |

- **J5 is numbered the other way round from the reference docs.** In
  [display bus](../reference/display-bus.md) pin 1 is ground (the spoked
  pad on the machine's board) and pin 4 is `Disp-P4`. On this board pad 1
  is `Disp-P4` and pad 4 is ground. Never clip a ground lead to "J5 pin 1"
  of this board. The board's ground test point is TP1.
- **J4's `+` is the middle pin.** It and J5's `Disp-P4` cross the board as
  isolated tracks: two header pins and nothing else. Nothing may ever be
  connected to either ([safety](safety.md#the-two-lines-nothing-may-touch)).
- **J2 has no ground.** The board's ground comes from the machine through
  J5 (`VSS`) and J4 (`T`). With neither the J25 nor the J24 cable on the
  machine, a lever press does not read.
- The positions were read off the machine-side plugs of one machine (wire
  end toward the reader, latches up): on J4 green `+` in the middle, black
  `#` on pad 1, yellow `T` on pad 3; on J5 `Disp-P4` on pad 1; on J2 the
  +5 V common on pad 1. Step 6 of the metering confirms them on yours.
  **Wire colour is not evidence**: the J5 harness is red, black, red, black
  and its ground is one of the red ones.

---

## Before opening the machine

- Unplug it from the mains and let it cool.
- Photograph everything before touching it: the DIP switch positions (SW1),
  each connector with its plug in, the wire colours, the routing of the
  harness.
- The logger lives outside the machine, in a box behind it. Inside is hot,
  damp and carries mains.
- The display should show `U2.4` (read on the glass as `02.4`) for about
  3 s at power-on. Everything in the reference docs was measured on a
  machine that shows it
  ([display bus](../reference/display-bus.md#which-machine-this-was-measured-on)).

---

## Parts

The fabrication files are in `hardware/pcb/fab/`: the Gerber and drill zip
(2 layers, 1.6 mm FR-4, 100 × 100 mm, fab defaults otherwise), the parts
list `espressolog-board-bom.csv`, and a 1:1 print of the pads and outlines
for trying parts on paper.

Notes on the parts list:

- **Resistors: 1 % metal film, ¼ W, for every tap value** (8.2 kΩ, 100 kΩ,
  150 kΩ, 220 kΩ). The parts list states a tolerance only for the 330 Ω.
  The display-bus shunt fails its margin with 5 % parts
  ([taps and dividers](../reference/taps-and-dividers.md)). Never
  substitute: 150 kΩ for the 100 kΩ at J4, 220 kΩ for the 150 kΩ at J2, or
  15 kΩ as the J5 shunt. Each fails a tolerance corner or leaves almost no
  margin. The J5 shunt is two 8.2 kΩ
  in series.
- **The 100 kΩ and 150 kΩ bags look alike.** Meter each resistor before it
  goes in.
- **`AQY212EH` is the through-hole DIP-4 part.** `AQY212EHA`, `…EHAX` and
  `…EHAZ` are surface-mount versions with the same first eight characters.
  Check for four long legs and the exact number; the package is printed
  `212EH`.
- **`CD74HC221E`**, the DIP-16 part, never a 74HC123
  ([drive](../reference/drive.md)). It runs on 3.3 V here; an HCT part is
  not specified at that voltage.
- **`BC547B`, not a 2N3904.** The footprint's pad 1 is the collector, and a
  2N3904 has its legs in the opposite order.
- **The devkit is an ESP32-S3-DevKitC-1 clone with the N16R8 module and its
  RGB LED on GPIO48.** A DevKitC-1 v1.1 has the LED on GPIO38, which on
  this board is the drive stage's gate enable. [Board and pins](../reference/board.md)
  has the check.
- **Connectors are JST XH**, 2.5 mm pitch: side-entry `S*B-XH-A` for IN,
  vertical `B*B-XH-A` for OUT. Sellers call them "XH2.54" and some listings
  say "EH" or "vertical" for parts that are neither. Verify by mating with
  the machine's plug
  ([identifying a JST XH](../reference/display-bus.md#identifying-a-jst-xh)).
- **The 1 µF timing capacitors are film parts** (MKT, 5 mm pitch), not
  electrolytics.
- J11 and J12 are 1 × 22 female headers. Cut from 1 × 40 strips, the
  position you cut through is lost, and the strips do not snap cleanly.

**Not on the parts list** (it has only the schematic's parts):

| Part | For |
|---|---|
| ESP32-S3-DevKitC-1 clone, N16R8 | sits in J11 / J12 |
| DIP-16 sockets, turned-pin, × 3 | U1 to U3 |
| DIP-8 sockets, turned-pin, × 4, **uncut** (a fifth for U8 if the J3 tap is fitted) | U4 to U7. The footprint is a DIP-8 with the relay at the pin-1 end; pads 3 to 6 are unconnected |
| `XHP-3`, `XHP-4`, `XHP-5` housings, two of each, and `SXH-001T-P0.6` contacts | the OUT cables. Two `XHP-2` for the J23 cable, if J3 is run through the board |
| 26 AWG silicone wire | the OUT cables |
| jumper shunts × 3 | two fitted for good (JP2, JP3); the third for the bench and supervised tests, kept outside the box |
| nylon M3 screw, nut and wide washer | mounting hole H2 |
| USB-C cable and a USB charger | power |

**Not fitted** (the silk does not mark them, and the render shows them
fitted): C1 to C3, and of the J3 tap R61, R62, R67 and R68. **The rest of
the J3 tap (C20 to C22, R60, R63, R64, R66, U8) is in the parts list as
fitted, because it is on the board that was built, but it goes in last
and only by the
[PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)**: its checks
on J3 need the tap parts out, and they decide between R60 and R61. U3's socket is fitted;
its chip and R36 go in or stay out together. `press`, `drivetest` and `target` need
both in, and the board built has them; the silk says out, and a board
that only logs may leave them out
([drive](../reference/drive.md#the-gate-decided) gives the cost of each).

## Tools

- A multimeter with a continuity beep.
- A temperature-controlled soldering iron with a fine tip, 0.5 mm solder, a
  flux pen.
- A loupe or headband magnifier. The bridge inspections below need it.
- A ratcheting crimp tool for open-barrel contacts. The XH contact has
  separate wings for wire and insulation, and pliers do not seat it.
- Calipers, if you have to tell XH from EH.
- Optional: an 8-channel logic analyser that works with sigrok (`fx2lafw`)
  and test-hook clips, for looking at the display bus. Check what its
  inputs tolerate: the one used here says 0 to 5.5 V on its listing and is
  not 5 V tolerant (a 74HC245 on 3.3 V behind 100 Ω). Never connect one to
  a machine line without a series resistor, and never to J4 `+` or
  `Disp-P4`. On this board, clip it on the divided side: devkit socket
  positions A4 and A5, ground on TP1.

---

## Soldering

Do the paper test first: press the real parts into the 1:1 print. On the
parts tried, everything fitted as drawn except two that need their legs
bent:

- **BC547:** the holes are 2.54 mm apart on purpose, wider than the legs.
  Splay the two outer legs. **The flat faces the top (connector) edge**, as
  the silk shows.
- **100 nF disc capacitors:** the holes are 5.0 mm apart. Splay the legs if
  yours are narrower.

Then:

1. **Mate every XH header with its real plug before soldering it**: each IN
   header with the machine's harness plug, each OUT header with a housing.
   The latch faces up on a side-entry header. A plug on a vertical OUT
   header clears the plug in the side-entry header in front of it, with
   about 1.2 mm between the bodies; check adjacent OUT plugs as well (about
   2 mm).
2. **Solder XH headers with a plug mated.** A heated pin can move in its
   housing; the plug holds the pins in line. These joints take the strain
   of the cables on a machine with a vibrating pump.
3. Resistors, by value, each one metered. The divider resistors sit close
   together and a swapped value changes a divider without any other sign.
4. **The timing resistors and capacitors (R27 to R31, C10 to C14) are
   soldered, never socketed.** A bad contact on a timing resistor makes a
   pulse that does not end ([drive](../reference/drive.md)).
5. Sockets, then the devkit's two female headers. Seat the devkit in them
   while soldering so they stand parallel. Nothing connects to the devkit's
   5 V pin, and its neighbour is ground: keep solder away from that pair.
6. **The relays (U4 to U7) go at the pin-1 end of their sockets**, marked
   `AQY` on the silk. Pin 1 is the LED's anode and is the corner with the
   dimple (the datasheet shows this in a drawing, not in words). The LED is
   the only polarity on the part: a reversed one is not damaged and never
   closes.
7. **The four jumper headers get no shunt.** JP1 (`a1`) and JP2 (`a2`) are
   in series with the relay outputs, JP3 (`b`) feeds the relay LEDs, JP4 is
   for `selftest`. All four are open until the `press` test on the machine;
   after it JP2 and JP3 stay fitted.
8. Leave out everything in "Not fitted" above.

### Inspection

Under the loupe, before any meter work:

- **The jumper posts.** They are 0.84 mm apart and hand-soldered. A bridged
  JP1 or JP2 defeats the one thing that keeps the drive stage from
  conducting, and nothing at the connectors shows it.
- **JP4 pin 1 and the track beside it** (0.26 mm). A bridge there is the
  `selftest` jumper fitted invisibly.
- **Adjacent pins of every '221 socket, and the collector and base legs of
  every BC547.** Several single bridges there arm the drive stage or light
  a relay LED and look normal in a static check. The table is in
  [drive](../reference/drive.md).
- **The XH headers.** Their pins are 0.8 mm apart, and a bridge joins two
  machine lines:

  | Bridge | Effect |
  |---|---|
  | J2 +5 V to steam | starts a steam cycle |
  | J2 steam to 2Cup, 2Cup to 1Cup, 1Cup to hot water | one press asserts two directions; what the machine does is not known |
  | J4 `+` to `T` | shorts the machine's sensor supply to ground |
  | J4 `+` to `#` | ties the sensor supply to the sensor output |
  | J4 `#` to ground (not neighbours; a ground track passes at 1.2 mm) | no flow pulses reach the machine: an `E01` fault |
  | J5 data to ground | holds the bus low: no display |
  | J5 clock to `Disp-P4` | loads the line that must not be loaded |
  | J5 clock to data | joins the two bus lines |

- The routing-specific list of close pad pairs in the
  [PCB README](../../hardware/pcb/README.md).

---

## The OUT cables

Three cables, 3, 4 and 5 conductors, with an XH housing at each end, and a fourth with 2 conductors for J23 if J3 is run through the board.

- **Pin 1 to pin 1.** Parallel wires with both latches on the same face
  when the cable lies flat map pin 1 to pin n: that is a mirrored cable. A
  pin-1-to-pin-1 cable has its latches on opposite faces. Do not buy by
  "same direction" or "reverse" in a listing. Crimp by cavity, then meter
  (step 1 below); the meter decides. Tug each crimp and meter each
  conductor again while flexing the cable: a loose crimp reads sound at
  rest ([safety](safety.md#the-cables-are-not-protected)).
- **Wire:** 26 AWG silicone. The contact takes AWG 28 to 22; a crimp tool
  labelled up to AWG 18 says nothing about the contact. No mains or
  building wire: it does not fit the contact and is not made to flex.
- **No Dupont pins in place of XH parts.** They go into a header but
  nothing latches.
- **Short, and routed with the machine's own loom**, away from the boiler
  and the mains wiring. The machine's own harness on that path is PVC. The
  temperature there has not been measured.
- Silicone insulation abrades easily. **These cables carry the machine's
  raw lines with no resistor in series**, so a chafed wire is a short on a
  machine line ([safety](safety.md#the-cables-are-not-protected)). Sleeve
  them where they pass an edge.
- Try each OUT cable in each wrong OUT header. A smaller harness plug did
  not seat in a larger IN header in the paper test; the OUT cables are new
  parts and that has not been tried. The worst case is a smaller plug in
  J22.

---

## Metering before the first fit

Board unpowered, devkit out, nothing in the "Not fitted" list fitted, the
NTC plug left on the machine. Pin numbers are this board's
([pin map](#connector-pin-map)); A4 to A10 are positions in the devkit's
signal-column socket, J11.

On a bare board only the pass-through and no-bridge readings of steps 2 and
3 apply; the divider readings come out open.

**0. The jumpers are open.** Each of JP1, JP2, JP3 and JP4 reads open
across its two posts. On a board whose JP2 and JP3 are fitted for good,
take them off for this metering and refit them last, after metering
JP2's relay-side post to J2 position 3 open (step 4 and 5 of
[drive](../reference/drive.md#testing-it-on-the-machine)). J22 pin 1 reads open to U4 pad 8 and to U6 pad 8.

**1. Each OUT cable, on this board.** Plug its two ends into that
connector's own IN and OUT headers, with no harness and no machine. A
correct cable only loops each line back to itself. A mirrored one joins
pin 1 to pin n. Meter on the IN header's solder side:

| Connector | Reading | A mirrored cable gives |
|---|---|---|
| J5 | pin 1 to 4 open; pin 2 to 3 about 49 kΩ | `Disp-P4` on ground; about 0 Ω |
| J4 | pin 1 to 3 about 320 kΩ | about 0 Ω: `#` on ground, the `E01` fault |
| J3 | pin 1 to 2 open | about 0 Ω |
| J2 | pin 1 to 5 open; pin 2 to 4 about 740 kΩ | about 0 Ω |

**Any reading near 0 Ω is a mirrored cable. Do not use it.** This finds a
mirrored cable and nothing else: an unseated plug or a broken wire reads
like a good cable. So, for every conductor: one end in the OUT header,
probe each contact of the free plug to the same pin of the IN header,
about 0 Ω.

**2. The pass-through.** IN pin k reads about 0 Ω to OUT pin k and not to
any other pin of either header. Between different pins the readings are the
board's own dividers:

| Connector | Between pins |
|---|---|
| J5 | 2 to 3 about 49 kΩ; 2 or 3 to 4 about 24.6 kΩ; pin 1 open to all |
| J4 | 1 to 3 about 320 kΩ; pin 2 open to all |
| J2 | any two of pins 2 to 5 about 740 kΩ; pin 1 open to all |
| J3 | open |

About 0 Ω between different pins is a solder bridge.

**3. The isolated lines.** J24 pin 2 (`+`) and J25 pin 1 (`Disp-P4`) read
open to every other pin, to TP1 (ground) and to TP2 (3.3 V). J23 pins 1 and
2 read open to everything.

**4. Ground.** J25 pin 4 and J24 pin 3 read about 0 Ω to TP1. **J24 pin 2
does not.** No J2 pin reads near 0 Ω to TP1.

**5. The taps, by value.** Use resistance, not the continuity beep: the
series resistors are in the path.

| From | To | Reading |
|---|---|---|
| J25 pin 3 | A5 | 8.2 kΩ |
| J25 pin 2 | A4 | 8.2 kΩ |
| J24 pin 1 | A6 | 100 kΩ |
| J22 pins 5, 4, 3, 2 | A10, A7, A8, A9 | 150 kΩ each |
| A4, A5 | TP1 | 16.4 kΩ. 8.2 kΩ means one resistor where two belong; open means half the shunt is missing |
| A6 to A10 | TP1 | 220 kΩ |

A display-bus shunt with one half missing probably still decodes, so only
this reading finds it.

**6. At the machine.** Machine off and unplugged from the mains. OUT cables
on the machine's headers, harness plugs **not** on the IN headers. Look and
confirm that the flowmeter's own plug is off: no reading reliably shows it.

- TP1 reads about 0 Ω to the spoked pad of the machine's J5 (ground) and to
  J4's `T`.
- J24 pin 2 reads about 0 Ω to the machine's J4 `+`, and not to TP1. It is
  never open to TP1 there: the machine's own path from `+` through 10 kΩ
  and 147 kΩ to `T`, with the board's 320 kΩ beside it, is about 110 kΩ,
  and the machine's unpowered 5 V supply can pull that lower. The value to
  expect is what `+` to `T` reads on the machine's own J4 plug with no
  board attached. A reading near 10 kΩ points at a mirrored J4 cable. Anything under about 1 kΩ means
  `+` is on or near ground. Stop in either case.
- J24 pin 1 reads about 0 Ω to `#`.
- J25 pin 1 reads about 0 Ω to the square pad of the machine's J5
  (`Disp-P4`).
- J22 pin 1 reads about 0 Ω to the machine's J2 common, the pin that is in
  every lever's continuity pair.

This confirms the orientation of J5, J4 and J2 on your machine. J3 has
its own checks in the
[PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap).

If the pins of the machine's headers cannot be reached with a probe
(back-probing J4 gave no reading on the machine this was built for), there
is a check for J4 that does not need them. It is derived from readings on
the machine's flowmeter node and has not been tried: with the J24 cable on
the unpowered machine and no harness plug, J24 pin 1 to pin 2 reads about
10 kΩ (the machine's pull-up from `#` to `+`) and TP1 to J24 pin 2 does
not. With a mirrored cable TP1 to J24 pin 2 reads about 10 kΩ, and with
the J25 cable on the machine as well, so does pin 1 to pin 2. It only
tells the two apart if the machine's unpowered 5 V supply reads well above 10 kΩ: meter
`+` to `T` once on the machine's own J4 plug, with no board attached,
before relying on it.

**7.** Only now do the harness plugs go on the IN headers. The NTC's only by the procedure in the PCB README.

---

## First power

1. Flash the firmware and set it up **before** the board goes on the
   machine ([the software guide](software.md)), including the
   one-time `format yes`. Of the devkit's two USB ports, use the native
   one once the board is in service: opening the UART bridge's port resets
   the board.
2. Machine off. Seat the devkit, unpowered: USB end and antenna end as on
   the silk.
3. Power the devkit from a USB charger of its own, never from the machine.
   For the serial console use a laptop on battery, never an earthed
   computer ([safety](safety.md#power-and-ground)).
4. Machine on. **Watch the machine's display through the first heat-up.**
   If it stays blank or shows `E01`, switch off and put the original plugs
   back on the machine's headers.
5. The taps are off until enabled, and the settings are stored:

   | Command | Then check |
   |---|---|
   | `display on` | `status` shows frames counting and the temperature the machine shows. `frames=0` with both lines high in `pins` is clock and data exchanged ([display bus](../reference/display-bus.md#tapping-it)) |
   | `switches on` | press each lever direction briefly: the log names `1cup`, `2cup`, `water`, `steam`. **Each press starts a cycle that keeps running; press the same direction again to stop it.** Have a cup under the group and the wand in a jug. A hold of 2 s reprograms the machine |
   | `ntc on` | only with the J3 tap fitted: `ntc` prints a voltage that falls as the boiler heats, about 1.9 V at a display of 95 ([PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)). Without the tap the pin floats and its reading would be recorded as if real |
   | `flow on` | run a flush: `status` shows pulses counting. What the count means is unresolved ([flowmeter](../reference/flowmeter-j4.md)) |

   From firmware 0.23.1 these commands are refused while the pump may be
   running, and after a hot-water press that is 75 s whatever the draw
   took: wait it out before the next row. `force` is for a tap that keeps
   the guard busy, not for this. One such case: with `flow on` and nothing
   plugged into J4 the input counts by itself, and `flow off force`
   switches it off (firmware 0.23.2).

   Enable the display and switch taps together, and the flow tap once J4
   is fitted. The firmware uses all three to
   know when the pump runs, and with one off it can write to flash
   during a shot ([lever switches](../reference/switches-j2.md#the-brew-guard)).
6. **Once: machine on, USB unplugged**, read J25 pin 2 and pin 3 against
   TP1, and see whether the machine's display still reads correctly. This
   is the unmeasured case under "What the board does". The lines switch
   constantly, so a meter shows an average; an oscilloscope shows the
   level.
7. `selftest` is a bench test of the pulse counter. It drives a pin that
   reaches the flowmeter line through JP4, which is why the silk says never
   to fit JP4. The whole sequence: machine off, the **J24 OUT cable** off
   the machine, `flow on`, fit JP4, run it, take JP4 off, cable back on.
   Pulling only the flowmeter's plug from the IN header is not enough.

## Fitted as a branch board

The one board built is on the machine this way, not through its own
pass-through, except for J3. The machine's harness stays plugged into the machine; a
T-piece in each harness carries a branch cable to the logger, and the
branch plug sits on one header of the matching pair (IN and OUT are the
same nets). The branches carry: display, three wires (ground, clock, data;
`Disp-P4` is not branched); flowmeter, two (`#` and `T`; `+` is not
branched); levers, five, with the +5 V common. The T-pieces are not
described in this repository.

- **A branch plug pinned for another board can be mirrored on this one.**
  This board's headers take the machine's own plug orientation. A mirrored
  flowmeter plug puts `#` on ground: `E01`
  ([incident 3](../reference/flowmeter-j4.md#e01-incidents)).
- **Before power, machine off and unplugged, meter every branch plug.**
  This check was written after that incident and has not been run as
  written:
  - Display: the plug's empty cavity sits on pin 1. With it on, TP1 is the
    machine's ground.
  - Flowmeter, before plugging it in: of the plug's two contacts, the one
    that reads about 0 Ω to TP1 is `T` and belongs on pin 3. Plugged in,
    J24 pin 1 to TP1 does not read near 0 Ω.
  - Levers: J22 pin 1 reads open to TP1.
- **The free header of each pair has bare pins on the machine's raw
  lines.** On the lever pair that is the +5 V common beside Steam: a
  bridge there starts a cycle.
- **Wherever this guide or [safety](safety.md) says to take an OUT cable
  off the machine, take the branch plug off the board instead**, machine
  off: before `selftest`, a reflash or a drive bench run. With J3 run
  through the board, the NTC plug goes back on the machine's own J3 before
  the machine is switched on again ([safety](safety.md#the-boiler-sensor)).

## The drive stage

It is populated so that the layout is tested before the box is closed, and
it stays unable to conduct until the `press` test on the machine: JP1 and
JP2 open. Its bench procedure, off the machine, is in
[`drive-bench.md`](drive-bench.md). JP1 and JP2 are fitted for a
supervised `press` test, one at a time
([drive](../reference/drive.md#testing-it-on-the-machine)); after it JP2
and JP3 stay fitted ([drive](../reference/drive.md#jumpers)).

- The bench test needs U3 and R36 fitted, together. On the machine they
  may stay or come out, but together
  ([drive](../reference/drive.md#the-gate-decided)); `press` needs them
  in. JP3 stays fitted with JP2.
- The `drive` command refuses to run with the display or flow tap on.
  Turn both back on afterwards and check with `status`.
- Before a bench run, `drive status` must print `Q(GPIO11)` for channel 1.
  A build that prints `Q(GPIO1)` has the pin map of the earlier prototype
  and reports no pulse on a healthy channel.

## The case

`hardware/case/case.scad` is a draft: a box that hangs from the back bar of
the machine's top rail, board upright, connectors up. Only its rail clip
has been printed. What any case has to respect:

- **Nothing conductive along the board's right edge or at mounting hole
  H2**, on either face. The raw 2Cup line runs 1.2 mm from that edge, and
  H2 is about 2 mm from the +5 V jumper pin. Nylon hardware at H2.
- 20 to 25 mm above the board's top edge for the vertical plugs and their
  cables.
- PETG or ASA, not PLA, which softens at about 60 °C.
- The jumpers must be visible without guessing: checking them is the point
  of having them. The draft has windows over them.
- Mounting holes are 3.2 mm, 3.5 mm in from each corner. They have not been
  checked against the draft's standoffs.

---

## Not done

- The OUT cables, metering steps 1, 6 and 7, and a fit with the harness
  plugs on the IN headers (J3 excepted). Apart from metering steps 0 and 2 to 5,
  everything from "The OUT cables" on is the intended procedure, not a
  record. First power was done on a branch fit only.
- The branch-plug check under "Fitted as a branch board", as written.
- Why the PCB rejects more flowmeter edges than the prototype did, and
  why its two sessions differ (2.0 and 3.9 per count)
  ([flowmeter](../reference/flowmeter-j4.md#on-the-pcb-2026-12-14)).
- Why the board hung once at the start of a flush
  ([status](../status.md)).
- The display bus's level with the devkit unpowered (first power, step 6).
- The OUT cables in wrong headers.
- The J4 check without access to the machine's pins.
- The temperature where the cables run.
- The drive stage's warm run and the readback-value test. Both were
  dropped by decision and are not owed
  ([drive](../reference/drive.md#the-gate-decided)).
- The NTC tap on any board but the one built, and a record that carries
  its reading.
- The case base and lid.
- The antenna end of the devkit sits about 10 mm above board copper (a
  ground track, one resistor, the 3.3 V trunk). Whether that costs range
  has not been looked at.
