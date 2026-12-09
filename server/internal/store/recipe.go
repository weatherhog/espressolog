package store

import (
	"database/sql"
	"time"
)

// defaultContext resolves the machine, grinder and its most recent grind
// epoch (seeded by migration 003) so ingested shots reference them from the
// start. Any of these may be nil on an unseeded database — that degrades the
// row, never fails the ingest.
// startedAt bounds the epoch for the same reason it bounds the recipe: a
// replayed shot must be filed under the epoch in force when it was PULLED.
// Without it a shot recovered after a burr change lands in the epoch created
// after it happened — wrong under invariant 5, since v_dialin groups on
// grind_epoch_id, and it then sends defaultRecipe hunting the wrong epoch for
// a dial. No query on the ingest path asks "as of now".
func defaultContext(tx *sql.Tx, startedAt time.Time) (machineID, grinderID, epochID any) {
	at := startedAt.UTC().Format(time.RFC3339)
	var id int64
	if tx.QueryRow(`SELECT id FROM equipment WHERE kind='machine' ORDER BY id LIMIT 1`).Scan(&id) == nil {
		machineID = id
	}
	if tx.QueryRow(`SELECT id FROM equipment WHERE kind='grinder' ORDER BY id LIMIT 1`).Scan(&id) == nil {
		grinderID = id
		if tx.QueryRow(`SELECT id FROM grind_epoch
		                 WHERE grinder_id=? AND started_at <= ?
		                 ORDER BY started_at DESC, id DESC LIMIT 1`, id, at).Scan(&id) == nil {
			epochID = id
		}
	}
	return
}

// The recipe a shot was pulled on, inferred rather than asked for — the same
// bargain as dose attribution. Both values are defaults a human can correct,
// never a claim that a human confirmed them; bean_source records which.
//
//	bean  the loaded bag (bean.loaded_at, newest wins).
//	grind carried forward from the last shot IN THE SAME GRIND EPOCH,
//	      because the grinder is physically still wherever it was last set.
//	      There is no "current grind" to store — the last shot IS the record
//	      of it.
//
// The epoch scope is hard invariant 5, not tidiness: a dial reading is
// relative to a zero point that moves whenever the burrs come out, so
// carrying 7.9 across a burr change would assert a setting that never
// existed. Across a boundary this degrades to NULL, which is the honest
// answer — the first shot of a new epoch genuinely has no known dial until
// someone says so.
//
// Both may be nil: no bag loaded, or no shot in this epoch has carried a
// grind. A nil must leave the column NULL rather than invent a value.
// startedAt bounds both queries: the recipe must be the one in force WHEN THE
// SHOT WAS PULLED, not when the record happened to arrive. Those differ more
// often than they look like they would — the firmware spools to flash and
// uploads only on confirmed success, so a WiFi outage delivers a backlog
// hours later, and the replay tool re-ingests archived curves long after the
// fact. Unbounded, replaying an old capture after loading today's bag stamps
// every recovered shot with today's coffee and marks it 'loaded', which reads
// as authoritative.
// brewTemp and preinfusion are carried the same way as grindDial but WITHOUT
// the epoch scope, because an epoch boundary is a burr change — it says
// nothing about the PID setpoint or the pre-infusion time, which are machine
// settings and survive it.
//
// The capture screen sends only the fields a human touched (migration 009
// records what a screen that PATCHed every seeded field on save did to the
// archive). That leaves the two columns with no source of their
// own, so the carry-forward has to exist somewhere: here, at ingest, where it
// is at least honest about being an inference and is bounded by the shot's
// own start time.
// thisShotEditedAParameter: the incoming record's own setpoint_touched. A shot
// that recorded an edit must NOT be stamped with the pre-edit settings, and
// the bound below cannot see that on its own — defaultRecipe runs before this
// row exists, so the MAX(started_at) subquery finds no edit to stop at and
// carries the superseded value onto the very shot that reports the change.
// Every later shot then inherits it THROUGH that row, defeating the guard
// entirely (recipe_carry_test.go).
func defaultRecipe(tx *sql.Tx, epochID any, startedAt time.Time, thisShotEditedAParameter bool) (beanID, grindDial, brewTemp, preinfusion any) {
	at := startedAt.UTC().Format(time.RFC3339)
	var id int64
	if tx.QueryRow(`SELECT id FROM bean
	                 WHERE loaded_at IS NOT NULL AND loaded_at <= ?
	                 ORDER BY loaded_at DESC, id DESC LIMIT 1`, at).Scan(&id) == nil {
		beanID = id
	}
	if epochID != nil {
		var dial float64
		if tx.QueryRow(`SELECT grind_dial FROM shot
		                 WHERE grind_dial IS NOT NULL AND grind_epoch_id = ?
		                   AND started_at <= ?
		                 ORDER BY started_at DESC, id DESC LIMIT 1`, epochID, at).Scan(&dial) == nil {
			grindDial = dial
		}
	}
	// KNOWN GAP, and it is not closable here: this guard only works when the
	// edit record is THE ONE BEING INGESTED or already in the table. Reverse
	// the arrival order and it is bypassed — a shot pulled AFTER the edit but
	// ingested BEFORE it carries the pre-edit value (there is no edit row yet
	// to stop at), and every later shot then finds that row sitting at
	// started_at > the edit and carries the stale value forward indefinitely.
	//
	// "Across boots order is arbitrary" cuts both ways and only one direction
	// is handled. The root cause is that the carry is STAMPED at ingest and
	// nothing re-evaluates it. Since migration 012 an inference CAN be told
	// from a confirmation (brew_temp_source / preinfusion_source = 'carried'),
	// but nothing yet unwrites one retroactively. Closing it needs one of:
	//
	//   (a) compute the carry at READ time (a view) instead of stamping it, or
	//   (b) have the ingest of a setpoint_touched record NULL any
	//       later-pulled 'carried' rows (the source columns exist since 012).
	//
	// A v5 record that saw the setpoint dialled (brew_temp_source 'display')
	// does not depend on any of this: its value is the machine's own.
	//
	// Neither has been made. TestRecipeCarryKnownGapOnReversedArrival
	// documents the case: it is skipped and asserts the correct behaviour, so
	// it passes once the gap is closed and its Skip is removed. The same gap
	// applies to setpoint_pending (v5): a pending shot that arrives after a
	// later one does not unwrite that one's carried temperature.
	//
	// STOP AT A RECORDED PARAMETER EDIT, for BOTH values.
	//
	// KNOW WHAT THE FLAG ACTUALLY RECORDS BEFORE TRUSTING THIS GUARD.
	// `main.cpp` calls clearSetpointTouched() on the transition into POURING,
	// deliberately ("a new shot starts with a clean slate, otherwise one tweak
	// at the start of a session condemns every shot after it"). So the flag
	// that reaches this column means "a parameter was edited BETWEEN pour
	// start and shot completion" — while the display is showing the brew
	// timer. An edit made between shots, which is the realistic case, is
	// latched and then cleared at the next pour start and never lands on any
	// row. In practice this guard therefore fires rarely — *for real edits*.
	// (A brew-temperature edit still BLINKING, unconfirmed, at pour start is
	// the one between-shots edit that does land, and on its own column,
	// setpoint_pending, v5 — not here: see the brew-temperature carry below.)
	// BEFORE FIRMWARE 0.9.9 the decoder latched on ANY two blank frames
	// within BLINK_WINDOW_US, so every steam cycle latched too
	// (docs/reference/display-bus.md, "The blink rule"). A shot from that
	// firmware that saw a post-steam blink after pump-off reached this guard
	// and lost its carried brew_temp_c / preinfusion_s — and, through the
	// `since` floor
	// below, so did every later shot until a value was typed. Whether any
	// shot did is unchecked. 0.9.9 latches on blank onsets and steam does
	// not latch.
	//
	// That is a firmware-side question, not a reason to drop the guard: when
	// the flag IS set it is the machine's own word that a setting moved, and
	// carrying across it would be wrong. But do not read a database full of
	// setpoint_touched = 0 as "no edits ever happened".
	//
	// setpoint_touched latches on the display blanking twice inside
	// BLINK_WINDOW_US, plus `PrG`. It is evidence of a parameter edit IN
	// GENERAL, not only of a brew-temperature change, so preinfusion_s is not
	// exempt: the SET UP menu holds `Pr` (pre-infusion, 0-5 s), edited by the
	// same gesture and rendered by the same blanking
	// (docs/reference/display-bus.md, "Buttons and menus"). The flag is at
	// least as informative about preinfusion as about temperature, and
	// exempting it would carry preinfusion across exactly the event the guard
	// exists to stop.
	//
	// COMPARE started_at, NOT id (`id > (SELECT MAX(id) ...)`): id is
	// INGEST order while started_at is PULL order. They diverge as
	// documented normal behaviour: the spool uploads in filename order,
	// Spool::oldest() says "across boots order is arbitrary", and a WiFi
	// outage — the whole reason the spool exists — delivers a backlog out of
	// chronological sequence. Measured with the id comparison: a shot pulled
	// before an edit but ingested after it carried a pre-edit setpoint
	// straight across.
	//
	// AND USE >=, NOT >. The edit shot itself can hold the NEW value — when a
	// human typed it — and is then the only row that does. Excluding it means
	// brew_temp_c goes NULL on the edit shot and stays NULL on every shot
	// after it, since nothing downstream ever has a value to carry.
	// Measured with >. Its MACHINE values ('display', 'flow') predate the edit
	// and are excluded below instead.
	since := `COALESCE((SELECT MAX(started_at) FROM shot
	                     WHERE setpoint_touched = 1 AND started_at <= ?), '')`
	// The brew temperature alone also stops at a shot pulled while a
	// temperature edit was still unconfirmed (setpoint_pending, v5): the
	// value before it is the pre-edit one. >= so a value typed ON that shot
	// still carries. Pre-infusion is not affected.
	sincePending := `COALESCE((SELECT MAX(started_at) FROM shot
	                     WHERE setpoint_pending = 1 AND started_at <= ?), '')`
	if thisShotEditedAParameter {
		// Only brew_temp_c and preinfusion_s: beanID and grindDial are already
		// assigned above and stay. setpoint_touched latches on the machine's
		// DISPLAY, and the machine's SET UP menu holds no grinder parameter,
		// so an edit says nothing about the dial or the bag. (So only these
		// two go NULL, not all four.)
		return
	}
	// A shot that recorded an edit is NOT a carry source unless a human typed
	// its value (or it predates 012 and has no source, when only a human
	// could have put it there — the guard above gave it no carry). A
	// 'display' value is the setpoint as it stood at POUR START, before the
	// edit; a 'flow' run was measured before it. (A touched shot is never
	// given a carry — see the guard above — so it holds no 'carried' value.)
	// Taking either would carry the pre-edit value onto every later shot.
	// COALESCE: a v1 record has no setpoint_touched at all, and
	// NOT (NULL AND ...) is NULL, which would drop it as a source.
	var t float64
	if tx.QueryRow(`SELECT brew_temp_c FROM shot
	                 WHERE brew_temp_c IS NOT NULL AND started_at <= ?
	                   AND NOT (COALESCE(setpoint_touched, 0) = 1 AND COALESCE(brew_temp_source, '') = 'display')
	                   AND started_at >= ? AND started_at >= `+since+`
	                   AND started_at >= `+sincePending+`
	                 ORDER BY started_at DESC, id DESC LIMIT 1`,
		at, staleFloor(startedAt), at, at).Scan(&t) == nil {
		brewTemp = t
	}
	var pre float64
	if tx.QueryRow(`SELECT preinfusion_s FROM shot
	                 WHERE preinfusion_s IS NOT NULL AND started_at <= ?
	                   AND NOT (COALESCE(setpoint_touched, 0) = 1 AND COALESCE(preinfusion_source, '') = 'flow')
	                   AND started_at >= ? AND started_at >= `+since+`
	                 ORDER BY started_at DESC, id DESC LIMIT 1`,
		at, staleFloor(startedAt), at).Scan(&pre) == nil {
		preinfusion = pre
	}
	return
}

// How far back an inferred machine setting may reach. Without this the carry
// is unbounded: a shot ingested a YEAR after the last recorded value inherits
// it, and an inferred temperature reads like a confirmed one to anything that
// does not check brew_temp_source (migration 012). That is the very
// distinction migration 009 exists to restore, so leaving the carry unbounded
// would move fabrication from the UI to the server and drop its audit trail
// on the way.
//
// 14 days is long enough to cover a holiday and short enough that a long gap
// degrades to NULL.
//
// BE CLEAR WHAT THIS DOES NOT DO: it does NOT
// bound "time since a human confirmed the value". insertShot writes the
// INFERRED value into the new row, so the next ingest reads an inference as
// its source and the clock measures the gap between consecutive SHOTS. For
// anyone pulling several a day the bound never fires and one confirmation
// propagates indefinitely (marked 'carried' since 012, but still carried).
// The parameter-edit guard above is the real protection; this is only a
// staleness floor for a long silence.
const recipeMaxAge = 14 * 24 * time.Hour

func staleFloor(startedAt time.Time) string {
	return startedAt.UTC().Add(-recipeMaxAge).Format(time.RFC3339)
}
