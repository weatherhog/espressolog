// Which number the PWA shows as a shot's time. Plain functions, kept out of
// components.jsx, which may export only components (react-refresh lint).

// The headline shot time is the machine's own: pump on to pump off, the
// number on the display and the one recipes mean by "25-30 s" (counted from
// pump start, pre-infusion included). total_s is the scale's time, first
// drip to a flat weight, ~10 s shorter with pre-infusion.
//
// machine_timer_s is the firmware's timer reading for the shot, and it is
// not always THIS shot's run. Before 0.16.1: the previous brew on a
// hot-water draw (the display runs no timer then) or with the display tap
// off; a flush pressed inside the 5 s settle (the timer is copied at
// completion), which leaves the flush's first seconds; and before 0.9.7 a
// misread " 95" idle frame, 9.5 s. From 0.16.1 the firmware stores only a
// run it saw start, with two exceptions (docs/reference/display-bus.md,
// "What the firmware stores as the shot timer"): a flush pressed after
// pump-off but before the scale's stop is stored at its own full length,
// which can read above OR below the press-to-stop span p (for example a
// 1Cup flush after a 2Cup shot: 10.5 against 32); and a pour with no timer
// of its own, confirmed within 0.5 s of another run's last count, carries
// that run.
//
// The rule, in order:
//  - a confirmed hot-water press (pump_line 3), any firmware: rejected --
//    the display runs no timer for it, so a stored one is another run's;
//  - with a usable p, any firmware: a lopsided window, at most 3 s over p
//    and at most this far under it: 3 s on detector 0a.8 and 0a.9 (a lift
//    keeps the stop, so p - m is only the drips, ~1 s; 0a.9's hold while
//    the pump runs keeps a stop from falling much before pump-off -- a
//    lift counts only from when the hold lets go; but a sink the hold kept
//    from a lift until pump-off ends as one with stop_ms ~2.6 s after
//    pump-off, p - m ~3 s, so that rare shot's timer can be rejected --
//    check real 0a.9 records before widening), 9 s on 0a.7 and earlier
//    (a lift while settling pushed stop_ms up to ~7 s late; shot 212:
//    timer 35.9, p 42.3) or any other detector, until one is checked and
//    named here (as migrations 016/017 name the versions they judge). That
//    also catches 0.16.1's late flush, which is detector 0a.8 or 0a.9;
//  - 0.16.1+ with no usable p: trusted;
//  - older, no usable p: on a v3+ record (pump_line set) with no press
//    at all (pump_line 0), unchecked -- a missed hot-water press looks the
//    same and carries the previous brew; otherwise it stands alone if it is
//    a brew's length on 0.9.7+, else unchecked.
// A usable p: present, total_s > 0 (not a sub-5 g abort), stop_ms < 60000
// (a forced stop is not backdated).
//
// A rejected timer never disappears silently. The fallback is shown with
// the timer beside it: "disagreed" (≠) when a comparison or the hot-water
// press rejected it, "unchecked" (?) when nothing could check it. The
// cautious choice is visible, and a correct timer rejected because p is
// wrong (a borrowed press, a lift mid-pour) can still be read off the row.
// Not caught: a stale timer inside the window; on records with no switch
// data a stale timer >= 15 s (the display tap off); and on 0.16.1 a pour
// with no timer of its own, confirmed within 0.5 s of another run's last
// count, whose carried timer lands inside the window or has no p to check
// it.
// Fallbacks say what they are: "Press→stop" (p), then "Pour" (first drip
// to a flat weight, ~10 s short of the machine on a pre-infused shot).
const MIN_BREW_S = 15;
const TIMER_UNDER_P_MAX_S_0A7 = 9; // 0a.7 and earlier, or unknown
const TIMER_UNDER_P_MAX_S_0A8 = 3; // 0a.8 and 0a.9
const TIMER_OVER_P_MAX_S = 3;

function timerUnderPMax(detector) {
  // '0a.8', '0a.9' or '0a.9-rc', as 017's GLOB; not '0a.80'.
  return /^0a\.[89]($|[^0-9])/.test(detector || "") ? TIMER_UNDER_P_MAX_S_0A8 : TIMER_UNDER_P_MAX_S_0A7;
}

function firmwareAtLeast(v, want) {
  const m = /^(\d+)\.(\d+)\.(\d+)/.exec(v || "");
  if (!m) return false;
  const a = [+m[1], +m[2], +m[3]];
  for (let i = 0; i < 3; i++) if (a[i] !== want[i]) return a[i] > want[i];
  return true;
}

// "ok": the timer is this shot's; null: there is none; "disagreed" or
// "unchecked": there is one and it is not shown as the time.
function timerVerdict(shot, p) {
  const m = shot.machine_timer_s;
  if (m == null || !(m > 0)) return null;
  if (shot.pump_line === 3) return "disagreed";
  if (p != null) {
    // p is whole milliseconds and m whole tenths, so their difference is
    // a whole number of milliseconds and rounding recovers it exactly. As
    // floats, 20.1 - 11.1 is 9.000000000000002, and a timer exactly on the
    // edge of the window would be rejected.
    const under = Math.round((p - m) * 1000);
    return under <= timerUnderPMax(shot.detector_version) * 1000 && -under <= TIMER_OVER_P_MAX_S * 1000
      ? "ok" : "disagreed";
  }
  if (firmwareAtLeast(shot.firmware_version, [0, 16, 1])) return "ok";
  if (shot.pump_line === 0) return "unchecked";
  return m >= MIN_BREW_S && firmwareAtLeast(shot.firmware_version, [0, 9, 7]) ? "ok" : "unchecked";
}

// Props for the time Readout. A rejected timer shows as a mark after the
// value and as visible small text under the label (a tooltip never shows
// on a tablet); the title repeats it in words for a pointer.
export function timeReadout(shot) {
  const t = shotTime(shot);
  const props = { value: t.s?.toFixed(1) ?? "—", unit: "s", label: t.label };
  if (t.timer) {
    const sign = t.timer === "disagreed" ? "≠" : "?";
    const m = shot.machine_timer_s.toFixed(1);
    props.mark = sign;
    props.note = `${sign} ${m}s`; // short: a phone cell is ~52 px; the title says "machine timer"
    props.title = t.s == null
      ? `machine timer ${m} s ${t.timer}; no other time available`
      : `machine timer ${m} s ${t.timer}; showing ${t.label.toLowerCase()}`;
  }
  return props;
}

// { s, label, timer }: timer is "disagreed" or "unchecked" when a machine
// timer was stored and is not the value shown, else null.
export function shotTime(shot) {
  const p = shot.pump_to_stop_s != null && shot.total_s > 0 && shot.stop_ms < 60000
    ? shot.pump_to_stop_s : null;
  const v = timerVerdict(shot, p);
  if (v === "ok") return { s: shot.machine_timer_s, label: "Time", timer: null };
  const timer = v; // null, "disagreed" or "unchecked"
  if (p != null) return { s: p, label: "Press→stop", timer };
  if (shot.total_s > 0) return { s: shot.total_s, label: "Pour", timer };
  return { s: null, label: "Time", timer };
}
