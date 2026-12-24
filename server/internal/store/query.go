package store

import "encoding/json"

// The read side: what the API serves. v_shot is the single definition of
// every derived value of a shot, so these add nothing to it. The one value
// added here is each sample's boiler_c (boiler.go).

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
	samples, err := s.queryJSON(`SELECT t_ms, weight_mg, inlet_pulses, temp_dc, ntc_mv FROM shot_sample WHERE shot_id = ? ORDER BY t_ms`, id)
	if err != nil {
		return nil, nil, err
	}
	addBoilerC(samples)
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

// MarshalJSONRows is a helper for handlers.
func MarshalJSONRows(rows []map[string]any) ([]byte, error) {
	if rows == nil {
		rows = []map[string]any{}
	}
	return json.Marshal(rows)
}
