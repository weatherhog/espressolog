"""
check-facts.py: the matching helpers, then whole runs in a scratch
repository.

The marker text is assembled at run time. check-facts.py reads this file
like any other, and a marker written out here would count as a real one.
"""
import contextlib
import io
import os
import subprocess
import tempfile
import unittest

from util import load

facts = load("check-facts.py")


def marker(fact, value):
    return "<!-- " + "fact" + f":{fact} {value} -->"


class NeedleIn(unittest.TestCase):
    def test_not_in_the_middle_of_a_number(self):
        self.assertTrue(facts.needle_in("330 ohm", "a 330 ohm resistor"))
        self.assertFalse(facts.needle_in("330 ohm", "a 1330 ohm resistor"))
        self.assertFalse(facts.needle_in("2.9 %", "by 12.9 %"))
        self.assertFalse(facts.needle_in("134mv", "moves by -134mv"))
        self.assertFalse(facts.needle_in("330", "1,330"))

    def test_end_boundary(self):
        self.assertTrue(facts.needle_in("pin 1", "on pin 1."))
        self.assertTrue(facts.needle_in("pin 1", "pin 1, and"))
        for longer in ("pin 10", "pin 1.5", "pin 1,5", "pin 1-5"):
            self.assertFalse(facts.needle_in("pin 1", longer), longer)

    def test_a_following_letter_is_allowed(self):
        self.assertTrue(facts.needle_in("pin 1", "pin 1vss"))

    def test_needle_starting_with_punctuation_is_a_plain_substring(self):
        self.assertTrue(facts.needle_in("+5 v", "the +5 v common"))
        self.assertTrue(facts.needle_in("| t |", "x| t |y"))


class Normalise(unittest.TestCase):
    def test_three_spellings_of_one_resistor(self):
        self.assertEqual(
            {facts.normalise(s) for s in ("16.4 kΩ", "16.4 K", "16.4K")},
            {"16.4k"})

    def test_different_numbers_stay_different(self):
        self.assertNotEqual(facts.normalise("2.7 %"), facts.normalise("2.9 %"))

    def test_units_markup_and_signs(self):
        self.assertEqual(facts.normalise("**134 mV**"), "134mv")
        self.assertEqual(facts.normalise("330 K / 1 µF"), "330k/1uf")
        self.assertEqual(facts.normalise("100 K + 220 K"), "100k+220k")
        self.assertEqual(facts.normalise("−5 °C"), "-5 °c")

    def test_blockquote_wrap(self):
        self.assertEqual(
            facts.normalise("> and nothing\n> else."), "and nothing else.")


class SplitNeedles(unittest.TestCase):
    def test_bar_separates(self):
        self.assertEqual(facts.split_needles("134 mV|2.9 %"), ["134 mV", "2.9 %"])

    def test_double_semicolon_wins_so_a_needle_can_hold_a_bar(self):
        self.assertEqual(
            facts.split_needles("| T | yellow |;;| + | green |"),
            ["| T | yellow |", "| + | green |"])


class WholeRun(unittest.TestCase):
    """main() on a scratch git repository, with the registry of required
    facts emptied: that registry describes this repository, not the
    scratch one."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        subprocess.run(["git", "init", "-q", self.tmp.name], check=True)
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(self.tmp.name)
        required = facts.REQUIRED
        facts.REQUIRED = {}
        self.addCleanup(setattr, facts, "REQUIRED", required)

    def write(self, path, text):
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)

    def run_main(self):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = facts.main()
        return status, out.getvalue() + err.getvalue()

    def test_two_copies_that_agree(self):
        self.write("a.md", "The guard is 75 s. " + marker("guard", "75 s") + "\n")
        self.write("b.md", "Guard: **75 s**. " + marker("guard", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 0, text)
        self.assertIn("1 facts, 2 sites", text)

    def test_two_copies_that_disagree(self):
        self.write("a.md", "The guard is 75 s. " + marker("guard", "75 s") + "\n")
        self.write("b.md", "The guard is 90 s. " + marker("guard", "90 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 1)
        self.assertIn("2 different values", text)

    def test_prose_that_stopped_saying_it(self):
        self.write("a.md", "The guard is 90 s. " + marker("guard", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 1)
        self.assertIn("guard", text)

    def test_a_file_not_yet_added_is_read(self):
        self.write("new.md", "The guard is 90 s. " + marker("guard", "75 s") + "\n")
        self.assertEqual(self.run_main()[0], 1)

    def test_a_malformed_version_suffix_is_an_error(self):
        self.write("a.md", "The guard is 75 s. " + marker("guard@1x", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 1, text)


if __name__ == "__main__":
    unittest.main()
