# espressolog

[![CI](https://github.com/weatherhog/espressolog/actions/workflows/ci.yml/badge.svg)](https://github.com/weatherhog/espressolog/actions/workflows/ci.yml)

Instrumentation for an **Ascaso Dream PID** espresso machine and a **Eureka
Mignon Single Dose** grinder. An ESP32-S3 reads two Bluetooth scales, detects
shots from the weight curve, spools them to flash, and uploads them to a
small Go service that stores them in SQLite and serves a PWA.

![Shot log with three curves overlaid](docs/images/shots.png)

**It logs, and stops 2Cup shots at a weight.** Every tap on a machine
signal is high-impedance and read-only. The circuit board also has a stage that can
press the brew levers, behind jumpers. The firmware has a bench test for
it, a `press` command and a relay test (`drivetest`) that a person at the
machine types, and `target`, which stops a 2Cup shot at a weight by
pressing the lever again. `press`
is tested on the machine; `target` stops 2Cup shots in daily use, at the
dose times the loaded bag's brew ratio. Nothing starts a shot by itself.

**Status:** the software is in daily use on one machine. One circuit board
from this repository is built and reads the machine's signals in place of
the hand-wired prototype; **its pass-through is untested except for the boiler sensor**, and its drive
stage has pressed both levers on the machine. What works, what is untested and what
is open is in [docs/status.md](docs/status.md).

A visual tour is in [docs/overview.md](docs/overview.md).

## Two results worth reading even if you don't own this machine

**The front display bus is decoded.** The Ascaso's mainboard talks to its
display over **I²C, at address 0x00, to what the evidence says is an AS1115
LED driver with keyscan** (no chip on this machine has been read).
~9.9 kHz SCL, and a **67-bit frame about 25 times a second, followed four
times in five by a 66-bit frame** — the 67 is a read of the keyscan
registers and carries the button state, the 66 a write of the three digit
registers, at known bit offsets. (The two usually arrive glued together; a "133-bit frame" is that
merge artefact, not a frame, and a parser keyed on 133 bits throws away digit
readings exactly when the machine is working hardest.) Idle it carries boiler
temperature; during a brew it carries the
machine's own shot timer in tenths of a second. The full decode is in
[docs/reference/display-bus.md](docs/reference/display-bus.md); the decoder is
[tools/decode-display-bus.py](tools/decode-display-bus.py) and the raw logic
analyser captures it was derived from are attached to the
[archive/pre-cleanup release](https://github.com/weatherhog/espressolog/releases/tag/archive/pre-cleanup).
As far as I can tell nobody had published this.

**The noise floor is measured, not guessed.** 46 shots on a fixed recipe, one
grind epoch, one detector version: **σ = 0.21 g/s on mean flow (12.2 %)**.
That number is the honest go/no-go on closed-loop control, and it is demanding.
Workings in [analysis/noise-floor.ipynb](analysis/noise-floor.ipynb),
including why pooling detector versions inflates it and why shot time correlates
with yield. A companion measurement,
[analysis/overshoot.py](analysis/overshoot.py), finds that weight overshoot
after the stop is **+0.20 g with σ 0.071 g at the 2 s mark** — which makes
stop-at-weight viable: it is a threshold, not a control loop, so the flow
noise floor does not limit it. Both are in
[docs/reference/shot-detection.md](docs/reference/shot-detection.md).

## Where to start

| You want to | Read |
|---|---|
| run the server and web app, or build the firmware (no hardware needed) | [docs/build/software.md](docs/build/software.md) |
| build the board and fit it to a machine | [docs/build/safety.md](docs/build/safety.md), then [docs/build/hardware.md](docs/build/hardware.md) |
| know how the machine's signals work | [docs/reference/](docs/reference/): display bus, lever switches, flowmeter, dividers, hydraulics |
| read the stored data | [shot detection](docs/reference/shot-detection.md), [record format](docs/reference/record-format.md), [architecture](docs/reference/architecture.md) |
| send a change or a report from another machine | [CONTRIBUTING.md](CONTRIBUTING.md) |

**Do not copy the wiring without reading the safety page.** There is mains
inside the machine, its signals are 5 V and the ESP32 is not 5 V tolerant,
and all four incidents so far came from fitting a tap.

Everything here was measured on one machine, whose display shows `U2.4` at
power-on (read on the glass as `02.4`). Hostnames, IPs and MAC addresses in the docs and configs are
placeholders (`espressolog.lan`, `espresso.example.com`,
`aa:bb:cc:dd:ee:01`).

## Layout

```
firmware/   ESP32-S3, PlatformIO. BLE scales, shot detector, flash spool,
            WiFi upload, display-bus reader, lever and flowmeter inputs.
            The logic is host-testable: firmware/test/host.
server/     Go. SQLite via modernc (no CGO), embedded migrations, PWA served
            from embed.FS, WebSocket live stream.
web/        Vite + React PWA.
analysis/   A notebook and two scripts reading the SQLite file directly, and
            the fit behind the boiler temperature with its data.
docs/       status.md, overview.md, build/ (software, hardware, safety,
            drive bench),
            reference/ (one file per subsystem).
hardware/   The PCB (generator scripts, KiCad files, Gerbers, BOM) and a draft
            printed case.
tools/      Display-bus decoder, check-facts.py and check-links.py (both run in
            CI), and their tests in tests/.
```

## Licence

[MIT](LICENSE). That covers the code, the PCB and case design files under
`hardware/`, and the documentation; vendored code is the one exception. Take
the display-bus decoder and use it.

The vendored `firmware/lib/remote_scales/` keeps its own MIT licence and copyright
(© 2023 kstam) — see that directory's `LICENSE` and `VENDORED.md`.

## Credits

The reverse-engineered mainboard schematic comes from
[techdregs/Ascaso_Dream_PID_Electronics](https://github.com/techdregs/Ascaso_Dream_PID_Electronics)
— note it ships the wrong MCU datasheet (the 20-pin TSSOP variant); the part is
an STM32F030R8T6.

`firmware/lib/remote_scales/` vendors a pruned copy of
[Zer0-bit/esp-arduino-ble-scales](https://github.com/Zer0-bit/esp-arduino-ble-scales)
(MIT), Bookoo driver only. Provenance in that directory's `VENDORED.md`.
