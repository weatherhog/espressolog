package main

import (
	"database/sql"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	_ "modernc.org/sqlite"
)

var now = time.Date(2026, 12, 8, 15, 0, 0, 0, time.UTC)

func query(t *testing.T, path, q string, dest ...any) {
	t.Helper()
	db, err := sql.Open("sqlite", path)
	if err != nil {
		t.Fatal(err)
	}
	defer db.Close()
	if err := db.QueryRow(q).Scan(dest...); err != nil {
		t.Fatalf("%s: %v", q, err)
	}
}

// What `make sample` promises: every shot is one the server kept, with the
// dose from its own weighing, the bean, a grind setting and a tasting, and
// the detector's settle ran its course in each.
func TestSampleShotsAreWholeShots(t *testing.T) {
	path := filepath.Join(t.TempDir(), "sample.db")
	n, err := run(path, 6, now)
	if err != nil {
		t.Fatal(err)
	}
	if n != 12 {
		t.Errorf("run reported %d shots, want 12", n)
	}
	var shots, excluded, measured, byUser, dials, tasted int
	query(t, path, `SELECT COUNT(*), SUM(excluded), SUM(dose_source = 'measured'),
	                       SUM(bean_name = 'Sample Espresso' AND bean_source = 'user'),
	                       SUM(grind_dial IN (7.9, 7.6)), COUNT(overall)
	                  FROM v_shot`, &shots, &excluded, &measured, &byUser, &dials, &tasted)
	if shots != 12 || excluded != 0 || measured != 12 || byUser != 12 || dials != 12 || tasted != 12 {
		t.Errorf("shots=%d excluded=%d measured doses=%d bean by user=%d with dial=%d tasted=%d",
			shots, excluded, measured, byUser, dials, tasted)
	}
	// Each dose on the shot pulled 70 s after it, and nowhere else.
	var weighings, onItsShot int
	query(t, path, `SELECT COUNT(*),
	                       SUM(EXISTS (SELECT 1 FROM shot s WHERE s.id = w.shot_id
	                                    AND s.dose_ground_g = w.grams
	                                    AND unixepoch(s.started_at) - unixepoch(w.observed_at) = 70))
	                  FROM weighing w`, &weighings, &onItsShot)
	var lifts int
	query(t, path, `SELECT COUNT(*) FROM v_shot_end WHERE ended_by_lift`, &lifts)
	if lifts != 0 || weighings != 12 || onItsShot != 12 {
		t.Errorf("lifts=%d weighings=%d on their own shot=%d", lifts, weighings, onItsShot)
	}
	var minYield, maxYield, minPour, maxPour float64
	query(t, path, `SELECT MIN(yield_final_g), MAX(yield_final_g), MIN(pour_s), MAX(pour_s) FROM v_shot`,
		&minYield, &maxYield, &minPour, &maxPour)
	if minYield < 34 || maxYield > 39 || minPour < 15 || maxPour > 35 {
		t.Errorf("yield %.1f..%.1f g, pour %.1f..%.1f s: not a plausible espresso", minYield, maxYield, minPour, maxPour)
	}
	// The machine's timer and the pump run the record implies agree, as
	// they do on the machine; the web app marks a shot where they do not.
	var apart int
	query(t, path, `SELECT COUNT(*) FROM v_shot WHERE ABS(machine_timer_s - pump_to_stop_s) > 0.05`, &apart)
	if apart != 0 {
		t.Errorf("%d shots whose timer and pump run disagree", apart)
	}
	// Two a day, the last on the UTC day before now, and the bag loaded.
	var first, last string
	var loaded int
	query(t, path, `SELECT MIN(started_at), MAX(started_at) FROM shot`, &first, &last)
	query(t, path, `SELECT COUNT(*) FROM bean WHERE loaded_at IS NOT NULL`, &loaded)
	if !strings.HasPrefix(first, "2026-12-02T07:30") || !strings.HasPrefix(last, "2026-12-07T07:35") || loaded != 1 {
		t.Errorf("first shot %s, last %s, loaded bags %d", first, last, loaded)
	}
}

// The same shots on every run, whatever else the process has done.
func TestSampleIsTheSameEveryRun(t *testing.T) {
	rows := func() (s string) {
		path := filepath.Join(t.TempDir(), "sample.db")
		if _, err := run(path, 3, now); err != nil {
			t.Fatal(err)
		}
		query(t, path, `SELECT group_concat(started_at || ' ' || yield_final_g || ' ' || mean_flow_gps
		                                    || ' ' || dose_ground_g || ' ' || stop_ms, ';') FROM v_shot`, &s)
		return s
	}
	if a, b := rows(), rows(); a != b {
		t.Errorf("two runs differ:\n%s\n%s", a, b)
	}
}

// It must never write into a database that exists, and a refusal leaves
// that database as it was.
func TestSampleRefusesAnExistingDatabase(t *testing.T) {
	path := filepath.Join(t.TempDir(), "sample.db")
	if _, err := run(path, 1, now); err != nil {
		t.Fatal(err)
	}
	state := func() (s string) {
		t.Helper()
		query(t, path, `SELECT (SELECT COUNT(*) FROM shot) || ' ' || (SELECT COUNT(*) FROM bean)
		                       || ' ' || (SELECT COUNT(*) FROM tasting) || ' ' || (SELECT MAX(updated_at) FROM shot)`, &s)
		return s
	}
	before := state()
	// The plain name, and the two spellings the SQLite driver would open
	// as that same file.
	for _, name := range []string{path, path + "?", "file:" + path} {
		if _, err := run(name, 1, now); err == nil {
			t.Errorf("run(%q) wrote into an existing database", name)
		}
		if after := state(); after != before {
			t.Errorf("after run(%q): %s, was %s", name, after, before)
		}
	}
}

func TestSampleRefusesWhatItCannotDo(t *testing.T) {
	dir := t.TempDir()
	for _, days := range []int{0, -1, maxDays + 1} {
		path := filepath.Join(dir, "days.db")
		if _, err := run(path, days, now); err == nil {
			t.Errorf("days=%d: no error", days)
		}
		if _, err := os.Stat(path); err == nil {
			t.Errorf("days=%d left a file behind", days)
		}
	}
	if _, err := run(dir, 1, now); err == nil {
		t.Error("a directory as the database: no error")
	}
}

// The largest run still tags every shot.
func TestSampleAtItsLargest(t *testing.T) {
	path := filepath.Join(t.TempDir(), "sample.db")
	n, err := run(path, maxDays, now)
	if err != nil {
		t.Fatal(err)
	}
	var shots, tagged int
	query(t, path, `SELECT COUNT(*), COUNT(bean_name) FROM v_shot`, &shots, &tagged)
	if n != 2*maxDays || shots != n || tagged != n {
		t.Errorf("reported %d, stored %d, with bean %d, want %d", n, shots, tagged, 2*maxDays)
	}
}
