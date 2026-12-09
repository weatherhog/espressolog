// Package store owns the SQLite file. modernc.org/sqlite keeps the binary
// CGO-free. One file per job:
//
//	store.go        opening the database, ErrNotFound
//	migrate.go      applying server/migrations
//	ingest.go       an uploaded record becomes rows
//	recipe.go       the machine, grinder, bean, grind, temperature and
//	                pre-infusion a shot is taken to have been pulled on
//	dose.go         which weighing is a shot's dose; fragments
//	preinfusion.go  the pre-infusion run measured from the pulse train
//	edit.go         what the app may change
//	query.go        what the API reads
//	ambient.go      the ambient worker's queue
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

// ErrNotFound lets a handler distinguish "that row does not exist" from a
// database failure, so a broken DB cannot masquerade as a 404.
var ErrNotFound = errors.New("no such row")

// Healthy pings the database.
func (s *Store) Healthy() error {
	var one int
	return s.db.QueryRow("SELECT 1").Scan(&one)
}
