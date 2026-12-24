"""The analysis scripts, run as commands; two of them against a small database.

The database here has only the columns the scripts read, as plain tables;
the real one is built by the server's migrations, where v_shot is a view.
"""
import os
import re
import sqlite3
import subprocess
import sys
import tempfile
import unittest

ANALYSIS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "analysis")


def run(script, *args):
    return subprocess.run([sys.executable, os.path.join(ANALYSIS, script), *args],
                          capture_output=True, text=True)


class Database(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = os.path.join(self.dir.name, "t.db")
        self.conn = sqlite3.connect(self.path)
        self.addCleanup(self.conn.close)
        self.conn.executescript("""
            CREATE TABLE v_shot (id INTEGER PRIMARY KEY, started_at TEXT, excluded INTEGER,
              bean_name TEXT, grind_dial REAL, grind_epoch_id INTEGER, detector_version TEXT,
              yield_final_g REAL, total_s REAL, mean_flow_gps REAL, dose_ground_g REAL,
              disturbed INTEGER, stop_ms INTEGER, settle_offset_g REAL);
            CREATE TABLE shot_sample (shot_id INTEGER, t_ms INTEGER, weight_mg INTEGER);
        """)

    def shot(self, shot_id, started_at="2026-01-01T07:00:00Z", bean="Bean", dial=5.0,
             epoch=1, detector="0a.9", flow=1.5, stop_ms=20000, yield_g=36.0,
             excluded=0, disturbed=0):
        # total_s is stop_ms / 1000 in the real view.
        self.conn.execute(
            "INSERT INTO v_shot VALUES (?,?,?,?,?,?,?,?,?,?,18.0,?,?,0.2)",
            (shot_id, started_at, excluded, bean, dial, epoch, detector, yield_g,
             stop_ms / 1000, flow, disturbed, stop_ms))
        self.conn.commit()

    def curve(self, shot_id, rise_mg, tail_ms=7000, stop_ms=20000):
        """36 g at the stop, then rise_mg more one second later."""
        for t in range(0, stop_ms + tail_ms + 1, 100):
            w = 36000 * min(t, stop_ms) // stop_ms + (rise_mg if t >= stop_ms + 1000 else 0)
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
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("shots considered 3   lift-terminated (excluded) 1   measured 2", r.stdout)

    def test_a_forced_stop_needs_only_the_settle(self):
        # Stopped by the detector at 60 s: the record ends 5 s later, not
        # 7, and t_ms has room for 4.5 s of that.
        for shot_id, tail in ((1, 4600), (2, 4600), (3, 4500)):
            self.shot(shot_id, stop_ms=60000)
            self.curve(shot_id, 200, tail_ms=tail, stop_ms=60000)
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("shots considered 3   lift-terminated (excluded) 1   measured 2", r.stdout)

    def test_reports_the_window_with_the_smallest_spread(self):
        # The rises differ at 1 s and agree again from 3 s on.
        for shot_id, rise in ((1, 100), (2, 300)):
            self.shot(shot_id)
            for t in range(0, 27001, 100):
                w = 36000 * min(t, 20000) // 20000
                if t >= 23000:
                    w += 200
                elif t >= 21000:
                    w += rise
                self.conn.execute("INSERT INTO shot_sample VALUES (?,?,?)", (shot_id, t, w))
        self.conn.commit()
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertIn("Tightest at 0.5 s: overshoot +0.00 g, sigma 0.000 g.", r.stdout)

    def test_only_the_chosen_shots(self):
        self.shot(1)
        self.shot(2)
        self.shot(3, bean="Other")
        self.shot(4, dial=6.0)
        self.shot(5, detector="0a.6")
        self.shot(6, excluded=1)
        self.shot(7)
        self.shot(8, epoch=2)        # the same dial reading after a burr clean
        self.shot(9, disturbed=1)    # something landed on the scale
        self.shot(10, yield_g=14.9)  # a drip, not a shot
        for shot_id in range(1, 11):
            self.curve(shot_id, 200)
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertIn("Bean, dial 5.0 in epoch 1, detector 0a.9", r.stdout)
        self.assertIn("shots considered 3 ", r.stdout)
        r = run("overshoot.py", "--db", self.path, *self.ARGS, "--epoch", "2")
        self.assertIn("shots considered 1 ", r.stdout)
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
        self.assertIn("Moonwalker, dial 7.9 in epoch 1, detector 0a.6", r.stdout)
        self.assertIn("shots considered 2 ", r.stdout)

    def test_a_database_without_the_disturbed_column(self):
        self.conn.execute("ALTER TABLE v_shot DROP COLUMN disturbed")
        for shot_id in (1, 2):
            self.conn.execute(
                "INSERT INTO v_shot VALUES (?,'2026-01-01T07:00:00Z',0,'Bean',5.0,1,'0a.9',"
                "36.0,20.0,1.5,18.0,20000,0.2)", (shot_id,))
            self.curve(shot_id, 200)
        r = run("overshoot.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("measured 2", r.stdout)


class Paths(Database):
    """Both scripts open the database read-only, whatever its name."""
    COMMANDS = (("overshoot.py", Overshoot.ARGS),
                ("session_warmup.py", ["--bean", "Bean", "--dial", "5", "--detectors", "0a.9"]))

    def test_a_wrong_path_is_an_error_and_creates_nothing(self):
        missing = os.path.join(self.dir.name, "missing.db")
        for script, args in self.COMMANDS:
            r = run(script, "--db", missing, *args)
            self.assertNotEqual(r.returncode, 0, script)
            self.assertEqual(os.listdir(self.dir.name), ["t.db"], script)

    def test_a_name_with_uri_characters_is_still_that_file(self):
        self.shot(1)
        self.shot(2)
        self.curve(1, 200)
        self.curve(2, 200)
        self.conn.close()
        for name in ("a?b.db", "a#b.db", "a%41 b.db"):
            odd = os.path.join(self.dir.name, name)
            os.rename(self.path, odd)
            self.path = odd
            before = sorted(os.listdir(self.dir.name))
            for script, args in self.COMMANDS:
                r = run(script, "--db", odd, *args)
                self.assertEqual(r.returncode, 0, f"{script} {name}: {r.stderr}")
                self.assertIn("2", r.stdout.splitlines()[1], f"{script} {name}")
                self.assertEqual(sorted(os.listdir(self.dir.name)), before, f"{script} {name}")


class SessionWarmup(Database):
    ARGS = ["--bean", "Bean", "--dial", "5", "--detectors", "0a.9"]

    def test_pairs_the_first_shot_with_the_later_ones(self):
        # Three mornings, the first shot slower each time.
        for day in (1, 2, 3):
            self.shot(day * 10, f"2026-01-0{day}T07:00:00Z", flow=1.4)
            self.shot(day * 10 + 1, f"2026-01-0{day}T07:05:00Z", flow=1.6)
        # Not clean shots, each for one reason. Each would move the mean.
        day3 = "2026-01-03T07:1%d:00Z"
        self.shot(91, day3 % 0, bean="Other", flow=3.0)
        self.shot(92, day3 % 1, epoch=2, flow=3.0)
        self.shot(93, day3 % 2, excluded=1, flow=3.0)
        self.shot(94, day3 % 3, disturbed=1, flow=3.0)
        self.shot(95, day3 % 4, yield_g=14.9, flow=3.0)
        self.shot(96, day3 % 5, detector="0a.6", flow=3.0)
        r = run("session_warmup.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("main-session shots by detector: {'0a.9': 6}", r.stdout)
        self.assertIn("6 clean shots, 3 sessions, 3 with 2+ | later faster in 3/3, +0.200 g/s", r.stdout)
        self.assertIn("opened by another record            : 0 clean shots", r.stdout)
        r = run("session_warmup.py", "--db", self.path, *self.ARGS, "--epoch", "2")
        self.assertIn("opened by another record            : 1 clean shots", r.stdout)

    def test_a_session_opened_by_another_record_is_set_apart(self):
        # A flush or a rejected shot first: the machine is no longer cold.
        self.shot(1, "2026-01-01T07:00:00Z", excluded=1)
        self.shot(2, "2026-01-01T07:02:00Z", flow=1.4)
        self.shot(3, "2026-01-01T07:05:00Z", flow=1.6)
        # More than the gap later, a session opened by a clean shot.
        self.shot(4, "2026-01-01T08:05:01Z", flow=1.4)
        self.shot(5, "2026-01-01T08:10:00Z", flow=1.7)
        r = run("session_warmup.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("main (sessions opened by a clean shot): 2 clean shots, 1 sessions, 1 with 2+ "
                      "| later faster in 1/1, +0.300 g/s", r.stdout)
        self.assertIn("opened by another record            : 2 clean shots, 1 sessions, 1 with 2+ "
                      "| later faster in 1/1, +0.200 g/s", r.stdout)

    def test_a_gap_of_exactly_the_limit_does_not_start_a_session(self):
        self.shot(1, "2026-01-01T07:00:00Z", flow=1.4)
        self.shot(2, "2026-01-01T08:00:00Z", flow=1.6)
        r = run("session_warmup.py", "--db", self.path, *self.ARGS)
        self.assertIn("2 clean shots, 1 sessions, 1 with 2+", r.stdout)

    def test_shots_all_alike_and_no_detector_named(self):
        for day in (1, 2):
            self.shot(day * 10, f"2026-01-0{day}T07:00:00Z")
            self.shot(day * 10 + 1, f"2026-01-0{day}T07:05:00Z")
        r = run("session_warmup.py", "--db", self.path, *self.ARGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("4 clean shots, 2 sessions", r.stdout)
        r = run("session_warmup.py", "--db", self.path, "--detectors", " , ")
        self.assertEqual(r.returncode, 2)
        self.assertIn("names no detector version", r.stderr)
        r = run("session_warmup.py", "--db", self.path, "--bean", "Bean", "--dial", "5",
                "--detectors", " 0a.9 ,0a.6")
        self.assertIn("4 clean shots, 2 sessions", r.stdout)

    def test_the_defaults_are_the_measured_stratum(self):
        self.shot(1, bean="Moonwalker", dial=7.9, detector="0a.6", flow=1.4)
        self.shot(2, "2026-01-01T07:05:00Z", bean="Moonwalker", dial=7.9, detector="0a.6", flow=1.6)
        self.shot(3, "2026-01-01T07:10:00Z", bean="Moonwalker", dial=7.9, detector="0a.9")
        r = run("session_warmup.py", "--db", self.path)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("main-session shots by detector: {'0a.6': 2}", r.stdout)


class BoilerFit(unittest.TestCase):
    """boiler_fit.py gives the constants the server converts with."""

    def test_the_fit_gives_the_servers_constants(self):
        r = run("boiler_fit.py")
        self.assertEqual(r.returncode, 0, r.stderr)
        fitted = re.search(r"supply_mv=(\S+) ratio25=(\S+) beta=(\S+)", r.stdout)
        self.assertIsNotNone(fitted, r.stdout)
        with open(os.path.join(ANALYSIS, "..", "server", "internal", "store", "boiler.go")) as f:
            go = f.read()
        server = []
        for name in ("ntcSupplyMV", "ntcRatio25", "ntcBeta"):
            found = re.search(name + r"\s*=\s*([0-9.]+)", go)
            self.assertIsNotNone(found, name + " not found in boiler.go")
            server.append(found.group(1))
        self.assertEqual([float(v) for v in fitted.groups()], [float(v) for v in server])


if __name__ == "__main__":
    unittest.main()

