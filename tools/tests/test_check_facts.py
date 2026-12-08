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
import unittest

from util import load, scratch_repo

facts = load("check-facts.py")


def marker(fact, value, opener="<!-- ", closer=" -->"):
    return opener + "fact" + f":{fact} {value}" + closer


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
        self.assertEqual(facts.normalise("16.4 kOhm"), "16.4k")
        self.assertEqual(facts.normalise("  134\u00a0mV \n"), "134mv")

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
        scratch_repo(self)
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
        self.assertIn("claims '75 s'", text)

    def test_untracked_and_staged_files_are_both_read(self):
        bad = "The guard is 90 s. " + marker("guard", "75 s") + "\n"
        self.write("new.md", bad)
        self.assertIn("new.md:1", self.run_main()[1])
        subprocess.run(["git", "add", "new.md"], check=True)
        self.assertIn("new.md:1", self.run_main()[1])

    def test_window_suffix(self):
        for suffix, message in (("@1x", "malformed window suffix"),
                                ("@0", "has @0"),
                                ("@11", "has @11")):
            self.write("a.md", "The guard is 75 s. "
                       + marker("guard" + suffix, "75 s") + "\n")
            status, text = self.run_main()
            self.assertEqual(status, 1, suffix)
            self.assertIn(message, text)
        self.write("a.md", "The guard is 75 s. " + marker("guard@1", "75 s") + "\n")
        self.assertEqual(self.run_main()[0], 0)

    def test_window_is_the_marker_line_and_n_either_side(self):
        tag = marker("guard@2", "75 s")
        self.write("a.md", f"75 s\n\n{tag}\n")
        self.assertEqual(self.run_main()[0], 0)
        self.write("a.md", f"75 s\n\n\n{tag}\n")
        self.assertEqual(self.run_main()[0], 1)

    def test_comment_leaders_of_source_files(self):
        self.write("a.py", "GUARD_S = 90  " + marker("guard", "75", "# ", "") + "\n")
        self.write("a.c", "int guard = 90;  " + marker("cap", "500", "// ", "") + "\n")
        self.write("a.sql", "SELECT 90;  " + marker("lift", "7", "-- ", "") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 1)
        for where in ("a.py:1", "a.c:1", "a.sql:1"):
            self.assertIn(where, text)

    def test_two_markers_on_one_line(self):
        self.write("a.md", "| 75 s | 90 ms | " + marker("guard", "75 s") + " "
                   + marker("pulse", "250 ms") + " |\n")
        status, text = self.run_main()
        self.assertEqual(status, 1)
        self.assertIn("fact:pulse", text)
        self.assertNotIn("fact:guard at", text)

    def test_a_neighbouring_marker_is_not_evidence(self):
        # The value in the second marker must not anchor the first.
        self.write("a.md", "x " + marker("guard", "75 s") + "\n"
                   + marker("cap", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 1)
        self.assertIn("fact:guard at a.md:1", text)
        self.assertIn("fact:cap at a.md:2", text)

    def test_registry(self):
        self.write("a.md", "The guard is 75 s. " + marker("guard", "75 s") + "\n")
        facts.REQUIRED = {
            "guard": {"min_files": 2, "min_sites": 3, "claude_md": True}}
        status, text = self.run_main()
        self.assertEqual(status, 1)
        self.assertIn("is tagged in 1 file(s)", text)
        self.assertIn("has 1 tagged site(s)", text)
        self.assertIn("no site in CLAUDE.md", text)

        self.write("CLAUDE.md", "Guard 75 s. " + marker("guard", "75 s") + "\n"
                   + "\n" * 12 + "Again 75 s. " + marker("guard", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 0, text)

    def test_the_script_does_not_read_itself(self):
        os.mkdir("tools")
        self.write("tools/check-facts.py",
                   "x = 90  " + marker("guard", "75", "# ", "") + "\n")
        self.assertEqual(self.run_main()[0], 0)

    def test_a_file_that_is_not_text_is_skipped(self):
        with open("blob.md", "wb") as f:
            f.write(b"\xff\xfe\x00 not utf-8")
        self.assertEqual(self.run_main()[0], 0)

    def test_a_weak_anchor_is_reported_and_passes(self):
        self.write("a.md", "The guard is 75 s.\nAgain: 75 s. "
                   + marker("guard", "75 s") + "\n")
        status, text = self.run_main()
        self.assertEqual(status, 0)
        self.assertIn("1 weak anchor(s), not a failure", text)


if __name__ == "__main__":
    unittest.main()
