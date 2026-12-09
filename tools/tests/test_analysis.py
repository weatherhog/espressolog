"""The two analysis scripts, run as commands against a small database.

The database here has only the columns the scripts read, as plain tables;
the real one is built by the server's migrations, where v_shot is a view.
"""
import os
import sqlite3
import subprocess
import sys
import tempfile
import unittest

ANALYSIS = os.path.join(os.path.dirname(__file__), "..", "..", "analysis")


def run(script, *args):
    return subprocess.run([sys.executable, os.path.join(ANALYSIS, script), *args],
                          capture_output=True, text=True)


class Database(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = os.path.join(self.dir.name, "t.db")
        self.conn = sqlite3.connect(self.path)
        self.conn.executescript("""
            CREATE TABLE v_shot (id INTEGER PRIMARY KEY, started_at TEXT, excluded INTEGER,
              bean_name TEXT, grind_dial REAL, grind_epoch_id INTEGER, detector_version TEXT,
              yield_final_g REAL, total_s REAL, mean_flow_gps REAL, dose_ground_g REAL,
              disturbed INTEGER, stop_ms INTEGER, settle_offset_g REAL);
            CREATE TABLE shot_sample (shot_id INTEGER, t_ms INTEGER, weight_mg INTEGER);
        """)

    def shot(self, shot_id, started_at="2026-01-01T07:00:00Z", bean="Bean", dial=5.0,
             detector="0a.9", flow=1.5, total_s=24.0, excluded=0, disturbed=0):
        self.conn.execute(
            "INSERT INTO v_shot VALUES (?,?,?,?,?,1,?,36.0,?,?,18.0,?,20000,0.2)",
            (shot_id, started_at, excluded, bean, dial, detector, total_s, flow, disturbed))
        self.conn.commit()

    def curve(self, shot_id, rise_mg, tail_ms=7000):
        """36 g at the stop (20 s), then rise_mg more one second later."""
        for t in range(0, 20000 + tail_ms + 1, 100):
            w = 36000 * min(t, 20000) // 20000 + (rise_mg if t >= 21000 else 0)
            self.conn.execute("INSERT INTO shot_sample VALUES (?,?,?)", (shot_id, t, w))
        self.conn.commit()


class Overshoot(Database):
    ARGS = ["--bean", "Bean", "--dial", "5", "--detector", "0a.9", "--skip", ""]

    def test_measures_the_rise_after_the_stop(self):
        for shot_id, rise in ((1, 100), (2, 200), (3, 300)):
            self.shot(shot_id)
            self.curve(shot_id, rise)
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("shots considered 3   lift-terminated (excluded) 0   measured 3", r.stdout)
        rows = {line.split("|")[0].strip(): [c.strip() for c in line.split("|")[1:]]
                for line in r.stdout.splitlines() if " s |" in line}
        # Nothing yet half a second after the stop; the rise from 1 s on.
        self.assertEqual(rows["0.5 s"][0], "+0.000")
        self.assertEqual(rows["2.0 s"][0], "+0.200")   # median
        self.assertEqual(rows["2.0 s"][3], "+0.200")   # mean
        self.assertEqual(rows["2.0 s"][4], "0.100")    # sd

    def test_a_lifted_cup_is_counted_and_left_out(self):
        for shot_id in (1, 2):
            self.shot(shot_id)
            self.curve(shot_id, 200)
        self.shot(3)
        self.curve(3, 200, tail_ms=6900)   # ends before the settle could
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertIn("shots considered 3   lift-terminated (excluded) 1   measured 2", r.stdout)

    def test_only_the_chosen_shots(self):
        self.shot(1)
        self.shot(2)
        self.shot(3, bean="Other")
        self.shot(4, dial=6.0)
        self.shot(5, detector="0a.6")
        self.shot(6, excluded=1)
        self.shot(7)
        for shot_id in range(1, 8):
            self.curve(shot_id, 200)
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertIn("shots considered 3 ", r.stdout)
        r = run("overshoot.py", "--db", self.path, *self.ARGS[:-1], "2,7")
        self.assertIn("shots considered 1 ", r.stdout)
        self.assertIn("nothing to measure", r.stdout)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_the_defaults_are_the_measured_stratum(self):
        self.shot(1, bean="Moonwalker", dial=7.9, detector="0a.6")
        self.shot(2, bean="Moonwalker", dial=7.9, detector="0a.6")
        self.shot(37, bean="Moonwalker", dial=7.9, detector="0a.6")   # skipped by default
        for shot_id in (1, 2, 37):
            self.curve(shot_id, 200)
        r = run("overshoot.py", "--db", self.path)
        self.assertIn("Moonwalker, dial 7.9, detector 0a.6", r.stdout)
        self.assertIn("shots considered 2 ", r.stdout)

    def test_a_wrong_path_is_an_error_and_creates_nothing(self):
        missing = os.path.join(self.dir.name, "missing.db")
        r = run("overshoot.py", "--db", missing)
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(os.path.exists(missing))


class SessionWarmup(Database):
    ARGS = ["--bean", "Bean", "--dial", "5", "--detectors", "0a.9"]

    def test_pairs_the_first_shot_with_the_later_ones(self):
        # Three mornings, the first shot slower each time.
        for day in (1, 2, 3):
            self.shot(day * 10, f"2026-01-0{day}T07:00:00Z", flow=1.4)
            self.shot(day * 10 + 1, f"2026-01-0{day}T07:05:00Z", flow=1.6)
        # Not in the stratum, so not a clean shot.
        self.shot(99, "2026-01-03T07:10:00Z", bean="Other", flow=3.0)
        r = run("session_warmup.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("main-session shots by detector: {'0a.9': 6}", r.stdout)
        self.assertIn("6 clean shots, 3 sessions, 3 with 2+ | later faster in 3/3, +0.200 g/s", r.stdout)

    def test_the_defaults_are_the_measured_stratum(self):
        self.shot(1, bean="Moonwalker", dial=7.9, detector="0a.6", flow=1.4)
        self.shot(2, "2026-01-01T07:05:00Z", bean="Moonwalker", dial=7.9, detector="0a.6", flow=1.6)
        self.shot(3, "2026-01-01T07:10:00Z", bean="Moonwalker", dial=7.9, detector="0a.9")
        r = run("session_warmup.py", "--db", self.path)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("main-session shots by detector: {'0a.6': 2}", r.stdout)


if __name__ == "__main__":
    unittest.main()
