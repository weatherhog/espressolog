# Shot detection and dose attribution

How the logger board turns a stream of scale readings into shot records,
how the server finds each shot's dose, and what the stored numbers mean.
The code is `firmware/src/detector.{h,cpp}` (detector `0a.9`, firmware
0.17.0 onward) and `server/internal/store/` (`ingest.go`, `dose.go`). Where the
pieces sit in the system is in [architecture](architecture.md); the bytes of a record and
the machine-sourced fields are in [record format](record-format.md).

The detector works on the cup scale alone. The machine taps add to it
(which lever started the pump, the machine's own timer) but it runs without
them.

## Inputs

- Cup-scale samples at about 10 Hz, each stamped with `millis()` when it
  arrives over BLE. The interval is never assumed to be even.
- The flowmeter's pulse count. Each sample stores the pulses counted since
  the pour was confirmed, about 300 ms after `t = 0`; the backdated samples
  before that store 0 ([flowmeter](flowmeter-j4.md)).
- From detector 0a.9: the state of the machine's shot timer, read from the
  display bus (see "Pump hold").

Everything is integer: milligrams, milliseconds, mg/s.

## Constants

All in `detector.h`.

| Constant | Value | Used for |
|---|---|---|
| `ARM_BAND_MG`, `ARM_HOLD_MS` | 0.5 g, 1 s | arming: flat within the band for this long |
| `POUR_FLOW_MGPS`, `POUR_HOLD_MS` | 0.3 g/s, 300 ms | pour start |
| `FLOW_WINDOW_MS` | 700 ms | flow rate window |
| `PLACEMENT_STEP_MG` | 5 g | a single-sample step this large is an object, not coffee |
| `STOP_DELTA_MG`, `STOP_WINDOW_MS` | 0.3 g, 2 s | flat stop |
| `ABORT_FLAT_MS` | 8 s | giving up on a pour that never reached 5 g |
| `SETTLE_MS` | 5 s | settling after the stop |
| `REJECT_MIN_MG` | 5 g | below this it is not a shot |
| `LIFT_DROP_MG`, `LIFT_HOLD_MS` | 5 g, 2 s | cup lifted |
| `MAX_SHOT_MS` | 60 s | forced stop |
| `DRIP_STEP_MG` | 0.5 g | how far above the peak a reading may be and still count as drips |
| `MAX_POUR_MGPS` | 10 g/s | faster than any pour |
| `PLACEMENT_RISE_MG`, `PLACEMENT_RISE_MS` | 20 g, 1 s | a cup set down |
| `PARKED_FLOW_MGPS`, `PARKED_HOLD_MS` | 0.05 g/s, 2 s | re-baselining while armed |
| `SCALE_QUIET_MS` | 3 s | the scale has gone silent |
| `PUMP_LEAD_MIN_MS`, `PUMP_GAP_MS`, `PUMP_READ_PAST_MS`, `PUMP_NEW_RUN_MS`, `PUMP_COUNTING_MS` | 1 s, 1.5 s, 1 s, 1 s, 0.5 s | pump hold |

`SCALE_QUIET_MS` must equal the scale manager's `STALE_MS` (a
`static_assert` checks it). A shorter value ends normal shots on an
ordinary BLE gap.

`SETTLE_MS` stays at 5 s. A shorter settle would make `yield_final_g`
tighter but would change what the field means across the archive. Changing
it needs a new detector version.

## States

`IDLE`, `ARMED`, `POURING`, `SETTLING`. A finished shot goes back to IDLE.

### Arming

From IDLE, when every reading of the last second lies within 0.5 g of the
current one, the detector arms and takes the mean of that second as the
**baseline**. The curve is recorded relative to the baseline.

The band is about flatness, not about zero. A cup of any weight arms, tared
or not. A tare is just a baseline the scale applied for you.

While ARMED:

- a single-sample step over 5 g either way is a cup being moved: back to
  IDLE, and it arms again a second later on the new weight;
- a slow rise is first drips: stay armed on the same baseline;
- a weight sitting flat more than 0.5 g away from the baseline for 2 s
  becomes the new baseline.

### Pour start

Flow above 0.3 g/s held for 300 ms starts a pour. `t = 0` is put back to
the moment the flow crossed the threshold, and the samples since then are
copied into the record.

- A pour can start from IDLE as well. The baseline is then the weight
  about one second before the crossing, but never from before the cup
  landed, so the cup's own weight does not become yield.
- No pour starts within 900 ms of a single-sample step over 5 g. A landing
  cup would otherwise read as a pour of hundreds of g/s.
- While the pour has less than 5 g, a single-sample step over 5 g either
  way shifts the baseline by the step. This covers a tare or a nudge during
  pre-infusion. Drips from before the tare stay in the yield, so the logged
  yield can be a gram or two above what the scale displays.

### Limits of a record

A record holds up to 2048 samples. Sample time is 16 bits, so samples
later than 65.5 s after `t = 0` are not stored; the final weight is still
tracked. Two samples in the same millisecond keep the later reading.

## How a shot ends

| Ending | When | `stop_ms` | `yield_at_stop` | `yield_final` |
|---|---|---|---|---|
| Flat stop, then a full settle | net change under 0.3 g over 2 s, once the shot has 5 g | where the 2 s window **opened** | the weight at that instant | the last weight after settling (the frozen peak if something landed, see "Flags") |
| Forced stop, then a full settle | 60 s after `t = 0` | the sample that hit the limit | the weight at that instant | the last weight after settling |
| Cup lifted during the pour | weight more than 5 g under the peak for 2 s | the last sample before the drop (under the pump hold: before the hold let go, see its known gap) | the peak | the peak |
| Cup lifted while settling | same test, during settling | as stored by the stop | as stored by the stop | the peak |
| Abort under 5 g | flat for 8 s and never reached 5 g | 0 | 0 | the peak |
| Scale went quiet | no sample for 3 s, see below | depends | depends | depends |

<!-- fact:stop-ms-backdating backdated STOP_WINDOW_MS -->
<!-- fact:stop-ms-row-mapping where the 2 s window opened | the weight at that instant;;the sample that hit the limit | the weight at that instant;;the last sample before the drop;;| the peak | the peak |;;as stored by the stop | as stored by the stop | the peak -->
On a flat stop `stop_ms` is backdated `STOP_WINDOW_MS`: the plateau began
when the window opened, and that is the stop. The other endings do not
backdate, so a query cannot subtract 2 s across the board.

**Settling.** After a stop the detector keeps sampling for 5 s past the
sample that confirmed it. On a flat stop that is at least 7 s after
`stop_ms`.
`settle_offset = yield_final - yield_at_stop`.

While settling after a flat stop, the peak follows a reading only when it
is less than 0.5 g above the peak. That keeps the press of a hand gripping
the cup out of the yield when the shot then ends by a lift. A full settle
reads the last weight, whatever the peak did.

**Lift.** A shorter dip than 2 s is a bump and is ignored. The samples of
the drop are cut off the curve. Lifting the cup after a pour is normal and
not a fault.

A lift while settling keeps the stop. Its `settle_offset` is the drips the
peak followed before the lift. It is not a lower bound on a full settle:
jitter and the start of a grip can read a few tenths high, and it covers
only the time settled. After a forced stop it is 0.

**Forced stop.** It waits while a drop is pending, so a lift across the
60 s mark ends as a lift and not as a stop taken mid-dip.

**Abort under 5 g.** This is the one ending that sets no `stop_ms`, no
`yield_at_stop` and no mean flow (`peak_flow_gps` is set). It is stored as
a reject and reads `total_s = 0.0` in `v_shot`. Other
rejects (a lift under 5 g, a stop whose final yield is under 5 g) do have a
`stop_ms`.

**Quiet scale.** `loop()` calls `tick()` on every pass. Once the cup scale
has sent nothing for 3 s:

- settling with a lift pending past its 2 s: ends as a lift;
- settling past its window: ends normally on the last weight (the frozen
  peak if something landed);
- pouring, 65 s after `t = 0` (when a forced stop would have settled):
  under 5 g it is a reject, otherwise it is stored at the peak as a
  **fault**, "yield scale lost mid-pour".

Without this, a scale switched off with the cup, or one whose battery died,
held the shot open and blocked every later write. The second before a scale
vanishes cannot tell jitter, drips, a lift and a reconnect apart, so a
scale-lost pour is not classified further. If the shot was good, un-exclude
it by hand.

No field says "ended by a lift". The view `v_shot_end` derives it, see
"Views".

## Pump hold

From detector 0a.9. While the machine's shot timer is counting, a pour is
**held**: no flat stop, no abort under 5 g, and no lift as long as the
weight is at least half its peak.

Why: about 8 s into some brews the cup weight jumps 12 to 16 g and then
sinks a few grams. The sink used to read as a stop or a lift, and the real
pour became a second record. What the jump is (a hand, the cup shifting, a
gush) is not known. It falls about where the pump resumes after a 5 s
pre-infusion pause, which is an inference, not a finding.

`main.cpp` hands the detector the timer's state on every pass
(`pump_run.h`): the run's start, its last rise and the last decoded display
frame. Each sample is judged against its own time.

- **A pour is held only if its flow crossing came at least 1 s after the
  run started.** The lever press can jolt the scale; that knock crosses as
  the run starts and must end as before, or its few grams land in the
  shot.
- The timer counts as running until 1.5 s after its last rise, and beyond
  that until 1 s of display frames from after it have been decoded without
  a rise. A stalled `loop()` or dropped frames therefore do not read as
  pump-off, up to 2 s.
- The display timer counts straight through the pre-infusion pause, so a
  held pour stays held across it. "Pump" in this section means the timer's
  run.

The hold lets go for the rest of that pour when:

- the timer stops;
- another run starts counting (a flush);
- the display has been silent, or `loop()` stalled, for over 2 s;
- 60 s have passed since `t = 0`;
- the curve rises like a cup being set down.

The ordinary rules then apply to what has accumulated. A cup taken off,
swapped or tared drops below half the peak and ends the shot as a lift,
after the usual 2 s.

Consequences:

- **An ordinary shot's flat stop is stored up to about 0.7 s after
  pump-off**, because the hold lets go about 2.5 s after the last rise.
- **A hold that prevented an ending sets `disturbed`**, when the timer was
  visibly counting at that sample. The merged shot keeps the jump and the
  sink in its curve and has `t = 0` at the jump, so its `mean_flow_gps`
  (about half the pour's) and `first_drip_ms` are not the pour's. A choked
  shot that sits flat while the pump runs is flagged too. An ending
  prevented inside a display frame gap, or in the 1.5 s after the last
  rise, is not flagged.
- **Known gap:** a drop that is still there when the hold lets go ends the
  shot as a lift, with the peak (jump included) as the yield, and a
  `stop_ms` about 2.6 s after pump-off. The web UI accepts the machine
  timer only within 3 s of the press-to-stop time (`web/src/shotTime.js`),
  so on such a shot it can reject the right timer.

Without a usable display reading (tap off, display silent, a hot-water
draw, the `replay` tool) the detector behaves as 0a.8, and such a shot can
still split in two.

## Flags

| Flag | Set when | Server |
|---|---|---|
| reject | not valid and not a fault: final yield under 5 g | excluded, `reject: under 5 g` |
| placement | the curve rose more than 20 g above its **earlier peak** within 1 s | excluded, `cup placement: …` |
| fault | the cup scale went quiet mid-pour (see above) | excluded, `fault: yield scale lost mid-pour` |
| truncated | forced stop at 60 s | not stored; `stop_ms >= 60000` identifies it |
| disturbed | something landed on the scale, or the pump hold prevented an ending | stored as `shot.disturbed`; **does not exclude** |

Every result is written to the spool, rejects included. When several
apply, the server takes the first of placement, scale-lost fault, old
cup-removed fault, reject. The placement flag exists from firmware 0.11.1;
older records are never flagged, so a cup set down can be stored there as
a shot.

**Placement.** The steepest of 75 real shots rose 7.7 g in one second, so
20 g is far outside espresso. The rise is measured against the highest
weight before the one-second window, not against the window's lowest
reading. A shot recovering from a dip only climbs back to where it was. For
one second after a gap of more than a second in the samples nothing is
judged, because the rise
across the gap is unknown; a cup set down in that second goes unflagged.

**Disturbed, while settling after a flat stop.** A weight that ends up more
than 5 g above the peak, in one step or several, is an object. The peak is
frozen for the rest of settling and never unfrozen, so the object stays out
of the yield, and the placement test stops at that sample. Drips after the
landing are lost.

**Disturbed, during the pour or after a forced stop.** Only flagged: once
the shot has 5 g, one sample lands more than 5 g above the peak and rose
faster than 10 g/s (not judged in the second after a sample gap). The
yield is computed as usual, so the object can be in it. **Do not trust the
yield or mean flow of a disturbed shot unless its curve shows the jump
after the stop.**

`disturbed` is NULL on records from before 0a.7: unknown, not "no".

## Derived numbers

- **Flow rate** is a backward slope: from the newest sample that is at
  least 700 ms old (or the oldest one there is) to now, over the real time
  between them.
- **`peak_flow_gps`** is the highest flow rate while pouring.
- **`mean_flow_gps`** runs from the first sample at 5 g to the first sample
  at 80 % of the final yield. That skips the first-drop lag and the
  tail-off.
- **`first_drip_ms`** is how long before `t = 0` the lever was pressed. It
  needs the lever tap. The press is the latest pump press at or before
  `t = 0`, within 60 s. `switch_direction` and `pump_line` say which lever.
  All of these are NULL on records from before firmware 0.10.0, and
  `switch_direction` is NULL for a hot-water draw.
- **`stop_ms` counts from first drip**, not from pump-on.

Limits of `first_drip_ms`: a start press the poller missed gets an earlier
flush's stop press instead, if one lies within 60 s; a manual stop and
restart before first drip counts from the restart; and `t = 0` includes
100 to 200 ms of BLE delay that is not measured.

### Views

`v_shot` (migration 010):

| Column | Meaning |
|---|---|
| `total_s` | `stop_ms / 1000`: first drip to stop |
| `pour_s` | the same, but NULL when no lever press was seen |
| `pump_to_stop_s` | `(first_drip_ms + stop_ms) / 1000`: lever press to stop |
| `machine_timer_s` | the machine's own timer, see [display bus](display-bus.md) |

`v_shot` does not filter excluded shots. A query has to. (`v_dialin`
does.)

`v_shot_end` (migrations 016 and 017) derives `ended_by_lift` from the
samples: a full settle leaves samples until at least 7 s after `stop_ms`
(5 s after a forced stop); a curve that ends sooner was lifted. It judges
detectors 0a.5 to 0a.9 and is NULL for any other, and for a record with
`stop_ms` 0. It also reads 1 when the scale went quiet, during the pour or
during the settle, even if the settle then closed on time with a full
yield. After a gap in the samples a lift late in the settle can pass as a
full settle, and near the 65.5 s sample limit it can be wrong either way.

## Known limits

- An object under 5 g set down while settling is not flagged, and the end
  of settling counts it.
- Anything that creeps onto the scale in steps under 0.5 g (a hand leaning
  in) is followed like drips. It cannot be told from a pour that resumed.
- If the pour resumes after a flat stop, the peak stops following it at
  the first step of 0.5 g or more. If the weight then climbs more than 5 g
  above the peak, the yield is frozen low and flagged `disturbed`. Below
  that nothing is flagged: a full settle reads the last weight, a lift the
  low peak.
- During the pour, an object that lands in steps of 5 g or less is not
  seen.
- After a gap in the samples, a flat stop can be backdated further than
  2 s.
- With the display tap off, a shot can still split in two at a mid-brew
  jump. The server's fragment rule then repairs the dose, not the curve.

## Weighings

The workflow weighs the dose once, after grinding, and **nothing has to be
tapped before it**. Every stable reading on either scale becomes an
anonymous weighing record. The server decides afterwards which one was a
dose.

A reading is stable when, for at least 1 s (`STABLE_HOLD_MS`):

- each sample differs from the one before by at most 0.25 g (`STEP_MG`);
- the whole span stays within 0.3 g (`RANGE_MG`);
- the weight is above 5 g;
- no shot is pouring or settling.

So a dose cup needs a little over a second on the scale. The record holds
the mean over the stable span. One record is written per placement: when
the weight changes again, or after 30 s (`STABLE_CAP_MS`) if it just sits
there. Putting the cup down again makes a new record.

The firmware applies no plausibility window. Everything the scale saw is
recorded.

## Dose attribution

On the server, when a shot arrives:

> the latest unattributed weighing of 12 to 24 g, from either scale, within
> the 4 hours before the shot started, is its dose.

- It sets `dose_ground_g` and `dose_source = 'measured'`, unless a dose is
  already there.
- Earlier candidates in the window are kept and marked `superseded = 1`.
  They show what the scale saw when a dose looks wrong.
- The scale's role does not matter. One scale works like two.

When a weighing arrives after its shot (in a backlog all shots upload
before all weighings), it goes to the earliest shot without a dose that
started within 4 hours after it. In that case the first weighing to arrive
wins, not the last one before the shot.

**A record excluded at ingest takes no dose**: reject, placement, or an old
cup-removed fault. A knock must not take the real shot's dose. The
exception is a scale-lost fault, which was a real shot and used the coffee
(unless it is also a placement).
A shot the user excluded by hand can still receive a dose.

The exclusion reasons are stored as text, and attribution matches on that
text. Changing a reason string needs a migration for the stored rows.

**Corrections.** The capture screen shows the dose with a stepper. It is a
default to correct, not a required input. Saving a changed dose sets
`dose_source = 'manual'`. `dose_in_g` (the weight before grinding) is only
ever typed by the user. Where it is empty, `v_shot` computes `retention_g`
from the bag's `portion_target_g` and says so in `retention_basis`.

### Fragments

Two things can leave a small record holding the dose just before the real
shot: the lever press jolting the scale (a knock), and a shot split in two
during pre-infusion.

When a shot with a 1Cup or 2Cup press and no dose arrives, the server looks
for a record under 15 g that holds a measured dose and is:

- **a knock**: stopped within 3 s, and started between 7 s before and 2 s
  after the shot's press; or
- **a split piece**: same lever, and its press within 2 s of the shot's
  press.

The dose moves to the shot and the fragment is excluded. After a split, the
remaining shot keeps the dose but is excluded too, because its yield lacks
the first piece.

Conditions and gaps:

- Both records need a valid device clock, and the shot needs the lever tap.
- Only an untouched fragment moves. One that was saved on the capture
  screen or edited is left alone. One that was only discarded there still
  moves.
- A shot that uploads before its fragment is not repaired.
- A weighing that arrives after its fragment is not moved on.

`reclaimDoseFromFragment()` in `dose.go` has the details.

## Detector versions

Every record carries `detector_version`. Neither the firmware nor the
server recomputes a stored record, so older rows keep the behaviour of
their version.

| Version | Change | What it means for stored rows |
|---|---|---|
| up to 0a.3 | a drop over 5 g mid-pour was a fault | real shots can be stored as `fault: cup removed mid-pour` |
| 0a.3 | arms on any stable weight, not only zero | |
| 0a.4 | a lift ends the shot at the peak instead of a fault | the flow-based stop rarely fired, so the lift often stands in for the stop |
| 0a.5 | flat stop (0.3 g over 2 s); abort under 5 g; pour from IDLE; rejects are kept | first version with a usable `stop_ms` |
| 0a.6 | a step over 5 g before the shot has 5 g shifts the baseline | |
| 0a.7 | `disturbed`; the drip band while settling | before it, an object or a grip while settling entered the yield |
| 0a.8 | a lift while settling keeps the stop; `tick()` and the scale-lost fault; held shots | before it, see below |
| 0a.9 | pump hold | merged shots are flagged `disturbed` |

**Up to 0a.7, a lift while settling overwrote `stop_ms`.** The lift could
come any time in the settle window, so `stop_ms` can be up to
`STOP_WINDOW_MS + SETTLE_MS`, ~7 s, after the real stop. <!-- fact:stop-ms-lift-bound@1 STOP_WINDOW_MS + SETTLE_MS|~7 s --> After a
forced stop, which is not backdated, the bound is `SETTLE_MS`. It also set
`settle_offset_g` to 0, and a shot that was force-stopped and then lifted
keeps `truncated` with lift values. On those versions the lift also needed
no 2 s hold: the first sample more than 5 g under the peak ended the
settle, so a bump or the single 0 g of a scale reconnect did too. And a
forced stop could fall in the middle of a dip and store a negative
`yield_at_stop`. Nothing in the row marks such a shot; use `v_shot_end`.

**Up to 0a.6, a lift-terminated yield can read high** by the press of the
hand that picked the cup up (0.7 to 7.6 g seen). Nothing marks which.

For analysis, treat each detector version as its own group unless you have
checked that the difference does not matter for your question. `total_s`
in particular changes meaning at 0a.8 for lifted shots.

## Testing

`firmware/test/host` compiles the detector on the host. `make test` runs
the suites; `detector_test` and `pump_run_test` cover the endings above and
replay three real curves (two in `shot_curves.h`, one inline in
`detector_test.cpp`).

`detector_trace_test` is a different kind of test. It runs the detector
over 8000 made-up scale traces: half random (cups, pours of every rate,
lifts, bumps, objects, gaps, a pump timer that agrees with the curve or
not), half with steps and intervals that sit on the detector's constants.
Everything the detector did, after every call, is reduced to one number
per hundred traces, which must equal `detector_trace.golden`. It says
nothing about what is right, only that nothing changed, which is what a
rewrite of the detector's code has to show. Two boundaries it does not
reach are named at the top of the file.

When it fails, it names a range of traces, and `--seed N` or `--edge N`
prints one of them call by call. It also fails on a change to the live
values (state, flow, baseline) that alters no stored record. A change to
what is stored needs a new detector version; then, in
`firmware/test/host`, `make detector_trace_test &&
./detector_trace_test --write-golden`. After a change to the traces
themselves, write the file with the detector untouched.

`replay` reads `t_ms,weight_mg` lines and prints the records the detector
makes of them. It calls `tick()` as the firmware would, skips dose-scale
lines, and does not simulate the pump hold. Input can come from the serial
stream, or be extracted from the server's live journal
([architecture](architecture.md)).

## What the data showed

Measured on one machine, one grinder, one coffee and one grind setting.
They are results, not constants, and say how far the numbers above can be
trusted. The database is not in the repository.

### Noise floor

`analysis/noise-floor.ipynb`, 46 shots on a fixed recipe, detector 0a.6:

| | Mean | σ | |
|---|---|---|---|
| mean flow | 1.75 g/s | **0.21 g/s** | 12.2 % |
| shot time (`total_s`) | 24.1 s | 3.43 s | 14.2 % |
| yield | 37.6 g | 2.2 g | 5.9 % |

A controller that tries to resolve less than this is chasing noise. The
figure includes grinding, distribution and tamping, so it is an upper bound
on what control could fix, not a property of the machine. There was no
drift over five weeks and no effect of bean age (r = +0.13). Before
comparing a new run, keep to one bean, one grind epoch and one detector
version; mixing detector versions inflates σ.

### Overshoot after the stop

`analysis/overshoot.py`, 38 shots that settled fully: two seconds after the
stop the weight is **+0.20 g, σ 0.071 g** higher. The script admits 45
shots; seven of them were lifted at the stop, so their offset of 0 is not a
measurement and they are left out. Seven of 45 is not a lift rate: the
script's filter drops the low-yield and excluded shots, the ones most
likely to be lifts, and the 45 are an analysis snapshot, not the archive.
Later the spread about doubles (σ 0.12 g
at 5 s), because the load cell drifts under a hot cup. So a trigger set
0.2 g below the target, with the result read 2 s after the stop, can land
within about ±0.14 g (2σ). It is a threshold, not a control loop, so the
flow noise floor above does not limit it. The 2 s figure is read from the
samples and does not depend on `SETTLE_MS`, which sets when `yield_final_g`
and `settle_offset_g` are taken; at 5 s that is inside the drift.

This is why `settle_offset_g` matters: shots are stopped by hand when the
scale reads the target, so the overshoot is the calibration for stopping
automatically. The same habit is why shot time follows yield.

### The first shot of a session is slower

`analysis/session_warmup.py`. First run, detector 0a.6 only, 69 shots in
32 sessions (a session is records at most 60 minutes apart):

| Position in session | Mean flow |
|---|---|
| 1st | 1.66 g/s |
| 2nd | 1.80 g/s |
| 3rd | 1.89 g/s |

Within sessions, later shots were faster in 23 of 30, by 0.15 g/s (about
9 %, p ≈ 0.0075). The split explains 12 % of the variance; separating first
shots would cut σ by about 6 %. So group by position as well.

The script now also pools 0a.7 and 0a.8 and leaves disturbed shots out.
Run that way two days later: 67 shots, later shots faster in 22 of 28
sessions, +0.15 g/s, p ≈ 0.010, 14 % of the variance.

Open:

- The cause. A grinder's first grind and a machine not yet warm both fit.
  First shots also carried 0.2 g more dose, untested.
- Whether it grew over time. A split by date suggests it, at p ≈ 0.05 to
  0.07 on a date chosen after looking.
- It needs an intervention to separate grinder from machine, for example
  comparing mornings with a short and a long warm-up.
