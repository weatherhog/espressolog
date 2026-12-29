# Record format

What the logger board writes for each shot and each weighing, byte by byte,
and what the server makes of every field. The same bytes are the file on
the board's flash and the body of the upload. The code is
`firmware/src/spool.h` (the header struct), `firmware/src/detector.h`
(`sample_t`), `server/internal/record/record.go` (the decoder) and
`server/internal/store/ingest.go` (record to database). The current format
is **v9**, written by firmware 0.23.0 and later.

Two v9 records, a shot and a weighing that between them set every header
field, are in `server/internal/record/testdata/` (`shot-v9-host.bin`,
`weighing-v9-host.bin`). The firmware's host test writes them with the real
`spool.cpp` and must reproduce them byte for byte, and the decoder's tests
must read every field back, so a field that moves in the struct or in the
decoder fails a test. After a deliberate change to what a v9 record holds:
`cd firmware/test/host && make spool_test && ./spool_test --write-golden`,
then update `TestDecodeHostWrittenShotV9` and `TestDecodeHostWrittenWeighingV9`.
A new format version gets a pair of its own; the older pairs stay (the v6
pair, `shot-v6-host.bin` and `weighing-v6-host.bin`, is read by
`TestDecodeHostWrittenShot` and `TestDecodeHostWrittenWeighing`, the v7
pair by `TestDecodeHostWrittenShotV7` and `TestDecodeHostWrittenWeighingV7`,
the v8 pair by `TestDecodeHostWrittenShotV8` and
`TestDecodeHostWrittenWeighingV8`).

How a record gets from the board to the database (the hold, the spool, the
upload and what each HTTP answer does) is in
[architecture](architecture.md), "From shot to database". How the detector
arrives at `stop_ms`, the yields and the flow numbers is in
[shot detection](shot-detection.md).

## Rules

- **Packed binary, never JSON.** A shot is about 3.5 KB; the same data as
  JSON is about 20 KB and slower to write.
- **Raw values, never derived ones** (invariant 3): flowmeter pulses, not
  millilitres; pulse times, not a pre-infusion length; the boiler sensor's
  millivolts, not a temperature. What the server
  derives is listed under "What the server derives" and can be recomputed.
  The header does carry the detector's results (`stop_ms`, the yields, the
  flow numbers), but the raw samples travel with them and
  `detector_version` says which rules produced them, so they can be
  recomputed too.
- **Weights are integer milligrams** on the wire and in
  `shot_sample.weight_mg` (invariant 4). The per-shot summary columns
  (`yield_final_g`, `mean_flow_gps`, `weighing.grams` and the like) are
  REAL grams, converted once at ingest.
- **Every format ever written still decodes** (invariant 6). The server
  reads v1 to v9.
- **"Unknown" is never a value that could be a measurement.** Each field
  has a sentinel for "the machine did not say" (0 for `machine_timer_dl`
  and `pump_line`, where no real value is 0), and the server stores NULL
  for it, except in the four columns listed under "Versions".

## Container

One file per record:

```
header (109 to 160 bytes, by version)
sample_count x sample_t (10 bytes each)       shots only
pre-infusion pulse tail (v4 and later)        shots only, a multiple of 10 bytes
```

A weighing is the same header with `record_type` 2, no samples and no
tail. Everything is little-endian and packed (no padding).

| | |
|---|---|
| File on the board | `/spool/<s or w>-<boot_id, 8 hex digits>-<seq, 4 digits>.bin` |
| Identity | (`X-Device-Id` of the upload, `boot_id`, `seq`). `boot_id` is random per boot, `seq` counts up from 0 within it. The server stores a record once per identity and answers 200 to a repeat. |
| Checksum | CRC-32 (IEEE) over the whole record, header, samples and tail, with the `crc32` field itself set to zero |
| Largest record | 21,160 bytes: 160 + 2048 samples + 256 pulse offsets. The server accepts up to 64 KiB. |
| Typical shot | 350 samples, about 3.5 KB |

The first eight bytes are the same in every version:

| Offset | Field | Type | |
|---|---|---|---|
| 0 | `magic` | uint32 | `0x4C505345`, the bytes `ESPL` |
| 4 | `format_version` | uint8 | 1 to 9 |
| 5 | `record_type` | uint8 | 1 shot, 2 weighing |
| 6 | `header_len` | uint16 | header size in bytes |

The server's decoder checks, in this order, and refuses the record at the
first that fails:

1. at least 6 bytes, and the magic;
2. the version is 1 to 9 (for any other version see "Changing the
   format");
3. the record is at least as long as that version's header;
4. `header_len` is the one that version has;
5. from v4, `pre_pulse_count` is at most 256;
6. the total length is exactly header plus samples plus tail;
7. the CRC.

## Samples

```c
typedef struct __attribute__((packed)) {
  uint16_t t_ms;         // ms since the shot's t = 0
  int32_t  weight_mg;    // signed: tare drift goes negative
  uint16_t inlet_pulses; // flowmeter pulses, cumulative
  int16_t  temp_dc;      // up to v8: decidegrees C; INT16_MIN = no reading
                         // from v9: ntc_mv, millivolts; INT16_MIN = no reading
} sample_t;              // 10 bytes
```

- **`t_ms`** tops out at 65,535, so a curve is at most 65.5 s long. At most
  2048 samples are kept.
- **`inlet_pulses`** counts from pour confirmation, about 300 ms after
  `t = 0`, and saturates at 65,535. The samples before confirmation store
  0: they are replayed from the detector's ring, which holds weights only.
  **A stored value is a measurement only if the header flag `FLOW_TAP` is
  set** (and the format is v2 or later); without it the field holds a
  placeholder 0 and the server stores NULL. Because the count is windowed
  to the shot, a hot-water draw pulled beforehand is not attributed to it.
  The pulses before confirmation are in the pulse tail, below.
- **`temp_dc` is `INT16_MIN` in every sample of every record up to v8**,
  so `shot_sample.temp_dc` is always NULL. The machine's display
  shows its timer, not the boiler, while the pump runs; the one boiler
  temperature a shot has is the header's `boiler_temp_start_dc`.
- **From v9 the same two bytes are `ntc_mv`**: the boiler-sensor tap's
  reading at that sample, in millivolts ("Boiler sensor" below).
  `INT16_MIN` is "no reading". The decoder keeps the two apart: a v9 value
  never reaches `temp_dc`, and an older record has no `ntc_mv`.
- `shot_sample.pressure_cbar` exists in the schema and nothing writes it.

## Header

Offsets are in bytes. The first 95 bytes are the same in every version;
each later version inserted its fields before `grams_mg`, so the last four
fields move.

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | prelude | 8 bytes | above |
| 8 | `boot_id` | uint32 | random per boot |
| 12 | `seq` | uint32 | record number within the boot |
| 16 | `started_at_unix_ms` | uint64 | wall-clock start; 0 if the clock was never set |
| 24 | `started_at_millis` | uint32 | `millis()` at the start; always valid |
| 28 | `tz_offset_min` | int16 | local offset from UTC |
| 30 | `time_valid` | uint8 | 1 if `started_at_unix_ms` can be trusted |
| 31 | `scale_role` | uint8 | 0 cup scale, 1 dose scale; the server ignores it |
| 32 | `scale_mac` | 6 bytes | the scale's BLE address; all zero = unknown |
| 38 | `flags` | uint8 | see "Flags" |
| 39 | `detector_version` | char[8] | e.g. `0a.9`, NUL-padded |
| 47 | `firmware_version` | char[16] | e.g. `0.17.0`, NUL-padded |
| 63 | `stop_ms` | uint32 | shot: the stop, ms after `t = 0` |
| 67 | `yield_at_stop_mg` | int32 | shot |
| 71 | `yield_final_mg` | int32 | shot |
| 75 | `settle_offset_mg` | int32 | shot: final minus at-stop |
| 79 | `peak_flow_mgps` | int32 | shot |
| 83 | `mean_flow_mgps` | int32 | shot |
| 87 | `flow_win_start_ms` | uint32 | shot: the window `mean_flow` covers |
| 91 | `flow_win_end_ms` | uint32 | shot |

Fields added since, with their offset in v9 (v8 is the same without the last one):

| Offset | Field | Type | Since | Unknown is |
|---|---|---|---|---|
| 95 | `boiler_temp_start_dc` | int16 | v2 | `INT16_MIN` |
| 97 | `machine_timer_dl` | uint16 | v2 | 0 |
| 99 | `pump_line` | uint8 | v3 | 0 |
| 100 | `pump_lead_ms` | uint32 | v3 | `0xFFFFFFFF` |
| 104 | `pre_pulse_total` | uint16 | v4 | `0xFFFF` |
| 106 | `pre_pulse_flags` | uint8 | v4 | |
| 107 | `pre_pulse_count` | uint16 | v4 | |
| 109 | `setpoint_dc` | int16 | v5 | `INT16_MIN` |
| 111 | `machine_on_ms` | uint32 | v6 | `0xFFFFFFFF` |
| 115 | `machine_on_flags` | uint8 | v6 | |
| 116 | `pump_idle_ms` | uint32 | v6 | `0xFFFFFFFF` |
| 120 | `target_mg` | int32 | v7 | 0 (off) |
| 124 | `target_lag_ms` | uint16 | v7 | |
| 126 | `target_drip_mg` | uint16 | v7 | |
| 128 | `target_outcome` | uint8 | v7 | 0 |
| 129 | `target_press_ms` | uint32 | v7 | `0xFFFFFFFF` |
| 133 | `target_yield_mg` | int32 | v7 | `INT32_MIN` |
| 137 | `target_source` | uint8 | v8 | 0 (fixed) |
| 138 | `target_ratio_pm` | uint16 | v8 | 0 (none) |
| 140 | `target_dose_mg` | int32 | v8 | `INT32_MIN` |
| 144 | `ntc_start_mv` | int16 | v9 | `INT16_MIN` |

The last four fields, by version:

| Field | Type | v1 | v2 | v3 | v4 | v5 | v6 | v7 | v8 | v9 |
|---|---|---|---|---|---|---|---|---|---|---|
| `grams_mg` (weighing) | int32 | 95 | 99 | 104 | 109 | 111 | 120 | 137 | 144 | 146 |
| `stable_ms` (weighing) | uint32 | 99 | 103 | 108 | 113 | 115 | 124 | 141 | 148 | 150 |
| `sample_count` | uint16 | 103 | 107 | 112 | 117 | 119 | 128 | 145 | 152 | 154 |
| `crc32` | uint32 | 105 | 109 | 114 | 119 | 121 | 130 | 147 | 154 | 156 |
| **header length** | | **109** | **113** | **118** | **123** | **125** | **134** | **151** | **158** | **160** |

`crc32` is the last header field in every version.

`started_at_unix_ms` is worked out when the record is written: the clock
then, minus the `millis()` that have passed since the start. A shot pulled
before the board first got the time but written after it carries a valid
time. With `time_valid` 0 the server uses the time the upload arrived as
`started_at`, and skips the room-climate lookup (`ambient_source =
'no_clock'`); such a shot is also ordered by its arrival time for the
recipe carry and dose attribution.

## Versions

| Format | Firmware | Header | Added |
|---|---|---|---|
| v1 | up to 0.7.0 | 109 | scale-only shots and weighings |
| v2 | 0.8.0 | 113 | `boiler_temp_start_dc`, `machine_timer_dl`, flag `SETPOINT_TOUCHED` |
| v3 | 0.10.0 | 118 | `pump_line`, `pump_lead_ms` |
| v4 | 0.11.0 | 123 | `pre_pulse_total`, `pre_pulse_flags`, `pre_pulse_count`, the pulse tail |
| v5 | 0.12.0 | 125 | `setpoint_dc`, flag `SETPOINT_PENDING` |
| v6 | 0.15.0 | 134 | `machine_on_ms`, `machine_on_flags`, `pump_idle_ms` |
| v7 | 0.21.0 | 151 | `target_mg`, `target_lag_ms`, `target_drip_mg`, `target_outcome`, `target_press_ms`, `target_yield_mg` |
| v8 | 0.22.0 | 158 | `target_source`, `target_ratio_pm`, `target_dose_mg` |
| v9 | 0.23.0 | 160 | `ntc_start_mv`; the samples' `temp_dc` becomes `ntc_mv` |

Three flags arrived without a format change, because the layout did not
move: `FLOW_TAP` (firmware 0.9.0), `PLACEMENT` (0.11.1) and `DISTURBED`
(0.14.0, detector 0a.7).

The decoder fills the fields a version predates with their "unknown"
value, the same one current firmware writes when it has nothing to report.
That makes old and new records alike in the decoded form. **It does not
make them alike in the database**: four columns distinguish "the record
could not say" from "no":

| Column | NULL | 0 |
|---|---|---|
| `setpoint_touched` | v1 record | v2 or later, no edit latched (also with the display tap off) |
| `setpoint_pending` | before v5 | v5 or later, no edit pending |
| `pump_line` | before v3 | v3 or later, no press matched (also with the switch tap off) |
| `disturbed` | detector before 0a.7 | detector 0a.7 or later, not disturbed |

`disturbed` goes by the detector version in the record, not the format
version. `firmware_version` does not separate every binary ever flashed:
some early builds changed behaviour under one version string.

## Flags

Header byte 38. All eight bits are in use.

| Bit | Name | Since | Set when | Server |
|---|---|---|---|---|
| `0x01` | `FAULT` | v1 | detector up to 0a.3: cup removed mid-pour. From 0a.8: the cup scale went quiet mid-pour. Nothing set it in between. | `stopped_by = 'fault'`; excluded |
| `0x02` | `TRUNCATED` | v1 | the shot was force-stopped at 60 s | **not stored**; find these by `stop_ms >= 60000` |
| `0x04` | `REJECT` | v1 | a pour was detected but stayed under 5 g | excluded |
| `0x08` | `SETPOINT_TOUCHED` | v2 | the display showed a setpoint or parameter edit between this shot's pour start and its completion | `setpoint_touched` |
| `0x10` | `FLOW_TAP` | fw 0.9.0 | flowmeter counting was on when the pour began | gates `inlet_pulses` and the pulse tail |
| `0x20` | `PLACEMENT` | fw 0.11.1 | the detector judged the curve a cup set down, not a pour | excluded |
| `0x40` | `SETPOINT_PENDING` | v5 | a brew-temperature edit had begun before this pour and was not confirmed | `setpoint_pending` |
| `0x80` | `DISTURBED` | fw 0.14.0 | something landed on the scale after the shot had substance, or (detector 0a.9) the pump hold prevented an ending | `disturbed` |

- **No bit says the cup was lifted.** The view `v_shot_end` derives it from
  the samples ([shot detection](shot-detection.md), "Views").
- The server reads a bit only from the version that defined it:
  `SETPOINT_TOUCHED` and `FLOW_TAP` from format v2, `PLACEMENT` from v4,
  `SETPOINT_PENDING` from v5, and `DISTURBED` from detector 0a.7 (a
  detector string it cannot parse, such as a test build's, reads as
  unknown). On older records the bit is ignored.
- Firmware 0.11.0 also wrote v4 and never set `PLACEMENT`, so a clear bit
  means "not a placement" only from 0.11.1.
- `SETPOINT_TOUCHED` is cleared when a pour begins. An edit made between
  two shots therefore lands on no record, and a database full of zeros does
  not mean nothing was edited. **Before firmware 0.9.9 every steam cycle
  set it too.** Whether any stored shot carries such a false 1 has not been
  checked.
- What the exclusions and `disturbed` mean for a query is in
  [shot detection](shot-detection.md), "Flags".

## Machine fields

These come from the taps on the machine, not from the scale. Each is
"unknown" when its tap is off, so a column of NULLs can simply mean the tap
was not switched on. Weighing records carry none of them.

| Field | Needs |
|---|---|
| `boiler_temp_start_dc`, `machine_timer_dl`, `setpoint_dc` | display tap |
| `pump_line`, `pump_lead_ms` | switch tap |
| `inlet_pulses` | flow tap |
| `pre_pulse_*`, `pump_idle_ms` | flow tap and switch tap |
| `machine_on_ms` | display tap and switch tap (it is measured to the press) |
| `ntc_start_mv` | NTC tap and display tap (it belongs to a display frame) |
| `ntc_mv` | NTC tap |

### Boiler temperature: `boiler_temp_start_dc`

The last temperature the display showed, as it stood when the pour was
confirmed, in decidegrees (whole degrees times ten), if it was read less
than 60 s earlier. The server stores it as `boiler_temp_start_c`.

**It is not a verified boiler temperature.** At ` 95` the display cannot
be told from the setpoint, and that is where a shot normally starts. A
shot pulled during steam, for seconds after it, or after a setpoint change
can store a value that is not a brew temperature, and a single misread
frame just before the pour is stored as it is. From firmware 0.9.9 a
frame decoded as a blinking setpoint or steam target invalidates the
reading, which shortens those windows and does not close them.
[Display bus](display-bus.md), "What the stored boiler temperature means",
has the evidence.

### Boiler sensor: `ntc_start_mv`, `ntc_mv`

The voltage on the machine's own boiler NTC (J3), read through the
logger's follower
([PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)). It is the
sensor the machine regulates on, so it is a boiler temperature and not the
water at the puck. The voltage **falls** as the boiler heats.

Recording it is a saved setting, `ntc on` or `ntc off`, and off by
default: a board without the tap fitted reads a floating input, and
nothing in a record tells that from a reading. With it off every field
here is "no reading". The firmware reads the tap at most every 50 ms, the
mean of 8 conversions, and with the display tap on only in the gap
between two display frames, because a conversion masks the interrupt that
reads the display bus (how long is not measured). A sample (about every
100 ms) normally has a reading of its own; samples that queued up while
the main loop was blocked, as during the stop press, share the one taken
when they were drained, so the curve can show a short flat step there.
When two samples carry the same millisecond the later weight is kept with
the earlier one's reading.

- **Millivolts, not a temperature.** What a value means in degrees depends
  on the NTC and on what the machine puts on its other side (most likely a
  pull-up, inferred), which are not known well enough to store a
  conversion. It is worked out afterwards, by the server when it serves a
  shot ("Boiler sensor: an approximate temperature" below).
- **Millivolts, not ADC counts**, the one exception to invariant 3. The value is what the ESP32's ADC driver
  reports after applying the calibration burnt into that chip. The count
  is the rawer value, but it can only be turned into a voltage with that
  chip's calibration, which the server does not have. A change of the
  driver's calibration method would shift the values without a trace in
  the record; `firmware_version` is the only marker.
- **Above 3100 mV is beyond the ADC's range**, which is where a cold
  boiler sits: below a display of somewhere between 34 and 54 (measured,
  PCB README; between 34 and 41 in the heat-up of
  `analysis/boiler-heatup-2026-12-23.csv`). Such a value is stored as it is and is not a measurement.
  If any of the 8 conversions is above the range, the largest is stored
  in place of the mean, so a clipped reading shows by its value.
- **`ntc_start_mv`** is the reading taken when the display frame
  `boiler_temp_start_dc` comes from was first seen, so each shot gives one
  pair of display temperature and millivolts, at most one read period and
  one pass of the main loop apart. It is "no reading" when that field is,
  and with the tap off.
- **`ntc_mv`** is the reading at each sample. The samples up to and
  including the one that confirmed the pour (about the first 300 ms) are
  replayed from the detector's ring, which holds weights
  only, and carry `INT16_MIN`. That is unlike `inlet_pulses`, which is 0
  there: a 0 in this field would be stored as 0 mV, a boiler hotter than
  any real one.

### Boiler sensor: an approximate temperature

The server turns `ntc_mv` into degrees when it serves a shot: each sample
of `GET /api/v1/shots/{id}` carries `boiler_c` beside `ntc_mv`, rounded to
0.1 °C. It is stored nowhere, and no view has it: the conversion is
`BoilerCelsius` in `server/internal/store/boiler.go`, and a better
calibration changes only its constants. `boiler_c` is null without a
reading, for a reading above 3100 mV, and for one below 400 mV: that
would be more than about 165 °C, so it is a floating pin (`ntc on` on a
board without the tap) or a glitch, not a boiler. A floating pin that
happens to sit between the two limits is still drawn as a temperature.

The conversion is a model of an NTC against a pull-up, `V = supply × R /
(R + pull-up)` with `R = R25 × exp(β × (1/T − 1/298.15 K))`, with three
constants **fitted** to readings, not taken from parts: supply 3400 mV,
R25 over the pull-up 30.5, β 5020 K. They are not the parts' real values,
only what reproduces the readings: the PCB README's own estimate from
meter readings is an NTC about three times the pull-up and a β near 2600
([PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap), calculated
there on an assumed 5 V rail). Why the two differ so much is unresolved;
the display lagging the sensor during a heat-up would bend a fit this way
(inferred).

What it is fitted to (one heat-up from cold, firmware 0.23.0, the `ntc`
command's reading about every 5 s; `analysis/boiler-heatup-2026-12-23.csv`,
fitted by `analysis/boiler_fit.py`, and a test fails when the script and
the server disagree):

- **11 pairs of the display's temperature and the tap, from a display of
  52 to 88** (2978 mV to 2071 mV). The display rose by 3 to 5 °C between
  two readings there, and how far it lags the sensor is not known, so
  each pair is off by an unknown amount in one direction. The fit leaves
  residuals of up to 48 mV in these pairs, which is 2 °C (calculated).
- **1887 mV as 95 °C**: the mean of 13 readings over 62 s at a setpoint of
  95, from the peak of the first overshoot on (1852 to 1937 mV), a little
  more than one cycle of the heater. This takes the machine to hold its
  own sensor at the setpoint on average (assumed), and one cycle straight
  after a heat-up is not the boiler at rest; leaving the first readings
  out gives 1892 to 1898 mV, a few tenths of a degree (calculated). It is
  the only point above 88, because there the display shows 95 and stops
  following the sensor ([display bus](display-bus.md)).

How far to trust it:

- **A shot's readings are mostly above the last pair**: the three shots
  looked at ran between about 1840 and 2180 mV, start value and samples,
  85 to 96 °C by this conversion (measured, three shots). There the temperature hangs on the
  one assumed point and on the shape of the model. The same fit without
  that point reads 0.9 °C lower at 2200 mV, 2.0 °C at 2000 mV and 3.3 °C
  at 1800 mV (calculated).
- **Differences are better than absolute values, and not exact**: a move
  from 2000 to 1850 mV is 4.8 °C with the point and 3.9 °C without, about
  20 % apart (calculated).
- **A second heat-up agrees**: the PCB README's table (firmware 0.22.1)
  has 2953, 2722, 2348 and 2072 mV at a display of 54, 67, 79 and 88, and
  the conversion gives 54.8, 65.8, 79.8 and 88.9 °C (calculated). It was
  taken the same way, so it shares any lag.
- **The meter readings in the PCB README do not agree**: 2.5 V at a
  display of 70 converts to 74.5 °C and 1.94 V at 85 to 93.2 °C, 4.5 and
  8 °C off (calculated). That README already calls the gap between its
  meter readings and its `ntc` table unresolved, and it stays so.
- Below about 57 °C (above 2900 mV) the ADC is near its ceiling and the
  value is rougher still. The data file's readings are the `ntc`
  command's, the mean of 16 conversions; a shot stores the mean of 8, or
  the largest when one is above the range, which differs only up there.

So: read the absolute value as approximate, to a few degrees
(unresolved), and compare shots with each other. A slower heat-up, or a
reference thermometer on the boiler, would tighten it.

### Shot timer: `machine_timer_dl`

The machine's own timer for this shot's pump run, in tenths of a second.
The server stores it as `machine_timer_s`, NULL when 0. It does not say
which lever ran, and the display runs no timer during a hot-water draw.
From firmware 0.16.1 it is this shot's run or 0, with two rare exceptions;
earlier records can hold another run's value. The rules and their limits
are in [display bus](display-bus.md), "What the firmware stores as the
shot timer". The web UI checks the value against the press-to-stop time
before showing it (`web/src/shotTime.js`).

### Lever press: `pump_line`, `pump_lead_ms`

`pump_line` is the lever direction that started the pump: 1 = 1Cup,
2 = 2Cup, 3 = hot water, 0 = not known. Steam is never recorded.
`pump_lead_ms` is the time from that press to `t = 0`.

The board remembers the last four presses. A press can start or stop the
pump and the board cannot tell which, so when a pour begins it takes the
latest press at or before `t = 0`, within 60 s. If none was found it looks
once more when the shot completes.

The server stores the pair only if `pump_line` is 1 to 3 and the lead is at
most 60 s: `first_drip_ms` is the lead, and `switch_direction` is `'up'`
for 1Cup or `'down'` for 2Cup (NULL for hot water). `shot.pump_line` keeps
the raw byte.

Known limits:

- A start press the poller missed is replaced by an earlier press within
  60 s, such as the stop of a flush: the wrong lever and too long a lead.
- After a manual stop and restart before the first drip, the restart is
  the press that counts.
- `t = 0` is stamped when the scale sample arrives over BLE, so the lead
  includes a link delay of roughly 100 to 200 ms that is not measured.

### Pulses before the pour: `pre_pulse_*` and the tail

Every counted flowmeter pulse from the lever press to pour confirmation,
as milliseconds after the press. Together with `inlet_pulses`, which
starts at confirmation, this covers the pump run from press to stop:
`pre_pulse_total` plus the last sample's `inlet_pulses` is every pulse.

| Field | |
|---|---|
| `pre_pulse_total` | pulses in the window; saturates at `0xFFFE`; `0xFFFF` = not captured |
| `pre_pulse_count` | offsets stored in the tail: the oldest, at most 256 |
| `pre_pulse_flags` bit 0, `COMPLETE` | no pulse in the window was lost |

The tail follows the samples: `pre_pulse_count` uint16 offsets, oldest
first, then `0xFFFF` padding up to a multiple of five entries (10 bytes),
so every record still ends on a 10-byte boundary after its header. Its
length is `(count + 4) / 5 * 10` bytes. An offset of `0xFFFF` is also a
legal saturated value (the window is clamped to 65,535 ms), and the server
reads by count and never looks at the padding.

The offsets live in a tail, not the header, because a fixed array in the
header would push every weighing record out of LittleFS's inline storage.

`COMPLETE` is clear when the board cannot vouch for the window: the
512-entry pulse log (about 22 s of pumping) had already overwritten its
start, or the log has a gap in the window or within 2 s after it (the
interrupt ring overflowed, or `flow on` or `selftest` cleared the log). A
press that was only matched when the shot completed is captured then, and
by that time the log has usually overwritten the window.

The server stores the train only for a record that has the `FLOW_TAP`
flag, a total other than `0xFFFF`, a count of at most 256 and no more than
the total. Then `shot.pre_pulse_total` and `pre_pulse_complete` are set
and the offsets go to `shot_pre_pulse`, raw. In every other case
`pre_pulse_total` is NULL, which is not the same as 0.

**Records from firmware 0.9.0 to 0.10.x (v2, v3) have no pulses before
confirmation, for good.** The board did not write them.

### Brew setpoint: `setpoint_dc`, `SETPOINT_PENDING`

The brew temperature last dialled in on the front panel, in decidegrees,
as it stood when the pour began. An edit made during a shot applies to the
next one.

The board takes a setpoint only from the display's edit blink: the same
value, between 80 and 130 °C, shown and blanked twice in a row. Steam's
`165` and the `95` it cools to blink more slowly and are never taken. The
value is kept across shots and forgotten on a reboot and whenever the
`display` command is given. It is not written into a record while the
display is not decoding. After a reboot the setpoint is unknown until the
next edit.

An edit is **pending** when two blinks in a row differ from the remembered
value and from each other, or when the pump's timer (two timer frames in a
row) cuts off a blinking value that differs from the remembered one. The
timer rule judges the value that last blinked, or the one shown if none
has blinked yet, because the display can show a different number for about
0.6 s after an edit confirms. The
remembered setpoint is then dropped and the next shot gets the
`SETPOINT_PENDING` flag instead of a value. A confirmed edit clears it.

The server stores a setpoint as `brew_temp_c` with `brew_temp_source =
'display'`. On a pending shot it stores no brew temperature and carries
none across it.

Known limits:

- A single different blink ended by an ordinary temperature frame is
  ignored, because a misread looks the same.
- A lever pressed before the new value has shown as a setpoint once
  (about 1 s after the last button press; an edit's first two blinks
  decode as plain temperature) gets the old value, stored as `'display'`, on
  that shot and on later ones until the next edit. The same happens when
  the lever is pressed while a re-edit's first new value shows, or when one
  misdecoded frame falls between the pump's first two timer frames. The
  button bits the bus also carries would settle both; the firmware does
  not use them.
- Pending survives a `display` command and not a reboot.
- An edit made while J5 was unplugged, with `display` left on, is not
  seen. Forgetting the setpoint on a quiet bus is not an option: the bus
  is quiet at every machine power-off.

### Machine on-time and pump idle: `machine_on_ms`, `pump_idle_ms`

Both are measured to this shot's lever press. They exist to answer whether
the first shot of a session differs because the machine is not warm
([shot detection](shot-detection.md), "The first shot of a session is
slower").

**`machine_on_ms`** is the time from the machine's first display frame to
the press. The display bus is silent while the machine is off. After
power-on it carries a set-up burst for about 1.1 s, which the decoder does
not count as frames, then nothing until the first counted frame at about
4.1 s. A running machine sends a frame every 34 to 41 ms:

- The first frame the board sees, after at least 0.5 s of watched silence,
  is a power-up. If frames were there sooner, the machine was already
  running: the value is a lower bound and `machine_on_flags` bit 0 says so.
- A frame after more than 10 s of watched silence is a power cycle and
  restarts the count.

Silence counts only while capture was whole: from the moment the tap was
enabled, or from the drain that emptied the edge ring after it last
overflowed. A drop during the set-up burst therefore does not hide the
silence after it, and a frame drained from a full ring is not taken for
the first. The boot log prints the silence the board judged.

The value is stored raw: **add about 4.1 s** (±0.1 s for a power-up seen
as the first frame) for the time the machine had been powered before its
first counted frame. Values from firmware 0.15.0 and 0.15.1 are on the
same footing. It is unknown without the display
tap, without a matched press, or when the bus was not seen within 10 s of
the first drip. The server stores `machine_on_s` and
`machine_on_lower_bound`.

**`pump_idle_ms`** is the time from the last counted flowmeter pulse before
the press to the press. The server stores it as `s_since_flush`, which
despite the name is the time since *any* pump run: a shot, a flush, a
hot-water draw, or noise that got past the glitch filter. Whether steam
runs the pump, and so counts, is not established. It is unknown with the
flow tap off, with no earlier pulse logged, after a gap in the pulse log
(`flow on`, `selftest`, a ring overflow), and under 1 s (a stalled loop
across the press can put the run's own first pulses before it).

Known limits:

- Firmware 0.15.0 flagged a power-up as a lower bound when board and
  machine share one switched socket. 0.15.1 and later do not.
- A running bus that drops frames for 0.5 s just as watching begins reads
  as a power-up. Such dropouts happen and their cause is not known. They
  can last seconds, which is why a power cycle needs 10 s of witnessed
  silence (`MACHINE_OFF_GAP_MS`).
- J5 plugged into a running machine for the first time, 0.5 s or more
  after watching began, reads as a power-up at that moment. Unplugged and
  plugged back without a `display` command, it is not seen at all within
  10 s, and reads as a power-on after that.
- An off period the board did not watch for a full 10 s, for instance
  across a long upload, keeps the older on-time. A stalled loop across a
  power cycle shortens the on-time, unflagged.
- Under the lever-press limits above, both fields describe the press that
  was matched. After a manual stop and restart the idle time is the
  pre-infusion pause.

### Stop at a target weight: `target_*`

What `target` was set to for this shot and what its watch did
([drive](drive.md), "Stopping at a target weight"). The settings are the
ones at the start of the pour; `target` refuses a change while a pour is
under way. With `target_mg` 0 the target was off and the other five say
nothing.

`target_outcome` is what the watch ended with. The numbers are on the
wire, so firmware only ever appends to the list:

| Code | Outcome | The shot was stopped by |
|---|---|---|
| 0 | `none`: a target was set and the pour ended before the watch decided. Most often the pump stopped before the yield reached the threshold (a 1Cup shot, a short program); also a lift, the detector ending it, a lost scale | the machine or a person |
| 1 | `pressed`: the stop press went through, the 2Cup line read high | the logger (inferred: a press that lands just after the machine stopped by itself reads the same, and starts a new cycle; seen on two shots: so does a press the machine ignores, [drive](drive.md#drivetest-on-the-machine)) |
| 2 | `not_seen`: pressed, the lever line never read high | not known |
| 3 | `fault`: the stop press faulted | not known |
| 4 | `refused`: the stop press was refused and nothing was driven | the machine or a person |
| 5 | `hand`: a person pressed a lever during the pour | a person |
| 6 | `not_pinned`: the pour was not this run's 2Cup press | the machine or a person |
| 7 | `late`: the crossing was not caught in time | the machine or a person |
| 8 | `pump_stopped`: the pump was not running on both signals | the machine or a person |
| 9 | `passed`: well past the target with no stop decided | the machine or a person |

A `refused` with a lever line held high is `refused` here; the serial
log and the live event tell it apart (`refused_line_high`).

`target_yield_mg` is the cup's yield on the sample the watch decided on,
`INT32_MIN` with no decision. `target_press_ms` is when the stop press
drove the relay, in ms after t = 0 (the time base of the samples and
`stop_ms`), `0xFFFFFFFF` when it did not, a refused press included. A weighing carries `target_mg` 0 and the two
sentinels.

Where `target_mg` came from (v8; [drive](drive.md), "A target from a brew
ratio"). `target_ratio_pm` is the brew ratio saved on the board at the
start of the pour, in thousandths (2000 = 1:2), 0 for none.
`target_dose_mg` is the dose-scale weighing the target was computed from,
or would have been had the product passed the range check; `INT32_MIN`
when no dose was weighed recently. With `target_mg` 0 all three say
nothing (0, 0, `INT32_MIN`), and so does a weighing.

| Code | `target_source` | `target_mg` is |
|---|---|---|
| 0 | `fixed`: no ratio saved | the fixed `target` |
| 1 | `ratio` | `target_dose_mg` x `target_ratio_pm` / 1000, rounded to the mg |
| 2 | `fallback_no_dose`: a ratio saved, no dose of 12 to 24 g on the dose scale in the 10 min before t = 0 | the fixed `target` |
| 3 | `fallback_range`: the product fell outside 25 to 42 g | the fixed `target` |

The numbers are on the wire: firmware only appends.

## Weighings

A weighing record uses `grams_mg` (the stable weight) and `stable_ms` (how
long it had been stable), plus the common fields up to `firmware_version`.
The server stores `weighing.grams`, `stable_ms` and `observed_at`; which
shot a weighing belongs to is decided afterwards
([shot detection](shot-detection.md), "Dose attribution").

Its shot and machine fields are not meaningful and the server ignores
them. A second reader should do the same: `boiler_temp_start_dc`, for one,
is 0 in a weighing, not `INT16_MIN`.

## What the server stores

NULL means "the record did not say", never 0, except in the four columns
listed under "Versions".

| Record | Database | Conversion |
|---|---|---|
| `started_at_unix_ms`, `time_valid` | `shot.started_at`, `ingest_record.time_valid` | RFC 3339 UTC; arrival time if not valid |
| `tz_offset_min` | `shot.tz_offset_min` | as is |
| `scale_mac` | `shot.scale_id` | looked up in `equipment.ble_address`, added if new; NULL if all zero |
| `stop_ms`, `flow_win_*_ms` | same names | as is |
| `yield_at_stop_mg`, `yield_final_mg`, `settle_offset_mg` | `yield_at_stop_g`, `yield_final_g`, `settle_offset_g` | / 1000 |
| `peak_flow_mgps`, `mean_flow_mgps` | `peak_flow_gps`, `mean_flow_gps` | / 1000 |
| flags `FAULT`, `REJECT`, `PLACEMENT` | `stopped_by`, `excluded`, `exclude_reason` | |
| flag `TRUNCATED` | none | |
| `boiler_temp_start_dc` | `boiler_temp_start_c` | whole degrees |
| `machine_timer_dl` | `machine_timer_s` | / 10; NULL if 0 |
| `pump_line`, `pump_lead_ms` | `pump_line`, `switch_direction`, `first_drip_ms` | |
| `pre_pulse_*`, tail | `pre_pulse_total`, `pre_pulse_complete`, `shot_pre_pulse` | raw |
| `setpoint_dc` | `brew_temp_c`, `brew_temp_source = 'display'` | / 10 |
| `machine_on_ms`, `machine_on_flags` | `machine_on_s`, `machine_on_lower_bound` | / 1000 |
| `pump_idle_ms` | `s_since_flush` | / 1000 |
| `target_outcome` | `target_outcome`; `stopped_by = 'auto_weight'` on `pressed` (a `FAULT` flag keeps `'fault'`) | its name; `'off'` with `target_mg` 0; `'unknown'` for a code this server does not know; NULL before v7 |
| `target_mg`, `target_lag_ms`, `target_drip_mg` | `target_g`, `target_lag_ms`, `target_drip_g` | / 1000, as is, / 1000; NULL when off |
| `target_yield_mg`, `target_press_ms` | `target_decision_g`, `target_press_ms` | / 1000, as is; NULL on the sentinel |
| `target_source` | `target_source` | its name; `'unknown'` for a code this server does not know; NULL before v8 or with the target off |
| `target_ratio_pm`, `target_dose_mg` | `target_ratio`, `target_dose_g` | / 1000; NULL on 0 / the sentinel, before v8 or with the target off |
| `detector_version`, `firmware_version` | same names | |
| `ntc_start_mv` | `ntc_start_mv` | as is; NULL on the sentinel and before v9 |
| samples | `shot_sample` | `inlet_pulses` NULL without `FLOW_TAP`; `temp_dc` NULL; `ntc_mv` as is, NULL on the sentinel and before v9 |
| `grams_mg`, `stable_ms` | `weighing.grams`, `weighing.stable_ms` | / 1000, as is |
| the whole record | `ingest_record.raw` | byte for byte |

`ingest_record.raw` keeps every record as it arrived. Nothing reads it
back yet: there is no tool or endpoint that re-parses stored records.

## What the server derives

Besides the two below, each sample's `boiler_c`: the boiler sensor as an
approximate temperature, worked out when a shot is served and not stored
("Boiler sensor: an approximate temperature" above).

### Pre-infusion from the pulse train

With `Pr` set, the machine runs the pump for that many seconds, pauses,
then runs again. The flowmeter shows this as a dense run of pulses (about
25 per second), a few slowing pulses as the turbine coasts, silence, then
the resume. The server measures the first run
(`server/internal/store/preinfusion.go`):

- `preinfusion_run_s`: the length of the dense run, to 0.1 s.
- `preinfusion_s`: the whole-second `Pr` that run corresponds to, 0 to 5,
  with `preinfusion_source = 'flow'`.

It measures only a shot started by lever A with a complete, stored pulse
train, and only three shapes:

1. a gap of at least 1 s among the stored pulses: the run before it, with
   the coasting tail (gaps over 150 ms) stripped;
2. the first drip fell inside the pause: no gap is stored, the whole
   train is stored, and the dense run, coasting tail stripped, ends at
   least 1 s before pour confirmation (first drip plus 300 ms);
3. the whole train is stored and is one unbroken run (no gap over 150 ms)
   of at least 6 s: a measured 0, the pump ran straight through.

Anything else is not measured, and neither is a run of a single pulse or
of less than 0.5 s. A run that matches no `Pr` leaves `preinfusion_s`
empty on that shot only, so the next shot carries the earlier value across
it.

**The thresholds come from one shot** (shot 179, `Pr` = 5 s, measured
5.1 s). They are the first thing to revisit if a measurement disagrees
with the setting. The server re-measures every stored train each time it
starts, so a threshold change reaches the archive. It never overwrites a
value a person typed or cleared.

### Carried recipe values

At ingest the server fills in what the record cannot know, from the bean
table and from earlier shots, bounded by the shot's own `started_at` so that a backlog uploaded
late is not stamped with today's values:

| Column | Carried from |
|---|---|
| `bean_id` | the bag loaded at that time |
| `grind_dial` | the last shot in the same grind epoch (invariant 5) |
| `brew_temp_c`, `preinfusion_s` | the most recent earlier shot that has a value, at most 14 days back |

`brew_temp_source` and `preinfusion_source` say where a value came from:
`'display'` or `'flow'` (measured, above), `'carried'`, or `'user'` (typed
in the web UI, or cleared there: an empty value with `'user'` is a
deliberate blank and is not refilled). A measured value outranks a carried
one. Rows older than migration 012 have no source, except where the
re-measurement at server start has since given one `'flow'`.

The carry stops at an edit:

- A shot with `setpoint_touched` gets no carried brew temperature or
  pre-infusion, and later shots carry only from it onward. Its own
  measured values predate the edit, so its `'display'` or `'flow'` value
  is not carried on; a value a person typed on it is.
- A shot with `setpoint_pending` stops the brew-temperature carry the same
  way. Pre-infusion is not affected.

Known limits:

- A shot pulled after an edit but uploaded before the edit's own record
  carries the pre-edit value, and later shots inherit it. Records upload
  in file-name order, not time order, so this can happen after a reboot.
- The 14-day bound measures the gap between consecutive shots, because
  each carried value is written into its row. For daily use it never
  fires.
- A re-measured pre-infusion run does not reach shots that already carried
  the old value.

## Changing the format

- A layout change needs a new `format_version`, a decoder for it in
  `server/internal/record`, and every older version still decoding.
- In `record.go` that is, in this order: copy today's `Header` to a
  struct for the current version and map from it in that version's decode
  function, as the older versions do; then change `Header`, and add the
  new version's header length and decode function to `formats`. Skip the
  first step and the current version's records still decode without an
  error, with their last header fields taken from their samples.
- `TestDecodeIsUnchanged` compares what `Decode` returns, for every
  version and for each way of turning a record down that it lists, with
  `testdata/decode-golden.txt`. After a deliberate change, regenerate the
  file from `server/` with
  `go test ./internal/record -run TestDecodeIsUnchanged -update` and read
  its diff. A new version adds its own section and its new fields, at
  "unknown", to every older version's section. Its own number leaves the
  list of unknown versions in `characterise_test.go`, and the "newer"
  cases move up to the next number; their answers must stay what they
  were.
- **Deploy the server before flashing firmware that writes a new format.**
  A server that does not know the version answers 503 if the record looks
  intact, and the board keeps the record and retries. Intact means:
  version 10 to 16, `header_len` at least 109 and no longer than the
  record, the rest a multiple of 10 bytes, and a CRC that verifies with
  the header's last four bytes taken as `crc32`. Anything else is treated
  as corruption and answered 422, which the board quarantines: otherwise
  one flipped bit in a version byte would block the upload queue for ever.
  A server older than this rule answers 422 to every unknown version.
- For that check to work, a future format must keep the eight-byte
  prelude, `crc32` as the last four bytes of the header, and a body after
  the header that is a multiple of 10 bytes.
- All eight flag bits are taken. A new flag is a layout change.
- A new field or flag must read as "unknown" on records written before it
  existed: gate it on the format or detector version, in the decoder or at
  ingest.
- The pulse tail holds at most 256 offsets on both sides
  (`PRE_PULSES_MAX` in the firmware, `PrePulsesMax` on the server); a
  longer tail would be refused.

## Known limits

- **The decoder does not check `record_type`.** A value other than 1 or 2
  is refused at storage with a 500, which the board retries for ever, and
  since the board never skips a record it blocks every record behind it.
  No firmware writes one.
- The serial `dump` command prints v9 records only. An older file on the
  board is intact and uploads; `dump` refuses it instead of misreading it.
- Nothing in a record says its flow count is bad. The dropped-edge and
  glitch counters are serial output only; `COMPLETE` covers the pulses
  before the pour and nothing after.
- The over-pressure valve setting changes what the flow numbers mean and
  no field records it ([flowmeter](flowmeter-j4.md)).
- File names sort correctly only up to `seq` 9999 within one boot.
- The v1 path of the current decoder is exercised by test fixtures only.
  The real v1 records were ingested by the server that predates it.
