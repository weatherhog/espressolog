package main

import (
	"database/sql"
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
// dose from its weighing, the bean and a grind setting, and the detector's
// settle ran its course in each.
func TestSampleShotsAreWholeShots(t *testing.T) {
	path := filepath.Join(t.TempDir(), "sample.db")
	n, err := run(path, 6, now)
	if err != nil {
		t.Fatal(err)
	}
	if n.shots != 12 || n.tasted != 4 {
		t.Errorf("run reported %+v, want 12 shots and 4 tasted", n)
	}
	var shots, excluded, measured, withBean, dials, tasted int
	query(t, path, `SELECT COUNT(*), SUM(excluded), SUM(dose_source = 'measured'),
	                       COUNT(bean_name), COUNT(DISTINCT grind_dial), COUNT(overall)
	                  FROM v_shot`, &shots, &excluded, &measured, &withBean, &dials, &tasted)
	if shots != 12 || excluded != 0 || measured != 12 || withBean != 12 || dials != 2 || tasted != 4 {
		t.Errorf("shots=%d excluded=%d measured doses=%d with bean=%d dials=%d tasted=%d",
			shots, excluded, measured, withBean, dials, tasted)
	}
	var lifts, weighings, loose int
	query(t, path, `SELECT COUNT(*) FROM v_shot_end WHERE ended_by_lift`, &lifts)
	query(t, path, `SELECT COUNT(*), SUM(shot_id IS NULL) FROM weighing`, &weighings, &loose)
	if lifts != 0 || weighings != 12 || loose != 0 {
		t.Errorf("lifts=%d weighings=%d without a shot=%d", lifts, weighings, loose)
	}
	var minYield, maxYield, minPour, maxPour float64
	query(t, path, `SELECT MIN(yield_final_g), MAX(yield_final_g), MIN(pour_s), MAX(pour_s) FROM v_shot`,
		&minYield, &maxYield, &minPour, &maxPour)
	if minYield < 34 || maxYield > 39 || minPour < 15 || maxPour > 35 {
		t.Errorf("yield %.1f..%.1f g, pour %.1f..%.1f s: not a plausible espresso", minYield, maxYield, minPour, maxPour)
	}
	// The last shot is yesterday, the bag is loaded now: a shot pulled
	// after this gets the bean by itself.
	var last, loaded string
	query(t, path, `SELECT MAX(started_at) FROM shot`, &last)
	query(t, path, `SELECT loaded_at FROM bean`, &loaded)
	if !strings.HasPrefix(last, "2026-12-07T07:35") || loaded <= last {
		t.Errorf("last shot %s, bean loaded %s", last, loaded)
	}
}

// The same shots on every run.
func TestSampleIsTheSameEveryRun(t *testing.T) {
	sum := func() (s float64) {
		path := filepath.Join(t.TempDir(), "sample.db")
		if _, err := run(path, 3, now); err != nil {
			t.Fatal(err)
		}
		query(t, path, `SELECT SUM(yield_final_g + mean_flow_gps + dose_ground_g) FROM v_shot`, &s)
		return s
	}
	if a, b := sum(), sum(); a != b {
		t.Errorf("two runs differ: %v and %v", a, b)
	}
}

// It must never write into a database that exists.
func TestSampleRefusesAnExistingDatabase(t *testing.T) {
	path := filepath.Join(t.TempDir(), "sample.db")
	if _, err := run(path, 1, now); err != nil {
		t.Fatal(err)
	}
	var before int
	query(t, path, `SELECT COUNT(*) FROM shot`, &before)
	if _, err := run(path, 1, now); err == nil || !strings.Contains(err.Error(), "exists") {
		t.Fatalf("second run into the same file: err = %v, want a refusal", err)
	}
	var after int
	query(t, path, `SELECT COUNT(*) FROM shot`, &after)
	if before != 2 || after != 2 {
		t.Errorf("shots before %d, after %d, want 2 and 2", before, after)
	}
}
