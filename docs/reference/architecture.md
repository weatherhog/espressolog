# Architecture

How the parts fit together: what runs where, what talks to what, and which
rules the software keeps. For building and running it see
[the software guide](../build/software.md). The machine-side signals have
their own documents: [display bus](display-bus.md),
[switches](switches-j2.md), [flowmeter](flowmeter-j4.md). The detector and
the dose attribution are in [shot detection](shot-detection.md).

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
- **Small target.** One small Linux box or container is enough (sized for
  512 MB RAM; the database is expected to stay around 50 MB after several
  years). No other services are needed.

### Not built

| Item | State |
|---|---|
| MQTT summary entities for Home Assistant | Planned: four or five summary entities by MQTT discovery, together with a command path for actuation. No code, no broker, no topics defined. |
| Firmware update over the air | The partition table has two app slots for it. There is no OTA code; flash over USB. |
| Actuation beyond a lever press | Nothing starts a shot or drives any other machine signal. Built: `press` and `drivetest`, typed by a person, and the stop press of `target` on 2Cup, through the drive stage's jumpers ([drive](drive.md#jumpers)). The bench `drive` command is not for the machine. |
| Authentication | None. No login on any route, and the WebSocket origin check is off. Run it on a trusted network. |
| Offline web UI | There is a web manifest but no service worker. |

## Rules the software keeps

These are the project invariants that bind the code. Invariant 1 (nothing
actuates the machine but `press`, `drivetest` and `target`'s stop press) is about hardware and is in `CLAUDE.md`.

| # | Rule | Where it is kept |
|---|---|---|
| 2 | Never write flash during a shot. A write blocks for tens of ms, stalls BLE and leaves gaps in the curve. | `loop()` gates the routine flash writes and the upload on "quiet". The exceptions are listed under "One pass of `loop()`". |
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
| `littlefs` | 0x610000 | 1.875 MB | spool: 480 blocks of 4 KB, so roughly 400 shots (a usual shot fits one block; writes stop at 90 % full) |
| `coredump` | 0x7F0000 | 64 KB | ends at 0x800000 |

### Source files

All in `firmware/src/`.

| File | Job |
|---|---|
| `main.cpp` | the sketch's state, the taps and their two interrupt handlers, `setup()`, `loop()` |
| `app.h` | what the five sketch files share: the sense pins and their table, the state, the functions one calls in another |
| `shot_writer.cpp` | a finished shot becomes a record; held shots |
| `cli.cpp` | the serial commands |
| `selftest.cpp` | `selftest` and GPIO8, `pins`, the flowmeter and switch lines of `status` |
| `drive_cmd.cpp` | the bench `drive` command, `press`, `drivetest` and the drive pins |
| `press.h` | the decisions of `press` (host-tested) |
| `drivetest.h` | the decisions of `drivetest` (host-tested) |
| `stop_at_weight.h` | when `target` presses (host-tested) |
| `scale.{h,cpp}` | BLE connection to both scales, reconnect, the connect task |
| `detector.{h,cpp}` | shot detector and weighing detector |
| `spool.{h,cpp}` | one file per record on LittleFS; the header struct is the wire format ([record format](record-format.md)). Host-tested against an in-memory file system (`firmware/test/host/shim/`) |
| `spool_pick.{h,cpp}` | which spool file uploads next |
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
without anyone deciding it. It needs NimBLE-Arduino 2.x. Bookoo publish
the scale's protocol at `github.com/BooKooCode/OpenSource`.

Everything except the sketch files above, `scale`, `spool` and `net` is
plain C++ with no Arduino dependency and is compiled and tested on the host
(`firmware/test/host`, `make test`). `spool` is tested there too, against a
stand-in for the Arduino core. `make replay` builds `replay`, which reads
lines of `t_ms,weight_mg` on standard input and runs them through the real
detector.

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
| 3 | Drain the sample queue. Cup-scale samples go to the shot detector; samples of both scales go to the serial stream, the live stream and that scale's weighing detector. A shot that finishes here is copied to a hold slot (without PSRAM it is written here, at once). |
| 4 | Poll the levers and the display, update the machine context, send the display reading to the live stream. |
| 5 | `detector.tick()`: end a shot on the clock when the cup scale has gone quiet. |
| 6 | Decide "quiet": detector IDLE or ARMED, and the brew guard says the pump is not running. |
| 7 | Write held shots if quiet. |
| 8 | Write pending weighings if quiet, newest first. |
| 9 | Scale housekeeping (reconnects). |
| 10 | Network: the live socket always; upload and clock sync only if quiet. |
| 11 | Status LED, serial commands, then a 5 ms delay. |

The machine polls in step 4 come before the decision in step 6 on purpose:
deciding on the previous pass's lever state lets a flash write through just
after a press.

**Quiet** includes ARMED because a cup left on the scale keeps the detector
ARMED most of the day. The brew guard separates "armed and idle" from
"armed and pumping":

- a pump lever held right now counts as pumping;
- while the display is being decoded, its timer decides for a brew;
- while it is not, a 1Cup or 2Cup press counts for 75 s;
- from firmware 0.23.2, with the flow tap on, a flowmeter pulse in the
  last 5 s counts, for at most 10 minutes of unbroken counting;
- a hot-water press always counts for 75 s, because the display runs no
  timer for it.

With all three taps switched off it always says "not running", so rule 2 then
rests on the detector alone. Its known gaps are in
[switches](switches-j2.md).

Flash writes that do not wait for quiet:

- a held shot past its time limit, or pushed out by a third shot (see
  "From shot to database");
- a finished shot on a board without PSRAM;
- the serial commands marked "no check" in the command table, and `reboot`;
- the settings write of `display`, `flow` and `switches` given with
  `force` (from firmware 0.23.1). It skips the guard's 75 s window after
  a lever press and, from 0.23.2, its flowmeter signal, and nothing else:
  it is still refused while pouring or
  settling, while the display shows the shot timer and just after a
  `press`. The window is a guess, and a lever line that chatters would
  renew it for as long as it does (inferred, not seen), so without
  `force` such a tap could not be switched off. A hot-water draw is not
  on the display: `force` during one writes flash with the pump running,
  which is why the refusal says to use it only with the pump seen off;
- saving the scale address the first time a scale is bound.

### Settings

Runtime settings are in NVS, namespace `espl`:

| Key | Meaning |
|---|---|
| `wifi_ssid`, `wifi_pass` | WiFi |
| `endpoint` | base URL of the Go service: plain `http://host:port`, no path and no trailing slash. With `https://` the live stream is off. |
| `yield_mac`, `dose_mac` | which scale has which role |
| `display`, `flow`, `switches` | whether each machine tap is on (all off by default) |

`firmware/include/secrets.h` (copy `secrets.h.example`) supplies WiFi, the
endpoint and optionally the scale addresses. These are only seeds: each is
written to NVS when its key is empty, and after that NVS wins.
The time zone (`TIMEZONE_POSIX`) is the exception: it is compiled in.

The flowmeter glitch filter (`flow filter <us>`) is not saved; it is
2000 µs after every boot.

The current bean and the grind epoch are server state, not device state.
The loaded bag's brew ratio is both: the server sends it on the live
socket and the board saves a copy (`target ratio`, [drive](drive.md), "A
target from a brew ratio").

**A new board needs `format yes` once.** The spool partition is never
formatted automatically, so on a blank board it does not mount, the boot
log says `LittleFS: MOUNT FAILED`, and no shot is kept until it is
formatted.

### Clock

The board starts SNTP once WiFi is up and the detector is quiet. The
servers are fixed in `net.cpp` (`pool.ntp.org`, `time.cloudflare.com`), so
the board needs to reach the internet for a valid clock. A record carries both `millis()` and, when the clock is valid, the
wall-clock time. A record written without a valid clock gets its upload
time as `started_at` on the server, gets no room reading, and takes no
part in the fragment rule.

Without WiFi credentials the network code does nothing: no live stream, no
upload, no clock. Shots still go to the spool.

### Scales

Two Bookoo Themis scales: one under the cup (role *yield*), one for the
ground dose (role *dose*). The system works the same with one: a dose
weighed on the cup scale is attributed like any other.

- The first Bookoo the scanner sees is bound to the yield role and saved.
  Switch on only the cup scale for the first boot, or set the roles with
  `assign`.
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
one per line. The USB port also carries the raw sample stream. **Opening
the UART bridge's port resets the board** (observed); opening the native
USB port does not. A reset loses a shot in progress, any held shot not yet
written and the queued weighings, so use the native port while the machine
is in use.

| Command | Does | Refused when |
|---|---|---|
| `help`, `h` | list the commands | |
| `status`, `s` | scales, detector state, flow, spool count, heap, taps | |
| `net` | WiFi, address, clock, live link, endpoint, stuck upload | |
| `scales` | list the Bookoos in range | |
| `assign <yield\|dose> <mac\|last>` | bind a scale to a role | no check |
| `tare`, `t` | tare the cup scale | |
| `raw`, `r` | toggle the raw sample stream (on by default) | |
| `verbose`, `v` | toggle BLE library log lines | |
| `display [on\|off [force]]` | J5 display tap | pouring or settling, or the pump seen running; from firmware 0.23.1 also for 75 s after a lever press with nothing showing the pump stopped and (0.23.2) for 5 s after a flowmeter pulse, unless `force` |
| `flow [on\|off [force]]` | J4 flowmeter tap | pouring or settling, or the pump seen running; from firmware 0.23.1 also for 75 s after a lever press with nothing showing the pump stopped and (0.23.2) for 5 s after a flowmeter pulse, unless `force` |
| `flow filter [<us>]` | read or set the glitch filter | setting it while pouring or settling |
| `switches [on\|off [force]]` | J2 lever tap | pouring or settling, or the pump seen running; from firmware 0.23.1 also for 75 s after a lever press with nothing showing the pump stopped and (0.23.2) for 5 s after a flowmeter pulse, unless `force` |
| `pins` | print the tap pin levels | |
| `ntc` | print the J3 NTC tap's voltage on GPIO1, in the millivolts the ADC driver reports, whether recording it is on, and the display line after it. It stores nothing itself. Above 3100 mV (a cold boiler) the line says so. It cannot tell a board without the tap, or without the machine's ground on J4 or J5, from a real reading ([PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)). | |
| `ntc on\|off` | record the tap with every shot (format v9): each sample's reading and, when the display tap gave a boiler temperature, the one at the start. Saved, off by default. Switch it on only on a board with the J3 tap fitted: a floating pin reads as a voltage too ([record format](record-format.md#boiler-sensor-ntc_start_mv-ntc_mv)). | pouring, settling or the pump running |
| `press <1cup\|2cup>`, `press status` | one press of a lever through the drive stage, typed by a person at the machine; `status` prints the guard's state ([drive](drive.md#pressing-a-lever-press)). **An agent never sends it.** | a drive fault latched, the display or switch tap off, no display frames, a lever line high, 3 s since the last arm window, `drivetest` running |
| `drivetest 2cup`, `drivetest stop`, `drivetest` | start a 2Cup flush, fire each relay of the 2Cup pair alone, stop the flush: is one of them shorted ([drive](drive.md#testing-the-relays-drivetest)). Typed by a person at the machine. **An agent never sends it.** While it runs every other command is refused. | as `press`, and a shot pouring or settling, or the pump possibly running |
| `target [<g>\|off\|drip <g>\|lag <ms>\|ratio <r>\|ratio off]` | the stop at a target weight on 2Cup ([drive](drive.md#stopping-at-a-target-weight-target)). Saved. | pouring or settling, or the pump possibly running |
| `selftest [n] [hz]` | drive GPIO8 into the flowmeter input and check the count. **Disconnect the machine side of J4 first** ([flowmeter](flowmeter-j4.md)). Blocks for seconds. | `flow` is off, detector not IDLE, or the run would take over 30 s |
| `drive status\|gate\|fire\|direct` | bench timing of the drive circuit ([drive bench](../build/drive-bench.md)) | detector not IDLE, `display` or `flow` on, a tap pin reads high, more than 50 runs |
| `ls`, `dump <file>`, `rm <file>` | list, print, delete spool files | no check |
| `fake` | write a synthetic shot to the spool. It uploads and is stored like a real one; `rm` it first. | no check |
| `set <ssid\|pass\|endpoint> <value>` | write a setting; `reboot` to apply | no check |
| `format`, `format yes` | erase the spool, including quarantined records. Without `yes` it prints what would be lost. | detector not IDLE |
| `reboot [force]` | write held shots, then restart. Does not look at the detector: a shot in progress and any pending weighings are lost. | a held shot could not be written (`force` loses it) |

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
   30 minutes with it ARMED. When a third shot finishes with both slots
   full, the oldest is written at once to make room. A failed write is
   retried every 30 s.
4. Stable scale readings (weighings) wait in a RAM queue of 8 and are
   written when quiet.

The spool is one file per record in `/spool/` on LittleFS, named by kind
(`s-` shot, `w-` weighing), boot id and sequence number. The file system is
never formatted automatically; only `format yes` does that.

### Upload

When quiet and online, the board POSTs one spool file as it is to
`/api/v1/ingest`, with `X-Device-Id` set to its WiFi MAC. It takes the file
whose name sorts first: all shots before all weighings, then by boot id,
then by sequence number. Within one boot that is oldest first; across
boots the order is arbitrary, because the boot id is random. So in a
backlog the shots arrive before the weighings that hold their doses. After a success it
sends the next one at once. After a failure it backs off from 5 s to 60 s.

What the board does with the answer:

| Answer | Board |
|---|---|
| 2xx with the header `X-Espressolog-Ingest` | deletes the record |
| 2xx without that header | keeps it and warns |
| 422 with the header | moves it to `/spool/bad/` and never sends it again |
| anything else | keeps it and retries |

A spool file that is not a record at all (wrong magic, impossible header
length, cut short) is moved to `/spool/bad/` without being sent. `ls`
prints a QUARANTINED count when `/spool/bad/` holds files and says nothing
about it otherwise.

The header exists because a 2xx alone proves nothing: the service answers
any unknown path outside `/api/` with the web UI and status 200, so a wrong endpoint would
otherwise make the board delete its only copy. The service sets the header
on exactly three answers: 201 (stored), 200 (already had it) and 422
(cannot be decoded).

The board never skips ahead. A record the server never accepts blocks
everything behind it. Every 20 failures in a row on the same record the
board prints a line: `STUCK` when the answers point at the record (a 2xx
without the header, or a 4xx other than 408 and 429), "still retrying"
otherwise. `net` shows the same from 5 failures. Someone has to look.

### On the server

The handler first decodes the record (formats v1 to v9,
[record format](record-format.md)). One that cannot
be decoded is answered 422 and stored nowhere. The rest is one transaction:

1. Look up `(device, boot_id, seq)` in `ingest_record`. A record seen
   before is answered 200 and not stored again.
2. For a shot: decide whether it is excluded (reject, fault, cup
   placement), fill in the bean, grind epoch and carried recipe values,
   store the samples, then look for its dose among the weighings (an
   excluded shot takes none, except one whose scale was lost mid-pour)
   and apply the fragment rule. For a weighing: store it, then see whether
   a shot without a dose is waiting for it. Only a weighing of 12 to 24 g
   can become a dose.
3. Store the raw bytes in `ingest_record`.

The rules for step 2 are in [shot detection](shot-detection.md), "Dose
attribution".

A record in a format newer than the server knows, with a valid checksum,
is answered 503 so the board keeps it. Still, **deploy the server before
flashing firmware that changes the record format.**

### Where a shot can still be lost

- The spool is not mounted (a new board before `format yes`).
- Power loss while a shot is held in RAM, before it reaches the spool.
- The spool refuses new records above 90 % full. Two held shots then stay
  in RAM and are retried; a third is lost. Without PSRAM every one is lost.
- A weighing is dropped when the queue of 8 is full or when its spool
  write fails.
- `reboot` during a shot loses that shot, and any `reboot` loses the
  weighings still in the queue.
- Opening the UART bridge's serial port resets the board, with the same
  losses as a `reboot`, and a held shot not yet written.
- `rm`, `format yes` and `reboot force`, by request.

## Server

### Packages

| Package | Job |
|---|---|
| `cmd/espressolog` | flags and wiring |
| `cmd/sample` | `make sample`: a new database of made-up shots, sent through the ingest handler and the API |
| `internal/api` | HTTP routes |
| `internal/live` | WebSocket hub and the live journal |
| `internal/record` | decodes the on-flash record |
| `internal/store` | SQLite: migrations, ingest, recipe and dose attribution, edits and reads; one file per job, listed in the package comment in `store.go` |
| `internal/ambient` | room readings from Home Assistant |
| `internal/web` | the embedded web UI |

Flags: `-addr` (default `:8080`), `-db` (default `espressolog.db`),
`-check-ambient` (test the Home Assistant settings and exit; writes
nothing).

SQLite runs in WAL mode with foreign keys on and a single connection.

### Migrations

`server/migrations/NNN_*.sql`, applied in name order, each in a
transaction. `PRAGMA user_version` counts how many have been applied, by
position in the sorted list, not by the number in the name. There are 17.
**Never change the SQL of a migration that has been applied**: it is
skipped on existing databases without a word. Never delete or rename one,
or add one that sorts before an applied one. Add a new file at the end.
Comments may be edited.

At every start the service also measures the pre-infusion run again from
the stored pulse trains (`preinfusion_run_s`, and `preinfusion_s` where its
source is `'flow'`).

A deploy does not back up the database. Before deploying a version with a
new migration, stop the service and copy the database file, or use
`sqlite3 <file> ".backup <copy>"`. A migration that rewrites or clears
stored values cannot be undone except from the copy: run it on a copy first and compare the
result with what its comments say to expect.

### HTTP API

No authentication. JSON bodies are limited to 64 KiB, and so is a record.
Every route with an `{id}` or a JSON body also answers 400 for a bad id or
bad JSON, and any route can answer 500 on a database error.

| Route | Does | Answers |
|---|---|---|
| `POST /api/v1/ingest` | take one record from the board | 201 stored, 200 duplicate, 422 undecodable (these three carry the ingest header); 413 too large; 503 body not received, or format too new; 500 |
| `GET /api/v1/live` | WebSocket for browsers | |
| `GET /api/v1/live/device` | WebSocket for the board | |
| `GET /api/v1/shots?limit=N` | newest shots from `v_shot`; `limit` 1 to 1000, anything else means 50 | 200 |
| `GET /api/v1/shots/{id}` | one shot and its samples; each sample also carries `boiler_c`, the boiler sensor as an approximate temperature, worked out on the way out ([record format](record-format.md#boiler-sensor-an-approximate-temperature)) | 200, 404 |
| `PATCH /api/v1/shots/{id}` | change user fields | 204, 404; 500 when the body names no known field |
| `DELETE /api/v1/shots/{id}` | delete a shot; the raw record stays | 204, 404 |
| `POST /api/v1/shots/{id}/tasting` | add a tasting | 201; 500 for an unknown shot |
| `GET /api/v1/beans` | all bags | 200 |
| `POST /api/v1/beans` | add a bag (`roaster` and `name` required) | 201, 400 |
| `PATCH /api/v1/beans/{id}` | change a bag | 204, 404; 500 when the body names no known field |
| `POST /api/v1/beans/{id}/load` | mark the bag as the one in the hopper | 204, 404 |
| `GET /healthz` | liveness and a database ping | 200, 500 |
| any other `/api/...` | | 404 |
| everything else | the web UI; unknown paths get `index.html` | 200; 404 when the binary was built without the web UI |

Only user fields can be written through the API. Measured fields have no
route. Writing a dose marks `dose_source = 'manual'`; writing the bean,
brew temperature or pre-infusion marks that value's source as `'user'`
(clearing the bean clears its source).

There are no routes for weighings, grind epochs, equipment or maintenance.
Migration 003 seeds one machine (Ascaso Dream PID), one grinder (Eureka
Mignon Single Dose) and one initial grind epoch; scales are added when
their first record arrives. Other equipment names, and a new grind epoch
after cleaning or changing the burrs, have to be written by hand in SQL.

### Live stream

The board sends one small JSON text frame per event to
`/api/v1/live/device`. The service passes each frame unchanged to every
browser on `/api/v1/live`. A slow browser loses frames; nothing waits. A
frame from the board may be at most 1024 bytes. The one frame the service
sends to the board is its config, `{"ev":"config","ratio_pm":…}`: the
loaded bag's brew ratio in thousandths, 0 for none, on connect and
whenever a bag is loaded or edited.

| Frame | Meaning |
|---|---|
| `{"r":0,"t":…,"w":…,"s":…}` | cup-scale sample: time, weight in mg, detector state |
| `{"r":1,"t":…,"w":…}` | dose-scale sample |
| `{"ev":"shot",…}` | a shot finished: `valid`, `fault`, `placement`, `disturbed` |
| `{"ev":"switch",…}` | a lever press ended: line, duration |
| `{"ev":"machine","mode":…}` | what the machine's display shows |
| `{"ev":"ingested",…}` | from the service: a new record was stored |

The display reading is filtered before it is sent: a mode must hold for
three decoded frames (a blank display for 1.5 s), changes go out at most
every 250 ms, and the current reading is repeated every 5 s. It is for the web UI only and never
part of a record.

**Journal.** The service appends every frame from the board to
`live/YYYY-MM-DD.ndjson` next to the database file, as
`{"ts":…,"f":<frame>}`, about 1 MB a day while the scales are awake. It
is never pruned. When a shot is missing or looks wrong, the `t` and `w` of
the cup-scale frames can be extracted from it and fed to `replay`.

### Room readings from Home Assistant

Optional. A worker fills `ambient_c`, `ambient_rh` and `ambient_source` on
shots that have none yet: every 30 s, ten lookups per pass, newest shots
first. Ingest never waits for it, and an unreachable Home Assistant costs
time, not data. A shot whose lookup fails is retried with its own backoff
(1 minute up to 6 hours) and does not hold up the others.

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
HOST=root@host` builds the web UI and a static Linux binary, copies the
binary and the unit over and restarts the service. `DEPLOY_GOARCH` picks
the architecture (default `amd64`). It needs root on the target and
`npm ci` run once in `web/`. It does not copy the environment file (the
unit reads `/etc/espressolog/env`) or the Caddy configuration, which needs
a Caddy build with the Cloudflare DNS module and its own token.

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

It polls the shot list every 30 s. While the Pull tab is open it also
refreshes at once on an `ingested` frame. Which bag is loaded is server state (`bean.loaded_at`), so every
browser sees the same one. [Overview](../overview.md) shows the screens.

For development, `ESPRESSOLOG_API` tells the Vite dev server where the Go
service is.

## Data model

`server/migrations/001_init.sql` is the base and explains each table. In
short:

| Table or view | Holds | State |
|---|---|---|
| `shot` | one row per shot: measured summary, context, recipe values with their source, machine facts, exclusion | in use |
| `shot_sample` | the curve: time, weight in mg, raw pulses, the boiler sensor in mV (`ntc_mv`, from format v9); `temp_dc` is NULL in every row | in use |
| `shot_pre_pulse` | flowmeter pulses from the lever press to the pour | in use |
| `weighing` | every stable scale reading; one of 12 to 24 g can be attributed to a shot afterwards | in use |
| `ingest_record` | every uploaded record that could be decoded, raw bytes included | in use |
| `tasting` | one row per tasting of a shot | in use |
| `bean` | one row per bag | in use |
| `equipment` | machine, grinder, scales | in use; one machine and one grinder assumed, seeded by migration 003 |
| `grind_epoch` | grind zero points | read; one seeded row, further rows are added by hand |
| `v_shot` | the read view: shot, bean, ratio, times, latest tasting. Does not filter excluded shots. | in use |
| `v_shot_end` | whether a shot ended by lifting the cup | meant for analysis; no script queries it yet |
| `prep_profile`, `maintenance`, `machine_event`, `flowmeter_calibration`, `v_dialin`, `v_burr_load`, `v_shot_thermal` | planned features | not written or read by any code |

Deleting a shot removes its samples, pre-infusion pulses and tastings. Its
raw record stays. Its weighings stay too, detached, and a detached dose
weighing can be taken by a later-arriving shot that started within 4 hours
after it.

## Analysis

`boiler_fit.py` reads its own data file, one heat-up, and gives the
constants the server turns the boiler sensor's millivolts into a
temperature with ([record format](record-format.md#boiler-sensor-an-approximate-temperature)).
The rest of `analysis/` reads the SQLite file (copy it from the server) or, for
`session_warmup.py`, the HTTP API with `--api` (the newest 1000 shots). Nothing there writes to the
database. There is no measured sample database in the repository; `make
sample` in `server/` builds one of made-up shots
([software](../build/software.md)).
