# The ESP32 board and its pins

Which devkit the logger runs on, what every header position is, which
GPIO does what, and which pins must be left alone. The pin constants are
in `firmware/src/main.cpp`; the PCB that carries the devkit is described
in [`hardware/pcb/README.md`](../../hardware/pcb/README.md). Flash, PSRAM
and the partition table are in [architecture](architecture.md), "Board
constraints".

## The devkit

An ESP32-S3-DevKitC-1 clone with a WROOM-1 **N16R8** module: 16 MB flash,
8 MB octal PSRAM. Its two 22-pin headers match Espressif's published
**v1.1** pinout at all 44 positions (read off the board and compared).
The one difference is the onboard RGB LED, below.

Position 1 is at the module (antenna) end, position 22 at the USB end.

| Pos | Signal column | Used for | Opposite column | Used for |
|---|---|---|---|---|
| 1 | 3V3 | supply for the drive logic | GND | ground |
| 2 | 3V3 | | GPIO43 / TX | UART0 console |
| 3 | RST | | GPIO44 / RX | UART0 console |
| 4 | GPIO4 | display clock (`ESD4`) | GPIO1 | J3 NTC input (proposed) |
| 5 | GPIO5 | display data (`ESD1`) | GPIO2 | readback, 1Cup photoMOS 2 |
| 6 | GPIO6 | flowmeter `#` | GPIO42 | trigger, 1Cup photoMOS 1 |
| 7 | GPIO7 | 1Cup lever line | GPIO41 | trigger, 1Cup photoMOS 2 |
| 8 | GPIO15 | 2Cup lever line | GPIO40 | trigger, 2Cup photoMOS 1 |
| 9 | GPIO16 | Steam lever line | GPIO39 | trigger, 2Cup photoMOS 2 |
| 10 | GPIO17 | Hot Water lever line | GPIO38 | gate enable (proposed) |
| 11 | GPIO18 | free | GPIO37 | **PSRAM, do not use** |
| 12 | GPIO8 | `selftest` output | GPIO36 | **PSRAM, do not use** |
| 13 | GPIO3 | strapping | GPIO35 | **PSRAM, do not use** |
| 14 | GPIO46 | strapping | GPIO0 | strapping |
| 15 | GPIO9 | readback, gate (proposed) | GPIO45 | strapping |
| 16 | GPIO10 | gate trigger (proposed) | GPIO48 | onboard RGB LED |
| 17 | GPIO11 | readback, 1Cup photoMOS 1 | GPIO47 | readback, 2Cup photoMOS 1 |
| 18 | GPIO12 | free | GPIO21 | readback, 2Cup photoMOS 2 |
| 19 | GPIO13 | free | GPIO20 | native USB |
| 20 | GPIO14 | free | GPIO19 | native USB |
| 21 | **5Vin** | **nothing, ever** | GND | ground |
| 22 | GND | not used | GND | ground |

The seven sense inputs sit together at positions 4 to 10 of one column,
and the drive pins face them at positions 4 to 10 of the other.

## What each pin does

### Sense inputs

All seven are inputs behind a resistor divider
([taps and dividers](taps-and-dividers.md)). None draws from 3V3: every
divider is fed by a machine signal and returns to ground.

| GPIO | Signal | Read by |
|---|---|---|
| 4 | display clock, J5 `ESD4` | edge interrupt |
| 5 | display data, J5 `ESD1` | sampled on the clock |
| 6 | flowmeter, J4 `#` | falling-edge interrupt |
| 7 | 1Cup, J2 position 4 | polled |
| 15 | 2Cup, J2 position 3 | polled |
| 16 | Steam, J2 position 2 | polled |
| 17 | Hot Water, J2 position 5 | polled |

**GPIO4 and GPIO5 are not interchangeable.** Swapped, both lines still
idle high and the firmware reports zero frames
([display bus](display-bus.md)).

### Drive pins

The drive stage presses a lever line through two photoMOS relays in
series, each fired by its own one-shot channel. It is on the PCB and
bench-testable with the `drive` command; **on the machine its output
jumpers stay open** ([`drive-bench.md`](../drive-bench.md)).

| GPIO | Signal | External pull |
|---|---|---|
| 42, 41 | trigger, 1Cup photoMOS 1 and 2 | 10 K up to 3V3 |
| 40, 39 | trigger, 2Cup photoMOS 1 and 2 | 10 K up to 3V3 |
| 38 | gate enable (proposed) | 10 K down |
| 10 | gate trigger (proposed) | 10 K up to 3V3 |
| 11, 2 | readback of the 1Cup one-shot outputs | through 1 K (value not final) |
| 47, 21 | readback of the 2Cup one-shot outputs | through 1 K (value not final) |
| 9 | readback of the gate output (proposed) | through 1 K, fitted only with the gate chip |

- A trigger idles HIGH and fires on a low pulse. **The pull-ups are
  external because the chip cannot hold these pins during reset:**
  GPIO38 to 42 have no pull and no input stage then, and a reset from the
  serial port does not power-cycle the one-shots.
- Firmware writes a trigger HIGH before making it an output. In the other
  order the pin can drive low for an instant, which fires an armed
  channel.
- GPIO39 to 42 are the chip's JTAG pads. With the JTAG eFuses at their
  defaults (nothing here burns them) they are plain GPIO and nothing
  drives them at boot.
- The gate (a third one-shot that limits how long the drive channels are
  armed) is proposed, not decided: its socket is on the PCB and the chip
  is left out.

### Other

| GPIO | Use |
|---|---|
| 8 | **The only pin the firmware drives on a machine-facing net.** `selftest` makes it an output to feed a known pulse train into GPIO6 through jumper JP4, and returns it to an input when the run ends. JP4 is never fitted in service, and the machine-side flowmeter cable (J24) is unplugged before `selftest` runs. |
| 1 | input for the J3 boiler NTC tap. Proposed: the footprints are on the PCB and nothing is fitted. It is an ADC1 pin, which works while Wi-Fi is up. |
| 48 | the onboard RGB LED (status) |
| 43, 44 | UART0, the fallback flashing port |

## Pins to leave alone

| Pins | Why |
|---|---|
| GPIO33 to 37 | used inside the module by the octal PSRAM. 35, 36 and 37 are on the header. Configuring or even probing one can crash the firmware. |
| GPIO0, 3, 45, 46 | strapping pins, read at reset |
| GPIO19, 20 | native USB |
| GPIO26 to 32 | flash; not on the header |
| 5Vin (position 21) | the devkit's own USB 5 V. It sits beside GND at position 22: one solder bridge shorts the supply. The PCB connects nothing to either pin. |

Free: **GPIO12, 13, 14 and 18**.

- GPIO11 to 18 are on ADC2, which cannot be used for analog readings
  while Wi-Fi is up. As digital inputs they are fine. No ADC1 pin is free
  while the gate keeps GPIO9 and 10.
- GPIO15 to 18 emit a low pulse of about 60 µs at power-up. Three sense
  inputs are in that range; the series resistor between each pin and the
  machine line limits what the pulse can do to microamps. GPIO18 was
  passed over for the gate trigger for this reason, as a precaution; the
  other free pins have not been checked against the chip's power-up
  glitch table.

## The onboard LED is on GPIO48

Espressif moved the RGB LED from GPIO48 (devkit v1.0) to GPIO38 (v1.1),
and both are sold. **On this clone it is GPIO48**, although every other
position follows v1.1. That is why GPIO38 is free to be the gate enable.
On a different clone, check before trusting either.

The check needs two observations, with the board on USB and nothing
connected to the machine:

1. cup scale connected and `status` showing `detector=ARMED`: the LED is
   dim green;
2. scale switched off, `status` showing it lost: the LED is dark.

A dark LED on its own proves nothing. The firmware turns the LED off
whenever the cup scale is not connected, and a green power LED beside a
dark RGB LED looks like observation 1.

## How the pin map was checked

Two ways, and it takes both:

- **By function.** The display bus decoded on GPIO4/5; `selftest` counted
  500 of 500 pulses on GPIO6; each lever direction logged its own name on
  GPIO7, 15, 16 and 17.
- **By reading the silkscreen** on the devkit.

The functional check cannot tell "wired by label" from "wired by
position", and the silkscreen cannot tell whether the firmware agrees.
The `selftest` result says nothing about GPIO8 on its own: the jumper
joins whatever two pins it sits on.

## Mechanical

| | |
|---|---|
| Pin pitch | 2.54 mm |
| Between the two header rows | 10 pitches, 25.4 mm |
| Pin field | 25.4 × 53.3 mm |
| Body | overhangs the pin field by about 5 mm at each end (antenna one end, USB and buttons the other) |
| Clearance under the devkit, seated in female headers | 10 mm |

- A caliper across two neighbouring header pins reads about 1.9 mm. That
  is the gap between 0.635 mm posts at 2.54 mm pitch, not a 1.9 mm pitch.
  To be sure, measure outside edge to outside edge across eleven pins:
  26.04 mm.
- Row spacing is easy to miscount on a breadboard, where the centre
  channel is three pitches wide. Count pitches, not columns.

## Power

The devkit is powered over its USB socket from its own isolated supply,
an ordinary USB charger. **Never power it from the machine**, and in
particular never from the J4 `+` conductor. The machine's 5 V logic
supply is itself isolated, which is what makes a shared ground safe
([switches](switches-j2.md)).
