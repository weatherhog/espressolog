#!/usr/bin/env python3
"""
Overshoot after the pump stops — the calibration number stop-at-weight needs.

    cd analysis && python3 overshoot.py

That measures the shots the findings below are about. --bean, --dial,
--epoch, --detector and --skip choose others, and --db another file; on the
made-up shots of `make sample` (docs/build/software.md):

    python3 overshoot.py --db ../server/sample.db --bean "Sample Espresso" \
        --dial 7.6 --detector 0a.9 --skip ""

settle_offset_g matters more than it looks: today you stop the shot by
hand when the scale reads target, so the overshoot distribution IS the
calibration data stop-at-weight needs. This is that measurement
(docs/reference/shot-detection.md, "What the data showed").

FINDINGS (2026-09-28, n=38 after exclusions)

  Overshoot is most predictable ~2 s after the stop: +0.20 g, parametric
  sigma 0.071 g. Trigger 0.2 g below target and read at +2 s and you land
  within +-0.14 g at 2 sigma -- a third of a +-0.5 g tolerance. Stop-at-
  weight is viable on this machine.

  This is a THRESHOLD TRIGGER, not a control loop, so the 12 % flow noise
  floor (docs/reference/shot-detection.md, "Noise floor") does not gate it.
  Different problem, much easier.

  Measured later than ~3 s the spread doubles, because the Bookoo's load
  cell drifts under a hot cup (see shot 57: a smooth monotonic -0.8 g over
  the final 5 s with no step anywhere). The detector's SETTLE_MS is 5000 ms,
  i.e. squarely in the drift-contaminated region -- 2500 ms would give a
  tighter yield_final_g. Not a casual change: it redefines yield_final_g
  and breaks comparability with existing shots, so it needs a detector
  version bump.

TWO EXCLUSIONS, both earned rather than assumed

  Lift-terminated shots. Seven of the 45 rows CLEAN returns have NO samples
  after stop_ms at all -- the curve ends exactly there because the cup was
  lifted and the detector finalised at the peak. (The notebook's clean set
  is 46. CLEAN applies the same filters and drops ids 25, 26 and 37 on top
  -- net effect shot 37, since 25/26 are already excluded -- so it returns
  45, and 45 - 7 = 38.) Their settle_offset_g is 0 by construction, not by
  measurement, and pooling them drags the mean down while telling you
  nothing. Detected here by the curve's tail rather than by trusting the
  field: a settle that ran its course ends at least STOP_WINDOW_MS +
  SETTLE_MS (7 s) after stop_ms, SETTLE_MS (5 s) after a forced stop at
  60 s -- the test migration 016's v_shot_end applies. (On 0a.6 a flat
  ">= 4 s" tail test would separate the same shots as the exact one, since
  a lift there ends the curve AT stop_ms. From detector 0a.8 a lift while
  settling keeps stop_ms and stores a real-looking settle_offset_g, with a
  tail of 2-7 s, so only the exact test keeps it out -- and that is what
  must hold before this script admits 0a.8. v_shot_end has the one case it
  misses.)

  Shot 37. A -3.10 g step followed by +2.00 g within 180 ms at t=19.4 s --
  liquid cannot do that, something knocked the cup -- then a steady ~1 g/s
  decline from t=24 s that never reaches the 5 g lift threshold. A cup
  being picked up slowly, caught mid-lift by the settle window.
"""
import argparse
import pathlib
import sqlite3
import statistics as st

DB = "espressolog.db"
WINDOWS_MS = [500, 1000, 2000, 3000, 5000]
STOP_WINDOW_MS, SETTLE_MS, MAX_SHOT_MS = 2000, 5000, 60000   # firmware/src/detector.h


def settled_full_window(stop_ms, last_t_ms):
    """False when the curve ends before the settle window could have closed:
    the cup was lifted. Same test as migration 016 (v_shot_end)."""
    need = SETTLE_MS if stop_ms >= MAX_SHOT_MS else STOP_WINDOW_MS + SETTLE_MS
    need = min(need, 64535 - stop_ms)   # t_ms tops out at 65535
    return last_t_ms - stop_ms >= need

DISTURBED = [37]          # knocked cup, see docstring
SPLIT_SHOT = [25, 26]     # one pull the detector split in two

# One bean, one dial in one grind epoch (a dial reading means nothing across
# epochs: invariant 5), one detector version: the stratum the findings in
# the docstring are for. The ids to skip belong to that database.
BEAN, DIAL, EPOCH, DETECTOR = "Moonwalker", 7.9, 1, "0a.6"

CLEAN = """
  SELECT id, stop_ms, settle_offset_g FROM v_shot
   WHERE yield_final_g >= 15 AND COALESCE(excluded, 0) = 0
     AND bean_name = ? AND grind_dial = ? AND grind_epoch_id = ?
     AND detector_version = ?
"""
# Detectors from 0a.7 flag a shot on which something landed on the scale,
# which is the very window measured here. 0a.6 has no such flag, hence the
# hand-picked shot 37. A database older than the column has no such shots.
NOT_DISTURBED = " AND COALESCE(disturbed, 0) = 0"


def open_ro(path):
    """Read-only, and an error instead of a new empty file for a wrong path.
    As a URI built from the path, so that a '?' or '#' in a file name is
    part of the name."""
    return sqlite3.connect(pathlib.Path(path).resolve().as_uri() + "?mode=ro", uri=True)


def id_list(text):
    return [int(x) for x in text.split(",") if x.strip()]


def curve(conn, shot_id):
    return [(r[0], r[1] / 1000.0) for r in conn.execute(
        "SELECT t_ms, weight_mg FROM shot_sample WHERE shot_id=? ORDER BY t_ms", (shot_id,))]


def weight_at(samples, t_ms):
    """Last sample at or before t_ms — the scale reading a controller would see."""
    seen = [w for t, w in samples if t <= t_ms]
    return seen[-1] if seen else None


def spread(xs):
    med = st.median(xs)
    mad = st.median([abs(x - med) for x in xs])
    return med, mad, 1.4826 * mad, st.mean(xs), st.stdev(xs)


def main():
    ap = argparse.ArgumentParser(description=__doc__.strip().split("\n")[0])
    ap.add_argument("--db", default=DB)
    ap.add_argument("--bean", default=BEAN)
    ap.add_argument("--dial", type=float, default=DIAL)
    ap.add_argument("--epoch", type=int, default=EPOCH, help="grind epoch id")
    ap.add_argument("--detector", default=DETECTOR)
    ap.add_argument("--skip", type=id_list, metavar="ID,ID",
                    default=",".join(str(i) for i in SPLIT_SHOT + DISTURBED),
                    help="shot ids to leave out (default: %(default)s, which belong to "
                         "the database the findings are from); \"\" for none")
    args = ap.parse_args()
    conn = open_ro(args.db)
    have = {r[1] for r in conn.execute("PRAGMA table_info(v_shot)")}
    query = CLEAN + (NOT_DISTURBED if "disturbed" in have else "")
    rows = [r for r in conn.execute(query, (args.bean, args.dial, args.epoch, args.detector))
            if r[0] not in args.skip]
    acc = {w: [] for w in WINDOWS_MS}
    lifted = 0

    for shot_id, stop_ms, _ in rows:
        s = curve(conn, shot_id)
        if not s:
            continue
        if not settled_full_window(stop_ms, s[-1][0]):
            lifted += 1                       # lift-terminated: no settle to measure
            continue
        base = weight_at(s, stop_ms)
        for w in WINDOWS_MS:
            v = weight_at(s, stop_ms + w)
            if base is not None and v is not None:
                acc[w].append(v - base)

    n = len(acc[WINDOWS_MS[-1]])
    print(f"{args.bean}, dial {args.dial} in epoch {args.epoch}, detector {args.detector}")
    print(f"shots considered {len(rows)}   lift-terminated (excluded) {lifted}   measured {n}\n")
    if n < 2:
        print("Fewer than two shots that settled fully: nothing to measure.")
        return
    print(f"{'window':>8} | {'median':>7} | {'MAD':>6} | {'robust sd':>9} | {'mean':>7} | {'sd':>6}")
    print("-" * 60)
    best = None
    for w in WINDOWS_MS:
        med, mad, rsd, mean, sd = spread(acc[w])
        print(f"{w/1000:6.1f} s | {med:+7.3f} | {mad:6.3f} | {rsd:9.3f} | {mean:+7.3f} | {sd:6.3f}")
        if best is None or sd < best[1]:
            best = (w, sd, med)

    w, sd, med = best
    print(f"\nTightest at {w/1000:.1f} s: overshoot {med:+.2f} g, sigma {sd:.3f} g.")
    print(f"Trigger {abs(med):.2f} g below target, read at +{w/1000:.0f} s "
          f"-> +-{2*sd:.2f} g at 2 sigma.")


if __name__ == "__main__":
    main()
