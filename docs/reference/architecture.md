# Architecture

How the parts fit together: what runs where, what talks to what, and which
rules the software keeps. For building and running it see
[getting started](../getting-started.md). The machine-side signals have
their own documents: [display bus](display-bus.md),
[switches](switches-j2.md), [flowmeter](flowmeter-j4.md).

## Overview

```
Bookoo scales x2 --BLE------> ESP32-S3 --WebSocket (live)--------> Go service --> SQLite
J5 display bus --------------> (logger   --HTTP POST (one record)-->     |
J2 lever lines --------------->  board)                                  +--> serves the PWA
J4 flowmeter ---------------->                                           +<-- Home Assistant
                                                                              (room temp, humidity)
```

| Part | What it does |
|---|---|
| Logger board (ESP32-S3) | Owns the radio and the timing. Reads both scales over BLE and the three machine taps, detects shots, writes each finished shot to flash, uploads it. |
| Go service | Takes records, stores them in SQLite, serves the JSON API, the live WebSocket and the web UI. One static binary. |
| Web UI (PWA) | Runs on a tablet next to the machine. Talks only to the Go service. |
| Home Assistant | Optional. The service reads room temperature and humidity from it. Nothing is sent to it. |
| Analysis | Python scripts and a notebook that read the SQLite file. They never write it. |

Decisions behind this shape:

- **The tablet only talks to the Go service.** Web Bluetooth does not exist
  on iPadOS, and a sleeping tablet must not be able to lose a shot.
- **Shots are uploaded by HTTP POST.** Easy to test with `curl`, and the
  flash spool already handles retries.
- **The live stream is a picture, not a record.** Frames are dropped when
  the link is down. Nothing may depend on them; the spool is the record.
- **Go for the service, Python for the analysis, SQLite as the interface.**
  `modernc.org/sqlite`, so no CGO. The web UI and the migrations are
  embedded in the binary.
- **Small target.** One small Linux box or container is enough. No other
  services are needed.

### Not built

| Item | State |
|---|---|
| MQTT summary entities for Home Assistant | Planned. No code, no broker, no topics defined. |
| Firmware update over the air | The partition table has two app slots for it. There is no OTA code; flash over USB. |
| Actuation (pressing a lever) | Only the bench `drive` command, which reaches the machine only through jumpers that are left open ([switches](switches-j2.md)). |
| Authentication | None. No login on any route, and the WebSocket origin check is off. Run it on a trusted network. |
| Offline web UI | There is a web manifest but no service worker. |

## Rules the software keeps

These are the project invariants that bind the code. Invariant 1 (never
actuate) is about hardware and is in `CLAUDE.md`.

| # | Rule | Where it is kept |
|---|---|---|
| 2 | Never write flash during a shot. A write blocks for tens of ms, stalls BLE and leaves gaps in the curve. | `loop()` gates every flash write and the upload on "quiet", see below |
| 3 | Store raw sensor values, not derived ones. | Samples carry weight in mg and raw flowmeter pulses. The raw record is kept in `ingest_record`. |
| 4 | Weights are integer milligrams. | Firmware and `shot_sample`. Summary columns on `shot` and `weighing.grams` are REAL grams, derived at ingest. |
| 5 | Grind settings only compare within one grind epoch. | Ingest files each shot under the epoch in force at its start and carries the grind dial forward only within that epoch. |
| 6 | Never lose a shot. | Spool to flash, upload, delete only on a confirmed answer, see "From shot to database". |

The summary columns on `shot` (yield, mean flow and so on) are derived, which
rule 3 allows because `detector_version` names the algorithm and the raw
record is kept.

## Firmware

PlatformIO with the Arduino framework. The platform and framework versions
are pinned in `firmware/platformio.ini`; facts in this section were
established on that core (arduino-espressif32 2.0.17).

### Board constraints

The board is an ESP32-S3-DevKitC-1 clone with an N16R8 module: 16 MB quad
flash and 8 MB octal PSRAM.

- `board_build.arduino.memory_type = qio_opi` is required. Anything else
  boot-loops.
- GPIO33 to 37 are used by the octal PSRAM. Do not configure or probe them.
- **No partition may reach past 0x800000.** The flash is 16 MB, but any
  partition above 8 MB makes this clone boot-loop without output. Found by
  bisection on this core; test again after a platform upgrade.
- PSRAM is used for one thing: two 20 KB buffers that hold a finished shot
  until it is safe to write it. Without PSRAM a shot is written as it
  finishes.

Partition table (`firmware/partitions.csv`):

| Name | Offset | Size | Use |
|---|---|---|---|
| `nvs` | 0x9000 | 0x5000 | settings |
| `otadata` | 0xe000 | 0x2000 | unused (no OTA code) |
| `app0` | 0x10000 | 3 MB | firmware |
| `app1` | 0x310000 | 3 MB | unused (no OTA code) |
| `littlefs` | 0x610000 | 1.875 MB | spool, about 550 shots at 3.5 KB |
| `coredump` | 0x7F0000 | 64 KB | ends at 0x800000 |

### Source files

All in `firmware/src/`.

| File | Job |
|---|---|
| `main.cpp` | `setup()`, `loop()`, the serial commands, the two interrupt handlers, held shots |
| `scale.{h,cpp}` | BLE connection to both scales, reconnect, the connect task |
| `detector.{h,cpp}` | shot detector and weighing detector |
| `spool.{h,cpp}` | one file per record on LittleFS; the header struct is the wire format |
| `spool_pick.{h,cpp}` | which spool file uploads next (oldest first) |
| `upload_policy.{h,cpp}` | what to do with a record for each HTTP answer |
| `net.{h,cpp}` | WiFi, clock, live WebSocket, HTTP upload |
| `display.{h,cpp}` | decodes the J5 display bus |
| `display_watch.h` | detects the machine powering up from display-bus silence |
| `live_display.h` | when a display reading goes out on the live stream |
| `machine_io.{h,cpp}` | flowmeter pulse counter, lever poller with debounce |
| `pulse_log.h` | times of the last 512 flowmeter pulses |
| `machine_context.h` | per-shot machine facts for the record header |
| `pump_run.h` | hands the machine timer's state to the detector |
| `brew_guard.{h,cpp}` | "is the pump running?" for rule 2 |
| `drive_bench.h` | bench timing for the `drive` command |

`firmware/lib/remote_scales/` is a vendored copy of
`esp-arduino-ble-scales`, cut down to the Bookoo plugin and not modified.
It is vendored so a library update cannot change how shots are measured
without anyone deciding it. It needs NimBLE-Arduino 2.x.

Everything except `main.cpp`, `scale`, `spool` and `net` is plain C++ with
no Arduino dependency and is compiled and tested on the host
(`firmware/test/host`, `make test`). `make replay` runs a captured serial
stream through the real detector.

### Tasks and interrupts

- `loop()` runs on the Arduino loop task and does almost everything.
- One extra task, `scale_connect` (core 0), makes BLE connections, because
  a connect can block for seconds.
- The NimBLE host task delivers scale samples. Its callback only converts
  grams to milligrams, stamps `millis()` and puts the sample on a queue of
  64. A full queue drops the sample.
- Two interrupt handlers stamp edges into rings: the flowmeter (falling
  edge, GPIO6) and the display clock (rising edge).

Do not subscribe the loop task to the task watchdog. Uploads and `selftest`
block `loop()` for seconds.

### One pass of `loop()`

| Step | What happens |
|---|---|
| 1 | Count new flowmeter pulses, so each scale sample is tagged with a current count. |
| 2 | Hand the machine timer's state to the detector. |
| 3 | Drain the sample queue. Cup-scale samples go to the shot detector, the serial stream and the live stream. Every sample of either scale goes to that scale's weighing detector. |
| 4 | Poll the levers and the display, update the machine context, send the display reading to the live stream. |
| 5 | `detector.tick()`: end a shot on the clock when the cup scale has gone quiet. |
| 6 | Decide "quiet": detector IDLE or ARMED, and the brew guard says the pump is not running. |
| 7 | Write held shots if quiet. |
| 8 | Write pending weighings if quiet. |
| 9 | Scale housekeeping (reconnects). |
| 10 | Network: the live socket always; upload and clock sync only if quiet. |
| 11 | Status LED, serial commands, then a 5 ms delay. |

The machine polls in step 4 come before the decision in step 6 on purpose:
deciding on the previous pass's lever state lets a flash write through just
after a press.

**Quiet** includes ARMED because a cup left on the scale keeps the detector
ARMED most of the day. The brew guard separates "armed and idle" from
"armed and pumping". It uses the display (the timer is showing) and the
levers (a pump lever pressed within the last 75 s). With both taps switched
off it always says "not running", so rule 2 then rests on the detector
alone. Its known gaps are in [switches](switches-j2.md).

Not every serial command checks for a shot in progress; see the command
table.

### Settings

Runtime settings are in NVS, namespace `espl`:

| Key | Meaning |
|---|---|
| `wifi_ssid`, `wifi_pass` | WiFi |
| `endpoint` | base URL of the Go service, plain `http://` |
| `yield_mac`, `dose_mac` | which scale has which role |
| `display`, `flow`, `switches` | whether each machine tap is on (all off by default) |

`firmware/include/secrets.h` (copy `secrets.h.example`) supplies WiFi, the
endpoint and optionally the scale addresses. These are only seeds: they are
written to NVS on the first boot with an empty NVS, and after that NVS wins.
The time zone (`TIMEZONE_POSIX`) is the exception: it is compiled in.

The flowmeter glitch filter (`flow filter <us>`) is not saved; it is
2000 µs after every boot.

The current bean and the grind epoch are server state, not device state.

### Clock

The board syncs its clock by SNTP once WiFi is up and the detector is
quiet. A record carries both `millis()` and, when the clock is valid, the
wall-clock time. A record written without a valid clock gets its upload
time as `started_at` on the server.

Without WiFi credentials the network code does nothing: no live stream, no
upload, no clock. Shots still go to the spool.

### Scales

Two Bookoo Themis scales: one under the cup (role *yield*), one for the
ground dose (role *dose*). The system works with one; the dose is then
typed in.

- The first Bookoo the scanner sees is bound to the yield role and saved.
- The dose scale is only used after `assign dose <mac>` (or
  `SCALE_DOSE_MAC`). Binding the second scale automatically would be a
  guess.
- A scale sleeps after about 9 minutes idle (measured), so reconnecting is
  the normal case. A scale counts as gone after 3 s without a sample.
- Failed connects back off from 1 s to 30 s. A link that delivered weight
  and then dropped is retried within 4 s at most.
- Scanning and connecting do not share the radio: the scan stops during a
  connect.
- Samples arrive at about 10 Hz and are stamped with `millis()` on
  arrival. The scale's own clock is not used.

### Status LED

Off: cup scale not connected. Amber: idle. Green: armed. Blue: pouring or
settling. The LED is on GPIO48 on this board.

### Serial commands

Both serial ports (native USB and the UART bridge) take the same commands,
one per line. The USB port also carries the raw sample stream.

| Command | Does | Refused when |
|---|---|---|
| `help`, `h` | list the commands | |
| `status`, `s` | scales, detector state, flow, spool count, heap, taps | |
| `net` | WiFi, address, clock, live link, endpoint, stuck upload | |
| `scales` | list the Bookoos in range | |
| `assign <yield\|dose> <mac\|last>` | bind a scale to a role | |
| `tare`, `t` | tare the cup scale | |
| `raw`, `r` | toggle the raw sample stream (on by default) | |
| `verbose`, `v` | toggle BLE library log lines | |
| `display [on\|off]` | J5 display tap | pouring or settling |
| `flow [on\|off]` | J4 flowmeter tap | pouring or settling |
| `flow filter [<us>]` | read or set the glitch filter | setting it while pouring or settling |
| `switches [on\|off]` | J2 lever tap | pouring or settling |
| `pins` | print the tap pin levels | |
| `selftest [n] [hz]` | drive GPIO8 into the flowmeter input and check the count. **Disconnect the machine side of J4 first** ([flowmeter](flowmeter-j4.md)). Blocks for seconds. | |
| `drive status\|gate\|fire\|direct` | bench timing of the drive circuit ([drive bench](../drive-bench.md)) | |
| `ls`, `dump <file>`, `rm <file>` | list, print, delete spool files | no check |
| `fake` | write a synthetic record to the spool | no check |
| `set <ssid\|pass\|endpoint> <value>` | write a setting; `reboot` to apply | no check |
| `format`, `format yes` | erase the spool, including quarantined records. Without `yes` it prints what would be lost. | detector not IDLE |
| `reboot [force]` | write held shots, then restart | a shot is still held (`force` loses it) |

"No check" means the command touches flash without looking at the
detector. Do not use those during a shot.

## From shot to database

### On the board

1. The detector finishes a shot. Every result is kept, including rejects
   under 5 g, flagged as such.
2. The shot and its machine context are copied into one of two PSRAM hold
   slots.
3. When the machine is quiet the held shot is written to the spool, oldest
   first. It is written anyway after 5 minutes with the detector IDLE, or
   30 minutes with it ARMED, and at once when both slots are full. A failed
   write is retried every 30 s.
4. Stable scale readings (weighings) wait in a RAM queue of 8 and are
   written when quiet.

The spool is one file per record in `/spool/` on LittleFS, named by kind
(`s-` shot, `w-` weighing), boot id and sequence number. The file system is
never formatted automatically; only `format yes` does that.

### Upload

When quiet and online, the board POSTs the oldest spool file as it is to
`/api/v1/ingest`, with `X-Device-Id` set to its WiFi MAC. After a success it
sends the next one at once. After a failure it backs off from 5 s to 60 s.

What the board does with the answer:

| Answer | Board |
|---|---|
| 2xx with the header `X-Espressolog-Ingest` | deletes the record |
| 2xx without that header | keeps it and warns |
| 422 with the header | moves it to `/spool/bad/` and never sends it again |
| anything else | keeps it and retries |

The header exists because a 2xx alone proves nothing: the service answers
any unknown path with the web UI and status 200, so a wrong endpoint would
otherwise make the board delete its only copy. The service sets the header
on exactly three answers: 201 (stored), 200 (already had it) and 422
(cannot be decoded).

The queue is strictly oldest first. A record the server never accepts
blocks everything behind it; after 20 failures in a row the board prints a
`STUCK` line (and `net` shows it from 5). It does not skip ahead. Someone
has to look.

### On the server

Ingest is one transaction:

1. Look up `(device, boot_id, seq)` in `ingest_record`. A record seen
   before is answered 200 and not stored again.
2. Decode the record. Formats v1 to v6 are accepted.
3. For a shot: decide whether it is excluded (reject, fault, cup
   placement), fill in the bean, grind epoch and carried recipe values,
   store the samples, then look for its dose among the weighings. For a
   weighing: store it, then see whether a shot without a dose is waiting
   for it.
4. Store the raw bytes in `ingest_record`.

The rules for step 3 are in `server/internal/store/store.go`.

A record in a format newer than the server knows, with a valid checksum,
is answered 503 so the board keeps it. Still, **deploy the server before
flashing firmware that changes the record format.**

### Where a shot can still be lost

- Power loss while a shot is held in RAM, before it reaches the spool.
- The spool refuses new records above 90 % full. A held shot then stays in
  RAM and is retried; without PSRAM it is lost.
- A weighing is dropped when the queue of 8 is full.
- `format yes` and `reboot force`, by request.

## Server

### Packages

| Package | Job |
|---|---|
| `cmd/espressolog` | flags and wiring |
| `internal/api` | HTTP routes |
| `internal/live` | WebSocket hub and the live journal |
| `internal/record` | decodes the on-flash record |
| `internal/store` | SQLite: migrations, ingest, attribution, reads and writes |
| `internal/ambient` | room readings from Home Assistant |
| `internal/web` | the embedded web UI |

Flags: `-addr` (default `:8080`), `-db` (default `espressolog.db`),
`-check-ambient` (test the Home Assistant settings and exit; writes
nothing).

SQLite runs in WAL mode with foreign keys on and a single connection.

### Migrations

`server/migrations/NNN_*.sql`, applied in name order, each in a
transaction, tracked by `PRAGMA user_version`. There are 17. **Never change
the SQL of a migration that has been applied**: it is skipped on existing
databases without a word. Add a new file. Comments may be edited.

A deploy does not back up the database. Copy the file before deploying a
version with a new migration.

### HTTP API

No authentication. JSON bodies are limited to 64 KiB, and so is a record.

| Route | Does | Answers |
|---|---|---|
| `POST /api/v1/ingest` | take one record from the board | 201 stored, 200 duplicate, 422 undecodable (these three carry the ingest header); 413 too large; 503 body not received, or format too new; 500 |
| `GET /api/v1/live` | WebSocket for browsers | |
| `GET /api/v1/live/device` | WebSocket for the board | |
| `GET /api/v1/shots?limit=N` | newest shots from `v_shot`; default 50, at most 1000 | 200 |
| `GET /api/v1/shots/{id}` | one shot and its samples | 200, 404 |
| `PATCH /api/v1/shots/{id}` | change user fields | 204, 404; 500 when the body names no known field |
| `DELETE /api/v1/shots/{id}` | delete a shot; the raw record stays | 204, 404 |
| `POST /api/v1/shots/{id}/tasting` | add a tasting | 201; 500 for an unknown shot |
| `GET /api/v1/beans` | all bags | 200 |
| `POST /api/v1/beans` | add a bag (`roaster` and `name` required) | 201, 400 |
| `PATCH /api/v1/beans/{id}` | change a bag | 204, 404 |
| `POST /api/v1/beans/{id}/load` | mark the bag as the one in the hopper | 204, 404 |
| `GET /healthz` | liveness and a database ping | 200 |
| any other `/api/...` | | 404 |
| everything else | the web UI; unknown paths get `index.html` | 200 |

Only user fields can be written. Measured fields have no write path.
Writing a dose marks `dose_source = 'manual'`; writing the bean, brew
temperature or pre-infusion marks that value's source as `'user'`.

There are no routes for weighings, grind epochs, equipment or maintenance.
A new grind epoch (after cleaning or changing the burrs) has to be inserted
by hand in SQL.

### Live stream

The board sends one small JSON text frame per event to
`/api/v1/live/device`. The service passes each frame unchanged to every
browser on `/api/v1/live`. A slow browser loses frames; nothing waits.

| Frame | Meaning |
|---|---|
| `{"r":0,"t":…,"w":…,"s":…}` | cup-scale sample: time, weight in mg, detector state |
| `{"r":1,"t":…,"w":…}` | dose-scale sample |
| `{"ev":"shot",…}` | a shot finished: `valid`, `fault`, `placement`, `disturbed` |
| `{"ev":"switch",…}` | a lever press ended: line, duration |
| `{"ev":"machine","mode":…}` | what the machine's display shows |
| `{"ev":"ingested",…}` | from the service: a new record was stored |

The display reading is filtered before it is sent (a reading must hold for
three frames) and repeated every 5 s. It is for the web UI only and never
part of a record.

**Journal.** The service appends every frame from the board to
`live/YYYY-MM-DD.ndjson` next to the database file, about 1 MB a day while
the scales are awake. When a shot is missing or looks wrong, the weights
can be taken from there and run through `make replay`.

### Room readings from Home Assistant

Optional. After ingest, a worker fills `ambient_c`, `ambient_rh` and
`ambient_source` on each shot. Ingest never waits for it, and an
unreachable Home Assistant costs time, not data.

| `ambient_source` | Meaning |
|---|---|
| `ha_state` | the sensor's last reported value at the shot's start, however old. Available while Home Assistant keeps raw history (10 days by default). |
| `ha_hourly` | the mean of that hour from long-term statistics. This is what fills older shots. |
| `none` | Home Assistant answered and had no temperature for that moment. Final. |
| `no_clock` | the shot was recorded without clock time, so it is not looked up |
| NULL | not looked up yet |

Before writing anything, and again every hour, the worker checks that the
sensors exist, report °C and %, keep long-term statistics and that an
hourly mean comes back. A shot younger than 2 hours is retried later rather
than written as `none`.

Configure it with four environment variables, see
`server/deploy/espressolog.env.example`: `ESPRESSOLOG_HA_URL`,
`ESPRESSOLOG_HA_TOKEN`, `ESPRESSOLOG_HA_TEMP` and, optionally,
`ESPRESSOLOG_HA_RH`. Without them the worker does not start. Keep the token
out of the repository. The sensor reads the room, not the machine.

### Deploying

`server/deploy/` has a systemd unit, an example environment file and a
Caddy configuration for HTTPS in front of the service. `make deploy
HOST=user@host` builds the web UI and a static Linux binary, copies both
the binary and the unit over and restarts the service. `DEPLOY_GOARCH`
picks the architecture (default `amd64`).

The board talks plain HTTP to the service port directly, not through the
HTTPS proxy.

## Web UI

Vite and React, plain JavaScript, no router. Four tabs:

| Tab | For |
|---|---|
| Pull | the live view while brewing: weight curve, the previous shot as a ghost, the machine's display |
| Shots | the list, curves overlaid, details |
| Capture | tag the latest shot: everything pre-filled, nothing required |
| Beans | the bags, and which one is in the hopper |

It polls the shot list every 30 s and refreshes at once on an `ingested`
frame. Which bag is loaded is server state (`bean.loaded_at`), so every
browser sees the same one. [Overview](../overview.md) shows the screens.

For development, `ESPRESSOLOG_API` tells the Vite dev server where the Go
service is.

## Data model

`server/migrations/001_init.sql` is the base and explains each table. In
short:

| Table or view | Holds | State |
|---|---|---|
| `shot` | one row per shot: measured summary, context, recipe values with their source, machine facts, exclusion | in use |
| `shot_sample` | the curve: time, weight in mg, raw pulses, temperature | in use |
| `shot_pre_pulse` | flowmeter pulses from the lever press to the pour | in use |
| `weighing` | every stable scale reading, attributed to a shot afterwards | in use |
| `ingest_record` | every uploaded record, raw bytes included | in use |
| `tasting` | one row per tasting of a shot | in use |
| `bean` | one row per bag | in use |
| `equipment` | machine, grinder, scales | in use; one machine and one grinder assumed |
| `grind_epoch` | grind zero points | read; rows are added by hand |
| `v_shot` | the read view: shot, bean, ratio, times, latest tasting. Does not filter excluded shots. | in use |
| `v_shot_end` | whether a shot ended by lifting the cup | for analysis |
| `prep_profile`, `maintenance`, `machine_event`, `flowmeter_calibration`, `v_dialin`, `v_burr_load`, `v_shot_thermal` | planned features | not written or read by any code |

Deleting a shot removes its samples and tastings. Its raw record and its
weighings stay.

## Analysis

`analysis/` reads the SQLite file (copy it from the server) or, for
`session_warmup.py`, the HTTP API with `--api`. Nothing there writes to the
database. There is no sample database in the repository yet.
