# espressolog — a tour

What it is: an ESP32-S3 watches two Bluetooth scales, works out on its own when
a shot started and stopped, and hands the curve to a small Go service that keeps
it in SQLite and draws it. No buttons to press while holding a portafilter.

---

## The log

![Shot log with three curves overlaid](images/shots.png)

Every shot, newest first, with its own sparkline. Tap any of them to overlay
their curves on the same axes — here three consecutive mornings on the same
recipe, which is what "repeatable" actually looks like.

With one shot selected the chart also draws its flow rate and, for a shot
recorded with the boiler-sensor tap on, the boiler temperature against a
scale of its own on the right. That temperature is approximate
([record format](reference/record-format.md#boiler-sensor-an-approximate-temperature)).

The badge on each row (`0A.6` in this screenshot) is the **detector version**
that measured it. That is not decoration: the algorithm has been through
several versions, each drawing the line between "pouring" and "stopped"
slightly differently. Mixing them in an analysis inflates the variance for no
physical reason, so every row carries the provenance of its own numbers.

---

## While it's pouring

![Live pull view](images/pull.png)

The curve draws live over a WebSocket as the shot happens, against a target box
you should exit through — grams by seconds, not a stopwatch. The ghost trace
behind it is the previous shot on the same recipe.

The three status dots are the whole health check: is the server up, is the cup
scale awake, is the grinder scale awake. That's all you can usefully glance at
with both hands full.

---

## Beans

![Bean detail](images/beans.png)

Origin, region, variety, processing, days off roast, doses remaining. "Same
again" copies the last bag's details into a new one, because typing a Guatemalan
smallholder's name twice is how logging habits die.

Doses count down as shots are pulled. Going negative, as here, just means the bag
outlasted its nominal dose count.

---

## Two things it found

### The machine's own display, decoded

The Ascaso's mainboard drives its front display over a two-wire link. It is
**I²C** at address `0x00`, which is exactly what sigrok's I²C decoder says
when you point it at the pins, and the chip on the far end is almost
certainly an AS1115 LED driver with keyscan. ~9.9 kHz SCL, a
67-bit frame about 25 times a second and, after four in five of them, a
66-bit frame — a keyscan read, then a three-byte digit write — with three seven-segment fields at fixed bit
offsets. (They usually arrive glued together — a "133-bit frame" is that
merge artefact, not a frame.)

Idle it carries **boiler temperature**. During a brew the machine takes the
display over for its **own shot timer, in tenths of a second** — which is a
truer start and stop of the cycle than anything a scale can infer.

The decode validates against itself: the timer ran `001` → `169` across
16.8915 s of capture time. That is 168 displayed steps — 16.8 s — so the
error is **+92 ms**, of the order of the display's own 100 ms tick plus the
spacing of the digit writes (41 or 75 ms).

Protocol and probe point in
[docs/reference/display-bus.md](reference/display-bus.md), decoder in
[tools/decode-display-bus.py](../tools/decode-display-bus.py). The raw
captures are attached to the
[archive/pre-cleanup release](https://github.com/weatherhog/espressolog/releases/tag/archive/pre-cleanup).

### The noise floor

![Noise floor: flow distribution, stability over time, and time vs yield](images/noise-floor.png)

46 shots, one bean, one grind setting, one grind epoch, one detector version:

**σ = 0.21 g/s on mean flow — 12.2 %.**

The middle panel is the one that matters. If flow were drifting across five
weeks, the spread would be burr wear or a dosing change rather than shot-to-shot
noise, and pooling the shots would be invalid. It isn't drifting, so they pool.

The right panel explains part of the time spread: shot time tracks yield,
because each shot of this set was stopped by hand when the scale read the
target. That makes flow
the cleaner repeatability metric — it's a rate, independent of where you stopped.

Why it matters: any closed-loop controller trying to resolve differences smaller
than ~12 % is chasing noise. That's a demanding floor, and it's the honest
go/no-go this project exists to produce. Workings in
[analysis/noise-floor.ipynb](../analysis/noise-floor.ipynb).

---

## How it fits together

```
Bookoo ×2 ──BLE──► ESP32-S3 ──WebSocket──► Go service ──► SQLite
display bus ──────►  (buffer    (live)         │
lever lines ──────►   in RAM)                  ├─► serves the PWA
flowmeter ────────►       ──HTTP POST──►       └◄─ Home Assistant
                            (shot complete)        (room temp, humidity)
```

The tablet only ever talks to the Go service. Web Bluetooth doesn't exist on
iPadOS in any browser, and a sleeping tablet must never be able to lose a shot —
so the ESP32 owns the radio and the timing, spools every shot to flash, and
deletes its copy only once the server has confirmed receipt.

The details are in [reference/architecture.md](reference/architecture.md).

Current state and what's next: [status.md](status.md).
