package store

import (
	"database/sql"
	"errors"
	"fmt"
	"time"
)

// Capture writes.
//
// User-entered fields arrive as JSON objects; only whitelisted columns pass.
// Measured fields (yield, flow, timings) are never writable this way — the
// device is the authority on those.

var shotUserFields = map[string]bool{
	"bean_id": true, "grind_dial": true, "dose_ground_g": true, "dose_in_g": true,
	"preinfusion_s": true, "brew_temp_c": true, "target_yield_g": true, "target_time_s": true,
	"prep_deviation": true, "notes": true, "excluded": true, "exclude_reason": true,
	"from_frozen": true, "purge_g": true,
}

var tastingFields = map[string]bool{
	"overall": true, "balance": true, "acidity": true, "sweetness": true,
	"bitterness": true, "body": true, "defects": true, "descriptors": true,
	"notes": true, "drink": true,
}

var beanFields = map[string]bool{
	"roaster": true, "name": true, "origin": true, "region": true, "producer": true,
	"varietal": true, "altitude": true, "process": true, "roast_level": true, "roast_date": true,
	"bag_size_g": true, "price_cents": true, "currency": true, "opened_at": true,
	"frozen_at": true, "dose_count": true, "portion_target_g": true,
	"finished_at": true, "url": true, "notes": true, "ratio": true,
}

func filterFields(fields map[string]any, allowed map[string]bool) (cols []string, vals []any) {
	for k, v := range fields {
		if allowed[k] {
			cols = append(cols, k)
			vals = append(vals, v)
		}
	}
	return
}

// LoadBean records which bag is in the hopper. Ingest reads this to attribute
// every subsequent shot, so it is the one tap that replaces tagging every
// shot individually — and it is pressed when you open a bag, not while
// holding a portafilter.
//
// Loading is a timestamp rather than a boolean so the newest wins and the
// history of which bag was loaded when survives. Nothing is ever unloaded;
// a bag stops being current when another is loaded.
func (s *Store) LoadBean(id int64) error {
	res, err := s.db.Exec(`UPDATE bean SET loaded_at = ? WHERE id = ?`,
		time.Now().UTC().Format(time.RFC3339), id)
	if err != nil {
		return err
	}
	if n, _ := res.RowsAffected(); n == 0 {
		return fmt.Errorf("%w: %d", ErrNotFound, id)
	}
	return nil
}

// LoadedBean is the bag in the hopper (the newest loaded_at, as ingest
// attributes shots) and its brew ratio: loaded false when no bag is
// loaded, hasRatio false when it has no ratio.
func (s *Store) LoadedBean() (id int64, ratio float64, hasRatio, loaded bool, err error) {
	var r sql.NullFloat64
	err = s.db.QueryRow(`SELECT id, ratio FROM bean
	                      WHERE loaded_at IS NOT NULL AND loaded_at <= ?
	                      ORDER BY loaded_at DESC, id DESC LIMIT 1`,
		time.Now().UTC().Format(time.RFC3339)).Scan(&id, &r)
	if errors.Is(err, sql.ErrNoRows) {
		return 0, 0, false, false, nil
	}
	if err != nil {
		return 0, 0, false, false, err
	}
	return id, r.Float64, r.Valid, true, nil
}

// UpdateShot patches user-entered columns on one shot. A manual dose entry
// also stamps dose_source, and naming a bean stamps bean_source, so an
// analysis can always tell a human's value from an inferred one.
func (s *Store) UpdateShot(id int64, fields map[string]any) error {
	cols, vals := filterFields(fields, shotUserFields)
	if _, ok := fields["dose_ground_g"]; ok {
		cols = append(cols, "dose_source")
		vals = append(vals, "manual")
	}
	// A human naming the bean outranks whatever was inferred at ingest, and
	// the provenance has to move with it — otherwise a corrected shot still
	// looks guessed, and an analysis filtering on 'user' would discard the
	// one value it should trust most.
	if v, ok := fields["bean_id"]; ok {
		cols = append(cols, "bean_source")
		if v == nil {
			// Clearing the bean clears its provenance with it. Marking a
			// NULL as 'user' would claim someone confirmed there was no
			// bean, which is not what an empty field means.
			vals = append(vals, nil)
		} else {
			vals = append(vals, "user")
		}
	}
	// A typed brew temperature or pre-infusion is the user's word, and so is
	// clearing one: 'user' with a NULL value is a deliberate blank, which
	// the pre-infusion backfill must not refill on the next restart (it would,
	// if a clear also cleared the source).
	for field, src := range map[string]string{"brew_temp_c": "brew_temp_source", "preinfusion_s": "preinfusion_source"} {
		if _, ok := fields[field]; ok {
			cols = append(cols, src)
			vals = append(vals, "user")
		}
	}
	if len(cols) == 0 {
		return fmt.Errorf("no updatable fields in request")
	}
	set := ""
	for i, c := range cols {
		if i > 0 {
			set += ", "
		}
		set += c + " = ?"
	}
	vals = append(vals, time.Now().UTC().Format(time.RFC3339), id)
	res, err := s.db.Exec("UPDATE shot SET "+set+", updated_at = ? WHERE id = ?", vals...)
	if err != nil {
		return err
	}
	if n, _ := res.RowsAffected(); n == 0 {
		return sql.ErrNoRows
	}
	return nil
}

// InsertTasting adds a tasting row for a shot. Separate row on purpose: a
// missing tasting is visibly different from a bad shot.
func (s *Store) InsertTasting(shotID int64, fields map[string]any) (int64, error) {
	cols, vals := filterFields(fields, tastingFields)
	q := "INSERT INTO tasting (shot_id, tasted_at"
	placeholders := "?, ?"
	args := []any{shotID, time.Now().UTC().Format(time.RFC3339)}
	for i, c := range cols {
		q += ", " + c
		placeholders += ", ?"
		args = append(args, vals[i])
	}
	r, err := s.db.Exec(q+") VALUES ("+placeholders+")", args...)
	if err != nil {
		return 0, err
	}
	return r.LastInsertId()
}

func (s *Store) InsertBean(fields map[string]any) (int64, error) {
	cols, vals := filterFields(fields, beanFields)
	if fields["roaster"] == nil || fields["name"] == nil {
		return 0, fmt.Errorf("roaster and name are required")
	}
	q := "INSERT INTO bean ("
	placeholders := ""
	for i, c := range cols {
		if i > 0 {
			q += ", "
			placeholders += ", "
		}
		q += c
		placeholders += "?"
	}
	r, err := s.db.Exec(q+") VALUES ("+placeholders+")", vals...)
	if err != nil {
		return 0, err
	}
	return r.LastInsertId()
}

// DeleteShot removes a shot with its samples and tastings (schema cascades).
// The raw device record in ingest_record survives with shot_id nulled —
// deleting an interpretation never deletes the measurement.
func (s *Store) DeleteShot(id int64) error {
	res, err := s.db.Exec(`DELETE FROM shot WHERE id = ?`, id)
	if err != nil {
		return err
	}
	if n, _ := res.RowsAffected(); n == 0 {
		return sql.ErrNoRows
	}
	return nil
}

// UpdateBean patches whitelisted bean columns (bean has no updated_at).
func (s *Store) UpdateBean(id int64, fields map[string]any) error {
	cols, vals := filterFields(fields, beanFields)
	if len(cols) == 0 {
		return fmt.Errorf("no updatable fields in request")
	}
	set := ""
	for i, c := range cols {
		if i > 0 {
			set += ", "
		}
		set += c + " = ?"
	}
	vals = append(vals, id)
	res, err := s.db.Exec("UPDATE bean SET "+set+" WHERE id = ?", vals...)
	if err != nil {
		return err
	}
	if n, _ := res.RowsAffected(); n == 0 {
		return sql.ErrNoRows
	}
	return nil
}
