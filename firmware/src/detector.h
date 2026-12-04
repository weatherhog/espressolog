#pragma once
#include <stdint.h>
#include <stddef.h>

// On-flash sample record, per CLAUDE.md. In 0a inlet_pulses is always 0 and
// temp_dc is always INT16_MIN (no reading) — the fields exist so the flash
// format never changes when 0c/0d/0e arrive.
typedef struct __attribute__((packed)) {
  uint16_t t_ms;          // offset from shot start
  int32_t  weight_mg;     // signed; tare drift goes negative
  uint16_t inlet_pulses;  // cumulative
  int16_t  temp_dc;       // decidegrees C; INT16_MIN = no reading
} sample_t;               // 10 bytes

enum class ShotState : uint8_t { IDLE, ARMED, POURING, SETTLING };

// Everything integer: mg, ms, mg/s. detector_version is stamped by the
// caller (spool/upload layer) — this struct is measurement only.
struct ShotResult {
  bool     valid;          // false: rejected (<5 g) or faulted
  bool     fault;          // 0a.8: the yield scale went quiet mid-pour (tick()); up to 0a.3: cup removed mid-pour
  bool     truncated;      // hit the uint16 t_ms ceiling, stop was forced
  // The curve rose more than PLACEMENT_RISE_MG ABOVE ITS EARLIER PEAK
  // within PLACEMENT_RISE_MS somewhere (risesLikeAPlacement() in
  // detector.cpp has the rule and its gap exception): a cup set down, not espresso, which cannot add 20 g in a
  // second. The record is kept (a mistake here must not lose a real shot)
  // and the server excludes it. Added 2026-11-15 after shot 180: a cup put
  // back on the scale landed slowly enough — 3-4 g per sample — to pass the
  // per-sample step guard into POURING, then rose 151 g in ~0.6 s.
  bool     placement;
  // 0a.7. Something landed on the scale after the shot had substance.
  //   DURING SETTLING after a confirmed stop (2 s flat, so the true weight
  //   is the peak plus drips): the peak follows a reading only when it is
  //   less than DRIP_STEP_MG above the peak, so nothing whose first reading
  //   lands 0.5 g or more above the peak joins it, and the weight ending up
  //   more than PLACEMENT_STEP_MG above it -- in one step or several -- is
  //   an object. Something that CREEPS on in steps under 0.5 g is followed
  //   like drips and never flagged (see the limits). That freezes the peak for the rest of settling; a lift or the
  //   end of settling reads it, and the placement scan stops where it
  //   landed. Before 0a.7 a hand, the portafilter or a spoon set down while
  //   settling entered the peak as "late drips" -- and the yield, with or
  //   without a lift: shot 205 (2026-11-21, 37.8 g recorded as 49.41 g),
  //   shot 81 (37.4 as 43.5).
  //   DURING THE POUR, and after a FORCED stop at MAX_SHOT_MS (the pour may
  //   still be running), it is only flagged, by jumpsOntoScale(): one
  //   sample more than 5 g above the peak, rising faster than
  //   MAX_POUR_MGPS (10 g/s), not within 1 s after a > 1 s sample gap. The
  //   yield logic there is 0a.6's; taking an object out under a moving
  //   weight was tried and made things worse (reviews 2026-11-21). A jump
  //   mid-pour can still reach the yield or the mean-flow window -- the
  //   flag is what tells the reader to look.
  // The record is kept; the flag alone never excludes (SPOOL_FLAG_DISTURBED).
  // KNOWN LIMITS, while settling: an object under PLACEMENT_STEP_MG (5 g)
  // is not flagged -- if its first reading is 0.5 g or more above the peak
  // it stays out of the peak, so a lift reads the peak without it, but the
  // end of settling reads last_w and includes it; anything that creeps on
  // in steps under 0.5 g (a hand leaning in at ~3 g/s) is followed like
  // drips into the peak, unflagged, and cannot be told from a resumed
  // pour; drips after a landing are lost (a few tenths of a gram); and if
  // the pour RESUMES after a confirmed stop, the peak stops following it
  // for good at the first step of 0.5 g or more -- flow x sample interval,
  // so a single 240 ms BLE gap at 2.5 g/s is enough, and a 5 g/s resumption
  // at a clean 100 ms -- and freezes it low, flagged (main took last_w).
  // Shot 205 replays as 37.9 g (flat 37.8). During the pour an object that
  // creeps on slower than a pour, or in steps of 5 g or less, is not seen,
  // and one landing more than 20 g above its earlier peak within 1 s is
  // still a placement and excluded as one -- as it is after a forced stop,
  // where the placement scan is not cut. The lift paths were unchanged in
  // 0a.7 -- a lift during SETTLING still overwrote stop_ms; 0a.8 fixed that
  // (stop_ms, below).
  //   0a.9 also sets it when the pump hold PREVENTED an ending -- the curve
  // went flat or sank while the machine's timer counted (setPumpRun()) --
  // with nothing set on the scale: the merged shot's mean flow and
  // first_drip_ms are not its pour's.
  bool     disturbed;
  uint32_t started_at_ms;  // millis() of t=0 (backdated to the flow crossing)
  // Where the detector judged the pour to have ended. HOW that is derived
  // depends on which path finalized the shot, and ONLY THE FIRST BACKDATES:
  //
  //   flat stop (the normal one) — backdated STOP_WINDOW_MS from the sample
  //     that confirmed it: detector.cpp passes the ring entry at
  //     t − STOP_WINDOW_MS into enterSettling(), "the plateau began at
  //     t_then; that's the stop".
  // fact:stop-ms-backdating backdated STOP_WINDOW_MS
  //   truncated (MAX_SHOT_MS) — the confirming sample itself, NOT backdated.
  //   finalizeLifted() (a lift DURING THE POUR) — the last retained sample.
  //     Not backdated.
  //   tick() on a pour whose scale went quiet (0a.8, 65 s on), a short
  //     pending drop trimmed off first — a reject or a scale-lost fault:
  //     as finalizeLifted().
  //   finishLiftedSettling() (a lift WHILE SETTLING, from 0a.8) — whatever
  //     enterSettling() stored, from the flat or the truncated path, KEPT;
  //     yield_at_stop_mg too. The lift only ends settling early, after the
  //     same LIFT_HOLD_MS hold as during the pour. settle_offset_mg is the
  //     drips before the lift (0 after a forced stop) -- detector.cpp says
  //     why it is not a lower bound on a full settle.
  //
  // NOTHING IN THIS STRUCT FLAGS A LIFT, ON ANY VERSION, AND THE RECORD'S OWN
  // SAMPLES (nearly) DO: a settle that ran its course appends a sample at or after
  // the confirming sample + SETTLE_MS, so its last sample sits at least
  // STOP_WINDOW_MS + SETTLE_MS (7 s) after stop_ms -- SETTLE_MS (5 s) after
  // a forced stop, whose stop_ms is >= MAX_SHOT_MS -- and every lift, on
  // either path and every version from 0a.5, ends sooner. Migration 016
  // (v_shot_end) applies that test, capped below the t_ms = 65535 ceiling
  // (later samples are dropped), and lists the cases it misses. A lift
  // during the pour ends the curve at stop_ms (tail 0). From 0a.8 a
  // shot that tick() ended because the scale went quiet (3 s, settling or a
  // pour 65 s on) also ends early and reads as cut short -- which it was.
  //
  // STILL TRUE ON 0a.8: a lift during the pour goes through finalizeLifted()
  // as before (stop_ms = last kept sample, yield_at_stop = the peak), and
  // the sub-5 g flat abort (below) assigns none of these fields.
  //
  // UP TO 0a.7 ONLY -- the next two paragraphs, which describe every stored
  // record from those versions: finalizeLifted() HAD TWO CALL SITES AND THEY ARE NOT ALIKE. From POURING
  // (feed()'s POURING case) the drop must persist LIFT_HOLD_MS and the
  // descending transition is trimmed off buf first. From SETTLING it
  // fires on the FIRST sample below running_max − LIFT_DROP_MG, with no hold
  // and no trim — and that site also OVERWRITES the value enterSettling()
  // had already stored correctly. It is checked before the settle_until
  // expiry, so the lift can land as late as the confirming sample +
  // SETTLE_MS. How far that moves stop_ms depends on WHICH value is being
  // overwritten: entered from the flat stop it replaces that sample −
  // STOP_WINDOW_MS, so stop_ms ends up to STOP_WINDOW_MS + SETTLE_MS (~7 s)
  // later than the stop — NOT SETTLE_MS alone. Entered from the truncated
  // path there was no backdating to undo, so there the bound really is
  // SETTLE_MS.
  // fact:stop-ms-lift-bound STOP_WINDOW_MS + SETTLE_MS|~7 s
  //
  // truncated IS NOT EXCLUSIVE OF THE LIFT PATH. finalizeLifted() never
  // clears res.truncated, so a shot force-stopped at MAX_SHOT_MS and then
  // lifted during settling carries truncated = 1 with lift-derived stop_ms
  // and yield_at_stop_mg. Branching on truncated alone picks the wrong
  // derivation for both fields. (From 0a.8 that shot keeps the forced
  // stop's values.)
  //
  // END OF THE UP-TO-0a.7 PART. From here on, every version again.
  //
  // The lift path is not rare and no field flags it: valid/fault/truncated
  // all read as a normal stop. Up to 0a.7 settle_offset_mg == 0 was the
  // nearest field tell (a flat stop can hit 0 by coincidence); from 0a.8 a
  // lift while settling carries a real-looking offset. Use the tail test
  // above.
  // analysis/overshoot.py records SEVEN lift-terminated shots, found by the
  // curve's tail rather than the field (">= 4 s" until 2026-11-23, now the
  // tail test above, which separates the same 0a.6 shots). THAT SEVEN HAS
  // NO ARCHIVE-WIDE DENOMINATOR. Its filter admits only excluded = 0,
  // yield >= 15 g, one bean, one dial, one detector version, and drops ids
  // 25, 26 and 37 (net effect 37; 25/26 are already excluded), leaving 45
  // rows -- 45 - 7 = 38, the n=38 its docstring reports. Those 45 are a
  // subset of the 2026-09-29 ANALYSIS SNAPSHOT, which is not the archive:
  // production is larger and has been counted separately. CLAUDE.md's
  // lift-path entry carries both numbers and their scopes; deliberately NOT
  // restated here, because restating it is how this drifted twice. The lift
  // RATE is unknown against either, and 7/45 does not approximate it -- the
  // filter strips the low-yield and excluded shots most likely to BE lifts
  // (finalizeLifted() sets valid = running_max >= REJECT_MIN_MG, so a
  // sub-5 g lift lands as excluded = 1). Seven is that script's prose, and
  // nobody can recount it from here: this repo carries no shot archive (the
  // only .bin fixtures are two wire-format records for the decoder, and from
  // 0a.7 test/host/shot_curves.h holds two shots' curves, 205 and 81).
  // Said "seven of the first 46 logged shots" until 2026-10-27, and was
  // briefly a check-facts fact, which froze the wrong denominator into CI.
  // Shot 37 is NOT on this path — its decline never crossed LIFT_DROP_MG, so
  // finalizeLifted() never ran for it, and the query removes it by id anyway.
  //
  // A FOURTH path assigns this field nothing at all: the sub-5 g flat abort
  // (feed()'s POURING case, under 5 g) returns true with stop_ms, yield_at_stop_mg and
  // settle_offset_mg left at their res = {} zeros. It is spooled and
  // ingested like any other record, but store.go marks it excluded = 1,
  // 'reject: under 5 g' — which keeps it out of any query that honours the
  // flag, though the flag is broader than this path (see 001_init.sql) and
  // NEITHER v_shot definition filters on it.
  //
  // Said "t of first sample below the stop threshold" until 2026-10-27, left
  // from the withdrawn dw/dt rule; there is no stop threshold now. The fix
  // for that then asserted the backdating unconditionally — true of the flat
  // stop only — and a second pre-push review caught it the same day. A third
  // review, the same day again, found that fix had put the SETTLING overwrite
  // at SETTLE_MS rather than STOP_WINDOW_MS + SETTLE_MS, carried only the
  // POURING site's hold-and-trim, read truncated as exclusive of the lift,
  // and called the settle_offset identity universal.
  uint32_t stop_ms;
  // The yield stop_ms is paired with, so settle_offset_mg = final − at_stop
  // holds on every path that ASSIGNS these fields — which is every path but
  // the sub-5 g abort above, where all three stay 0 while yield_final_mg is
  // running_max, and (from 0a.8) a lift while settling after a forced stop,
  // where settle_offset_mg is 0 because nothing settled. It is the weight AT
  // stop_ms only on the flat-stop and truncated paths, which a 0a.8 lift
  // while settling keeps; finalizeLifted() stores running_max, which may be
  // an earlier sample than the one stop_ms names.
  int32_t  yield_at_stop_mg;
  int32_t  yield_final_mg;
  int32_t  settle_offset_mg;   // final − at_stop. THE PHASE-1 CALIBRATION.
  int32_t  peak_flow_mgps;
  int32_t  mean_flow_mgps;     // over 5 g-out .. 80 % of final
  uint32_t flow_win_start_ms;
  uint32_t flow_win_end_ms;
  uint16_t sample_count;
  const sample_t* samples;
};

// Shot state machine, thresholds per CLAUDE.md. Pure logic: no I/O, no
// millis() of its own — it consumes samples timestamped at BLE arrival, so
// consumer latency can never distort the curve and dt is never assumed
// uniform. feed() returns true when a completed ShotResult is available
// (including rejects and faults — the caller decides their disposition).
//
// 0a.3: arms on ANY stable weight, not just zero — the stable value becomes
// the baseline and the curve is recorded relative to it. Taring stopped
// being load-bearing after two real shots were lost to a skipped tare
// (2026-08-28 and 2026-09-02); a tare is just a baseline the scale applied
// for you, and detection never needed the absolute value.
// Anonymous stable-weight events, per CLAUDE.md's weighing attribution: the
// UI never asks "are you about to weigh a dose?" — every stable reading is
// recorded blind and a closing shot claims the last one retroactively on
// the server. Runs per scale, both roles: one scale doing both jobs must
// work (a flat battery degrades the data, never the workflow).
//
// An episode emits once: either when stability breaks (dose lifted off) or
// at a 30 s cap (parked cup — capping means the event exists even if the
// scale then sleeps). More weight landing later starts a new episode; the
// last event wins at attribution, earlier ones get superseded there.
// The 12–24 g dose plausibility window is applied at attribution time, not
// here — the schema wants everything the scale actually saw.
class WeighingDetector {
public:
  // Stability is judged per sample (|Δ| ≤ STEP_MG — Bookoo jitter flips
  // ±0.1 g between samples, i.e. 0.2 g steps) plus a span range check
  // (max−min ≤ RANGE_MG), so a cup landing costs no settle window and a
  // grinder filling the cup (~1 g/s) breaks the range within 0.4 s. A dose
  // cup needs ~1.1 s on the scale. (The old flow-window rule needed 2.2 s;
  // Lucas's dose cup sits for ~2.0 s — shot 20's dose was missed by 0.2 s.)
  static constexpr int32_t  STEP_MG          = 250;
  static constexpr int32_t  RANGE_MG         = 300;
  static constexpr uint32_t STABLE_HOLD_MS   = 1000;
  static constexpr uint32_t STABLE_CAP_MS    = 30000;
  static constexpr int32_t  MIN_WEIGHT_MG    = 5000;

  struct Event {
    uint32_t started_at_ms;  // millis() when stability began
    int32_t  grams_mg;       // mean over the stable span
    uint32_t stable_ms;
  };

  // shot_active: a shot is POURING/SETTLING anywhere in the system.
  // Returns true when an event completed; read it via event().
  bool feed(uint32_t t_ms, int32_t weight_mg, bool shot_active);
  const Event& event() const { return ev; }

private:
  uint32_t stable_since = 0;   // 0 = not stable
  int64_t  sum_mg = 0;
  uint32_t n = 0;
  int32_t  span_min = 0, span_max = 0;
  int32_t  prev_w = 0;
  bool     have_prev = false;
  bool     emitted = false;
  Event    ev = {};

  bool emit(uint32_t now);
};

class ShotDetector {
public:
  static constexpr size_t   MAX_SAMPLES     = 2048;   // >3 min @ 10 Hz, 20 KB SRAM
  static constexpr int32_t  ARM_BAND_MG     = 500;
  static constexpr uint32_t ARM_HOLD_MS     = 1000;
  static constexpr int32_t  POUR_FLOW_MGPS  = 300;
  static constexpr uint32_t POUR_HOLD_MS    = 300;
  // Stop (0a.5): the weight is FLAT — within STOP_DELTA_MG over the last
  // STOP_WINDOW_MS. Not "instantaneous flow < 0.1 g/s": the Bookoo's ±0.1 g
  // jitter over the 700 ms flow window reads as ±0.2–0.8 g/s while the cup
  // sits dead still, so that rule almost never confirmed (shot 19,
  // 2026-09-04: 13 s of flat weight, stop never fired). A 2 s net delta
  // averages the jitter out. Only checked once the shot has substance
  // (running_max ≥ REJECT_MIN_MG) so a pre-infusion soak isn't a stop.
  static constexpr uint32_t STOP_WINDOW_MS  = 2000;  // fact:stop-window-ms-const@1 STOP_WINDOW_MS  = 2000
  static constexpr int32_t  STOP_DELTA_MG   = 300;
  // Below REJECT_MIN_MG the stop rule doesn't apply (a pre-infusion soak is
  // flat and sub-5 g). So a false trigger — a knock, a drip — needs its own
  // exit or it would sit in POURING and swallow the next real shot into its
  // record: flat for ABORT_FLAT_MS while still under 5 g → reject. Longer
  // than any soak on this machine.
  static constexpr uint32_t ABORT_FLAT_MS   = 8000;
  static constexpr uint32_t SETTLE_MS       = 5000;  // fact:settle-ms-const@1 SETTLE_MS       = 5000
  static constexpr int32_t  REJECT_MIN_MG   = 5000;
  static constexpr int32_t  LIFT_DROP_MG    = 5000;   // cup this far below peak = being lifted
  static constexpr uint32_t LIFT_HOLD_MS    = 2000;   // sustained this long = really lifted, not a bump
  static constexpr uint32_t FLOW_WINDOW_MS  = 700;
  static constexpr uint32_t MAX_SHOT_MS     = 60000;  // force-stop before uint16 t_ms wraps
  // ARMED-state discrimination (0a.2/0a.3, learned from real shots):
  // a cup landing/lifting arrives as one huge sample step; first drips
  // arrive as a slow positive creep; a parked mass drifting from the
  // baseline is a new baseline, not a shot.
  static constexpr int32_t  PLACEMENT_STEP_MG = 5000;  // per-sample jump = cup moved
  // 0a.7: no pour adds weight faster than this. The steepest of 75 real shots
  // rose 7.7 g in 1 s; a rise faster than 10 g/s between two samples is
  // something set on the scale (jumpsOntoScale()).
  static constexpr int32_t  MAX_POUR_MGPS     = 10000;
  // 0a.7, SETTLING (not truncated): the peak follows a reading only when it
  // is less than this above the peak (shot 205's grip began at exactly +0.5). Drips creep up in tenths; the Bookoo
  // steps 0.1-0.2 g.
  static constexpr int32_t  DRIP_STEP_MG      = 500;
  // Over a whole second: espresso runs at ~1-5 g/s, so 20 g in 1 s is 4x the
  // fastest gusher and only something landing in (or on) the cup.
  static constexpr int32_t  PLACEMENT_RISE_MG = 20000;
  static constexpr uint32_t PLACEMENT_RISE_MS = 1000;
  static constexpr int32_t  PARKED_FLOW_MGPS  = 50;
  static constexpr uint32_t PARKED_HOLD_MS    = 2000;

  // The armed baseline (mg, absolute scale reading). Meaningful in ARMED
  // and during a shot; recorded weights are relative to it.
  int32_t baselineMg() const { return baseline; }

  // `inlet_pulses_total` is the FREE-RUNNING flowmeter count (0d). It is
  // windowed here rather than by the caller, so the stored number shares the
  // sample's own time base and can never inherit a hot-water draw pulled
  // before the shot — which CLAUDE.md warns is exactly how tap water gets
  // attributed to a brew. Still raw per invariant 3: a count, never ml.
  //
  // THE WINDOW OPENS AT POUR CONFIRMATION, NOT AT t=0. An earlier version of
  // this comment claimed "pulses since this shot's t=0", which is not what
  // the code does: t0 is backdated to the flow crossing, but pulse_base is
  // captured in beginPour(), which runs POUR_HOLD_MS (300 ms) later. So each
  // shot loses the 1-2 pulses that flowed in that window, and the backdated
  // replay samples store 0 while water was genuinely moving. The error is
  // small and one-directional (it never over-attributes), and it is dwarfed
  // by the first-order gap below — but it is not zero, and the claim that it
  // was zero was wrong.
  //
  // Defaulted so the scale-only path, the host tests and replay.cpp stay
  // untouched; 0 from a board with no flowmeter tap is indistinguishable
  // from a shot during which nothing flowed, and both are honest.
  bool feed(uint32_t t_ms, int32_t weight_mg, uint32_t inlet_pulses_total = 0);
  // 0a.8: finish a shot on time when the yield scale goes quiet
  // (detector.cpp). Call with millis() after draining the sample queue;
  // true = a completed ShotResult, exactly as from feed().
  bool tick(uint32_t now_ms);
  // = ScaleManager::STALE_MS: the silence after which the scale manager
  // itself gives the link up. Was 1000 for one commit; a routine 1 s BLE
  // gap at the end of settling then ended a normal shot early (review
  // 2026-11-23).
  static constexpr uint32_t SCALE_QUIET_MS = 3000;

  // 0a.9: NO STOP WHILE THE PUMP RUNS. What the machine's shot timer says,
  // as main.cpp last read it, ALL TIMES ON THIS DETECTOR'S CLOCK (millis()).
  // Judged per sample, against the sample's own time -- not "is it counting
  // now" -- so samples queued during a stalled loop() are judged for when
  // they were taken (review of 6d0a02d).
  struct PumpRun {
    bool     known = false;     // a timed run on a live display, as of read_until_ms
    uint32_t start_ms = 0;      // when the run started (the tracker's date for it)
    uint32_t last_rise_ms = 0;  // when it last counted up
    uint32_t read_until_ms = 0; // the last DECODED display frame (not the last poll)
  };
  // Call before each sample drain. known = false (the display tap off or
  // stale, no run, the replay tool) leaves the detector exactly as 0a.8.
  //   The pump counts as running at sample time t from start_ms until
  // PUMP_GAP_MS after the last rise -- and past that, until frames have
  // been decoded PUMP_READ_PAST_MS beyond it with no rise: pump-off needs
  // a second of display after the bridge (the display holds the final value
  // ~5 s, so it comes), so neither a stalled loop() nor a run of dropped
  // frames up to DISPLAY_FRESH_US reads as one. A display silent for over
  // 2 s is not known: 0a.8 then, so a dead tap cannot hold -- and that
  // includes a loop() stalled over 2 s (the display ring keeps only ~80 ms
  // of the oldest edges, so the newest frame after it is ~2 s old): the
  // hold is released for good and the shot can split as on 0a.8. Accepted:
  // stalls that long are rare since the BLE connect left loop() (0.11.1). The price: the
  // hold lets go ~2.5 s after the last rise (plus the tracker's second
  // frame and a poll), so a flat stop taken then (backdated STOP_WINDOW_MS)
  // can sit up to ~0.7 s after pump-off (pump_run_test: 0.70 s).
  //   A pour whose flow crossing came at least PUMP_LEAD_MIN_MS after the
  // run started is HELD while that run runs: no flat stop and no sub-5 g
  // abort, and no lift while the weight is still at least half its peak.
  // The hold lets go -- for good, for this pour -- once the pump has
  // stopped, when another run is counting (its start more than
  // PUMP_NEW_RUN_MS away: a flush), when the run is no longer known, at
  // MAX_SHOT_MS, or when the curve rises like a placement (20 g above its
  // earlier peak within 1 s: a cup set down, risesLikeAPlacement()). The
  // 0a.8 rules then apply to everything that has accumulated. A held drop
  // starts no lift: a lift counts from when the hold lets go and is trimmed
  // back no further, so what poured under the hold stays in the record --
  // and if the drop is still there then, the shot ends as a lift with the
  // peak (jump included) as its yield, though the cup never left.
  //   A hold that actually PREVENTED an ending -- a flat stop, a sub-5 g
  // abort, or a lift (a held drop lasting LIFT_HOLD_MS), at a sample where
  // the timer was visibly counting (pumpCountingAt) -- marks the shot
  // disturbed. One prevented inside a frame gap or the PUMP_GAP_MS bridge
  // is not flagged: the bridge also covers an ordinary shot's flat tail
  // just after the lever stops it. Flagged because the shot that would have been split
  // carries its jump and sink in the curve, with t0 at the jump, so its
  // mean flow and first_drip_ms are not the pour's.
  //   Why (shots 228/229, 242/243, 2026-11-27 and -29): ~8 s into a 2Cup
  // brew the cup weight shot up 12-16 g at ~10 g/s and sank 2-5 g over
  // several seconds, never below 6.9 g; the sink read as a flat stop (228)
  // or a lift (242), and the real pour that followed became a second record
  // under the same press. Every one of those endings came while the pump ran.
  //   Why the lead, dated from the run's own start: a knock -- the lever
  // press jolting the scale (257, 232) -- crosses at the press, as the run
  // starts. Held, its +5 g would land in the shot's yield; ending it as on
  // 0a.8 leaves a sub-5 g reject or a fragment the server hands the dose on
  // from. Dated from the first sample processed instead, a stalled loop()
  // made the run look seconds older and let a knock through (review).
  //   Why a lift is held only above half the peak: a cup taken off, swapped
  // or tared drops to around zero or below and must end the shot as on
  // 0a.8 -- held, a swap lost the second cup's pour and a lift-and-put-back
  // kept the dip in the curve (review of 388d8e5).
  //   Why it never comes back, and a new run ends it: a flush pressed after
  // the shot's pump-off is another timed run, and holding on it put stop_ms
  // ~10 s late (review of 388d8e5).
  //   Why a placement drops it: a cup set down slowly enough to start a
  // record (shot 180) was closed by the flat stop on 0a.8 and the espresso
  // after it became its own shot; held, the espresso was folded into the
  // excluded placement record and lost (invariant 6).
  void setPumpRun(const PumpRun& r) { pump = r; }
  static constexpr uint32_t PUMP_LEAD_MIN_MS = 1000;
  static constexpr uint32_t PUMP_GAP_MS      = 1500;
  // Pump-off also needs this much of decoded display beyond the bridge with
  // no rise (pumpOnAt): with DISPLAY_FRESH_US = 2 s, any gap that could
  // outlast it is already "not known".
  static constexpr uint32_t PUMP_READ_PAST_MS = 1000;
  static constexpr uint32_t PUMP_NEW_RUN_MS  = 1000;
  // A suppressed ending marks the shot disturbed only where the timer
  // counted at that sample: its last rise at most this long before it.
  static constexpr uint32_t PUMP_COUNTING_MS = 500;

  ShotState state() const { return st; }
  const ShotResult& result() const { return res; }
  int32_t flowNowMgps() const { return flow_now; }

private:
  struct RingEntry { uint32_t t; int32_t w; };
  static constexpr size_t RING_N = 128;  // ~12 s @ 10 Hz: covers ABORT_FLAT_MS + backdating

  ShotState st = ShotState::IDLE;
  ShotResult res = {};

  RingEntry ring[RING_N] = {};
  size_t ring_head = 0, ring_count = 0;
  int32_t flow_now = 0;

  sample_t buf[MAX_SAMPLES];
  uint16_t buf_count = 0;
  uint32_t t0 = 0;               // millis() of shot start
  int32_t  baseline = 0;         // absolute reading the curve is relative to
  uint32_t pour_cand_since = 0;  // 0 = no candidate
  uint32_t parked_since = 0;     // 0 = not parked at a new value
  uint32_t lift_since = 0;       // 0 = not currently dropped below peak
  uint16_t lift_buf = 0;         // buf_count at the moment the drop began
  uint32_t last_step_at = 0;     // last >5 g single-sample step (cup moved); 0 = none
  uint32_t settle_until = 0;
  uint32_t pulse_now = 0;        // latest free-running flowmeter count
  uint32_t pulse_base = 0;       // its value at pour CONFIRMATION (not t=0 —
                                 // see feed()); samples store the difference
  int32_t  running_max = 0;      // peak so far (0a.7: frozen once anything lands while settling)
  int32_t  last_w = 0;
  bool     disturbing = false;   // SETTLING only: something landed; the peak is frozen
  bool     scan_cut = false;     // placement_scan_end is set (an object landed while settling)
  bool     landed_now = false;   // it landed on this sample; set the cut after appending
  uint16_t placement_scan_end = 0;  // scan buf[0 .. this) when scan_cut
  uint32_t last_t = 0;           // this sample's time
  uint32_t prev_t = 0;           // the previous sample's time
  uint32_t gap_at = 0;           // first sample after the last > 1 s gap; 0 = none
  PumpRun  pump;                 // setPumpRun(): the timer, as last read
  bool     pump_at_onset = false;  // POURING: held; cleared for good when the hold lets go
  uint32_t held_start_ms = 0;    // the held run's start
  uint32_t held_drop_since = 0;  // a drop below the peak the hold is keeping from a lift; 0 = none
  bool pumpOnAt(uint32_t t) const;      // the pump ran at sample time t (detector.h, PumpRun)
  bool pumpCountingAt(uint32_t t) const; // ...and the timer was visibly counting then

  void ringPush(uint32_t t, int32_t w);
  int32_t computeFlow(uint32_t t, int32_t w) const;
  // Newest ring sample at or before target_t (oldest if none is that old).
  bool ringAt(uint32_t target_t, uint32_t& t_out, int32_t& w_out) const;
  // Shared ARMED/IDLE pour-onset logic. Returns true when a pour began.
  bool tryPourOnset(uint32_t t, int32_t w, int32_t prev_w, bool armed);
  void appendSample(uint32_t t, int32_t w);
  void beginPour(uint32_t crossing_t);
  void enterSettling(uint32_t t, int32_t w_at_stop, uint32_t stop_t, bool truncated);
  bool finishShot();
  bool finalizeLifted();         // a lift DURING THE POUR: finalize at the peak, stop_ms = last kept sample
  bool finishLiftedSettling();   // 0a.8: a lift WHILE SETTLING keeps the recognised stop
  // 0a.7: did this sample jump onto the scale (ShotResult::disturbed)?
  bool jumpsOntoScale(uint32_t t, int32_t w, int32_t prev_w, int32_t rel) const;
  bool risesLikeAPlacement() const;
  void computeFlowWindow();
  void resetToIdle();
};
