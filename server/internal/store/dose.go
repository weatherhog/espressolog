package store

import (
	"database/sql"
	"fmt"
	"time"

	"espressolog/internal/record"
)

// Retroactive dose attribution.
//
// The UI never declares intent before a weighing; instead, when a shot
// closes, the last unattributed dose-plausible weighing before it becomes
// its dose. Earlier candidates in the window stay as superseded rows — when
// a dose looks wrong you want to see what the scale actually saw. The
// 12–24 g plausibility window lives here, not in the firmware.

const (
	doseWindow = 4 * time.Hour // a dose ground longer ago than this is stale
	doseMinG   = 12.0
	doseMaxG   = 24.0
)

// A fragment is a small record the detector closed just before a real
// shot, and being first after the weighing it takes the dose. Two kinds,
// both seen twice:
//   - a KNOCK: the lever press itself jolts the scale. Shot 257's record
//     starts at 07:18:31.5 and shot 258's press is at 07:18:31.5; 232 is
//     0.6 s before 233's press. One step to 5.0 / 5.3 g, flat, stop_ms
//     under 1 s. It carries no press, or an earlier one (a flush within
//     60 s before it, which resolvePump() hands it).
//   - a SPLIT piece: the first record of a shot cut in two during
//     pre-infusion (228, 242), carrying the same press as the shot. The
//     remainder re-armed on what the piece left on the scale, so its yield
//     and flow miss the piece: it keeps the dose and is excluded.
const (
	fragmentMaxG   = 15.0             // fragments seen: 5.0-12.9 g; real shots ~37 g
	samePressSlack = 2 * time.Second  // started_at is stored to the second
	knockMaxStop   = 3000             // ms; seen 540 and 870, a real pour runs 10 s+
	knockBefore    = 5 * time.Second  // plus samePressSlack: a knock starts 7 s before the press at most, 2 s after at most
	splitWindow    = 60 * time.Second // a split piece starts at most this long before the shot
)

// reclaimDoseFromFragment runs when a shot with a lever-A press that may
// hold a dose is ingested. If it has no dose and an untouched fragment
// started before it holds a measured one, the dose and its weighings move
// here and the fragment is excluded as one (a reason the user already gave
// is kept inside the new one). The latest
// qualifying fragment wins. Only records with device time: without SNTP
// started_at is the upload time, and a burst of backlog would line up
// records from different sessions. It needs no "switches were live" bit,
// which the record does not carry: with the switches off no shot has a
// press, so nothing moves. A real shot whose press was missed is not a
// fragment however small: it runs far past knockMaxStop and does not share
// a press.
// UNTOUCHED means nobody has saved it on Capture or typed on it: a measured
// dose, no tasting (every Capture save posts one, empty or not), and no
// user-set column. A fragment the user acted on is left alone -- moving
// only the dose would strand the rest on an excluded record -- and the
// user moves it by hand. Discard on Capture posts no tasting, so a
// fragment only discarded there still moves (its reason is kept). Not
// seen: grind_dial (no source column), a bean the user cleared (source
// NULL), and an edit whose tasting POST failed after its PATCH.
// A record that passes both tests is a knock, not a split piece: a knock
// can carry the very press it jolted, and taking it for a split would
// exclude the real shot as a remainder. A short split piece that looks
// like a knock leaves its remainder included, short by the piece.
// KNOWN GAPS: upload order -- the reclaim runs from the later record's
// side only, so if the shot uploads before its fragment (a reboot, a
// retry) the shot keeps the dose and nothing is excluded. The candidate's device time is the ingest flag alone (a
// record claiming time_valid with started_at_millis 0 is not caught there).
// Reordered uploads: a weighing that arrives after the fragment goes to the
// earliest doseless shot after it -- the fragment, if it was not excluded
// yet -- and the shot's reclaim has already run. Uploads go oldest first,
// so it needs a retried weighing; the user moves that dose by hand.
func reclaimDoseFromFragment(tx *sql.Tx, shotID int64, startedAt time.Time, h *record.Header) error {
	line, leadMs, ok := h.PumpStart()
	if !ok || (line != record.Pump1Cup && line != record.Pump2Cup) ||
		h.TimeValid != 1 || h.StartedAtUnixMs == 0 {
		return nil
	}
	press := startedAt.Add(-time.Duration(leadMs) * time.Millisecond)
	var hasDose bool
	if err := tx.QueryRow(`SELECT dose_ground_g IS NOT NULL FROM shot WHERE id = ?`, shotID).Scan(&hasDose); err != nil {
		return err
	}
	if hasDose {
		return nil
	}
	lo := press.Add(-knockBefore - samePressSlack)
	if s := startedAt.Add(-splitWindow); s.Before(lo) {
		lo = s
	}
	rows, err := tx.Query(`
		SELECT s.id, s.started_at, s.pump_line, s.first_drip_ms, s.stop_ms,
		       s.yield_final_g, s.dose_ground_g
		FROM shot s
		JOIN ingest_record r ON r.shot_id = s.id AND r.time_valid = 1
		WHERE s.id != ?
		  AND s.dose_ground_g IS NOT NULL AND s.dose_source = 'measured'
		  AND COALESCE(s.bean_source, '') != 'user'
		  AND COALESCE(s.brew_temp_source, '') != 'user'
		  AND COALESCE(s.preinfusion_source, '') != 'user'
		  AND COALESCE(s.from_frozen, 0) = 0
		  AND s.notes IS NULL AND s.prep_deviation IS NULL AND s.purge_g IS NULL
		  AND s.target_yield_g IS NULL AND s.target_time_s IS NULL AND s.dose_in_g IS NULL
		  AND NOT EXISTS (SELECT 1 FROM tasting t WHERE t.shot_id = s.id)
		  AND s.pump_line IS NOT NULL
		  AND s.yield_final_g < ?
		  AND s.started_at <= ? AND s.started_at >= ?
		ORDER BY s.started_at DESC, s.id DESC`,
		shotID, fragmentMaxG,
		startedAt.UTC().Format(time.RFC3339), lo.Add(-time.Second).UTC().Format(time.RFC3339))
	if err != nil {
		return err
	}
	type cand struct {
		id           int64
		yield, dose  float64
		start        string
		line         int
		drip, stopMs sql.NullInt64
	}
	var cs []cand
	for rows.Next() {
		var c cand
		if err := rows.Scan(&c.id, &c.start, &c.line, &c.drip, &c.stopMs,
			&c.yield, &c.dose); err != nil {
			rows.Close()
			return err
		}
		cs = append(cs, c)
	}
	rows.Close()
	if err := rows.Err(); err != nil {
		return err
	}
	within := func(d, lo, hi time.Duration) bool { return d >= lo && d <= hi }
	for _, c := range cs {
		fs, err := time.Parse(time.RFC3339, c.start)
		if err != nil {
			continue // a heuristic must never block ingest
		}
		knock := c.stopMs.Valid && c.stopMs.Int64 <= knockMaxStop &&
			within(fs.Sub(press), -knockBefore-samePressSlack, samePressSlack)
		split := c.line == int(line) && c.drip.Valid &&
			within(fs.Add(-time.Duration(c.drip.Int64)*time.Millisecond).Sub(press), -samePressSlack, samePressSlack)
		if !knock && !split {
			continue
		}
		if _, err := tx.Exec(`UPDATE weighing SET shot_id = ? WHERE shot_id = ?`, shotID, c.id); err != nil {
			return err
		}
		if _, err := tx.Exec(`UPDATE shot SET dose_ground_g = NULL, dose_source = NULL, excluded = 1,
			exclude_reason = CASE WHEN excluded = 1 AND COALESCE(exclude_reason, '') != ''
			                      THEN ? || ' (was: ' || exclude_reason || ')' ELSE ? END
			WHERE id = ?`, reasonFragment, reasonFragment, c.id); err != nil {
			return err
		}
		if _, err := tx.Exec(`UPDATE shot SET dose_ground_g = ?, dose_source = 'measured' WHERE id = ?`,
			c.dose, shotID); err != nil {
			return err
		}
		if split && !knock {
			_, err = tx.Exec(`UPDATE shot SET excluded = 1, exclude_reason = ? WHERE id = ? AND excluded = 0`,
				fmt.Sprintf(reasonSplitRemainder, c.yield), shotID)
		}
		return err
	}
	return nil
}

func attributeDoseToShot(tx *sql.Tx, shotID int64, startedAt time.Time) error {
	started := startedAt.UTC().Format(time.RFC3339)
	cutoff := startedAt.Add(-doseWindow).UTC().Format(time.RFC3339)

	var wID int64
	var grams float64
	var observed string
	err := tx.QueryRow(`
		SELECT id, grams, observed_at FROM weighing
		WHERE shot_id IS NULL AND superseded = 0
		  AND grams BETWEEN ? AND ?
		  AND observed_at <= ? AND observed_at > ?
		ORDER BY observed_at DESC LIMIT 1`,
		doseMinG, doseMaxG, started, cutoff).Scan(&wID, &grams, &observed)
	if err == sql.ErrNoRows {
		return nil
	}
	if err != nil {
		return err
	}
	return applyAttribution(tx, shotID, wID, grams, observed, cutoff)
}

// Out-of-order arrival: a weighing whose shot was ingested first (upload
// retries can reorder) claims the first still-doseless shot after it.
// It skips the records the arrival path skips — those excluded AT INGEST
// (fault, reject, placement), keyed on their stored reason — and any
// fragment reclaimDoseFromFragment excluded (fragmentPrefix); nothing
// else: a shot the user excluded by hand (a prep error, "discarded at
// capture") still used the coffee and can take its dose, and a false reject
// the user un-excludes becomes eligible (keyed on the editable `excluded`
// alone, the two paths would disagree after any edit).
// KNOWN GAP: with reordered uploads it takes the earliest
// weighing to ARRIVE, not the last one before the shot.
func attributeWeighingToLaterShot(tx *sql.Tx, weighingID int64, grams float64, observedAt time.Time) error {
	if grams < doseMinG || grams > doseMaxG {
		return nil
	}
	observed := observedAt.UTC().Format(time.RFC3339)
	horizon := observedAt.Add(doseWindow).UTC().Format(time.RFC3339)

	var shotID int64
	err := tx.QueryRow(`
		SELECT id FROM shot
		WHERE dose_ground_g IS NULL
		  AND NOT (excluded = 1 AND (COALESCE(exclude_reason, '') IN (?, ?, ?)
		                             OR exclude_reason LIKE ? || '%'))
		  AND started_at >= ? AND started_at < ?
		ORDER BY started_at ASC LIMIT 1`,
		reasonFault, reasonReject, reasonPlacement, fragmentPrefix, observed, horizon).Scan(&shotID)
	if err == sql.ErrNoRows {
		return nil
	}
	if err != nil {
		return err
	}
	cutoff := observedAt.Add(-doseWindow).UTC().Format(time.RFC3339)
	return applyAttribution(tx, shotID, weighingID, grams, observed, cutoff)
}

func applyAttribution(tx *sql.Tx, shotID, weighingID int64, grams float64, observed, cutoff string) error {
	if _, err := tx.Exec(`UPDATE weighing SET shot_id=?, role='dose_ground', attributed_by='auto' WHERE id=?`,
		shotID, weighingID); err != nil {
		return err
	}
	// Earlier unclaimed candidates in the window were re-placings — the last
	// one won. Keep them, marked.
	if _, err := tx.Exec(`
		UPDATE weighing SET superseded = 1
		WHERE shot_id IS NULL AND superseded = 0
		  AND grams BETWEEN ? AND ?
		  AND observed_at < ? AND observed_at > ?`,
		doseMinG, doseMaxG, observed, cutoff); err != nil {
		return err
	}
	// Never clobber a dose the user already entered by hand.
	_, err := tx.Exec(`UPDATE shot SET dose_ground_g=?, dose_source='measured' WHERE id=? AND dose_ground_g IS NULL`,
		grams, shotID)
	return err
}
