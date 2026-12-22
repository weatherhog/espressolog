package store

import (
	"database/sql"
	"fmt"
	"time"

	"espressolog/internal/record"
)

// Ingest: one uploaded record becomes rows. The shot's context and recipe
// come from recipe.go, its dose from dose.go.

// IngestResult reports what an upload became.
type IngestResult struct {
	Duplicate  bool
	ShotID     int64
	WeighingID int64
}

// Ingest stores one decoded record plus its raw bytes, idempotently on
// (device, boot_id, seq). A duplicate returns Duplicate=true and no error —
// the device retries lost 200s by design.
func (s *Store) Ingest(deviceID string, r *record.Record, raw []byte, receivedAt time.Time) (IngestResult, error) {
	var res IngestResult
	h := &r.Header

	tx, err := s.db.Begin()
	if err != nil {
		return res, err
	}
	defer tx.Rollback()

	var exists int
	err = tx.QueryRow(`SELECT COUNT(*) FROM ingest_record WHERE device_id=? AND boot_id=? AND seq=?`,
		deviceID, h.BootID, h.Seq).Scan(&exists)
	if err != nil {
		return res, err
	}
	if exists > 0 {
		res.Duplicate = true
		return res, nil
	}

	scaleID, err := ensureScale(tx, h.ScaleMacString())
	if err != nil {
		return res, err
	}

	// started_at: the device clock when it had SNTP; the arrival time
	// otherwise. The raw record keeps started_at_millis + boot_id, so a
	// smarter backfill can refine unsynced records later.
	startedAt := receivedAt.UTC()
	if h.TimeValid == 1 && h.StartedAtUnixMs > 0 {
		startedAt = time.UnixMilli(int64(h.StartedAtUnixMs)).UTC()
	}

	now := receivedAt.UTC().Format(time.RFC3339)

	switch h.RecordType {
	case record.TypeShot:
		var excluded bool
		res.ShotID, excluded, err = insertShot(tx, r, scaleID, startedAt, now)
		// A record excluded at ingest — a placement, a reject, a fault — is
		// not the shot a weighing was for. Giving it the dose would take it
		// from the real shot pulled seconds later: set the cup back after
		// weighing and the placement would claim the 18 g. Rejects too:
		// almost every one is a knock or a drip, not a shot that choked.
		// The late-weighing path skips the same records by their stored
		// ingest reason (attributeWeighingToLaterShot). EXCEPT a pour whose
		// yield scale was lost (detector 0a.8): excluded because its yield is
		// short, but a real shot that used the coffee, like a shot the user
		// excluded -- so it takes its dose.
		if err == nil && (!excluded || excludeReasonAtIngest(&r.Header) == reasonScaleLost) {
			err = attributeDoseToShot(tx, res.ShotID, startedAt)
		}
		if err == nil && (!excluded || excludeReasonAtIngest(&r.Header) == reasonScaleLost) {
			err = reclaimDoseFromFragment(tx, res.ShotID, startedAt, &r.Header)
		}
	case record.TypeWeighing:
		res.WeighingID, err = insertWeighing(tx, h, scaleID, startedAt)
		if err == nil {
			err = attributeWeighingToLaterShot(tx, res.WeighingID, mg(h.GramsMg), startedAt)
		}
	default:
		err = fmt.Errorf("unknown record type %d", h.RecordType)
	}
	if err != nil {
		return res, err
	}

	_, err = tx.Exec(`
		INSERT INTO ingest_record (device_id, boot_id, seq, record_type, received_at, time_valid, shot_id, weighing_id, raw)
		VALUES (?,?,?,?,?,?,?,?,?)`,
		deviceID, h.BootID, h.Seq, h.RecordType, now, h.TimeValid,
		nullID(res.ShotID), nullID(res.WeighingID), raw)
	if err != nil {
		return res, err
	}
	return res, tx.Commit()
}

// ensureScale finds the equipment row for a scale's BLE address, creating a
// stub on first sight so ingest never blocks on manual data entry.
func ensureScale(tx *sql.Tx, mac string) (any, error) {
	if mac == "00:00:00:00:00:00" {
		return nil, nil
	}
	var id int64
	err := tx.QueryRow(`SELECT id FROM equipment WHERE ble_address = ?`, mac).Scan(&id)
	if err == sql.ErrNoRows {
		r, err := tx.Exec(`INSERT INTO equipment (kind, label, make, ble_address)
			VALUES ('scale', 'Bookoo Themis ' || ?, 'Bookoo', ?)`, mac, mac)
		if err != nil {
			return nil, err
		}
		id, _ = r.LastInsertId()
		return id, nil
	}
	if err != nil {
		return nil, err
	}
	return id, nil
}

func insertShot(tx *sql.Tx, rec *record.Record, scaleID any, startedAt time.Time, now string) (int64, bool, error) {
	h, samples := &rec.Header, rec.Samples
	var stoppedBy, excludeReason any
	excluded := 0
	if reason := excludeReasonAtIngest(h); reason != "" {
		excluded = 1
		excludeReason = reason
	}
	// The yield scale lost mid-pour (fault) is not a shot, whatever else
	// happened; otherwise the logger's own stop press says who stopped it.
	switch {
	case h.Fault():
		stoppedBy = "fault"
	case h.StoppedByLogger():
		stoppedBy = "auto_weight"
	}
	targetOutcome, targetG, targetLag, targetDrip, targetAtG, targetPressMs := targetColumns(h)
	targetSource, targetRatio, targetDoseG := targetOriginColumns(h)
	machineID, grinderID, epochID := defaultContext(tx, startedAt)
	beanID, grindDial, brewTemp, preinfusion := defaultRecipe(tx, epochID, startedAt, h.SetpointTouched())
	brewTempSource, preinfusionSource := sourceIf(brewTemp, "carried"), sourceIf(preinfusion, "carried")
	// A measurement outranks a carry. The setpoint the display showed being
	// dialled (v5) is the machine's own word for this shot's setpoint — and
	// it holds even when this shot recorded an edit, since it is the value
	// as it stood at pour start. The pre-infusion run is measured from this
	// shot's own pulses.
	if c, ok := h.Setpoint(); ok {
		brewTemp, brewTempSource = c, "display"
	} else if h.SetpointPending() {
		// An edit was blinking, unconfirmed, at pour start: the setpoint is
		// unknown — not the last one, which is the pre-edit value.
		brewTemp, brewTempSource = nil, nil
	}
	var preinfusionRun any
	if run, ok := measuredPreinfusion(rec); ok {
		preinfusionRun = run
		if pr, ok := preinfusionSetting(run); ok {
			preinfusion, preinfusionSource = pr, "flow"
		} else {
			// Measured, but no Pr the machine offers: a carried setting
			// beside a run that contradicts it would read as confirmed.
			preinfusion, preinfusionSource = nil, nil
		}
	}
	// 'loaded' only if a bag actually was: an absent bean must stay NULL
	// with no provenance rather than claim an attribution that never happened.
	var beanSource any
	if beanID != nil {
		beanSource = "loaded"
	}

	// Format v2 carries what the machine's own display said. A v1
	// record predates the display bus, and so does a v2 record written with
	// the bus switched off — both leave these NULL, which is the difference
	// between "no reading" and "zero".
	var boilerTempC, machineTimerS, setpointTouched, setpointPending any
	if c, ok := h.BoilerTempStartC(); ok {
		boilerTempC = c
	}
	if h.MachineTimerDl > 0 {
		machineTimerS = float64(h.MachineTimerDl) / 10.0
	}
	if h.FormatVersion >= 2 {
		// Only meaningful once the firmware could latch it at all.
		setpointTouched = boolToInt(h.SetpointTouched())
	}
	if h.FormatVersion >= 5 {
		setpointPending = boolToInt(h.SetpointPending())
	}
	// Detector 0a.7: something landed on the scale mid-record (kept out of
	// the yield while settling, only flagged during the pour); from 0a.9
	// also a shot the pump hold kept from ending (record.FlagDisturbed). NULL for an
	// older detector, which cannot say.
	var disturbed any
	if d, known := h.Disturbed(); known {
		disturbed = boolToInt(d)
	}
	// v6: warm-up -- how long the machine had been on, and the pump idle, at
	// this shot's press (migration 015). NULL when the record does not say.
	var machineOnS, machineOnLB, sinceFlushS any
	if d, lb, ok := h.MachineOn(); ok {
		machineOnS, machineOnLB = d.Seconds(), boolToInt(lb)
	}
	if d, ok := h.PumpIdle(); ok {
		sinceFlushS = d.Seconds()
	}

	// Format v3 carries the lever press that started the pump. Lever A
	// is the shot lever, so its two directions map onto the schema's
	// switch_direction ('up' = 1Cup, 'down' = 2Cup); a hot-water draw into
	// the cup has no direction the column can hold and stays NULL.
	// first_drip_ms is the schema's "pump-on to first liquid": the press's
	// lead over the detector's t=0, which IS the first drip. NOT on stop_ms's
	// time base — stop_ms counts from first drip — which is why v_shot's
	// pour_s is stop_ms alone from migration 010 on.
	// pump_line keeps the RAW byte for every v3 record (invariant 3), so a
	// hot-water draw and a value no firmware writes stay distinguishable even
	// though both leave switch_direction NULL.
	// Format v4: the pulse train from the press to pour confirmation. NULL
	// total means "not captured", which is not the same fact as 0 pulses;
	// PrePulses() also refuses it unless the record claims a live flow tap,
	// the same gate inlet_pulses has below.
	var prePulseTotal, prePulseComplete any
	preMs, preTotal, preComplete, preOK := rec.PrePulses()
	if preOK {
		prePulseTotal = preTotal
		prePulseComplete = boolToInt(preComplete)
	}

	var switchDirection, firstDripMs, pumpLine any
	if h.FormatVersion >= 3 {
		pumpLine = int(h.PumpLine)
	}
	if line, lead, ok := h.PumpStart(); ok {
		switch line {
		case record.Pump1Cup:
			switchDirection = "up"
		case record.Pump2Cup:
			switchDirection = "down"
		}
		firstDripMs = lead
	}

	// The J3 tap's reading that pairs with boiler_temp_start_c (v9), in
	// millivolts as recorded; NULL when the record has none.
	var ntcStartMv any
	if mv, ok := h.NtcStart(); ok {
		ntcStartMv = mv
	}

	r, err := tx.Exec(`
		INSERT INTO shot (
			started_at, tz_offset_min, scale_id,
			machine_id, grinder_id, grind_epoch_id,
			bean_id, bean_source, grind_dial, brew_temp_c, preinfusion_s,
			brew_temp_source, preinfusion_source, preinfusion_run_s,
			stop_ms, stopped_by,
			yield_at_stop_g, yield_final_g, settle_offset_g,
			peak_flow_gps, mean_flow_gps, flow_win_start_ms, flow_win_end_ms,
			boiler_temp_start_c, machine_timer_s, setpoint_touched, setpoint_pending,
			disturbed, machine_on_s, machine_on_lower_bound, s_since_flush,
			switch_direction, first_drip_ms, pump_line,
			pre_pulse_total, pre_pulse_complete,
			target_outcome, target_g, target_lag_ms, target_drip_g,
			target_decision_g, target_press_ms,
			target_source, target_ratio, target_dose_g,
			ntc_start_mv,
			detector_version, firmware_version,
			excluded, exclude_reason, created_at
		) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)`,
		// .UTC() to match every READ site. Equivalent today only because
		// Ingest hands this an already-UTC time; the moment anything passes a
		// zoned one, stored strings gain "+02:00" and MAX(started_at) — which
		// the parameter-edit guard in defaultRecipe (recipe.go) depends on —
		// stops being chronological.
		startedAt.UTC().Format(time.RFC3339), h.TzOffsetMin, scaleID,
		machineID, grinderID, epochID,
		beanID, beanSource, grindDial, brewTemp, preinfusion,
		brewTempSource, preinfusionSource, preinfusionRun,
		h.StopMs, stoppedBy,
		mg(h.YieldAtStopMg), mg(h.YieldFinalMg), mg(h.SettleOffsetMg),
		mg(h.PeakFlowMgps), mg(h.MeanFlowMgps), h.FlowWinStartMs, h.FlowWinEndMs,
		boilerTempC, machineTimerS, setpointTouched, setpointPending,
		disturbed, machineOnS, machineOnLB, sinceFlushS,
		switchDirection, firstDripMs, pumpLine,
		prePulseTotal, prePulseComplete,
		targetOutcome, targetG, targetLag, targetDrip,
		targetAtG, targetPressMs,
		targetSource, targetRatio, targetDoseG,
		ntcStartMv,
		h.Detector(), h.Firmware(),
		excluded, excludeReason, now)
	if err != nil {
		return 0, false, err
	}
	shotID, err := r.LastInsertId()
	if err != nil {
		return 0, false, err
	}

	if len(preMs) > 0 {
		pst, err := tx.Prepare(`INSERT INTO shot_pre_pulse (shot_id, n, ms_after_press) VALUES (?,?,?)`)
		if err != nil {
			return 0, false, err
		}
		for n, ms := range preMs {
			if _, err := pst.Exec(shotID, n, ms); err != nil {
				pst.Close()
				return 0, false, err
			}
		}
		pst.Close()
	}

	// inlet_pulses is a placeholder 0 in every record written without a live
	// flow tap — every v1 record, and a later record without FLOW_TAP
	// (firmware before 0.9.0, or the tap off) — so a stored 0 would be indistinguishable from "no water moved". The
	// header flag is the only thing that separates them, which is why this
	// is keyed on FlowTap() and not on the format version. temp_dc and
	// ntc_mv draw the same distinction with INT16_MIN; ntc_mv exists from
	// v9, where Decode fills rec.NtcMv.
	// OR REPLACE: BLE notifications can arrive in a same-millisecond burst,
	// producing two samples with equal t_ms — the later reading wins rather
	// than failing the whole ingest (the raw record keeps both regardless).
	stmt, err := tx.Prepare(`INSERT OR REPLACE INTO shot_sample (shot_id, t_ms, weight_mg, inlet_pulses, temp_dc, ntc_mv) VALUES (?,?,?,?,?,?)`)
	if err != nil {
		return 0, false, err
	}
	defer stmt.Close()
	for i, smp := range samples {
		var temp, ntc any
		if smp.TempDc != record.TempNone {
			temp = smp.TempDc
		}
		if i < len(rec.NtcMv) && rec.NtcMv[i] != record.NtcNone {
			ntc = rec.NtcMv[i]
		}
		var pulses any
		// Version-guarded for the same reason setpoint_touched is above: bit 4
		// only means anything from v2 onward, and a v1 record presenting it —
		// from a flipped bit in flash, a padded upload, or a hand-built
		// record — would otherwise turn 220 placeholder zeros into a
		// measurement reading "no water moved". That is the exact confusion
		// this flag exists to prevent, so it must not be the way in.
		if h.FormatVersion >= 2 && h.FlowTap() {
			pulses = smp.InletPulses
		}
		if _, err := stmt.Exec(shotID, smp.TMs, smp.WeightMg, pulses, temp, ntc); err != nil {
			return 0, false, err
		}
	}
	return shotID, excluded == 1, nil
}

func insertWeighing(tx *sql.Tx, h *record.Header, scaleID any, observedAt time.Time) (int64, error) {
	r, err := tx.Exec(`INSERT INTO weighing (scale_id, observed_at, grams, stable_ms)
		VALUES (?,?,?,?)`,
		scaleID, observedAt.Format(time.RFC3339), mg(h.GramsMg), h.StableMs)
	if err != nil {
		return 0, err
	}
	return r.LastInsertId()
}

func mg(v int32) float64 { return float64(v) / 1000.0 }

// targetColumns maps a record's `target` fields to migration 018's columns:
// all NULL before v7; the outcome alone ("off") when the target was off; the
// decision weight and press time NULL when the record says there were none.
func targetColumns(h *record.Header) (outcome, targetG, lagMs, dripG, atG, pressMs any) {
	mgTarget, name, ok := h.Target()
	if !ok {
		return nil, nil, nil, nil, nil, nil
	}
	if mgTarget == 0 {
		return name, nil, nil, nil, nil, nil
	}
	outcome, targetG, lagMs, dripG = name, mg(mgTarget), int64(h.TargetLagMs), mg(int32(h.TargetDripMg))
	if h.TargetYieldMg != record.TargetYieldNone {
		atG = mg(h.TargetYieldMg)
	}
	if h.TargetPressMs != record.TargetPressNone {
		pressMs = int64(h.TargetPressMs)
	}
	return
}

// targetOriginColumns is where a shot's target came from (v8, migration
// 019): NULL on an older record or with the target off; the ratio NULL
// when none was saved; the dose NULL when no recent dose was weighed.
func targetOriginColumns(h *record.Header) (source, ratio, doseG any) {
	src, r, doseMg, doseOK, ok := h.TargetOrigin()
	if !ok {
		return nil, nil, nil
	}
	source = src
	if r > 0 {
		ratio = r
	}
	if doseOK {
		doseG = mg(doseMg)
	}
	return
}

// excludeReasonAtIngest is the one place a record's ingest-time exclusion
// is decided ("" = not excluded). insertShot stores it and reports whether
// it excluded; Ingest calls this again for the one reason that still takes
// a dose (reasonScaleLost) -- the same answer, since the function is pure
// and insertShot applies no override of its own (keep it that way, or pass
// the reason out). First match wins, so a faulted placement is a placement.
func excludeReasonAtIngest(h *record.Header) string {
	// Placement first: a cup set down is never a shot, so a scale-lost fault
	// that is also a placement is stored as the placement -- and the
	// late-weighing path then skips it like one.
	switch {
	case h.Placement():
		return reasonPlacement
	case h.ScaleLost():
		return reasonScaleLost
	case h.Fault():
		return reasonFault
	case h.Reject():
		return reasonReject
	}
	return ""
}

// The exclude_reason values written at ingest. attributeWeighingToLaterShot
// matches stored rows against them, so CHANGING ONE STRANDS EVERY ROW
// ALREADY STORED WITH THE OLD TEXT — add a migration if one ever changes.
const (
	reasonFault = "fault: cup removed mid-pour"
	// Detector 0a.8: the yield scale went quiet mid-pour and the shot was
	// spooled 65 s on at the peak it saw -- the yield and mean flow are only
	// what came before the gap. Excluded, but it keeps its dose (Ingest).
	reasonScaleLost = "fault: yield scale lost mid-pour"
	reasonReject    = "reject: under 5 g"
	reasonPlacement = "cup placement: the detector judged it a cup set down, not a pour"
	// Set by reclaimDoseFromFragment, after ingest of the shot that follows.
	reasonFragment = fragmentPrefix + " a knock or a split piece before the shot that follows; its dose moved there"
	// The rest of a split shot: it keeps the dose (the coffee was used) and
	// is excluded, because its yield and flow miss the first piece.
	reasonSplitRemainder = "split remainder: yield and flow miss the first piece's %.1f g"
	// attributeWeighingToLaterShot skips every reason with this prefix,
	// including a user's reason kept inside reasonFragment.
	fragmentPrefix = "fragment:"
)

// sourceIf is the provenance for a value: src when there is one, NULL with it.
func sourceIf(v any, src string) any {
	if v == nil {
		return nil
	}
	return src
}

func nullID(id int64) any {
	if id == 0 {
		return nil
	}
	return id
}

func boolToInt(b bool) int {
	if b {
		return 1
	}
	return 0
}
