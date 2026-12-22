#pragma once
#include <stdint.h>
#include "display.h"
#include "machine_io.h"
#include "pulse_log.h"

// What the machine itself contributed to a shot record (spool format v2
// and later).
//
// Kept out of ShotResult on purpose: the detector is pure scale logic and
// must stay host-testable without a display bus. Kept out of main.cpp for
// the same reason: there it would have no tests.

// Which lever direction started the pump for a shot, in the spool's own
// encoding (format v3). Kept separate from SwitchBank::Line so the wire
// format does not move if the poller's enum is ever reordered.
enum PumpLine : uint8_t { PUMP_NONE = 0, PUMP_1CUP = 1, PUMP_2CUP = 2, PUMP_WATER = 3 };
static constexpr uint32_t PUMP_LEAD_NONE = 0xFFFFFFFF;

// v6: how long the machine had been on, and how long the pump had been idle,
// when this shot's pump started. 0xFFFFFFFF = not known.
static constexpr uint32_t MACHINE_ON_NONE = 0xFFFFFFFF;
static constexpr uint32_t PUMP_IDLE_NONE  = 0xFFFFFFFF;
// machine_on_flags bit 0: machine_on_ms is only a LOWER BOUND -- the first
// display frame came within POWERUP_SILENCE_MS (0.5 s) of this board starting
// to watch WITH WHOLE CAPTURE (it booted, or the tap was switched on, into a
// running machine; or the display ring dropped edges too close before the
// frame to rule out a missed earlier one). MachineContextTracker::onFirstFrame
// and firstFrameSilence. Only the first frame after watch start is judged
// this way; a later power cycle is never flagged.
static constexpr uint8_t  MACHINE_ON_LOWER_BOUND = 0x01;

// v4: the flowmeter pulses between the lever press and first drip.
static constexpr uint16_t PRE_PULSES_MAX    = 256;
static constexpr uint16_t PRE_PULSES_NONE   = 0xFFFF;   // pre_pulse_total: not captured
static constexpr uint8_t  PRE_PULSES_COMPLETE = 0x01;   // pre_pulse_flags: no pulse lost

// The poller's line -> the spool's encoding. Steam never runs the pump, and
// an unknown line is not guessed at: both are PUMP_NONE, so a line added to
// SwitchBank later cannot be silently recorded as hot water.
inline uint8_t pumpLineForSwitch(uint8_t sw_line) {
  switch (sw_line) {
    case SwitchBank::ONE_CUP:   return PUMP_1CUP;
    case SwitchBank::TWO_CUP:   return PUMP_2CUP;
    case SwitchBank::HOT_WATER: return PUMP_WATER;
    default:                    return PUMP_NONE;
  }
}

struct MachineContext {
  int16_t  boiler_temp_start_dc = INT16_MIN;   // INT16_MIN = machine did not say
  // The boiler-sensor tap's millivolts as read when the display frame
  // behind boiler_temp_start_dc was first seen: the two are a pair.
  // INT16_MIN = no such frame, or the tap off.
  int16_t  ntc_start_mv         = INT16_MIN;
  uint16_t machine_timer_dl     = 0;           // 0 = no timer seen
  bool     setpoint_touched     = false;
  // v3: the lever press that started the pump for this shot, and how long
  // before the detector's t=0 (first drip) it was. Both from raw millis()
  // timestamps; PUMP_NONE / PUMP_LEAD_NONE = not known.
  uint8_t  pump_line            = PUMP_NONE;
  uint32_t pump_lead_ms         = PUMP_LEAD_NONE;
  // v4: every counted flowmeter pulse from that press to pour confirmation,
  // as ms after the press: the pre-infusion phase the per-sample
  // inlet_pulses window (opened at pour confirmation) never sees. Raw:
  // analysis derives pump-on, pause and resume from the gaps.
  // pre_pulse_total is how many lay in the window (PRE_PULSES_NONE = not
  // captured: no press, flow tap off); at most PRE_PULSES_MAX are kept in
  // pre_pulse_ms, the first ones.
  uint16_t pre_pulse_total      = PRE_PULSES_NONE;
  uint8_t  pre_pulse_flags      = 0;
  uint16_t pre_pulse_count      = 0;
  uint16_t pre_pulse_ms[PRE_PULSES_MAX] = {};
  // v5: the brew-temperature SETPOINT, as last dialled in on the machine's
  // front panel while this board watched (INT16_MIN = no confirmed edit
  // seen since boot or since the display tap was switched, an edit not yet
  // confirmed — then setpoint_pending is set — or the display not
  // decoding at pour start). See MachineContextTracker::noteSetpoint.
  int16_t  setpoint_dc          = INT16_MIN;
  // v5: a brew-temperature edit had begun and not confirmed before this
  // pour — still blinking, or cut off by the pump's timer — so this shot's
  // setpoint is unknown, not "the last one".
  bool     setpoint_pending     = false;
  // v6: ms from the machine's first counted display frame (~4.1 s after it
  // was powered; MachineContextTracker::onFirstFrame) to this shot's pump
  // press; MACHINE_ON_NONE = not known, e.g. the display tap off or no
  // press. And machine_on_flags.
  uint32_t machine_on_ms        = MACHINE_ON_NONE;
  uint8_t  machine_on_flags     = 0;
  // v6: ms from the previous pump run's last flowmeter pulse to this shot's
  // pump press -- how long the pump had stood idle (a shot, a flush or a
  // hot-water draw all run it). PUMP_IDLE_NONE = not known: the flow tap off,
  // no pulse since it was enabled, or pulses lost in between.
  uint32_t pump_idle_ms         = PUMP_IDLE_NONE;
};

// Gathers MachineContext across a shot. None of it is available at the
// moment the shot completes, so it has to be accumulated:
//
//   boiler temperature  readable only BEFORE the pump starts. The machine
//                       takes the display over for its timer the moment the
//                       pump runs, so by the time the shot ends the last
//                       temperature is twenty seconds old. Tracked
//                       continuously, snapshotted backwards at pour start.
//   machine timer       counts up during the brew and is gone afterwards.
//   setpoint touched    PrG is a transient banner — two frames in a capture
//                       where the adjustment ran seven seconds. Latched.
//
// Pure logic: no Arduino, no I/O, no clock of its own.
class MachineContextTracker {
public:
  // How old the pre-shot temperature may be and still be called this
  // shot's. Generous, because the gap between pump-on and the detector
  // reaching POURING is first-drip lag, which is puck-dependent.
  static constexpr uint32_t BOILER_MAX_AGE_US = 60000000;   // 60 s
  // A dialled value outside this is not a brew setpoint (the manual's own
  // range is narrower; a capture held the button to 120).
  static constexpr int16_t SETPOINT_MIN_C = 80;
  static constexpr int16_t SETPOINT_MAX_C = 130;
  // A run must have counted up this recently at pour start to be carried
  // (onPourStart). A running timer rises every 100 ms; frames come every
  // ~41 ms and loop() takes ~50 ms a pass, so 0.5 s has room for a lost pair
  // and is well inside the ~5 s the display holds a final value.
  static constexpr uint32_t TIMER_LIVE_US = 500000;    // 0.5 s
  // Two TIMER frames are the same run when they date its start -- at_us
  // minus the reading -- this close. The estimate jitters by about the
  // display's 100 ms tick plus the 41 ms frame period; a misread digit
  // moves it by a second or more.
  static constexpr uint32_t RUN_AGREE_US = 300000;     // 0.3 s
  // A run's latest counted frame must be this recent for a frame to continue
  // it or to be judged against it. Dropouts last seconds; the display clock
  // runs slightly off real time (a run's date drifted 112-175 ms over
  // 10-21 s runs, measured), so over this a date would drift ~0.25 s, just
  // inside RUN_AGREE_US; a dropout that long is not known to happen.
  // And micros() wraps every ~71.6 min: a date compared across that could
  // match a new brew to an old run.
  static constexpr uint32_t RUN_RECENT_US = 30000000;  // 30 s
  // A run whose value has not risen for this long while the display shows
  // it, date walking, is held: the pump is off. Longer than any misread
  // burst (2-3 frames, ~120 ms); far shorter than the ~5 s hold.
  static constexpr uint32_t HOLD_US = 500000;          // 0.5 s

  // Call on every fresh display reading. `touched_latch` is
  // DisplayBus::setpointTouched(); the caller clears it at pour start.
  // ntc_mv: the boiler-sensor tap's latest reading, INT16_MIN for none. It
  // is kept only with a NEW TEMPERATURE frame, so it belongs to the same
  // moment as the temperature kept beside it, to within the tap's read
  // period and one loop pass.
  void onReading(const DisplayBus::Reading& r, bool touched_latch, int16_t ntc_mv = INT16_MIN) {
    // main.cpp calls this every loop with the CURRENT reading, so the same
    // frame arrives many times; `at_us` is what says a new frame decoded.
    const bool fresh = !have_frame || r.at_us != last_frame_us;
    if (fresh) {
      prev_frame_mode = have_frame ? last_frame_mode : DisplayBus::Mode::NONE;
      last_frame_mode = r.mode;
      last_frame_us = r.at_us;
      have_frame = true;
    }
    if (r.mode == DisplayBus::Mode::TEMPERATURE) {
      // Only Mode::TEMPERATURE is the boiler. SETPOINT is the number being
      // dialled in, TARGET is steam's 165 or the 95 it is cooling back to,
      // BLANK and TEXT are not temperatures at all.
      last_boiler_dc = (int16_t)(r.temp_c * 10);
      last_boiler_us = r.at_us;
      have_boiler = true;
      if (fresh) last_boiler_ntc_mv = ntc_mv;
    } else if (r.mode == DisplayBus::Mode::SETPOINT || r.mode == DisplayBus::Mode::TARGET) {
      // A SETPOINT frame is the number being dialled in; see noteSetpoint().
      if (r.mode == DisplayBus::Mode::SETPOINT) shown_setpoint_c = r.temp_c;
      // AND THEY INVALIDATE the last one. Several non-boiler values decode
      // as TEMPERATURE: a blink's first cycle (it is recognised at its
      // second onset), steam's steady 165 for as long as steam holds
      // temperature (minutes), and a held-button ramp. A later SETPOINT or
      // TARGET frame marks them untrustworthy, so a pour after it records
      // "the machine did not say". THIS SHORTENS THE EXPOSURE; IT DOES NOT
      // CLOSE IT: a pour that starts inside one of those windows, before the
      // next blink frame, still stores the value
      // (docs/reference/display-bus.md, "What the stored boiler temperature
      // means").
      have_boiler = false;
    }
    if (fresh) onTimerFrame(r);
    if (fresh) noteSetpoint(r);
    if (touched_latch) mc.setpoint_touched = true;
  }

  // THE TIMER, frame by frame (fresh frames only; a re-fed frame adds
  // nothing).
  //   EVERY TIMER FRAME DATES ITS RUN'S START: est = at_us − reading. A
  // frame COUNTS only when the frame just before it was TIMER too and the
  // two dates agree within RUN_AGREE_US. A real run gives the same date
  // frame after frame; a misdecoded seconds digit moves it by a second or
  // more, so such a misread counts for nothing, and neither does the frame
  // after it. A tenths digit off by one or two passes the pair rule; the
  // rise rule below keeps it out of the run's value. (Seen live: one idle
  // frame decoded as TIMER " 95" between two temperature frames; taken
  // alone it would overwrite a 28 s shot with 9.5 s.)
  //   A RUN IS ITS DATE, TAKEN WHILE IT COUNTS UP: a counted frame whose date
  // matches the run's latest RISING frame continues it, across a dropout or
  // a loop() stall. THE DISPLAY HOLDS THE FINAL VALUE ~5 s AFTER PUMP-OFF
  // (captures: 105 and 210, each for ~5.1 s), and a held value's date walks
  // forward with the clock, so a frame showing the run's own maximum keeps
  // the run without moving its date.
  //   ANYTHING ELSE IS A CANDIDATE, and becomes the run only once later
  // counted frames with the same date have read HIGHER twice: a run that
  // counts. A real restart, flush or brew does so within ~0.3 s; a misread
  // that repeats (two idle " 95" frames, the same wrong digit twice) does
  // not, so it never replaces the run, never locks the real one out, and
  // never becomes a shot's timer. Simpler rules (a bound on high readings,
  // a two-frame restart, a gap rule, "no run predates the last") each
  // leave a frame that can set a run's value or date.
  //   last_rise_us: when the run last counted up. onPourStart() carries the
  // run only if that was within TIMER_LIVE_US (a pump running now), never
  // a held final value, and never what the last shot stored.
  void onTimerFrame(const DisplayBus::Reading& r) {
    if (r.mode != DisplayBus::Mode::TIMER) {
      have_prev_est = false;
      run_broken = true;                            // see the blind-spot branch
      // Retire a run unseen for RUN_RECENT_US. Idle frames come every ~41 ms,
      // so while the machine is on this happens long before micros() wraps
      // (~71.6 min) and an old run's times could look recent again. With
      // the machine off the bus is silent and nothing retires it; carrying
      // it then needs a pour within 0.5 s of a wrap
      // (docs/reference/display-bus.md, "What the firmware stores as the
      // shot timer", known limits).
      if (have_glass_run && (uint32_t)(r.at_us - run_seen_us) > RUN_RECENT_US)
        have_glass_run = false;
      return;
    }
    const uint32_t est = r.at_us - (uint32_t)r.timer_dl * 100000u;
    const bool counts = have_prev_est && near(est, prev_est);
    // A RISE NEEDS BOTH FRAMES OF THE PAIR: the value the run has surely
    // reached is the lower of the two. A digit misread by a tenth or two
    // moves a frame's date by only 0.1-0.2 s, inside RUN_AGREE_US, so under
    // the pair rule alone one frame read 106 for 105 would raise the stored
    // timer and refresh liveness. Each value shows on 2-3 frames, so this
    // costs one frame per tick.
    const uint16_t sure_dl = r.timer_dl < prev_dl ? r.timer_dl : prev_dl;
    // The frame that showed sure_dl itself (the later one if both did).
    const uint32_t sure_at = r.timer_dl <= prev_dl ? r.at_us : prev_at;
    prev_est = est;
    prev_dl = r.timer_dl;
    prev_at = r.at_us;
    have_prev_est = true;
    if (!counts) return;
    const bool recent = have_glass_run
                     && (uint32_t)(r.at_us - run_seen_us) <= RUN_RECENT_US;
    // A RUN ADVANCES NO FASTER THAN TIME PASSES UNSEEN: two ticks of slack
    // (the pair's lag, a skipped frame) plus one per 100 ms since a frame
    // last showed a value at or below run_dl (run_at_us). While the display
    // is in view and counting, or once a hold is confirmed, that is 2-3 (in
    // the ~0.5 s before a hold is confirmed a few more: +5 measured), so a
    // misread pair dated to match the run (+N s about N s into the hold)
    // cannot raise it by seconds (replayed with an injected misread on real
    // captures: 115 for 105).
    // After a dropout or a loop() stall it grows with the gap, and
    // run_at_us moves only on a frame that showed run_dl or less, so the
    // first frames after the gap cannot spend it and lock the run out.
    const uint32_t allow = 2u + (uint32_t)(r.at_us - run_at_us) / 100000u;
    const bool within = sure_dl <= (uint32_t)run_dl + allow;
    bool new_run = false;
    if (recent && near(est, run_last_est)) {
      // A HELD run has stopped: once the display has shown its final value,
      // date walking, for HOLD_US (run_held, below) the pump is off, and a
      // run never resumes; a restart is a new date. So nothing raises it
      // after that. Without the run_held check a misread pair of +N s about
      // N s into the hold would match its date and be taken as a rise, into
      // the shot or a draw.
      if (sure_dl > run_dl && !run_held && within) {  // counting: the run goes on
        run_broken = false;
        run_at_us = sure_at;
        run_dl = sure_dl;
        run_last_est = est;
        last_rise_us = r.at_us;
        if ((int32_t)(est - run_start_us) < 0) run_start_us = est;
      } else {
        // Its date, but no rise: nothing to store. Falling through would
        // let a misread pair whose date matched (+N s, ~N s into the hold)
        // push the old run into a hot-water draw's empty pour.
        run_seen_us = r.at_us;
        if (r.timer_dl <= run_dl) run_at_us = r.at_us;
        return;
      }
    } else if (recent && r.timer_dl <= run_dl && r.timer_dl + 5u >= run_dl) {
      // The final value, held, or up to five tenths below it, which is as
      // far as a misread can raise the run before the hold is confirmed.
      // With a narrower band the true held frames match nothing after such
      // a raise and the hold is never recognised. A new run starts at 000
      // and is never this close. Held once HOLD_US has passed since the run
      // last rose: a 2-3 frame misread landing on run_dl mid-run crosses
      // the date window too, but within ~0.1 s of a rise, and must not
      // freeze the run. It refreshes run_at_us only once the hold is
      // confirmed: before that it may be a misread mid-run, and refreshing
      // then would starve the real run's next rise (case 41 of
      // machine_context_test).
      run_seen_us = r.at_us;
      if ((uint32_t)(r.at_us - last_rise_us) >= HOLD_US) run_held = true;
      if (run_held) run_at_us = r.at_us;
      return;
    } else if (recent && !run_held && !run_broken && sure_dl > run_dl && within
               && sure_dl == r.timer_dl) {
      // THE FINAL VALUE AFTER A BLIND SPOT AT PUMP-OFF: higher than the last
      // rise seen, date walked (the display is holding it), and only TIMER
      // frames since: a blind spot, not idle time with a glitch in it.
      // Taken as the run's value without refreshing liveness, so the hold
      // is recognised from here. Unrecognised, its frames would become
      // candidates and a misread pair could reach a draw.
      run_dl = sure_dl;
      run_seen_us = run_at_us = r.at_us;
      if (!stopped) {
        // Only into the pour this run belongs to: the one already holding it,
        // or one with no run yet whose FIRST DRIP came while this run was
        // still going (run_start + its final value). A hot-water draw
        // confirmed during the blind spot drips after pump-off and gets
        // nothing (else a draw 0.8 s after pump-off would store the brew's
        // 10.5 s); a brew whose POURING was confirmed late, inside a stall
        // or dropout, drips mid-run and gets its run (else it would store
        // 0 for 10.5 s).
        const uint32_t run_end_us = run_start_us + (uint32_t)run_dl * 100000u;
        if (n_runs > 0 && runs[n_runs - 1].start_us == run_start_us) {
          runs[n_runs - 1].dl = run_dl;
          mc.machine_timer_dl = run_dl;
        } else if (n_runs == 0 && (int32_t)(pour_t0_us - run_end_us) < 0
                   && (int32_t)(pour_t0_us - run_start_us) >= 0) {
          pushRun();
          mc.machine_timer_dl = run_dl;
        }
      } else if (timer_follow) {
        mc.machine_timer_dl = run_dl;
      }
      return;
    } else if (have_cand && near(est, cand_last_est)
               && (uint32_t)(r.at_us - cand_seen_us) <= RUN_RECENT_US) {
      cand_seen_us = r.at_us;
      if (sure_dl <= cand_dl) return;
      // It counted up. TWICE makes it a run: a real restart, flush or brew
      // ticks every 100 ms, so it does so within ~0.3 s; a misread pair on
      // a held value (one the tracker did not recognise as the hold: a
      // blind spot at pump-off, watching from mid-hold, a slow loop) rises
      // once and falls back, and promoted on that one rise it would reach
      // a hot-water draw.
      cand_dl = sure_dl;
      cand_last_est = est;
      if (++cand_rises < 2) return;
      new_run = true;
      have_glass_run = true;
      run_dl = sure_dl;
      run_held = false;
      run_broken = false;
      run_at_us = sure_at;   // the frame that showed it: r.at_us would, after
                             // a stall, spend the gap's allowance and store 0
      run_start_us = (int32_t)(cand_start_us - est) < 0 ? cand_start_us : est;
      run_last_est = est;
      last_rise_us = r.at_us;
      have_cand = false;
    } else {
      have_cand = true;
      cand_dl = r.timer_dl;
      cand_rises = 0;
      cand_start_us = cand_last_est = est;
      cand_seen_us = r.at_us;
      return;
    }
    run_seen_us = r.at_us;
    if (!stopped) {
      // DURING THE POUR the shot takes the latest run: a new run is a new
      // brew (a manual stop-and-restart takes the restart). Every run of the
      // pour is kept, oldest dropped past N_RUNS, so onPourStop() can go back
      // to the one in force at the stop however many came after it (a scale
      // lost mid-pour is completed up to 65 s on).
      if (new_run || n_runs == 0) pushRun();   // n_runs 0: none since pour start
      runs[n_runs - 1] = { run_start_us, run_dl };
      mc.machine_timer_dl = run_dl;
    } else if (new_run) {
      // AFTER THE STOP another run that counts (a flush pressed while
      // SETTLING) means the shot's pump run is over: frozen for good.
      timer_follow = false;
    } else if (timer_follow) {
      // The run in force at the stop goes on counting -- the pump can
      // outlast a flat scale.
      mc.machine_timer_dl = run_dl;
    }
  }
  static bool near(uint32_t a, uint32_t b) {
    const int32_t d = (int32_t)(a - b);
    return (d < 0 ? -d : d) <= (int32_t)RUN_AGREE_US;
  }

  // `ntc` was switched: the reading kept with the last temperature frame
  // was taken under the other setting. The next new frame brings its own.
  void forgetNtc() { last_boiler_ntc_mv = INT16_MIN; }

  // The display tap was switched off or on, or re-attached: a setpoint seen
  // before it may no longer be the machine's, because it could have been
  // edited while nothing watched. An edit already pending STAYS pending:
  // switching the tap mid-edit must not turn "unconfirmed" back into "carry
  // the old one".
  void forgetSetpoint() {
    last_setpoint_dc = INT16_MIN;
    shown_setpoint_c = blinked_setpoint_c = INT16_MIN;
  }

  // MACHINE ON-TIME, from the display bus, which is silent while the
  // machine is switched off (no frames at all). The first frame since
  // watching started goes to onFirstFrame() (below); later frames to
  // onBusFrame() with millis() and the time of the PREVIOUS poll, which
  // found no new frame.
  //   Only WITNESSED silence counts: frames are decoded when loop() polls, so
  // a loop blocked for 10 s or more (selftest, a drive sweep, a slow upload)
  // looks like a silent bus without being one. The gap that matters is from
  // the last frame to the last poll that still saw none; a blocked loop
  // adds nothing to it. A flag for "the board was blind" would not do: it
  // lingers while the machine is off and hides the next real power-on, and
  // it misses stalls just under 10 s.
  //   THE POWER-ON SHAPE (docs/reference/display-bus.md, "Power-on", two
  // boots byte-identical): rails up at 0; a ~1.1 s initialisation burst the
  // decoder rejects; then ~3 s with NO transactions while U2.4 shows; the
  // first counted frame at +4.1 s. A running machine sends a frame every
  // ~41 ms. So, for the FIRST frame since watching started (boot,
  // watchBusAgain), onFirstFrame() judges:
  //   - at least POWERUP_SILENCE_MS of whole capture before it: a power-up,
  //     seen whole or in part, including board and machine powered up by
  //     one switched strip, where the board misses the burst. Not flagged.
  //     Judged on the FRAME'S OWN TIME (the decoder's, from the ISR edge
  //     stamps), not when loop() got to it; the tap is enabled first thing
  //     in setup() and the ring is drained through the 2 s wait and between
  //     bring-up steps (not during the LittleFS mount), so the +4.1 s
  //     frames are not lost to a ring full of the init burst. Silence
  //     counts only from when capture was whole: the tap's enable, or the
  //     drain after the ring's latest drop. So a drop during the init burst
  //     does not hide the silence after it, and a frame drained from a full
  //     ring is not mistaken for the first.
  //   - sooner: the machine was already running; MACHINE_ON_LOWER_BOUND.
  //   Later frames go to onBusFrame(): one after more than
  // MACHINE_OFF_GAP_MS of witnessed silence is a power cycle. The threshold
  // stays long because a running bus has been seen to drop frames for
  // seconds, cause not identified (docs/reference/record-format.md,
  // "Machine on-time and pump idle"). KNOWN LIMIT: such a dropout of 0.5 s or
  // more starting right at watch start would read a running machine as a
  // power-up; nothing shows it has happened, nothing rules it out.
  //   RAW, invariant 3: machine_on counts from the first COUNTED frame. The
  // machine was powered ~STARTUP_MS before it (0.1 s or so either way:
  // skip_first can spend the first frame on the watch-start path); analysis
  // adds it. Values from firmware 0.15.0 and 0.15.1 are therefore on the
  // same footing.
  //   A frame is stamped when polled in onBusFrame(), so a power cycle
  // during a blocked loop is anchored at the end of the block.
  static constexpr uint32_t MACHINE_OFF_GAP_MS = 10000;
  static constexpr uint32_t POWERUP_SILENCE_MS = 500;
  static constexpr uint32_t STARTUP_MS = 4100;   // documentation: rails up to first frame
  // The first frame since watching started, at its own time frame_ms;
  // silence_ms since watching started (0 when frames may have been lost);
  // poll_ms when it was polled. last_bus_ms is the POLL time, as everywhere
  // else, so the blind time between the frame and its poll never counts as
  // witnessed silence.
  void onFirstFrame(uint32_t frame_ms, uint32_t silence_ms, uint32_t poll_ms) {
    bus_on_since_ms = frame_ms;
    bus_lower_bound = silence_ms < POWERUP_SILENCE_MS;
    bus_seen = true;
    last_bus_ms = poll_ms;
  }
  bool busSeen() const { return bus_seen; }
  // The silence to judge a first frame on: how long the bus was WATCHED
  // WHOLE before it -- frame_ms − capture_ok_ms, where capture_ok_ms is the
  // tap's enable or the drain that emptied the ring after its latest drop
  // (main.cpp). A frame from before capture_ok_ms (drained from the ring
  // after a later drop) gets 0. Signed, so a wait of 24.8 days or more also
  // reads 0 -- a lower bound, the safe direction. Pure, for the host tests.
  static uint32_t firstFrameSilence(uint32_t frame_ms, uint32_t capture_ok_ms) {
    const int32_t d = (int32_t)(frame_ms - capture_ok_ms);
    return d > 0 ? (uint32_t)d : 0;
  }
  void onBusFrame(uint32_t now_ms, uint32_t prev_poll_ms) {
    if (!bus_seen) {
      // No first-activity judgement was made (the firmware always makes one,
      // onFirstFrame): poll time counts blind loop time as silence, so the
      // only safe reading is "already running" -- a lower bound.
      (void)prev_poll_ms;
      onFirstFrame(now_ms, 0, now_ms);
      return;
    } else if ((uint32_t)(prev_poll_ms - last_bus_ms) > MACHINE_OFF_GAP_MS) {
      // Unsigned: last_bus_ms was set at a poll no later than prev_poll_ms,
      // and a signed compare would miss a power-on after 24.8 days off.
      bus_on_since_ms = now_ms;                  // watched it go quiet: off, then on again
      bus_lower_bound = false;
    }
    last_bus_ms = now_ms;
  }
  // The display tap was switched or re-attached, or the board just booted:
  // what the bus did before is unknown from here on.
  void watchBusAgain(uint32_t now_ms) {
    bus_seen = false;
    watch_since_ms = now_ms;
  }

  // Is the machine's shot timer counting NOW (a run that counted up within
  // TIMER_LIVE_US), i.e. a pump running a timed brew or flush? The same
  // test onPourStart() carries a run by. Not "the display is in TIMER
  // mode": it holds the final value ~5 s after pump-off. A hot-water draw
  // is not timed, so it never reads true. The detector's pump hold uses
  // runFacts() below instead, judged per sample.
  bool timerCounting(uint32_t now_us, bool display_live) const {
    return display_live && have_glass_run
        && (uint32_t)(now_us - run_seen_us) <= RUN_RECENT_US
        && (uint32_t)(now_us - last_rise_us) <= TIMER_LIVE_US;
  }

  // The run on the glass, for ShotDetector::PumpRun: when it started
  // (refined by a fraction of a second as frames arrive; a new run, such as
  // a flush pressed after a shot, moves it by its whole distance) and when
  // it last counted up, both in micros(). False when there is no run, or it
  // was last seen more than RUN_RECENT_US before at_us.
  bool runFacts(uint32_t at_us, uint32_t& start_us, uint32_t& rise_us) const {
    if (!have_glass_run || (uint32_t)(at_us - run_seen_us) > RUN_RECENT_US) return false;
    start_us = run_start_us;
    rise_us = last_rise_us;
    return true;
  }

  // Call when the detector reaches POURING. Takes the temperature from
  // before the pump started, which is the only time it is readable, and
  // keeps whatever the timer has reached for this brew.
  //   THE TIMER IS KEPT ONLY IF A RUN IS COUNTING NOW (it counted up within
  // TIMER_LIVE_US), because then it is this pour's pump: POURING is
  // confirmed while the pump runs. A held final value is not: the display
  // keeps it ~5 s after pump-off, and a hot-water draw pressed inside that
  // hold would store the previous run's timer. If the timer were kept
  // unconditionally (as before firmware 0.16.1), a pour with no timer of
  // its own (a hot-water draw, which the display does not time; the
  // display tap off or stale) would store the PREVIOUS brew's or flush's
  // timer. Dropping it costs nothing
  // while the run goes on: its next counted frames put it back in the pour.
  // It costs the value when the timer has stopped counting by the time
  // POURING is confirmed (first drip + POUR_HOLD_MS (~300 ms) + BLE and
  // loop latency), i.e. the pump stopped at or just after first drip: then
  // 0, "no timer seen", not another run.
  //   Nothing is reset when the shot is written: the liveness rule above
  // does that job (case 16 of machine_context_test fails without it).
  // display_live: the display bus is on and decoding now. Without it the
  // remembered setpoint is not stamped, because an edit could be going
  // unseen, and no timer is carried.
  // t0_us: the detector's backdated first drip, in micros() (main.cpp
  // derives it from started_at_ms); 0 = now. It decides whether a run whose
  // held value is first seen after a blind spot is this pour's (onTimerFrame).
  void onPourStart(uint32_t now_us, bool display_live = true, uint32_t t0_us = 0) {
    pour_t0_us = t0_us ? t0_us : now_us;
    // Unsigned differences; a run unseen for RUN_RECENT_US is retired in
    // onTimerFrame, so a rise one micros() wrap ago cannot look recent.
    const bool run_live = timerCounting(now_us, display_live);
    uint16_t timer_carry = run_live ? run_dl : 0;
    n_runs = 0;
    if (timer_carry > 0) {
      pushRun();
      runs[0] = { run_start_us, run_dl };
    }
    stopped = false;
    timer_follow = false;
    // Field by field, not `mc = MachineContext{}`: that builds a ~530-byte
    // temporary on the loop task's 8 KB stack in the middle of the sample
    // drain. pre_pulse_ms needs no clearing: only pre_pulse_count entries
    // of it are ever read.
    mc.boiler_temp_start_dc = INT16_MIN;
    mc.ntc_start_mv         = INT16_MIN;
    mc.setpoint_touched     = false;
    mc.setpoint_pending     = false;
    mc.pump_line            = PUMP_NONE;
    mc.pump_lead_ms         = PUMP_LEAD_NONE;
    mc.pre_pulse_total      = PRE_PULSES_NONE;
    mc.pre_pulse_flags      = 0;
    mc.pre_pulse_count      = 0;
    mc.machine_timer_dl = timer_carry;
    // The setpoint as it stood when the pour began: an edit DURING the shot
    // applies to the next one. Kept across shots, unlike everything above.
    mc.setpoint_dc = display_live ? last_setpoint_dc : INT16_MIN;
    // An edit begun and not confirmed before this pour: this shot's setpoint
    // is unknown and the server must not carry one onto it, or across it
    // (noteSetpoint). Its OWN flag (SETPOINT_PENDING), not setpoint_touched:
    // a pending brew-temperature edit says nothing about pre-infusion, and
    // touched also stops that carry and rules the shot out of a noise-floor
    // run.
    mc.setpoint_pending = setpoint_pending;
    // It marks ONE shot. The server carries nothing across that shot, so
    // later ones get what was typed on it, or nothing. A pending that
    // waited for a confirmation instead would stick for the rest of the
    // boot when the pump's timer ends the blinking. The setpoint itself
    // stays unknown until the next confirmed edit.
    setpoint_pending = false;
    if (have_boiler && (uint32_t)(now_us - last_boiler_us) < BOILER_MAX_AGE_US) {
      mc.boiler_temp_start_dc = last_boiler_dc;
      mc.ntc_start_mv = last_boiler_ntc_mv;
    }
  }

  // Call when the detector leaves POURING for SETTLING (the stop is
  // confirmed) and again at completion, for a shot that finished straight
  // from POURING (a lift during the pour, a scale lost mid-pour). FREEZES
  // THE TIMER AT THE STOP. Were it read at completion instead (after the
  // 5 s settle, as before firmware 0.16.1), a flush pressed while SETTLING
  // would restart the timer and the shot would store the flush's run.
  // ms_since_stop: how long ago the detector's (backdated) stop was,
  // millis() now − (started_at_ms + stop_ms); the stop is confirmed
  // STOP_WINDOW_MS after it, so a restart in that window has already
  // replaced the value and is undone here. After this, only the run in
  // force at the stop may keep counting (onTimerFrame). Repeat calls before
  // the next onPourStart() do nothing.
  //   KNOWN LIMITS: a flush pressed after pump-off but before the stop (the
  // cup still dripping, the weight not yet flat) is the latest run AT the
  // stop and is stored as the shot's, followed to its full length, which can
  // be above or below the shot's own; N_RUNS (eight) or more new runs
  // between the stop and this call push the shot's run out (0); the stop
  // time is the scale's BLE arrival time, ~100-200 ms late.
  void onPourStop(uint32_t now_us, uint32_t ms_since_stop) {
    if (stopped) return;
    stopped = true;
    const uint32_t stop_us = now_us - ms_since_stop * 1000u;
    // The newest run of this pour that began at or before the stop. Every
    // entry was live at pour start or began during the pour, so its start is
    // minutes old at most and the signed compare cannot wrap.
    mc.machine_timer_dl = 0;
    timer_follow = false;
    for (int i = (int)n_runs - 1; i >= 0; i--) {
      if ((int32_t)(runs[i].start_us - stop_us) > 0) continue;   // began after the stop
      mc.machine_timer_dl = runs[i].dl;
      // The newest run is the one on the glass: it may keep counting if the
      // pump is still on (onTimerFrame).
      timer_follow = i == (int)n_runs - 1 && runs[i].dl > 0;
      break;
    }
  }

  // A lever press that runs the pump (1Cup, 2Cup, hot water — never steam),
  // backdated to the press edge, from a witnessed (non-synthetic) event.
  // Each press is remembered whether it STARTED the pump or stopped it: the
  // board latches, so the poller cannot tell the two apart. resolvePump()
  // sorts that out from the shot's own timing.
  // idle_ms: how long the pump had stood idle before this press, the
  // caller's PulseLog::idleBefore(); PUMP_IDLE_NONE when not known.
  void onPumpPress(uint8_t line, uint32_t pressed_at_ms, uint32_t idle_ms = PUMP_IDLE_NONE) {
    if (line == PUMP_NONE) return;
    presses[press_head] = { line, pressed_at_ms, idle_ms };
    press_head = (uint8_t)((press_head + 1) % N_PRESSES);
    if (press_count < N_PRESSES) press_count++;
  }

  // Call AT POUR START, right after onPourStart(), with the detector's t=0
  // (millis(), the backdated first-drip crossing, known from the moment
  // the detector enters POURING). Attributes the LATEST remembered press at
  // or before t=0 and no more than PUMP_LEAD_MAX_MS before it. Resolving
  // here rather than at completion means presses made during the shot (the
  // stop press, a flush started while it settles) cannot push the start
  // press out of the ring.
  //
  // KNOWN LIMITS. (1) If this shot's start press was never confirmed (the
  // poller's two-poll debounce can miss a very fast press), an earlier
  // flush's stop press within the window is attributed instead — wrong
  // lever possible, lead too long. Nothing here can see that. (2) A
  // stop-and-restart before first drip (a manual pre-infusion) attributes
  // the restart, so the lead leaves out the first pump run. (3) t=0 is the
  // scale sample's ARRIVAL time, so the lead includes the BLE delay (~10 Hz
  // plus link latency, unmeasured, roughly 100-200 ms).
  static constexpr uint32_t PUMP_LEAD_MAX_MS = 60000;
  void resolvePump(uint32_t t0_ms) {
    mc.pump_line = PUMP_NONE;
    mc.pump_lead_ms = PUMP_LEAD_NONE;
    mc.pump_idle_ms = PUMP_IDLE_NONE;
    mc.machine_on_ms = MACHINE_ON_NONE;
    mc.machine_on_flags = 0;
    bool found = false;
    uint32_t best_lead = 0;
    for (uint8_t i = 0; i < press_count; i++) {
      const Press& p = presses[i];
      uint32_t lead = t0_ms - p.at_ms;
      if ((int32_t)lead < 0 || lead > PUMP_LEAD_MAX_MS) continue;  // after t=0, or too old
      if (!found || lead < best_lead) {
        found = true;
        best_lead = lead;
        mc.pump_line = p.line;
        mc.pump_lead_ms = lead;
        mc.pump_idle_ms = p.idle_ms;
        // On-time at the PRESS, from the bus: only while the machine is on
        // (frames seen within the gap before t=0) and on since before it.
        // Signed: t=0 is backdated to first drip, so the newest frame is
        // normally AFTER it.
        if (bus_seen && (int32_t)(t0_ms - last_bus_ms) <= (int32_t)MACHINE_OFF_GAP_MS
            && (int32_t)(p.at_ms - bus_on_since_ms) >= 0) {
          mc.machine_on_ms = p.at_ms - bus_on_since_ms;
          mc.machine_on_flags = bus_lower_bound ? MACHINE_ON_LOWER_BOUND : 0;
        } else {
          mc.machine_on_ms = MACHINE_ON_NONE;
          mc.machine_on_flags = 0;
        }
      }
    }
  }

  // Call when the shot completes. If pour start found no press, look again:
  // the poller drains after the scale samples in loop(), so a press whose
  // first drip came within ~300 ms (or during a slow loop) is confirmed,
  // backdated to its edge, before t=0, only after the POURING transition.
  // A press already found at pour start is kept; this only fills a gap.
  void resolvePumpIfUnknown(uint32_t t0_ms) {
    if (mc.pump_line == PUMP_NONE) resolvePump(t0_ms);
  }

  // Call at the POURING transition with millis() then: that is when
  // beginPour() takes inlet_pulses' base, so a pre-drip window ending here
  // meets it. pre_pulse_total + the last inlet_pulses counts the press to
  // the stop with no pulse falling between the two.
  void notePourConfirmed(uint32_t now_ms) { confirm_ms = now_ms; }

  // Copy the pulses from this shot's press to pour confirmation out of the
  // log, as ms after the press. Call at pour start after resolvePump() and
  // notePourConfirmed() (the log holds ~22 s, so the pulses are surely
  // still there) and again at completion only if pour start found no press
  // (resolvePumpIfUnknown()), when they may be gone: the COMPLETE flag then
  // says so. Both end at the noted confirmation. The window is clamped to
  // 65535 ms so no offset saturates. Does nothing without a press, so the
  // record says "not captured" rather than "no pulses".
  void capturePrePulses(const PulseLog& log, uint32_t t0_ms) {
    if (mc.pump_line == PUMP_NONE || mc.pump_lead_ms == PUMP_LEAD_NONE) return;
    const uint32_t from_ms = t0_ms - mc.pump_lead_ms;
    uint32_t end_ms = confirm_ms;
    if ((int32_t)(end_ms - t0_ms) < 0) end_ms = t0_ms;           // never before t=0
    if (end_ms - from_ms > 0xFFFFu) end_ms = from_ms + 0xFFFFu;  // offsets fit u16
    bool complete = false;
    uint16_t copied = 0;
    uint16_t total = log.extract(from_ms, end_ms, mc.pre_pulse_ms,
                                 PRE_PULSES_MAX, &copied, &complete);
    mc.pre_pulse_total = total >= PRE_PULSES_NONE ? (uint16_t)(PRE_PULSES_NONE - 1) : total;
    mc.pre_pulse_count = copied;
    mc.pre_pulse_flags = complete ? PRE_PULSES_COMPLETE : 0;
  }
  bool prePulsesCaptured() const { return mc.pre_pulse_total != PRE_PULSES_NONE; }

  // Switch sensing turned off or back on: remembered presses describe a
  // tap state that may no longer hold, so forget them.
  void clearPresses() { press_head = press_count = 0; }

  const MachineContext& context() const { return mc; }

private:
  struct Press { uint8_t line; uint32_t at_ms; uint32_t idle_ms; };
  static constexpr uint8_t N_PRESSES = 4;
  Press   presses[N_PRESSES] = {};
  uint8_t press_head = 0;
  uint8_t press_count = 0;
  uint32_t confirm_ms = 0;
  // On-time state (onFirstFrame, onBusFrame).
  bool     bus_seen = false;
  bool     bus_lower_bound = true;
  uint32_t bus_on_since_ms = 0;
  uint32_t last_bus_ms = 0;
  uint32_t watch_since_ms = 0;

  MachineContext mc;
  // Timer-run state (onTimerFrame, onPourStart, onPourStop).
  bool     have_prev_est = false;   // the frame before was TIMER, dating prev_est
  uint32_t prev_est = 0;
  uint16_t prev_dl = 0;             // and read prev_dl
  bool     have_glass_run = false;  // a run has counted up since boot
  uint16_t run_dl = 0;              // the run on the glass: its highest reading
  uint32_t run_start_us = 0;        // its earliest date
  uint32_t run_last_est = 0;        // the date of its latest rising frame
  uint32_t run_seen_us = 0;         // its latest counted frame, held ones too
  bool     run_held = false;        // its final value has been held: it has stopped
  uint32_t run_at_us = 0;           // latest frame showing run_dl or less
  uint32_t pour_t0_us = 0;          // this pour's first drip (onPourStart)
  bool     run_broken = false;      // a non-TIMER frame since its last rise
  uint32_t prev_at = 0;             // the previous frame's time
  uint8_t  cand_rises = 0;          // rises seen in the candidate (2 promote it)
  uint32_t last_rise_us = 0;        // when it last counted up
  bool     have_cand = false;       // a counted pair of another date, not yet rising
  uint16_t cand_dl = 0;
  uint32_t cand_start_us = 0;
  uint32_t cand_last_est = 0;
  uint32_t cand_seen_us = 0;
  // The pour's runs, oldest first (onPourStart carries a live one in; each
  // new run before the stop adds one). onPourStop picks from these.
  struct Run { uint32_t start_us; uint16_t dl; };
  static constexpr uint8_t N_RUNS = 8;
  Run      runs[N_RUNS] = {};
  uint8_t  n_runs = 0;
  void pushRun() {
    if (n_runs == N_RUNS) {
      for (uint8_t k = 1; k < N_RUNS; k++) runs[k - 1] = runs[k];
      n_runs--;
    }
    runs[n_runs++] = { run_start_us, run_dl };
  }
  bool     stopped = false;         // onPourStop() seen for this shot
  bool     timer_follow = false;    // after the stop: the stop's run may keep counting
  int16_t  last_boiler_dc = INT16_MIN;
  int16_t  last_boiler_ntc_mv = INT16_MIN;   // the tap, at that frame
  int16_t  last_setpoint_dc = INT16_MIN;
  bool     setpoint_pending = false;         // an edit begun, not confirmed (see noteSetpoint)
  int16_t  shown_setpoint_c = INT16_MIN;     // SETPOINT value now shown, not yet blinked
  int16_t  blinked_setpoint_c = INT16_MIN;   // the last value that blinked

  // The setpoint is the value that BLINKS. An edit ends with the display
  // blinking the new value for ~3 s (six or more blinks in the buttons and
  // setup-menu captures), so a value counts once it has been shown as
  // SETPOINT and then blanked, TWICE IN A ROW with the same value. That
  // keeps out a ramp's passing values (no blank between them), the steady
  // frames after the blink stops, which still decode as SETPOINT for
  // ~0.6 s and could be the boiler after a large edit, and a single
  // misread frame. The range check keeps out anything that is not a brew
  // temperature; the SET UP menu's values never decoded as SETPOINT.
  // TARGET (steam's 165, the 95 it cools back to) is the machine moving
  // its own target and is never taken. NOT persisted: after a reboot it is
  // unknown until the next edit, and the server carries the last value
  // meanwhile.
  void noteSetpoint(const DisplayBus::Reading& r) {
    if (r.mode == DisplayBus::Mode::SETPOINT) return;          // shown; see onReading
    if (r.mode == DisplayBus::Mode::BLANK) {
      if (shown_setpoint_c == INT16_MIN) return;               // still the same blank
      const int16_t v = shown_setpoint_c;
      shown_setpoint_c = INT16_MIN;
      const bool in_range = inSetpointRange(v);
      const int16_t prev = blinked_setpoint_c;
      const bool prev_deviant = deviant(prev);
      if (v == prev && in_range) {
        last_setpoint_dc = (int16_t)(v * 10);
        setpoint_pending = false;
      }
      // TWO blinks in a row that are not the remembered value and do not
      // agree: an edit is passing through values. One alone is ignored: a
      // misread frame on an edit's last blink would otherwise set this for
      // the rest of the boot. A real new value confirms on its second blink
      // anyway, and a lever pressed before that is caught by the TIMER rule
      // below.
      else if (deviant(v) && prev_deviant)
        // A DIFFERENT value blinked: an edit is under way (or a misread),
        // so the remembered setpoint is no longer known to be the machine's
        // until the new one confirms. Without this a shot pulled in the
        // second before confirmation records the pre-edit value as the
        // machine's, and so does every shot after it. The steady frames
        // after a blink stops are never followed by a blank, so they cannot
        // clear it.
        //
        // Clearing alone would only relabel the old value: the server would
        // carry it from the last shot. So the edit is also PENDING, and a
        // shot pulled while it is carries the SETPOINT_PENDING flag
        // (onPourStart): the server records no brew temperature on it and
        // carries none across it until a value is confirmed, or typed on a
        // later shot.
      {
        last_setpoint_dc = INT16_MIN;
        setpoint_pending = true;
      }
      blinked_setpoint_c = v;
      return;
    }
    // The pump's TIMER cutting off a run whose latest value was a different
    // one: the lever was pressed mid-edit, and the new value will never get
    // to confirm. Pending, so the old value is not stamped as the machine's.
    // An edit's first two blinks decode as TEMPERATURE, so a one-degree
    // edit can reach the lever with a single SETPOINT blink; without this
    // rule the old value would go out as 'display' on every shot until the
    // next edit. A TEMPERATURE frame ending the run, the normal end of an
    // edit, leaves a lone different blink ignored: a misread.
    // KNOWN LIMITS: a lever pressed before the new value has shown as
    // SETPOINT even once (~1 s after the press) is not seen; nor is one
    // pressed while a re-edit's first new value shows during the confirmed
    // value's own blinking, before it blanks (the blinked value decides);
    // and one decoded non-TIMER frame between the first two TIMER frames
    // resets the run. The decoded button bits would settle the first two,
    // and are not used yet.
    //
    // TWO TIMER frames in a row, like onTimerFrame above: a stray TIMER
    // frame has been seen live, so the first one leaves the run as it is.
    // And the value that BLINKED decides, the shown one only if nothing has
    // blinked yet in this run: after an edit confirms, the display can keep
    // showing a different number for ~0.6 s (the steady tail), and a lever
    // pressed then would otherwise throw the confirmed edit away.
    if (r.mode == DisplayBus::Mode::TIMER) {
      if (prev_frame_mode != DisplayBus::Mode::TIMER) return;
      const int16_t latest = blinked_setpoint_c != INT16_MIN ? blinked_setpoint_c : shown_setpoint_c;
      if (deviant(latest)) {
        last_setpoint_dc = INT16_MIN;
        setpoint_pending = true;
      }
    }
    shown_setpoint_c = blinked_setpoint_c = INT16_MIN;         // anything else breaks the run
  }
  static bool inSetpointRange(int16_t c) { return c >= SETPOINT_MIN_C && c <= SETPOINT_MAX_C; }
  // A dialled brew temperature that is not the remembered setpoint.
  bool deviant(int16_t c) const { return inSetpointRange(c) && (int32_t)c * 10 != last_setpoint_dc; }
  uint32_t last_boiler_us = 0;
  bool     have_boiler = false;
  DisplayBus::Mode last_frame_mode = DisplayBus::Mode::NONE;
  DisplayBus::Mode prev_frame_mode = DisplayBus::Mode::NONE;
  uint32_t last_frame_us = 0;
  bool     have_frame = false;
};
