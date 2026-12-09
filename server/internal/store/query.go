package store

import (
	"encoding/json"
	"time"
)

// The read side.

func (s *Store) Beans() ([]map[string]any, error) {
	return s.queryJSON(`SELECT * FROM bean ORDER BY finished_at IS NOT NULL, roast_date DESC, id DESC`)
}

// Shots returns recent rows from v_shot as generic JSON objects — the view
// is the single definition of derived values, so the API adds nothing to it.
func (s *Store) Shots(limit int) ([]map[string]any, error) {
	return s.queryJSON(`SELECT * FROM v_shot ORDER BY started_at DESC LIMIT ?`, limit)
}

func (s *Store) Shot(id int64) (map[string]any, []map[string]any, error) {
	rows, err := s.queryJSON(`SELECT * FROM v_shot WHERE id = ?`, id)
	if err != nil || len(rows) == 0 {
		return nil, nil, err
	}
	samples, err := s.queryJSON(`SELECT t_ms, weight_mg, inlet_pulses, temp_dc FROM shot_sample WHERE shot_id = ? ORDER BY t_ms`, id)
	if err != nil {
		return nil, nil, err
	}
	return rows[0], samples, nil
}

func (s *Store) queryJSON(query string, args ...any) ([]map[string]any, error) {
	rows, err := s.db.Query(query, args...)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	cols, err := rows.Columns()
	if err != nil {
		return nil, err
	}
	var out []map[string]any
	for rows.Next() {
		vals := make([]any, len(cols))
		ptrs := make([]any, len(cols))
		for i := range vals {
			ptrs[i] = &vals[i]
		}
		if err := rows.Scan(ptrs...); err != nil {
			return nil, err
		}
		m := make(map[string]any, len(cols))
		for i, c := range cols {
			if b, ok := vals[i].([]byte); ok {
				m[c] = string(b)
			} else {
				m[c] = vals[i]
			}
		}
		out = append(out, m)
	}
	return out, rows.Err()
}

// AmbientPending is one shot still waiting for its room reading.
type AmbientPending struct {
	ID        int64
	StartedAt time.Time
	// ClockValid is false when the board had no clock time for the shot, so
	// StartedAt is the upload time (Ingest) and says nothing about the pour.
	// (Ingest also uses the upload time for time_valid = 1 with a zero
	// timestamp; the firmware never writes that, and it is not caught here.)
	ClockValid bool
	// BadTime: started_at does not parse; StartedAt is zero. Reported, not an
	// error, so one bad row cannot stop every other lookup.
	BadTime bool
}

// ShotsNeedingAmbient returns up to limit shots that have not been looked up
// in Home Assistant yet (ambient_source IS NULL), newest first so a shot
// just pulled is filled before the archive backfill. A row whose started_at
// does not parse comes back with BadTime set, never as an error: one bad row
// must not stop every other lookup.
func (s *Store) ShotsNeedingAmbient(limit int) ([]AmbientPending, error) {
	rows, err := s.db.Query(`SELECT id, started_at,
	                                NOT EXISTS (SELECT 1 FROM ingest_record ir
	                                             WHERE ir.shot_id = shot.id AND ir.time_valid = 0)
	                           FROM shot
	                          WHERE ambient_source IS NULL
	                          ORDER BY started_at DESC, id DESC LIMIT ?`, limit)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	var out []AmbientPending
	for rows.Next() {
		var p AmbientPending
		var ts string
		if err := rows.Scan(&p.ID, &ts, &p.ClockValid); err != nil {
			return nil, err
		}
		if p.StartedAt, err = time.Parse(time.RFC3339, ts); err != nil {
			p.StartedAt, p.BadTime = time.Time{}, true
		}
		out = append(out, p)
	}
	return out, rows.Err()
}

// SetAmbient stores a room reading and where it came from. Only a row not
// looked up yet is written, so a concurrent or repeated lookup cannot
// overwrite an earlier answer.
func (s *Store) SetAmbient(id int64, tempC, rh *float64, source string) error {
	_, err := s.db.Exec(`UPDATE shot SET ambient_c = ?, ambient_rh = ?, ambient_source = ?
	                     WHERE id = ? AND ambient_source IS NULL`,
		nullFloat(tempC), nullFloat(rh), source, id)
	return err
}

// MarshalJSONRows is a helper for handlers.
func MarshalJSONRows(rows []map[string]any) ([]byte, error) {
	if rows == nil {
		rows = []map[string]any{}
	}
	return json.Marshal(rows)
}
