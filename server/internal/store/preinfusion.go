package store

import (
	"database/sql"
	"math"

	"espressolog/internal/record"
)

// Pre-infusion measured from the flowmeter pulse train between the lever
// press and pour confirmation (shot_pre_pulse, spool v4+).
//
// The machine's `Pr` setting (whole seconds, 0-5) runs the pump for that
// long, pauses it, then runs it again. The meter sits on the suction side,
// so the pump-on run shows as dense pulses (~25/s), followed by a short
// coasting tail as the turbine slows, then silence, then the resume. Shot
// 179 (Pr = 5 s): dense from 117 to 5212 ms, coasting at 5370, 5670 and
// 6266 ms, silent until 8194 ms. That run measures 5.1 s.
//
// DERIVED, NOT RAW (invariant 3): the offsets stay in shot_pre_pulse, the
// run is stored as preinfusion_run_s, and backfillPreinfusion re-derives
// every 'flow' row at each server start, so changing a threshold here
// re-measures the archive. The thresholds come from that one shot and are
// the first thing to revisit if a measurement disagrees with the setting.
const (
	// A gap this long is the pause, not a missed pulse.
	preinfusionPauseMinMs = 1000
	// A gap longer than this at the END of the run is the turbine coasting,
	// not the pump: shot 179's pump-on gaps are ~36 ms, its coasting gaps
	// 158, 300 and 596 ms.
	preinfusionRunGapMaxMs = 150
	// The window runs from the press to pour confirmation, POUR_HOLD_MS
	// after first drip (detector.h).
	preinfusionWindowTailMs = 300
	// One unbroken dense run at least this long cannot be a pre-infusion
	// (Pr is at most 5 s): the pump ran straight through, which is a
	// measured 0. Anything shorter could be a pre-infusion run that first
	// drip interrupted, and is not measured.
	preinfusionContinuousMinMs = 6000
	// The largest Pr the machine offers.
	preinfusionPrMaxS = 5
)

// measurePreinfusion returns the pump-on time of the pre-infusion run in
// seconds (0.1 s resolution) and whether the train supports a measurement.
// offsets are ms after the press, oldest first — the FIRST of them when the
// firmware's 256-entry array filled; total and complete are pre_pulse_total
// and pre_pulse_complete; firstDripMs is the press-to-first-drip lead
// (first_drip_ms), negative if unknown.
//
// Three shapes are measured, anything else is not (finding no pause is not
// by itself a measured 0; only shape 3 is):
//
//  1. a pause — a gap of at least preinfusionPauseMinMs — among the stored
//     pulses: the run before it, coasting tail stripped. Holds for a
//     truncated train too, since the stored pulses are the oldest.
//  2. first drip during the pause: no gap, but the window (to pour
//     confirmation) ends at least preinfusionPauseMinMs after the dense
//     run's end, coasting tail stripped first.
//  3. one unbroken dense run of at least preinfusionContinuousMinMs: no
//     pre-infusion, a measured 0.
func measurePreinfusion(offsets []uint16, total int, complete bool, firstDripMs int64) (float64, bool) {
	if !complete || len(offsets) < 2 || total < len(offsets) {
		return 0, false
	}
	for i := 1; i < len(offsets); i++ {
		if int(offsets[i])-int(offsets[i-1]) >= preinfusionPauseMinMs {
			return runBefore(offsets, i-1)
		}
	}
	if total > len(offsets) {
		return 0, false // the pause may lie beyond the stored pulses
	}
	last := len(offsets) - 1
	end := stripCoast(offsets, last)
	if firstDripMs >= 0 && firstDripMs+preinfusionWindowTailMs-int64(offsets[end]) >= preinfusionPauseMinMs {
		return runBefore(offsets, end)
	}
	for i := 1; i < len(offsets); i++ {
		if int(offsets[i])-int(offsets[i-1]) > preinfusionRunGapMaxMs {
			return 0, false
		}
	}
	if int(offsets[last])-int(offsets[0]) >= preinfusionContinuousMinMs {
		return 0, true
	}
	return 0, false
}

// stripCoast walks back from end over the coasting tail.
func stripCoast(offsets []uint16, end int) int {
	for end > 0 && int(offsets[end])-int(offsets[end-1]) > preinfusionRunGapMaxMs {
		end--
	}
	return end
}

// runBefore measures the run ending at end (inclusive), coasting stripped.
// It is a run before a PAUSE, so it is a pre-infusion of at least Pr 1: a
// run that would round to 0 contradicts the pause and is not measured.
func runBefore(offsets []uint16, end int) (float64, bool) {
	end = stripCoast(offsets, end)
	if end == 0 {
		return 0, false // a run of one pulse is not a run
	}
	s := math.Round(float64(int(offsets[end])-int(offsets[0]))/100) / 10
	if s < 0.5 {
		return 0, false
	}
	return s, true
}

// preinfusionSetting is the Pr setting a measured run corresponds to: the
// nearest whole second, if it is one the machine offers.
func preinfusionSetting(runS float64) (float64, bool) {
	pr := math.Round(runS)
	if pr < 0 || pr > preinfusionPrMaxS {
		return 0, false
	}
	return pr, true
}

// measuredPreinfusion measures the pre-infusion run from a shot record's own
// pre-drip pulses, for a lever-A shot only (a hot-water draw has no
// pre-infusion). measurePreinfusion above has the thresholds.
func measuredPreinfusion(rec *record.Record) (float64, bool) {
	line, lead, ok := rec.Header.PumpStart()
	if !ok || (line != record.Pump1Cup && line != record.Pump2Cup) {
		return 0, false
	}
	ms, total, complete, ok := rec.PrePulses()
	if !ok {
		return 0, false
	}
	return measurePreinfusion(ms, total, complete, int64(lead))
}

// backfillPreinfusion (re-)measures pre-infusion for every lever-A shot
// with a pulse train, at every Open: preinfusion_run_s always, so a change
// to the thresholds re-measures the archive, and preinfusion_s where it is
// the server's to set — empty with no source (0.11.0's v4 shots, ingested
// before 012), 'carried', or 'flow' itself. NEVER 'user' (typed, or
// deliberately cleared) and never a pre-012 value with no source, which a
// human may have typed. A 'flow' row the new thresholds cannot measure loses
// its value, and so does a 'flow' or 'carried' row whose measured run maps
// to no Pr the machine offers. Returns how many rows changed; a no-op once settled.
func (s *Store) backfillPreinfusion() (int, error) {
	rows, err := s.db.Query(`
		SELECT id, pre_pulse_total, pre_pulse_complete, first_drip_ms,
		       preinfusion_s, preinfusion_source, preinfusion_run_s FROM shot
		WHERE pre_pulse_total IS NOT NULL AND pump_line IN (1, 2)
		  AND first_drip_ms IS NOT NULL`)
	if err != nil {
		return 0, err
	}
	type cand struct {
		id, total, drip int64
		complete        bool
		pre, run        sql.NullFloat64
		src             sql.NullString
	}
	var cands []cand
	for rows.Next() {
		var c cand
		var complete sql.NullInt64
		if err := rows.Scan(&c.id, &c.total, &complete, &c.drip, &c.pre, &c.src, &c.run); err != nil {
			rows.Close()
			return 0, err
		}
		c.complete = complete.Valid && complete.Int64 == 1
		cands = append(cands, c)
	}
	rows.Close()
	if err := rows.Err(); err != nil {
		return 0, err
	}
	n := 0
	for _, c := range cands {
		var ms []uint16
		pr, err := s.db.Query(`SELECT ms_after_press FROM shot_pre_pulse WHERE shot_id = ? ORDER BY n`, c.id)
		if err != nil {
			return n, err
		}
		for pr.Next() {
			var v int64
			if err := pr.Scan(&v); err != nil {
				pr.Close()
				return n, err
			}
			ms = append(ms, uint16(v))
		}
		pr.Close()
		run, measured := measurePreinfusion(ms, int(c.total), c.complete, c.drip)
		newRun := sql.NullFloat64{Float64: run, Valid: measured}
		newPre, newSrc := c.pre, c.src
		ours := c.src.String == "flow" || c.src.String == "carried" || (!c.src.Valid && !c.pre.Valid)
		if ours {
			if setting, ok := preinfusionSetting(run); measured && ok {
				newPre = sql.NullFloat64{Float64: setting, Valid: true}
				newSrc = sql.NullString{String: "flow", Valid: true}
			} else if c.src.String == "flow" || measured {
				// A 'flow' value the thresholds no longer support, or a
				// measured run no Pr matches beside a carried setting.
				newPre, newSrc = sql.NullFloat64{}, sql.NullString{}
			}
		}
		if newRun == c.run && newPre == c.pre && newSrc == c.src {
			continue
		}
		if _, err := s.db.Exec(`UPDATE shot SET preinfusion_run_s = ?, preinfusion_s = ?, preinfusion_source = ? WHERE id = ?`,
			newRun, newPre, newSrc, c.id); err != nil {
			return n, err
		}
		n++
	}
	return n, nil
}
