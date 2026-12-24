#!/usr/bin/env python3
"""
The constants that turn the boiler sensor's millivolts into a temperature.

    cd analysis && python3 boiler_fit.py

Reads one heat-up from cold, boiler-heatup-2026-12-23.csv: the `ntc`
command's reading about every 5 s (mean, lowest and highest of the
conversions) beside the temperature on the machine's display. It fits

    V = supply * R / (R + pull-up),  R = R25 * exp(beta * (1/T - 1/298.15))

by a grid search for the least squared error in millivolts (coarse over
BOUNDS, then fine around the best point; it stops with an error if a fit
ends on the edge of BOUNDS), over

  - the pairs with the display between 50 and 88: below that the ADC is
    near its ceiling, above it the display shows the setpoint and stops
    following the sensor;
  - the mean reading at the setpoint, from the peak of the first overshoot
    on (a little more than one cycle of the heater), taken as that
    setpoint and weighted like ten pairs: the only point above 88. It
    assumes the machine holds its own sensor at the setpoint on average.

It also prints the same fit without that point, to show how much hangs on
it.

The result is what server/internal/store/boiler.go holds, and
tools/tests/test_analysis.py fails when the two disagree. What the fit is
worth is in docs/reference/record-format.md, "Boiler sensor: an
approximate temperature".
"""
import argparse
import csv
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SETPOINT_C = 95
REST_SKIP = 4        # readings at the setpoint dropped: the climb to the first overshoot's peak
ANCHOR_WEIGHT = 10


def model(t_c, supply, ratio25, beta):
    r = ratio25 * math.exp(beta * (1 / (t_c + 273.15) - 1 / 298.15))
    return supply * r / (r + 1)


def celsius(mv, supply, ratio25, beta):
    x = mv / supply
    return 1 / (math.log(x / (1 - x) / ratio25) / beta + 1 / 298.15) - 273.15


def error(points, p):
    return sum(w * (model(t, *p) - mv) ** 2 for t, mv, w in points)


def frange(lo, hi, step):
    return [lo + i * step for i in range(int(round((hi - lo) / step)) + 1)]


# The search: a coarse grid over BOUNDS, then a fine one around its best
# point at the resolution the server's constants are given in.
BOUNDS = ((3150, 4500), (2.0, 150.0), (2000, 9000))   # supply mV, R25 / pull-up, beta K
COARSE = (50, 2.0, 100)
FINE = (10, 0.5, 20)


def fit(points):
    """points: (temperature, millivolts, weight). Returns ((supply, ratio25,
    beta), on_bound): on_bound says the search ended on an edge of BOUNDS, so
    the least error may lie outside it."""
    def best_of(axes):
        return min((error(points, (a, b, c)), (a, b, c))
                   for a in axes[0] for b in axes[1] for c in axes[2])[1]

    coarse = best_of([frange(lo, hi, st) for (lo, hi), st in zip(BOUNDS, COARSE, strict=True)])
    p = best_of([frange(max(lo, c - cs), min(hi, c + cs), fs)
                 for c, (lo, hi), cs, fs in zip(coarse, BOUNDS, COARSE, FINE, strict=True)])
    return p, any(v in b for v, b in zip(p, BOUNDS, strict=True))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--csv", default=os.path.join(HERE, "boiler-heatup-2026-12-23.csv"))
    args = ap.parse_args()

    with open(args.csv, newline="") as f:
        rows = [(int(r["display_c"]), int(r["ntc_mv"])) for r in csv.DictReader(f)]
    pairs = [(d, mv) for d, mv in rows if 50 <= d <= 88]
    rest = [mv for d, mv in rows if d == SETPOINT_C][REST_SKIP:]
    anchor = sum(rest) / len(rest)

    p, p_edge = fit([(d, mv, 1) for d, mv in pairs] + [(SETPOINT_C, anchor, ANCHOR_WEIGHT)])
    free, free_edge = fit([(d, mv, 1) for d, mv in pairs])
    if p_edge or free_edge:
        raise SystemExit(f"a fit ended on the edge of the search: {p} {free}; widen BOUNDS")

    print(f"pairs: {len(pairs)}, display {pairs[0][0]} to {pairs[-1][0]}")
    print(f"at the setpoint of {SETPOINT_C}: {len(rest)} readings, mean {anchor:.0f} mV, "
          f"{min(rest)} to {max(rest)}")
    print(f"supply_mv={p[0]} ratio25={p[1]} beta={p[2]}")
    print(f"without the setpoint point: supply_mv={free[0]} ratio25={free[1]} beta={free[2]}")
    worst = max((abs(model(d, *p) - mv), d, mv) for d, mv in pairs)
    print(f"largest residual: {worst[0]:.0f} mV at a display of {worst[1]}, "
          f"which converts to {celsius(worst[2], *p):.1f} C")
    print("mV     with the setpoint point   without it")
    for mv in (2200, 2100, 2000, 1900, 1800):
        print(f"{mv}   {celsius(mv, *p):6.1f} C                  {celsius(mv, *free):6.1f} C")
    a, b = 2000, 1850
    print(f"{a} to {b} mV is a rise of {celsius(b, *p) - celsius(a, *p):.2f} C with it, "
          f"{celsius(b, *free) - celsius(a, *free):.2f} C without")


if __name__ == "__main__":
    main()
