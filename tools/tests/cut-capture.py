#!/usr/bin/env python3
"""
Cut windows from a capture into a run-length file for the decoder tests.

    sigrok-cli -i capture.sr -O csv > capture.csv
    python3 tools/tests/cut-capture.py capture.csv 1e6 out.rle 1.56-1.79

Arguments: the CSV, its samplerate, the output file, then one or more
windows as START-END in seconds. Only the first two columns of the CSV are
read, and the clock must come out first: pass --swap for a capture with
the clock on the second channel (docs/reference/display-bus.md,
"Captures", says which those are). Header lines are skipped.

Each window edge is moved to the middle of the nearest stretch where the
clock stays high for 2 ms or more, so no frame is cut; a window that starts
at 0 keeps its start. Everything outside the windows is written as an idle
bus, both lines high, so the timestamps of the frames that remain are the
capture's own. The output has one line per run of identical samples:
clock, data, number of samples.

The capture is held in memory up to the end of the last window.

Not run by the tests. It is here so a fixture can be cut the same way
from a capture off another machine.
"""
import argparse
import sys

IDLE_S = 0.002


def window(text):
    start, sep, end = text.partition("-")
    try:
        if not sep:
            raise ValueError
        start, end = float(start), float(end)
    except ValueError:
        raise argparse.ArgumentTypeError(
            f"{text!r} is not START-END in seconds") from None
    if not 0 <= start < end:
        raise argparse.ArgumentTypeError(f"{text!r}: START must be below END")
    return start, end


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("csv")
    ap.add_argument("samplerate", type=float)
    ap.add_argument("out")
    ap.add_argument("windows", nargs="+", type=window, metavar="START-END")
    ap.add_argument("--swap", action="store_true",
                    help="the clock is the second column, not the first")
    args = ap.parse_args()
    rate = args.samplerate
    wins = sorted((int(a * rate), int(b * rate)) for a, b in args.windows)

    last = wins[-1][1] + int(0.1 * rate)
    rows = []
    with open(args.csv) as f:
        for line in f:
            if line[:1] not in "01" or not line.strip():
                continue
            if len(rows) >= last:
                break
            a, b = line.strip().split(",")[:2]
            rows.append(f"{b},{a}" if args.swap else f"{a},{b}")
    if wins[-1][1] > len(rows):
        sys.exit(f"the last window ends at {wins[-1][1] / rate} s, "
                 f"the capture at {len(rows) / rate} s")

    idle, start = [], None      # stretches with the clock high for >= 2 ms
    for i, row in enumerate(rows + ["0,0"]):
        if row[0] == "1":
            if start is None:
                start = i
        else:
            if start is not None and i - start >= IDLE_S * rate:
                idle.append((start, i))
            start = None
    mids = [(a + b) // 2 for a, b in idle]
    if not mids:
        sys.exit("the clock is never high for 2 ms: nowhere to cut. "
                 "Is the clock in the first column (--swap)?")

    def snap(x):
        return min(mids, key=lambda m: abs(m - x))

    wins = [(0 if a == 0 else snap(a), snap(b)) for a, b in wins]
    print("windows (s):", [(a / rate, b / rate) for a, b in wins])
    for (a, b), nxt in zip(wins, wins[1:] + [None], strict=True):
        if a >= b:
            sys.exit(f"window {a / rate}-{b / rate} s holds no frame after "
                     f"its edges were moved between frames; widen it")
        if nxt and nxt[0] < b:
            sys.exit("two windows overlap after their edges were moved "
                     "between frames; merge them")

    runs, cur, n, w = [], None, 0, 0
    for i in range(wins[-1][1]):
        while i >= wins[w][1]:
            w += 1
        v = rows[i] if wins[w][0] <= i else "1,1"
        if v == cur:
            n += 1
        else:
            if cur is not None:
                runs.append((cur, n))
            cur, n = v, 1
    runs.append((cur, n))
    with open(args.out, "w") as f:
        for v, n in runs:
            f.write(f"{v},{n}\n")
    print(args.out, len(runs), "runs")


if __name__ == "__main__":
    main()
