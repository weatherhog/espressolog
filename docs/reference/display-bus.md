# The display bus (J5)

The machine's front display is driven by the machine's control board over a 4-pin
harness on connector **J5**. The logger listens on two of its lines and gets,
without touching anything else: the temperature the display shows, the
machine's own shot timer in tenths of a second, both front-panel buttons, and
the signs that the brew temperature is being edited or that steam is in use.

**What works:** all of that is decoded by the firmware
(`firmware/src/display.{h,cpp}`) and stored with each shot.

**What to know before anything else:**

- **Pin 4 (`Disp-P4`) must never be driven and never be loaded.** Fit nothing
  on it: no resistor, no shunt, no probe that draws current.
- **Ground is pin 1, the pad with thermal-relief spokes.** The square pad is
  pin 4, the line that must never be driven. The usual "square pad is pin 1"
  convention does not hold on this board, and the wire colours say nothing.
- **On the logger PCB (`hardware/pcb`) the J5 pads are numbered the other way
  round**: pad 1 there is `Disp-P4`. This document uses the machine's
  numbering throughout.
- **Swapping clock and data is silent.** Both lines still idle high and no
  frame ever decodes.
- **On this bus the logger only listens.** Nothing drives a display line;
  the only machine signals the project drives are the lever lines
  (invariant 1 in [`CLAUDE.md`](../../CLAUDE.md), [drive](drive.md)).

Grades used below: **measured** (a figure from a capture or a meter),
**datasheet**, **manual** (the Ascaso user manual), **observed** (seen in
the captures, in firmware output or on the machine, with no figure
attached), **reported** (someone else's account, not checked here),
**calculated**, **inferred**, **decided**, **unresolved**.

Terms: "the machine board" is the machine's own control board; "the display
board" is the board behind the front panel; "the logger board" is the
perfboard or PCB. A **frame** is a run of clock edges with no gap of more than
1 ms inside it, which is how the firmware and the decoder script split the
bus. **Bit n** is the n-th rising clock edge of a frame, counted from 0.

Related: the resistor values and their arithmetic are in
[`taps-and-dividers.md`](taps-and-dividers.md). The logic-analyser captures
this decode rests on are no longer in the repository; see
[Captures](#captures).

---

## Which machine this was measured on

At power-on the display shows a version string for about 3 s. On the glass
it reads `02.4`; the bus writes **`U2.4`** (digit bytes `3E ED 33`), as the
last write of the machine board's power-on initialisation of the display
driver (measured, two boots). `U` is the usual seven-segment stand-in for
`V`, so `v2.4` is the natural reading. That it is the machine board
firmware's own version is an interpretation.

Everything below came from one machine in that state. If a capture from
another machine disagrees with the glyph table or the bit offsets, check
what it shows at power-on before assuming an error.

---

## The connector

J5 is a 4-pin **JST XH** (measured against the JST datasheet): `B4B-XH-A`
header on the machine board, `XHP-4` plug on the harness, `SXH-001T-P0.6`
crimp contacts (AWG 28–22).

| J5 pin | Net | What it is | Logger input |
|---|---|---|---|
| 1 | `VSS` | ground: **the pad with thermal-relief spokes** | ground |
| 2 | `ESD1` | I²C data (SDA) | GPIO5 |
| 3 | `ESD4` | I²C clock (SCL) | GPIO4 |
| 4 | `Disp-P4` | a third signal, idle high: **the square pad** | none, ever |

- **There is no +5 V on J5.** A line that sits high looks like a supply rail
  on a logic analyser; pin 4 is not one.
- **Identify the pins by the pads.** Spokes at one end, square pad at the
  other, two plain pads between. Pin 1 is also the only one with continuity
  to the ground pour. The machine's harness is red, black, red, black from
  pin 1, so two of the four wires are red and ground is one of them.
- A replacement or extension lead has its own colours. Hold its plug the way
  it mates, find which end lands on the spoked pad, and meter each position
  to its conductor.
- The net names and the path of pin 4 are from the community schematic
  (`techdregs/Ascaso_Dream_PID_Electronics`). Which pin is the clock was
  measured: the clock's low period takes two values (65 and 66 µs at 1 MHz
  sampling) where the data line's takes 31, and with the two exchanged no
  frame longer than 10 bits assembles.
- The schematic's net names `ESD1` and `ESD4` come from the ESD protection
  array the two lines pass through (U26, an ESDA6V1SC6).
- Which MCU pins the two lines reach is not traced
  ([Open questions](#open-questions)).
- Ascaso's part numbers: `I.4312` for the display harness, `I.3959` for the
  display board, `I.3957` for the main board (`I.4312` from parts
  listings, `I.3959` from a repairer's report, `I.3957` also on the board's
  silkscreen).

### Identifying a JST XH

Every connector on the machine board is XH, including J2 (5 pins) and J4
(3 pins). XH and EH share pitch (2.5 mm), pin span and width to within
0.3 mm. **The one measurement that separates them is depth:** an XH plug is
5.7 mm thick and an EH plug 3.8 mm; the header shrouds are 5.75 mm and
3.8 mm. Measured on the J5 plug: 12.3 mm wide across the latches, 5.5 mm
thick, about 8 mm pin span. XH has a friction latch with ribs; EH has
none.

- Sellers list XH parts as "XH2.54". They are the right part under a wrong
  name. A part actually specified as Molex 2.54 is not equivalent.
- Some listings print "JST EH" in the spec table of a part that is XH.
  Verify by mating. Ready-made XH leads are sold as LiPo balance
  extensions.
- The headers are moulded `H JST` with the pin count in front (`3 H JST` is
  a `B3B-XH-A`). That marking does not mean EH.

---

## Tapping it

The values are decided in [`taps-and-dividers.md`](taps-and-dividers.md),
which also carries the reasons:

- `ESD1` and `ESD4` each go through 8.2 kΩ in series to the GPIO, with
  16.4 kΩ from the GPIO to ground.
- Ground connects directly.
- `Disp-P4` passes straight through to the display and is not branched.
- No filter capacitor is fitted. 10 nF would stop the bus decoding
  (calculated).

**Clock on GPIO4, data on GPIO5.** With the two swapped, `pins` still shows
both lines high and `status` shows `frames=0`. Zero frames with correct
levels is the signature of a swap.

What the firmware's serial commands show:

- **Machine off:** `status` reports `display=[] mode=none (STALE)` and
  `frames=0 dropped_edges=0`; `pins` reads `clk/GPIO4=0 data/GPIO5=0`. The
  pull-ups are on the machine's supply, so both lines are low. A running bus
  also holds both lines low for part of every frame, so read `pins` several
  times: 0/0 every time is an unpowered machine, a 1 on either line is a
  powered one. A swapped pair also reads 0/0 with the machine off.
- **Machine on:** the first `status` with frames counting confirms the tap.
  On the machine the firmware followed a heat-up from 20 to 66 °C one degree
  at a time with `dropped_edges=0` over minutes (observed 2026-11-13).
- **A level that looks alive is not proof.** With a wrong shunt holding a
  line near the input threshold, `pins` flickered between 0 and 1 while no
  frame arrived, because a polled read cannot tell a signal from a pin
  hovering at the threshold (observed).

Two things to know when fitting the tap:

- **Check the levels before testing for a swap.** With a wrong shunt
  neither orientation decodes, so exchanging the two wires shows nothing
  and looks as if a swap had been ruled out. Fix the levels first; a swap
  then shows at once (observed).
- **Connecting in the middle of a frame does not fake a blank display.**
  The digit bytes sit in the last 66 bits of a merged pair, so a fragment
  of exactly that length is a correctly aligned digit write. Most other
  fragments are rejected by length, and the few that decode come out as
  text such as `-88`, which the firmware ignores (calculated; 60,000
  simulated connection points on three captures gave no blank). A data
  line that reads zero while the clock runs is a different matter, below.

Two things that have gone wrong when fitting the tap:

- **The machine's display stayed blank** at the first fit of the T-piece,
  and the logger saw no frames with both lines high (2026-11-13). The
  original harness restored it, and a second fit, after the wiring was
  re-checked, worked. The cause was not recorded; a `Disp-P4` conductor
  landing on a branch is the suspect, unconfirmed.
- **Plugging or unplugging the tap while the machine runs can mark a shot as
  "setpoint touched".** A data line that reads zero while the clock runs
  decodes as a blank display, and two blank phases close together are what
  an edit looks like ([Blinking](#blinking)). Reproduced on firmware up to
  0.9.8 by replugging the data wire; replugging the clock wire did not do
  it. From 0.9.9 one continuous disturbance is a single blank and cannot do
  it alone; whether a hot-plug still can is untested. The mark is cleared at
  the start of each pour, so it matters only during one.

A repairer of these display boards reports that the machine will not run
with the display unplugged (reported, not tested here).

---

## The protocol

<!-- fact:display-bus-driver@1 AS1115|address 0x00 -->
**The bus is I²C, to an AS1115 LED driver with keyscan at address 0x00.**
The machine board is the master.

**I²C is observed.** Every transaction starts with SDA falling while SCL is
high and ends with SDA rising while SCL is high. Bytes are nine clocks, the
ninth being the receiver's ACK (low, except the master's NACK after the last
byte of a read). SDA otherwise changes only while SCL is low. The address is
`0x00` in every transaction of every capture. The display end answers: a key
byte changes from `FF` to `BF` while a button is held.

**The AS1115 is inferred.** No chip on this machine's display board has been
read. The identification rests on six matches with the datasheet (ams,
`AS1115_Datasheet.pdf`, rev 1.08) and one outside report:

| What the bus does | AS1115 datasheet |
|---|---|
| addresses `0x00`, write and read | factory slave address `0000000`; self-addressing is never enabled here |
| writes register `0x01`, then three bytes | Digit 0 is `0x01`; the register address auto-increments |
| writes pointer `0x1C`, repeated START, reads two bytes, NACKs the second | KEYA is `0x1C`, KEYB `0x1D`; the documented read sequence |
| digit bytes are `DP a b c d e f g`, MSB first | no-decode format: D7 = DP, D6 = A … D0 = G |
| a held button clears bit 6 of a key byte; idle bytes are `FF` | keyscan: open = 1, closed = 0, 20 ms debounce |
| the power-on sequence writes `0x0E`, `0x0C`, `0x09`, `0x0A`, `0x0B`, `0x0F` with meaningful values | Feature, Shutdown, Decode, Intensity, Scan-limit, Display-test |

The outside report: a repairer of these display boards (Ascaso part
`I.3959`) on the kaffee-netz forum identifies the chip on them as an
AS1115. The community schematic agrees in shape: 4.7 kΩ pull-ups to +5 V on
both lines and 100 Ω series resistors at the MCU. Reading the chip marking
would make the identification observed
([what `Disp-P4` is](#what-disp-p4-is) has the procedure).

**Timing** (measured at 2 MHz): SCL high 35.5 µs, low 65.5 µs, so about
9.9 kHz at 35 % duty. SDA changes up to about 7 µs after SCL falls and at
least 58.5 µs before it rises. Between frames both lines idle high.

sigrok's stock `i2c` decoder reads the bus correctly.

---

## The two frames

The machine board sends two kinds of frame: a **67-bit frame** that reads
the two keyscan registers (the buttons), and a **66-bit frame** that writes
the three digit registers (the display) and follows a keyscan read
directly.

**Cadence** (measured on the steady captures):

- The keyscan read comes about 25.4 times a second. Most intervals are
  41 ms.
- **The digit write comes only about 19.9 times a second.** Every fourth or
  fifth keyscan read has no digit write after it, and the next read then
  follows after 34 ms instead of 41. Outside programming, digit writes
  are therefore 41 ms or 75 ms apart (in the 1Cup capture: 849 intervals
  of 41 ms, 326 of 75 ms).
- **In temperature programming and in the `SET UP` menu the display is
  written much less often.** While `PrG` shows there are no digit writes
  at all and the keyscan read comes every 34–38 ms (buttons capture: 106
  keyscan reads in 3.6 s and nothing else). Other digit writes in
  programming are 142, 176 or 210 ms apart. The driver keeps showing what
  it was last sent.

Each frame is three I²C transactions. The first two are empty writes
(START, address `0x00` + write, ACK, STOP: ten clock edges each); the third
carries the payload. The counts are 66 and 67 rather than a multiple of nine
because each STOP is set up by raising SCL with SDA low, which a counter of
rising edges sees as one more bit, and so is the repeated START in the read.

Inside a frame, a STOP and the next START share one SCL high of about
137 µs, so SCL never idles low between the three transactions.

In the tables, `S` is START, `P` STOP, `Sr` repeated START, `A` ACK, `N`
NACK.

**66-bit frame, the digit write:** `S 00 A · 01 A · d0 A · d1 A · d2 A · P`

| Bits | What |
|---|---|
| 0–9 | empty write 1 |
| 10–19 | empty write 2 |
| 20–27, 28 | address `0x00` + write, ACK |
| 29–36, 37 | register `0x01` (Digit 0), ACK |
| 38, **39–45**, 46 | Digit 0: decimal point, **segments a–g (left digit)**, ACK |
| **47**, **48–54**, 55 | Digit 1: **decimal point**, **segments a–g (middle digit)**, ACK |
| 56, **57–63**, 64 | Digit 2: decimal point, **segments a–g (right digit)**, ACK |
| 65 | STOP set-up edge |

**67-bit frame, the keyscan read:** `S 00 A · 1C A · Sr 01 A · KEYA A · KEYB N · P`

| Bits | What |
|---|---|
| 0–9, 10–19 | the two empty writes |
| 20–27, 28 | address `0x00` + write, ACK |
| 29–36, 37 | register `0x1C` (KEYA), ACK |
| 38 | repeated-START set-up edge |
| 39–46, 47 | address `0x00` + read, ACK |
| 48–55, 56 | KEYA, ACK. **Bit 49 (D6 of the byte) is the LEFT button**, active low |
| 57–64, 65 | KEYB, NACK. **Bit 58 (D6 of the byte) is the RIGHT button**, active low |
| 66 | STOP set-up edge |

### The 133-bit merge

When a digit write follows a keyscan read, the gap between them usually
falls under the 1 ms that ends a frame, so the two arrive as one run of 133
bits: the 67 followed by the 66. In that merged form the digits sit at bits
106, 115 and 124 and the middle decimal point at bit 114 (each 67 higher).

**A parser must accept all three lengths (66, 67 and 133).** A 67 alone is
normal (a keyscan read with no digit write). A 66 alone is a pair whose gap
ran long, and a parser that knows only the merged form loses that digit
reading. How often that happens varies with what the machine is doing.
Within one capture (`2026-10-03-display-bus-flush-timer.sr`), counting
66-bit frames against all frames in the window, keyscan reads alone
included:

| Window | 66-bit frames alone |
|---|---|
| idle before the flush | 1 of 84 frames (1.19 %) |
| during the flush | 20 of 552 (3.62 %) |
| settling | 7 of 135 (5.19 %) |
| idle after, boiler recovering | 54 of 825 (6.55 %) |

Counted the same way, other captures give 0.03 % at steady idle, 2.13 %
over a whole warm-up from 46 °C, and 8.26 % in an 8 s capture taken as the
display went from ` 88` to ` 95`. The rise after the flush suggests the
heater; the low figure for the whole warm-up does not fit that, so the
cause is unresolved. As a share of digit writes the rates are about a third
higher. Whether the shunt resistors of the tap change the rate is not
settled: of two idle captures, the one without shunts had 9 in 817 frames
and the one with shunts 0 in 1058, but they were not a controlled pair.

The timer's first value, `000`, is shown once per brew and has only been
seen in a split 66-bit frame.

### How well this fits the captures

Of 21,543 frames in the twelve display captures, 21,467 match the two
anatomies above edge for edge, with only the payload bytes varying (15,307
merged, 5,816 keyscan reads alone, 344 digit writes alone). The other 76
are power-on activity (64 bare clock pulses, the two initialisation
sequences, two scraps as the supply comes up) and fragments at the start
or end of a capture, plus one keyscan read with a stray leading edge. No
capture contains a corrupted digit frame, with or without the shunts.

To reproduce with stock tooling, with the archive unzipped (it unpacks into
`captures/`):

    sigrok-cli -i captures/2026-10-03-display-bus-setup-menu.sr \
      -P i2c:scl=D1:sda=D0 \
      -A i2c=start:repeat-start:stop:ack:nack:address-write:address-read:data-write:data-read

(`scl=D0:sda=D1` for the two 2026-09-28 files.)

---

## Digits and letters

Three seven-segment fields. Each is seven bits in the order a b c d e f g,
with the digit's decimal point in the bit before them.

| Glyph | abcdefg | Seen in |
|---|---|---|
| `0` | 1111110 | temperature, timer |
| `1` | 0110000 | |
| `2` | 1101101 | |
| `3` | 1111001 | |
| `4` | 0110011 | |
| `5` | 1011011 | |
| `6` | 1011111 | |
| `7` | 1110000 | |
| `8` | 1111111 | |
| `9` | 1111011 | |
| blank | 0000000 | leading field, blink |
| `P` | 1100111 | `PrG`, `UP`, `Pr` |
| `r` | 0000101 | `PrG`, `Pr`, `Cr` |
| `G` | 1011110 | `PrG` |
| `E` | 1001111 | `SET` |
| `t` | 0001111 | `SET` |
| `U` | 0111110 | `UP`, `Ud`, `U`, `U2.4` |
| `d` | 0111101 | `Ud` |
| `C` | 1001110 | `Cr` |
| `F` | 1000111 | `OFF` |
| `-` | 0000001 | in the firmware's table; a reader attached mid-frame can decode fragments as `-88` and the like |

- **`S` and `5` are the same segments, and so are `O` and `0`.** `SET`
  arrives as `5Et`, `OFF` as `0FF` and `PrS` as `Pr5`. Only context tells
  them apart.
- `n`, needed for the timer parameter's `ON` value, has not been captured.
- A frame with a field that matches no glyph is dropped whole by the
  firmware.

### The decimal point marks the timer

**The middle digit's decimal point (bit 47 of the digit frame, bit 114 of
the merged frame) is lit in the brew-timer frames and in no temperature
frame.** The display reads `16.9`, not `169`. So a three-digit reading is
never ambiguous between a timer and a temperature of 100 °C or more.

Counting merged frames:

| Capture | point lit | point clear |
|---|---|---|
| `2026-10-03-…-flush-timer.sr` (2Cup) | 492 frames, all `001`…`210` | 619, all ` 95` |
| `2026-10-03-…-1cup-clean.sr` | 307, all `001`…`105` | 878, all ` 95` |
| `2026-10-03-…-buttons.sr` | 0 | 363, including a setpoint ramp ` 96`…`120` |
| `2026-10-03-…-setup-menu.sr` | 0 | 803, including `0FF`, `Ud`, `Pr` |
| `2026-10-03-…-cold-boot.sr` | 0 | 1593 |

Across all twelve captures it is the only decimal point ever lit: in every
timer frame and in the `U2.4` written at power-on. The left and right
digits' points are set in no frame.

One exception was seen live: on 2026-11-13 a single idle frame decoded as a
timer reading ` 95` between two temperature frames, with no pump running
(observed; cause unresolved). The firmware therefore counts a timer value
only when two timer frames arrive in a row.

---

## What the display shows

| State | Display | Firmware mode |
|---|---|---|
| idle | a temperature in °C, leading field blank (` 95`) | `TEMPERATURE` |
| a lever-A cycle running (1Cup or 2Cup) | the shot timer in tenths, point lit (`16.9`) | `TIMER` |
| brew temperature being edited | the value, blinking fast | `SETPOINT` |
| steam, and cooling after it | `165`, then ` 95`, blinking slowly | `TARGET` |
| blank phase of a blink | nothing | `BLANK` |
| entering an edit, menus | letters (`PrG`, `Ud`, …) | `TEXT` |

A hot-water draw does not run the timer; the display keeps showing the
temperature.

### Temperature

- **Below about 88 °C the display follows the boiler** (inferred from the
  warm-up capture; there was no second thermometer). It climbs one degree at a time from ` 46` to ` 88` and flickers
  between neighbouring values (` 47`/` 48`, ` 54`/` 55`).
- **From ` 88` it jumps to ` 95` with no 89–94** and then holds ` 95` for
  1134 consecutive frames (57 s) without one change. A PID-controlled boiler
  does not hold to ±0 °C for a minute, so at ` 95` the displayed value
  cannot be told from the setpoint. Why it skips is unresolved; the display
  may switch from the boiler to the setpoint once the machine is ready.
- Warming up does not blink.

### The shot timer

- It counts in tenths of a second from `000` and takes the display over for
  as long as a lever-A cycle runs, so no temperature is readable during a
  brew.
- **It stops when the cycle stops.** A 2Cup cycle cut short by hand stopped
  at `210` (measured). It measures the run that happened; it does not count
  out the stored duration.
- **It counts straight through the pre-infusion pause**: the pump stops, the
  timer does not (observed by the operator on the glass, not captured).
- **The final value stays on the display for about 5 s** after the stop
  (`105` from 12.07 s to 17.18 s, `210` from 24.33 s to 29.41 s); the
  temperature is back in the next digit write, 41–75 ms later.
- **It does not say which lever direction ran.** 1Cup and 2Cup produce
  identical keyscan frames. Telling a shot from a cleaning flush needs the
  lever lines ([`switches-j2.md`](switches-j2.md)).

Agreement with real time, from the first frame showing `001` to the first
showing the final value:

| Run | Displayed steps | Measured | Difference |
|---|---|---|---|
| flush `001`→`169` | 16.8 s | 16.8915 s | +92 ms |
| 2Cup `001`→`210` | 20.9 s | 21.0061 s | +106 ms |
| 1Cup `001`→`105` | 10.4 s | 10.4303 s | +30 ms |

The differences are of the order of the display's 100 ms tick plus the
spacing of digit writes, so they say nothing about the display's clock
rate. Do not quote the agreement as "within 100 ms": 106 ms is not.
Compare intervals, not the final value against the elapsed time.

### Blinking

The display blinks for two different reasons, and blanks all three fields
in both.

| Cause | Blank onset to blank onset | Measured on |
|---|---|---|
| **brew temperature being edited** | **about 410 ms** (each half 0.204–0.210 s) | button captures |
| **steam, and cooling after it** | **1.021–1.101 s** | steam capture, 99 of 100 intervals; the other is the 5.77 s gap between the `165` and ` 95` phases |

- During steam the display blinks `165`; after steam is released it blinks
  ` 95` while the boiler cools. In both cases it is showing a target it has
  not reached. Once steam is at temperature the `165` is steady (observed
  live for about 2.7 min).
- **Only the interval separates the two.** Blank duration does not: steam's
  blanks average 0.550 s against an edit's 0.204 s, but its shortest is
  0.156 s.
- During an edit the shown phase can be a single frame, with nothing until
  the next blank about 209 ms later. Steam's shown phases carry 10–11
  frames.

### Buttons and menus

From the Ascaso Dream PID user manual, confirmed against the captures:

- **LEFT** (manual's button 22) enters temperature programming and the
  display shows `PrG`; further presses **decrease** the setpoint. On the
  bus `PrG` is written once or twice and then nothing is written while it
  shows (3.6 s in one capture), so very few frames carry it.
- **RIGHT** (button 23) **increases** it. Pressed alone outside programming
  it does nothing.
- Held, RIGHT steps the value once per digit write (95 to 120 in 41 ms
  steps). In the one capture of it, a held LEFT first showed `PrG` for
  4.2 s and then stepped down every 140–210 ms.
- Three seconds without a press returns the display to normal.
- **RIGHT held while LEFT is pressed, about 3 s, opens the `SET UP` menu.**
  The display alternates `5Et` and `UP `. LEFT scrolls the parameters in
  this order: `Ud` (units, C or F), `Pr` (pre-infusion, 0–5 s), `Cr` (timer
  on or off), `OFF` (stand-by: off, 0.5, 1 or 2 h), `U` (offset between set
  and displayed temperature). RIGHT shows the options. Three seconds idle
  saves and exits.
- **Holding RIGHT alone for three seconds is `PrS`, an immediate factory
  reset** (manual).

Four keyscan payloads exist: neither button, LEFT, RIGHT, and both. Both
together was seen only during the `SET UP` gesture.

The firmware decodes the two button bits and only prints them in `status`.
A setpoint edit is recognised from the blink period and the `PrG` text, not
from the buttons.

### Power-on

Times are from the first edge on any line. Measured on two boots
(`…-cold-boot.sr` and `…-boot-version.sr`); the sequence was the same on
both, to within 0.05 ms on the rows up to +411 ms. The boiler was hot both
times.

| Time | What happens |
|---|---|
| 0 | SCL and SDA leave 0 V; `Disp-P4` follows 0.2–0.4 ms later |
| +3.0 ms | SCL and SDA are driven low together |
| +3.4 ms | `Disp-P4` is driven low |
| +204.7 ms | `Disp-P4` is released high and stays high |
| +305.6 ms | SDA is released high |
| +411.4 ms | SCL is released high |
| +0.41 to +0.93 s | 32 bare SCL pulses with SDA high: two groups of 16 at 99 Hz (5.04 ms high, 5.04 ms low), 207 ms apart. The first group is high pulses from a low line, the second low pulses from a high line, and SCL idles high afterwards. Not I²C transactions; purpose unresolved |
| +1.03 to +1.11 s | **the driver initialisation: twelve I²C writes**, each preceded by the two empty writes |
| +1.1 to +4.1 s | **no bus activity at all.** The display shows `U2.4`, which the driver holds by itself |
| +4.12 s | one digit write alone: blank. Then 0.5 s with no frames |
| +4.63 s | one digit write alone: `  0` |
| +4.66 s | the first keyscan read |
| +4.69 s | the first merged frame, with the first real reading; normal framing from here |

The twelve writes, in order, with the datasheet's meaning: Feature ← `02`
(reset the control registers) · Shutdown ← `00` (shut down, and reset
Feature) · Feature ← `04` (hex decode select; has no effect with decode
off) · Digits 0–2 ← `00 00 00` (blank) · Decode ← `00` (raw segments) ·
Intensity ← `06` · Scan-limit ← `02` (three digits) · Display-test ← `00` ·
Shutdown ← `80`, then `81` (normal operation, Feature register kept) ·
Intensity ← `07` · Digits 0–2 ← `3E ED 33` (`U2.4`). Byte-identical on
both boots.

- **`  0` is a boot transient, not a boiler reading.** There is no lamp test
  and no `888`.
- A parser that expects frames gets one 48-bit run and one 564-bit run from
  the initialisation. The firmware rejects both by length.
- The firmware uses this silence to tell when the machine was switched on
  (`firmware/src/display_watch.h`, used by `machine_context.h`). A running
  machine sends a frame every 34–41 ms. The first frame of a recognised
  length after at least 0.5 s in which the reader was capturing without a
  gap counts as a power-up, and so does a frame after more than 10 s of
  silence that the firmware watched.

---

## What the firmware does with it

`DisplayBus` (`firmware/src/display.{h,cpp}`) takes each rising clock edge
with the data level and a timestamp. It is pure logic and is tested on the
host against frames copied from the captures
(`firmware/test/host/display_test.cpp`).

- **Frames are matched by exact length**: 66, 67 or 133 bits. Anything else
  is discarded, which keeps the power-on runs and fragments out.
- **The first frame of a recognised length after attaching is discarded.**
  The reader may have started mid-frame.
- **A number is classified in this order:** decimal point lit → `TIMER`;
  else a fast blink is live → `SETPOINT`; else a slow blink is live →
  `TARGET`; else `TEMPERATURE`. Only `TEMPERATURE` is taken as the boiler.
- Letters are kept as `TEXT`. `PrG` sets the "setpoint touched" latch.
- The host test includes two real frames that both read `100`, one from a
  flush timer and one from a setpoint ramp past 100 °C.

### The blink rule (firmware 0.9.9 and later)

The firmware times the interval between **blank onsets**. A blank frame is
an onset when the previous decoded digit frame was not blank and either no earlier onset
is being tracked, or the value before it had been showing for at least
120 ms (`MIN_SHOWN_US`). The 120 ms keeps a stray decodable frame inside
one long blank from counting as a second blink.

| Interval to the previous onset | Meaning | Effect |
|---|---|---|
| under 600 ms (`BLINK_WINDOW_US`) | an edit | numbers read `SETPOINT`; **latches "setpoint touched"** |
| 600 ms to 1.6 s (`TARGET_BLINK_MAX_US`) | steam or cooldown | numbers read `TARGET`; no latch |
| 1.6 s or more | unrelated | starts over |

- 600 ms sits between the two measured rates with 186 ms to spare below
  (414 ms) and 420 ms above (1020 ms).
- The edit state ends 600 ms after the last blank frame. The slow-blink
  state and the tracked onset end 1.6 s after it (`TARGET_END_US`). Both
  are checked on every
  shown frame and when the bus is silent, so a machine switched off
  mid-blink leaves nothing armed.
- **A blink is recognised only at its second onset.** The first cycle of an
  edit or of steam still reads `TEMPERATURE`.
- Replayed through the old and the new decoder, the steam capture latches
  on the old one only, and every edit in the button captures latches on
  both.
- Known and not fixed: after an edit made during steam, steam's values can
  read `SETPOINT` instead of `TARGET` for the rest of the blink. Neither is
  taken as the boiler.

**Records from firmware 0.9.8 and earlier are different.** That decoder
latched whenever two blank *frames* arrived within 600 ms, and one blank
lasts several frames, so every steam cycle set "setpoint touched". The
server does not carry brew temperature or pre-infusion forward from a shot
with that flag, so those columns can be empty on older shots for that
reason. Whether any stored shot was affected has not been checked.

### What the stored boiler temperature means

`boiler_temp_start_c` is the last `TEMPERATURE` reading as it stood when
the pour was confirmed, if that reading is less than 60 s old
(`BOILER_MAX_AGE_US`); otherwise nothing is stored.

- It is normally taken at ` 95`, the range where the display cannot be told
  from the setpoint. **A ` 95` means "at setpoint", not a verified boiler
  temperature.** A different value means the machine was not at setpoint.
  After steam the display blinks ` 95` while the boiler is still hotter
  than that.
- **For a shot pulled during steam, in the seconds after it, or just after a
  setpoint change, it is unreliable on any firmware.** Steam's steady `165`
  reads as `TEMPERATURE` for as long as steam holds. The first cycle of a
  blink reads as `TEMPERATURE` too, and so can a held-button ramp for
  seconds. From 0.9.9 the stored value is thrown away at the next
  `SETPOINT` or `TARGET` frame (`firmware/src/machine_context.h`), which
  shortens the exposure and does not close it. Exact windows are not stated
  here; replay the captures if they matter.
- **A single misread frame can be stored.** Idle frames one segment off were
  seen live a few times per hour (`85` and `99` at 95, `185` and `765` at
  165). Each decodes as an ordinary temperature, and the firmware takes any
  one frame. A two-frames-in-a-row rule would guard against it and is not
  built.

### Dropped edges

The interrupt handler puts edges in a 512-slot ring (511 usable) that
`loop()` drains. The bus averages about 3,000 edges per second (25.4
keyscan reads of 67 and 19.9 digit writes of 66), so the ring holds about
170 ms of average traffic. The densest stretch fills it in about 135 ms
(measured on three captures), so **a `loop()` stall of more than about
135 ms can drop edges**. `status` prints the count as `dropped_edges` with
a percentage.

- **`frames` counts frames and `dropped_edges` counts single edges**, 66 or
  more to a frame, so the two numbers are not comparable; use the
  percentage. Both count from boot or from the last `display on`, which
  zeroes them.
- The expected stalls, a shot's flash write and uploads, wait until the
  machine is quiet, when the display is back to showing the temperature.
  Edges lost there cost no data, though they still count in
  `dropped_edges`.
- Serial traffic can cause drops: during one run of repeated `status`
  polling the count went from 0 to 10,266 (about 3.4 s of bus traffic) and
  stayed there after the polling stopped. Polling every 3 s on other runs
  dropped none.
- A burst of about 6,000 dropped edges at pump start was seen on two shots.
  Its cause is unresolved; [`taps-and-dividers.md`](taps-and-dividers.md)
  has what is known. A test that would say whether the work done at the
  start of a pour is the cause: nothing waiting to upload (`ls` shows no
  records), `display on` to zero the counters, no serial polling, then one
  flush with the cup scale switched off so that nothing is recorded, and
  one `status` afterwards, including `worst poll gap`. Few drops would
  point at the pour-start work. Not run.
- On the machine the firmware decodes about 20 digit frames per second.
  That is the bus's own rate of digit writes (19.9 per second), not a
  loss.

## What the firmware stores as the shot timer

`MachineContextTracker` (`firmware/src/machine_context.h`) turns the `TIMER`
frames into a shot's `machine_timer_dl`. This section describes firmware
0.16.1 and later. Up to 0.16.0 the stored value could be another run's: the
previous brew's on a hot-water draw or with the display tap off, or a
flush's when the lever was pressed while the shot was settling.

"Pump-off" in this section means the end of the timer's run. The timer
counts through the pre-infusion pause, so a pause is not a pump-off here.

- **A run is identified by its start date**: frame time minus reading. A
  frame counts only when the frame before it was `TIMER` with the same date
  within 0.3 s, so a misread seconds digit never counts. Within one run the
  date jitters by up to 66 ms frame to frame and drifts 112–175 ms over
  10–21 s; the run's date follows each rising frame. Each value shows on 1–3
  frames.
- **A rise needs both frames of the pair** (the run reaches the lower
  reading), so one misread frame never raises it. **A run advances no faster
  than time passes unseen**: two ticks plus one per 100 ms since a frame last
  showed its value or less. In view that is 2–3 ticks (up to 5 more in the
  ~0.5 s before a hold is confirmed), so a misread dated to match the run
  cannot raise it by seconds; after a dropout or a `loop()` stall the
  allowance grows with the gap.
- **After a blind spot at pump-off the held final value is taken as the
  run's**, when it is within that allowance and only `TIMER` frames came
  between. It goes only into the pour that run belongs to: one already
  holding it, or one whose first drip came while the run was still going.
  It never goes into a hot-water draw that dripped after pump-off.
- **A frame showing the run's maximum (or up to five tenths below it) keeps
  the run** without moving its date. Once 0.5 s has passed since the run
  last rose, **the run has stopped and nothing raises it again**. A restart
  has a new date.
- **Another date is a candidate until it counts up twice.** A real restart,
  flush or brew does within about 0.3 s. A misread pair rises once and falls
  back, so a repeated misread never becomes a run.
- **Pour start carries the run only if it counted up within the last
  0.5 s.** At the shot's stop the tracker takes the newest run of the pour
  that began at or before the detector's backdated stop, and only that run
  may keep counting. A run unseen for 30 s is retired on the next frame of
  another kind.

**Known limits.** In two cases the stored value is another run's:

- A flush pressed after pump-off but before the scale's stop is stored as
  the shot's, at its full length. That can be above or below the shot's own.
- A pour with no timer of its own, confirmed within 0.5 s of another run's
  last count, carries that run.

Otherwise the value is the shot's own run, and can be short or a few tenths
high:

- A blind spot across pump-off that outlasts the ~5 s hold, or has a
  non-`TIMER` frame in it, loses everything after the last rise seen.
- A steady `loop()` period of about 300 ms or more never pairs two frames
  within 0.3 s and misses the final value.
- The same misread on two frames in a row, in the run's last rises or before
  the hold is confirmed, raises it by up to about 0.5 s (about 0.9 s on the
  first frames after a blind spot at pump-off, and a draw confirmed within
  0.5 s of that carries it). After such a blind spot a
  second, date-matched misread can raise it by seconds and reach a draw
  started in the hold (replayed with injected misreads: 26.0 s for 21.0 s;
  it takes two misreads and is rare).
- With a slow `loop()` (about 150 ms, one frame per tick) a misread pair
  late in the run can mark it held while the pump still runs, freezing it
  short (replayed with an injected misread on the 2026-09-28 flush capture
  at a 150 ms loop: 15.6 s for 16.9 s; rare).
- Eight or more new runs between the stop and its freeze lose the shot's run
  (stored as 0).
- The stop time is the scale sample's arrival over BLE, about 100–200 ms
  late.
- With the machine off the bus is silent and nothing retires a run. An off
  period ending within 30 s of a multiple of 71.6 min (the `micros()` wrap)
  could make an old run look recent; carrying it would also need a pour
  within 0.5 s of that wrap.
- A cap on how far one rise may go does not fix the two misread cases: it
  locks runs out after multi-second stalls and lets idle glitches in.

Tested by replaying all twelve display captures through the tracker: normal
shots, stops at and before pump-off, the scale going flat while the pump
runs, and pours inside and after the hold all stored what the glass showed.
The steam, button, menu and boot captures stored nothing. About 6,300
single-frame misread injections never raised a stored value, and runs
spliced back to back reproduced only the flush-before-the-scale's-stop
case above. Host tests:
`firmware/test/host/machine_context_test.cpp`.

---

## What `Disp-P4` is

Unresolved. The rule does not depend on the answer: never drive it, never
load it.

- **Circuit** (community schematic): it reaches the MCU net `P16` through
  R30 (100 Ω), Q11 (PDTC143ET), R31 (2.2 kΩ), Q10 and R32 (100 kΩ). One
  transistor lets the MCU pull the line low and the other lets it sense the
  line being pulled low from the display end. What pulls the line high is
  not recorded.
- **It has been seen moving only at power-on, apart from one pair of
  glitches** (measured). Across the seven captures of
  2026-10-03 and the boot capture of 2026-10-05, covering idle, every
  button, the whole `SET UP` menu, both brew directions and two power
  cycles, its only edges are in the first 205 ms after the supply comes up.
  It goes low at +3.43 ms on the first boot and +3.48 ms on the second,
  about 0.4 ms after SCL and SDA, and is released 201.273 ms and 201.3 ms
  later. Three lines pulled low within half a millisecond looks like the MCU
  initialising its pins (inferred). On the first boot the line has 25 edges
  in all: 19 as the supply settles, between 0.2 and 0.6 ms, then the fall
  at +3.43 ms with a few edges around it, then the release. The second
  boot has 3. The bus lines settle within about 5 µs on their 4.7 kΩ
  pull-ups, and this line sits behind 100 kΩ.
- **One capture may show it move outside power-on** (inferred: which
  channel carried `Disp-P4` in that capture was not written down). In the
  2026-09-28 flush capture, channel D2 has a 1 µs glitch at 47.959 s on its
  own. A second at 48.235 s is on all four connected channels at once, so
  it is a disturbance common to the probes, not a signal.
- **It is not the button line and the display does not answer on it.**
- **It does not behave like the AS1115's interrupt output.** That pin goes
  low when the keyscan registers change and is released when they are read.
  Across three captures with 79 changes of the key bytes over 130 s,
  `Disp-P4` has no edge. A 1 MHz capture would not miss a pulse of up to
  41 ms. The datasheet names two things that disturb keyscan,
  self-addressing and blink, and the initialisation leaves both off. The
  AS1115 has no reset input, so a reset line is not a reading of it
  either.

### Checking it with a meter

This needs the display board out of the front panel, so it waits for a
reason to open the machine. Use a meter in resistance mode: a continuity
beeper stays silent through a series resistor.

1. Switch the machine off and unplug it from the mains.
2. Mark pin 4 on the display harness's J5 plug before unplugging it. Pin 4
   is the end away from the spoked ground pad of the machine board's
   header; do not go by the numbering on a T-piece or on the logger PCB,
   which runs the other way.
3. Lift the plug off, take any T-piece off it, and take the display board
   out of the front panel with the harness still on it. Probe the plug's
   own contacts: a tap branch with a series resistor adds its value to
   every reading.
4. Measure J5 pin 2 to the driver's SDA pin and J5 pin 3 to its SCL pin,
   and write the values down. Both must connect before the pin 4 readings
   count: a reversed plug makes "pin 4" ground.
5. Measure pin 4 to the driver's `IRQ` pin and write the value down.
6. Measure pin 4 to the display board's supply. This tests whether the
   pull-up is on the display board, and gives its value if it is.
7. Read the chip marking.

AS1115 pins (datasheet): in QSOP-24, `IRQ` is pin 24, SDA 1, SCL 14; in
TQFN-24, `IRQ` 21, SDA 22, SCL 11. Confirm the package first. On a TQFN the
pads are under the body; probe the traces they fan out to.

- A low resistance to `IRQ` makes it the interrupt, and the question
  becomes why it never asserted.
- A finite value means a part in series. It is still a path.
- No continuity is inconclusive until the trace has been followed.
  Continuity probing on this machine board has given a false "no
  connection" before (the J4 header pins against the J5 ground pad).
- A traced path to somewhere else rules the interrupt out and leaves the
  question open.

---

## Captures

The logic-analyser captures are in `espressolog-captures.zip`, attached to
the release
[`archive/pre-cleanup`](https://github.com/weatherhog/espressolog/releases/tag/archive/pre-cleanup).
Nothing in the build or the tests reads them. The firmware's host tests use
bit patterns copied from them by hand, and the decoder's tests
(`tools/tests`) use short windows cut from three of them, kept in the
repository as run-length text. The captures themselves are needed only to
re-check or extend this decode. The button sequences in them cannot be
re-recorded identically.

All are sigrok `.sr` files from an fx2lafw analyser. The analyser stores
all eight inputs whatever was enabled; `Channels` below is how many were
enabled and exported. Where checked (three files), an input with nothing
connected reads flat, 50 Hz hum, or tens of kHz (inferred: crosstalk from
the clock).

| File | Rate | Clock on | Channels | Tap | Holds |
|---|---|---|---|---|---|
| `2026-09-28-display-bus-95c-static.sr` | 2 MHz | D0 | 8 | stubs | 114 s of steady idle, ` 95` in every digit frame (2268) |
| `2026-09-28-display-bus-flush-timer.sr` | 1 MHz | D0 | 8 | stubs | a flush, timer `001`→`169` |
| `2026-10-03-display-bus-95c-poweron.sr` | 1 MHz | D1 | 3 | series only | 8 s mid-warm-up (` 88`, then ` 95`); not a power-on despite the name |
| `2026-10-03-display-bus-buttons.sr` | 1 MHz | D1 | 3 | series only | 30 s: LEFT short at 2.06 s, RIGHT short at 5.69 s, LEFT held 2.8 s, RIGHT held 2.65 s, repeated LEFT presses from 18.25 s; a setpoint ramp 95→120 and back; the edit blink |
| `2026-10-03-display-bus-buttons-separated.sr` | 1 MHz | D1 | 3 | divider | 40 s: five RIGHT presses alone at 5.2–12.5 s (nothing), then five LEFT at 18.8–25.9 s (`PrG` each) |
| `2026-10-03-display-bus-setup-menu.sr` | 1 MHz | D1 | 3 | divider | 60 s through the whole `SET UP` menu; the letter glyphs; the both-buttons payload; the setpoint stepped 92→95 from 46.7 s |
| `2026-10-03-display-bus-flush-timer.sr` | 1 MHz | D1 | 3 | divider | 60 s with a 2Cup cycle stopped by hand, `001` at 3.326 s to `210` at 24.332 s |
| `2026-10-03-display-bus-1cup-clean.sr` | 1 MHz | D1 | 3 | divider | 60 s with a 1Cup cycle, `001` at 1.638 s to `105` at 12.068 s |
| `2026-10-03-display-bus-cold-boot.sr` | 1 MHz | D1 | 3 | divider | 90 s from switched off to a steady ` 95`; first edge at 4.022235 s; the boiler was still hot |
| `2026-10-05-display-bus-warmup.sr` | 1 MHz | D1 | 2 | series, shunt unknown | 114 s of warm-up, ` 46` to ` 88`, then ` 95` |
| `2026-10-05-display-bus-steam.sr` | 1 MHz | D1 | 2 | series, shunt unknown | 113 s across a steam cycle: `165` blinking to 49.487 s, ` 95` blinking from 54.647 s. 102 blank onsets; of the 101 intervals one is cut short by the start of the capture (0.707 s), one is the 5.77 s gap between the phases, and 99 are 1.021–1.101 s |
| `2026-10-05-display-bus-boot-version.sr` | 1 MHz | D1 | 3 | series, shunt unknown | 90 s, switched on with a hot boiler; first edge at 56.336406 s |
| `2026-10-03-flowmeter-j4-idle.sr`, `…-null.sr` | 100 kHz | | 2 | | J4; see [`flowmeter-j4.md`](flowmeter-j4.md) |
| `2026-11-03-oneshot-330k-1u.sr`, `…-470k-1u.sr` | 1 MHz | | 2 | | a one-shot on a breadboard; see [`switches-j2.md`](switches-j2.md) |

- **Clock on D0** means D0 = `ESD4`, D1 = `ESD1`. **Clock on D1** means
  D0 = `ESD1`, D1 = `ESD4`, and D2 = `Disp-P4` where there are three
  channels.
- **Tap:** "stubs" were four wires soldered to the J5 pads with 8.2 kΩ in
  series per channel and 1.5 kΩ in the ground lead. "Series only" is the T-piece with 8.2 kΩ in series into the
  analyser. "Divider" adds a 15 kΩ shunt on `ESD1` and `ESD4`. `Disp-P4`
  has 8.2 kΩ in series and no shunt in every capture. For the three
  2026-10-05 captures, also through the T-piece, 8.2 kΩ in series is
  recorded and whether the shunt was fitted is not. These are analyser
  arrangements, not the values to build.
- **Channels** is the number of enabled channels, which is the number of
  CSV columns. In the two 8-channel files D2 idles high like `Disp-P4`
  (which stub went to which channel was not written down; inferred) and
  D3–D7 are unconnected.
- An unconnected analyser channel carries mains hum or sits steady, and
  looks like signal.
- The archive's own `README.md` predates this document. Where they
  disagree, this document is the current one.

### Decoding a capture

`tools/decode-display-bus.py` reads sigrok's CSV on stdin and prints each
change of the displayed text with a timestamp.

- **Pass the sample rate.** It defaults to 2 MHz; a 1 MHz capture decoded
  at the default has every timestamp halved.
- **It takes column 0 as the clock.** Captures with the clock on D1 need
  their first two columns swapped.
- **It only understands the merged 133-bit form.** It keeps any frame of
  120 bits or more and drops the rest, split 66-bit frames included. It therefore never shows the timer's `000`, and misses the blank
  and `  0` at power-on. Do not use it to study boot behaviour.

For a three-channel capture with the clock on D1:

    sigrok-cli -i <file> -O csv \
      | python3 -c "import sys
    for l in sys.stdin:
        s=l.strip()
        if s and s[0] in '01':
            p=s.split(','); print(f'{p[1]},{p[0]},{p[2]}')" \
      | python3 tools/decode-display-bus.py 1e6

For a two-channel one, print `f'{p[1]},{p[0]}'`.

To take a new capture through the tap, put the clock (`ESD4`) on D0 so
that nothing needs swapping:

    sigrok-cli -d fx2lafw --config samplerate=1m \
               --channels D0,D1 --samples 5M -o capture.sr

Enable only the channels in use. 5M samples at 1 MHz is 5 s, about 100
digit writes. The captures in the archive also recorded `Disp-P4`, on D2
through 8.2 kΩ into the analyser. That puts the analyser's input on a line
this document says not to load, so it is left out here; the power-on
behaviour of `Disp-P4` cannot be re-captured without it.

---

## Open questions

- **What `Disp-P4` is**, and what pulls it high.
- **The chip marking** on the display board (the AS1115 is inferred).
- **Which MCU pins carry the bus.** The schematic leaves PB7/PB8 or PB8/PB9.
  On the STM32F030x8 both PB6/PB7 and PB8/PB9 can carry the I2C1 peripheral
  (PB7 as SDA, PB8 as SCL), so either pair fits a hardware peripheral
  provided PB8 is the clock, and a bit-banged bus would look the same at
  J5.
- **Why every fourth or fifth keyscan read has no digit write.**
- **The two empty writes** before every payload. SDA is low from the START
  to the STOP set-up, so a capture cannot tell whether the ACK is the
  driver's.
- **The 32 bare clock pulses** at power-on, and the 408 ms of SCL held low
  before them.
- **Why the display skips 89–94** on warm-up, and whether it ever shows the
  real boiler above 88 °C. A capture with the boiler pulled off setpoint and
  left to recover would answer it.
- **Why warm-up does not blink** while steam and cooldown do.
- **The stray idle frame** that decoded as a timer, and the single-frame
  misreads one segment off.
- **`E01` on the display.** The manual writes `E01`; on the glass it was
  read as `E.01`. No capture has caught an error code, so whether a point is
  lit on the left digit is not known.
- **The dropped-edge burst at pump start.**
- **Whether the tap's shunts affect how often the frame pair splits.**
- **The blank display at the first fit** of the T-piece.
