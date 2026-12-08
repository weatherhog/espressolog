"""
decode-display-bus.py against frames recorded off the machine.

The files in data/ are windows cut by cut-capture.py, in this directory,
from the logic-analyser captures listed in docs/reference/display-bus.md,
"Captures". Each line is one run of identical samples: clock, data, number
of samples. Everything outside a window is replaced by an idle bus (both
lines high), so the sample count, and with it every timestamp, is the
capture's own.

    fixture                        capture (.sr)                          rate  clock  windows (s)
    2026-09-28-95c-static.rle      2026-09-28-display-bus-95c-static      2e6   D0     0-0.1
    2026-10-03-1cup-clean.rle      2026-10-03-display-bus-1cup-clean      1e6   D1     1.56-1.79
    2026-10-03-setup-menu.rle      2026-10-03-display-bus-setup-menu      1e6   D1     9.05-9.16 10.09-10.18

With the clock on D1 the first two columns are swapped (--swap).
"""
import contextlib
import io
import os
import unittest
from unittest import mock

from util import DATA, load

decoder = load("decode-display-bus.py")


def csv_lines(name):
    """Expand a run-length file back into the CSV sigrok-cli writes."""
    with open(os.path.join(DATA, name)) as f:
        for run in f:
            clk, dat, n = run.strip().split(",")
            line = f"{clk},{dat}\n"
            for _ in range(int(n)):
                yield line


def run_main(name, *args):
    """What the tool prints for a fixture on stdin."""
    out = io.StringIO()
    with mock.patch("sys.argv", ["decode-display-bus.py", *args]), \
            mock.patch("sys.stdin", csv_lines(name)), \
            contextlib.redirect_stdout(out):
        decoder.main()
    return out.getvalue().splitlines()


class Captures(unittest.TestCase):
    def test_shot_timer_starts(self):
        # 1Cup cycle: the timer's first two readings. The frames before
        # them in this window are unmerged 66- and 67-bit ones, which the
        # tool skips.
        self.assertEqual(
            run_main("2026-10-03-1cup-clean.rle", "1e6"),
            ["    1.638s  [001]", "    1.758s  [002]"])

    def test_setup_banner_letters(self):
        # S renders as 5: the display cannot tell them apart. The first
        # line is the first frame in the window, not a change: ` 92` has
        # been showing since the capture began.
        self.assertEqual(
            run_main("2026-10-03-setup-menu.rle", "1e6"),
            ["    9.072s  [ 92]", "    9.113s  [5Et]", "   10.134s  [UP ]"])

    def test_two_megahertz_is_the_default(self):
        # Three merged frames, all ` 95`: one line, because only a change
        # is printed.
        self.assertEqual(
            run_main("2026-09-28-95c-static.rle"), ["    0.014s  [ 95]"])
        self.assertEqual(
            run_main("2026-09-28-95c-static.rle", "2e6"), ["    0.014s  [ 95]"])

    def test_default_samplerate_on_a_one_megahertz_capture(self):
        # The readings survive and every time is halved: why the
        # samplerate must be passed.
        self.assertEqual(
            run_main("2026-10-03-1cup-clean.rle"),
            ["    0.819s  [001]", "    0.879s  [002]"])

    def test_frame_lengths(self):
        # A keyscan frame, a digit frame, or the two merged; nothing else.
        for name, rate in (("2026-10-03-1cup-clean.rle", 1e6),
                           ("2026-10-03-setup-menu.rle", 1e6),
                           ("2026-09-28-95c-static.rle", 2e6)):
            lengths = {len(bits) for _, bits in decoder.frames_from_csv(
                csv_lines(name), rate)}
            self.assertLessEqual(lengths, {66, 67, 133}, name)
            self.assertIn(133, lengths, name)


class Render(unittest.TestCase):
    @staticmethod
    def frame(*segments):
        bits = ["0"] * 133
        for offset, seg in zip(decoder.DIGIT_OFFSETS, segments, strict=True):
            bits[offset:offset + 7] = seg
        return "".join(bits)

    def test_digits_and_blank(self):
        self.assertEqual(
            decoder.render(self.frame("0000000", "1111011", "1011011")), " 95")

    def test_every_digit(self):
        # Segments a to g, the standard seven-segment digits.
        digits = {"0": "1111110", "1": "0110000", "2": "1101101",
                  "3": "1111001", "4": "0110011", "5": "1011011",
                  "6": "1011111", "7": "1110000", "8": "1111111",
                  "9": "1111011", "-": "0000001", " ": "0000000"}
        for glyph, seg in digits.items():
            self.assertEqual(
                decoder.render(self.frame(seg, seg, seg)), glyph * 3, glyph)

    def test_letters_seen_on_the_machine(self):
        # PrG, Cr, Ud, 0FF: readings from the setup-menu capture.
        P, r, G = "1100111", "0000101", "1011110"
        self.assertEqual(decoder.render(self.frame(P, r, G)), "PrG")
        self.assertEqual(
            decoder.render(self.frame("1001110", r, "0000000")), "Cr ")
        self.assertEqual(
            decoder.render(self.frame("0111110", "0111101", "0000000")), "Ud ")
        self.assertEqual(
            decoder.render(self.frame("1111110", "1000111", "1000111")), "0FF")

    def test_unknown_glyph_prints_its_segments(self):
        self.assertEqual(
            decoder.render(self.frame("0000000", "0000000", "0100000")),
            "  <0100000>")

    def test_no_pattern_is_both_a_digit_and_a_letter(self):
        for seg in decoder.SEG:
            self.assertNotIn(seg, decoder.SEG_ALPHA)


class TwoColumnCsv(unittest.TestCase):
    def test_trailing_newline_does_not_reach_the_bits(self):
        frames = list(decoder.frames_from_csv(
            ["1,1\n", "0,1\n", "1,1\n", "0,0\n", "1,0\n"], 1e6))
        self.assertEqual(frames, [(2e-6, "10")])

    def test_header_lines_are_skipped(self):
        frames = list(decoder.frames_from_csv(
            ["; CSV generated by libsigrok\n", "logic,logic\n",
             "0,1\n", "1,1\n"], 1e6))
        self.assertEqual(frames, [(1e-6, "1")])


if __name__ == "__main__":
    unittest.main()
