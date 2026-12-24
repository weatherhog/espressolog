#!/usr/bin/env python3
"""
The constants that turn the boiler sensor's millivolts into a temperature.

    cd analysis && python3 boiler_fit.py

Reads one heat-up from cold, boiler-heatup-2026-12-23.csv: the `ntc`
command's reading about every 5 s (mean, lowest and highest of the
conversions) beside the temperature on the machine's display. It fits

    V = supply * R / (R + pull-up),  R = R25 * exp(beta * (1/T - 1/298.15))

by a grid search for the least squared error in millivolts, over

  - the pairs with the display between 50 and 88: below that the ADC is
    near its ceiling, above it the display shows the setpoint and stops
    following the sensor;
  - the mean reading at rest at the setpoint, taken as that setpoint and
    weighted like ten pairs: the only point in the range a shot runs in.
    It assumes the machine holds its own sensor at the setpoint on average.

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
REST_SKIP = 4        # readings at the setpoint dropped as the first overshoot
ANCHOR_WEIGHT = 10


def model(t_c, supply, ratio25, beta):
    r = ratio25 * math.exp(beta * (1 / (t_c + 273.15) - 1 / 298.15))
    return supply * r / (r + 1)


def celsius(mv, supply, ratio25, beta):
    x = mv / supply
    return 1 / (math.log(x / (1 - x) / ratio25) / beta + 1 / 298.15) - 273.15


def fit(points):
    """points: (temperature, millivolts, weight). Returns (supply, ratio25, beta)."""
    best = None
    for supply in range(3150, 3451, 10):
        for half in range(10, 101):
            for beta in range(3000, 5501, 20):
                p = (supply, half / 2, beta)
                err = sum(w * (model(t, *p) - mv) ** 2 for t, mv, w in points)
                if best is None or err < best[0]:
                    best = (err, p)
    return best[1]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--csv", default=os.path.join(HERE, "boiler-heatup-2026-12-23.csv"))
    args = ap.parse_args()

    with open(args.csv, newline="") as f:
        rows = [(int(r["display_c"]), int(r["ntc_mv"])) for r in csv.DictReader(f)]
    pairs = [(d, mv) for d, mv in rows if 50 <= d <= 88]
    rest = [mv for d, mv in rows if d == SETPOINT_C][REST_SKIP:]
    anchor = sum(rest) / len(rest)

    p = fit([(d, mv, 1) for d, mv in pairs] + [(SETPOINT_C, anchor, ANCHOR_WEIGHT)])
    free = fit([(d, mv, 1) for d, mv in pairs])

    print(f"pairs: {len(pairs)}, display {pairs[0][0]} to {pairs[-1][0]}")
    print(f"at rest at {SETPOINT_C}: {len(rest)} readings, mean {anchor:.0f} mV, "
          f"{min(rest)} to {max(rest)}")
    print(f"supply_mv={p[0]} ratio25={p[1]} beta={p[2]}")
    worst = max((abs(model(d, *p) - mv), d) for d, mv in pairs)
    print(f"largest residual: {worst[0]:.0f} mV at a display of {worst[1]}")
    print("mV     with the rest point   without it")
    for mv in (2200, 2100, 2000, 1900, 1800):
        print(f"{mv}   {celsius(mv, *p):6.1f} C              {celsius(mv, *free):6.1f} C")


if __name__ == "__main__":
    main()
