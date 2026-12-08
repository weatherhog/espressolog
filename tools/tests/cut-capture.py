#!/usr/bin/env python3
"""
Cut windows from a capture into a run-length file for the decoder tests.

    sigrok-cli -i capture.sr -O csv | grep '^[01]' > capture.csv
    python3 tools/tests/cut-capture.py capture.csv 1e6 out.rle 1.56-1.79

The CSV must have the clock in its first column and the data in its second
(docs/reference/display-bus.md, "Captures", says which captures need the
two swapped). Arguments: the CSV, its samplerate, the output file, then one
or more windows as START-END in seconds, in ascending order.

Each window edge is moved to the middle of the nearest stretch where the
clock stays high for 2 ms or more, so no frame is cut. Everything outside
the windows is written as an idle bus, both lines high, so the timestamps
of the frames that remain are the capture's own. The output has one line
per run of identical samples: clock, data, number of samples.

Not run by the tests. It is here so a fixture can be cut the same way
from a capture off another machine.
"""
import sys


def main():
    src, rate, out = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    wins = [tuple(int(float(x) * rate) for x in w.split("-"))
            for w in sys.argv[4:]]
    last = wins[-1][1] + int(0.1 * rate)
    rows = []
    with open(src) as f:
        for i, line in enumerate(f):
            if i >= last:
                break
            rows.append(line.strip())

    idle, start = [], None      # stretches with the clock high for >= 2 ms
    for i, row in enumerate(rows):
        if row[0] == "1":
            if start is None:
                start = i
        else:
            if start is not None and i - start >= 0.002 * rate:
                idle.append((start, i))
            start = None
    if start is not None:
        idle.append((start, len(rows)))
    mids = [(a + b) // 2 for a, b in idle]

    def snap(x):
        return min(mids, key=lambda m: abs(m - x))

    wins = [(0 if a == 0 else snap(a), snap(b)) for a, b in wins]
    print("windows (s):", [(a / rate, b / rate) for a, b in wins])

    runs, cur, n = [], None, 0
    for i in range(wins[-1][1]):
        v = rows[i] if any(a <= i < b for a, b in wins) else "1,1"
        if v == cur:
            n += 1
        else:
            if cur is not None:
                runs.append((cur, n))
            cur, n = v, 1
    runs.append((cur, n))
    with open(out, "w") as f:
        for v, n in runs:
            f.write(f"{v},{n}\n")
    print(out, len(runs), "runs")


if __name__ == "__main__":
    main()
