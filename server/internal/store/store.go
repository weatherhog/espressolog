// Package store owns the SQLite file: migrations, ingest writes, and the
// read queries the API serves. modernc.org/sqlite keeps the binary CGO-free.
package store

import (
	"database/sql"
	"embed"
	"errors"
	"fmt"
	"log"

	_ "modernc.org/sqlite"
)

type Store struct {
	db *sql.DB
}

func Open(path string, migrations embed.FS) (*Store, error) {
	// One writer: SQLite likes a single connection, and this workload is a
	// handful of shots a day.
	db, err := sql.Open("sqlite", path+"?_pragma=journal_mode(WAL)&_pragma=foreign_keys(ON)&_pragma=busy_timeout(5000)")
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(1)
	s := &Store{db: db}
	if err := s.migrate(migrations); err != nil {
		db.Close()
		return nil, err
	}
	if n, err := s.backfillPreinfusion(); err != nil {
		db.Close()
		return nil, fmt.Errorf("backfill pre-infusion: %w", err)
	} else if n > 0 {
		log.Printf("store: (re-)measured pre-infusion on %d shot(s) from their pulses", n)
	}
	return s, nil
}

func (s *Store) Close() error { return s.db.Close() }

func nullID(id int64) any {
	if id == 0 {
		return nil
	}
	return id
}

// ErrNotFound lets a handler distinguish "that row does not exist" from a
// database failure, so a broken DB cannot masquerade as a 404.
var ErrNotFound = errors.New("no such row")

func nullFloat(v *float64) any {
	if v == nil {
		return nil
	}
	return *v
}

// Healthy pings the database.
func (s *Store) Healthy() error {
	var one int
	return s.db.QueryRow("SELECT 1").Scan(&one)
}

func boolToInt(b bool) int {
	if b {
		return 1
	}
	return 0
}
