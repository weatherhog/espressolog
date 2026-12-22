package record

import (
	"bytes"
	"encoding/binary"
	"hash/crc32"
	"os"
	"reflect"
	"slices"
	"strings"
	"testing"
	"time"
)

// The fixtures are real records captured from the device (fw 0.4.0-stage4,
// the CLI's `fake` command): one written with SNTP synced, one without.
// They pin the v1 wire format; the v6 one is pinned by
// TestDecodeHostWrittenShot and TestDecodeHostWrittenWeighing.

func load(t *testing.T, name string) []byte {
	t.Helper()
	raw, err := os.ReadFile("testdata/" + name)
	if err != nil {
		t.Fatal(err)
	}
	return raw
}

func TestDecodeRealRecordTimeValid(t *testing.T) {
	r, err := Decode(load(t, "shot-fw040-timevalid.bin"))
	if err != nil {
		t.Fatal(err)
	}
	h := &r.Header
	if h.RecordType != TypeShot {
		t.Errorf("type = %d, want shot", h.RecordType)
	}
	if h.BootID != 0xa6d3b063 || h.Seq != 0 {
		t.Errorf("identity = %08x-%d", h.BootID, h.Seq)
	}
	if h.TimeValid != 1 || h.StartedAtUnixMs == 0 {
		t.Errorf("time_valid=%d unix_ms=%d, want synced", h.TimeValid, h.StartedAtUnixMs)
	}
	if h.TzOffsetMin != 120 { // CEST at capture time
		t.Errorf("tz = %d, want 120", h.TzOffsetMin)
	}
	if h.YieldFinalMg != 36800 {
		t.Errorf("yield = %d mg, want 36800", h.YieldFinalMg)
	}
	if h.Detector() != "0a.1" || h.Firmware() != "0.4.0-stage4" {
		t.Errorf("versions = %q / %q", h.Detector(), h.Firmware())
	}
	if h.ScaleMacString() != "aa:bb:cc:dd:ee:01" {
		t.Errorf("scale mac = %s", h.ScaleMacString())
	}
	if len(r.Samples) != 220 {
		t.Fatalf("samples = %d, want 220", len(r.Samples))
	}
	if r.Samples[0].TMs != 0 || r.Samples[219].TMs != 21900 {
		t.Errorf("sample times = %d..%d", r.Samples[0].TMs, r.Samples[219].TMs)
	}
	if r.Samples[219].TempDc != TempNone {
		t.Errorf("temp = %d, want none", r.Samples[219].TempDc)
	}
}

func TestDecodeRealRecordNoTime(t *testing.T) {
	r, err := Decode(load(t, "shot-fw040-notime.bin"))
	if err != nil {
		t.Fatal(err)
	}
	if r.Header.TimeValid != 0 || r.Header.StartedAtUnixMs != 0 {
		t.Errorf("expected unsynced record, got time_valid=%d unix_ms=%d",
			r.Header.TimeValid, r.Header.StartedAtUnixMs)
	}
}

// The two records firmware/test/host/spool_test.cpp writes with the real
// spool.cpp. Between them every header field is set, and no two fields of
// the same size hold the same value in both. That test holds the firmware
// to these bytes and these two hold the decoder to them, so a field that
// moves on one side only fails on that side.
func TestDecodeHostWrittenShot(t *testing.T) {
	r, err := Decode(load(t, "shot-v6-host.bin"))
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x01})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 6, RecordType: TypeShot, HeaderLen: headerLenV6,
		BootID: 0x0badf00d, Seq: 0,
		StartedAtUnixMs: 1796731200250 - 30000, StartedAtMillis: 20000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 0, ScaleMac: mac,
		Flags:           FlagFlowTap | FlagDisturbed,
		DetectorVersion: det, FirmwareVersion: fw,
		StopMs: 27300, YieldAtStopMg: 35900, YieldFinalMg: 36800, SettleOffsetMg: 900,
		PeakFlowMgps: 2100, MeanFlowMgps: 1650, FlowWinStartMs: 6100, FlowWinEndMs: 24000,
		BoilerTempStartDc: 940, MachineTimerDl: 273,
		PumpLine: Pump2Cup, PumpLeadMs: 7400,
		PrePulseTotal: 9, PrePulseFlags: 0, PrePulseCount: 7,
		SetpointDc:  950,
		MachineOnMs: 1800000, MachineOnFlags: 1, PumpIdleMs: 600000,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		SampleCount: 8,
		Crc32:       r.Header.Crc32, // Decode has checked it
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if len(r.Samples) != 8 {
		t.Fatalf("samples = %d, want 8", len(r.Samples))
	}
	for i, s := range r.Samples {
		w := Sample{TMs: uint16(i * 100), WeightMg: int32(i*4500 - 200), InletPulses: uint16(i * 3), TempDc: TempNone}
		if s != w {
			t.Errorf("sample %d = %+v, want %+v", i, s, w)
		}
	}
	wantPulses := []uint16{100, 111, 122, 133, 144, 155, 166}
	if !slices.Equal(r.PrePulseMs, wantPulses) {
		t.Errorf("pre-pulses = %v, want %v", r.PrePulseMs, wantPulses)
	}
}

func TestDecodeHostWrittenWeighing(t *testing.T) {
	raw := load(t, "weighing-v6-host.bin")
	if len(raw) != headerLenV6 {
		t.Fatalf("length = %d, want one %d-byte header", len(raw), headerLenV6)
	}
	r, err := Decode(raw)
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x02})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 6, RecordType: TypeWeighing, HeaderLen: headerLenV6,
		BootID: 0x0badf00d, Seq: 1,
		StartedAtUnixMs: 1796731200250 - 38000, StartedAtMillis: 12000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 1, ScaleMac: mac,
		DetectorVersion: det, FirmwareVersion: fw,
		// What the firmware writes for "a weighing has none of this".
		PumpLeadMs: PumpLeadNone, PrePulseTotal: PrePulsesNone, SetpointDc: TempNone,
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		GramsMg: 18040, StableMs: 2600,
		Crc32: r.Header.Crc32,
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if len(r.Samples) != 0 || len(r.PrePulseMs) != 0 {
		t.Errorf("samples = %d, pre-pulses = %d, want none", len(r.Samples), len(r.PrePulseMs))
	}
}

// The v7 pair: the same shot and weighing as the v6 pair, plus the target
// fields, written by the firmware's own spool.cpp (firmware 0.21.x
// spool_test). Mapped from headerV7: the v8 fields read as an older
// record's.
func TestDecodeHostWrittenShotV7(t *testing.T) {
	r, err := Decode(load(t, "shot-v7-host.bin"))
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x01})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 7, RecordType: TypeShot, HeaderLen: headerLenV7,
		BootID: 0x0badf00d, Seq: 0,
		StartedAtUnixMs: 1796731200250 - 30000, StartedAtMillis: 20000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 0, ScaleMac: mac,
		Flags:           FlagFlowTap | FlagDisturbed,
		DetectorVersion: det, FirmwareVersion: fw,
		StopMs: 27300, YieldAtStopMg: 35900, YieldFinalMg: 36800, SettleOffsetMg: 900,
		PeakFlowMgps: 2100, MeanFlowMgps: 1650, FlowWinStartMs: 6100, FlowWinEndMs: 24000,
		BoilerTempStartDc: 940, MachineTimerDl: 273,
		PumpLine: Pump2Cup, PumpLeadMs: 7400,
		PrePulseTotal: 9, PrePulseFlags: 0, PrePulseCount: 7,
		SetpointDc:  950,
		MachineOnMs: 1800000, MachineOnFlags: 1, PumpIdleMs: 600000,
		TargetMg: 36000, TargetLagMs: 500, TargetDripMg: 400,
		TargetOutcome: TargetPressed, TargetPressMs: 25100, TargetYieldMg: 33500,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		SampleCount: 8,
		Crc32:       r.Header.Crc32, // Decode has checked it
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if mg, outcome, ok := r.Header.Target(); !ok || mg != 36000 || outcome != "pressed" || !r.Header.StoppedByLogger() {
		t.Errorf("Target() = %d %q %v, stopped by logger %v", mg, outcome, ok, r.Header.StoppedByLogger())
	}
	if _, _, _, _, ok := r.Header.TargetOrigin(); ok {
		t.Error("a v7 record says where its target came from")
	}
	if len(r.Samples) != 8 {
		t.Fatalf("samples = %d, want 8", len(r.Samples))
	}
	for i, smp := range r.Samples {
		w := Sample{TMs: uint16(i * 100), WeightMg: int32(i*4500 - 200), InletPulses: uint16(i * 3), TempDc: TempNone}
		if smp != w {
			t.Errorf("sample %d = %+v, want %+v", i, smp, w)
		}
	}
	wantPulses := []uint16{100, 111, 122, 133, 144, 155, 166}
	if !slices.Equal(r.PrePulseMs, wantPulses) {
		t.Errorf("pre-pulses = %v, want %v", r.PrePulseMs, wantPulses)
	}
}

func TestDecodeHostWrittenWeighingV7(t *testing.T) {
	raw := load(t, "weighing-v7-host.bin")
	if len(raw) != headerLenV7 {
		t.Fatalf("length = %d, want one %d-byte header", len(raw), headerLenV7)
	}
	r, err := Decode(raw)
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x02})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 7, RecordType: TypeWeighing, HeaderLen: headerLenV7,
		BootID: 0x0badf00d, Seq: 1,
		StartedAtUnixMs: 1796731200250 - 38000, StartedAtMillis: 12000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 1, ScaleMac: mac,
		DetectorVersion: det, FirmwareVersion: fw,
		// What the firmware writes for "a weighing has none of this".
		PumpLeadMs: PumpLeadNone, PrePulseTotal: PrePulsesNone, SetpointDc: TempNone,
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		GramsMg: 18040, StableMs: 2600,
		Crc32: r.Header.Crc32,
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if _, _, ok := r.Header.Target(); ok {
		t.Error("a weighing says something about target")
	}
	if len(r.Samples) != 0 || len(r.PrePulseMs) != 0 {
		t.Errorf("samples = %d, pre-pulses = %d, want none", len(r.Samples), len(r.PrePulseMs))
	}
}

// The v8 pair: the v7 pair plus where the target came from, written by the
// firmware's own spool.cpp (spool_test). Whole-struct comparisons: v8 reads
// straight into Header, so these are what hold Header's field order
// against spool.h.
func TestDecodeHostWrittenShotV8(t *testing.T) {
	r, err := Decode(load(t, "shot-v8-host.bin"))
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x01})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 8, RecordType: TypeShot, HeaderLen: headerLenV8,
		BootID: 0x0badf00d, Seq: 0,
		StartedAtUnixMs: 1796731200250 - 30000, StartedAtMillis: 20000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 0, ScaleMac: mac,
		Flags:           FlagFlowTap | FlagDisturbed,
		DetectorVersion: det, FirmwareVersion: fw,
		StopMs: 27300, YieldAtStopMg: 35900, YieldFinalMg: 36800, SettleOffsetMg: 900,
		PeakFlowMgps: 2100, MeanFlowMgps: 1650, FlowWinStartMs: 6100, FlowWinEndMs: 24000,
		BoilerTempStartDc: 940, MachineTimerDl: 273,
		PumpLine: Pump2Cup, PumpLeadMs: 7400,
		PrePulseTotal: 9, PrePulseFlags: 0, PrePulseCount: 7,
		SetpointDc:  950,
		MachineOnMs: 1800000, MachineOnFlags: 1, PumpIdleMs: 600000,
		TargetMg: 36000, TargetLagMs: 500, TargetDripMg: 400,
		TargetOutcome: TargetPressed, TargetPressMs: 25100, TargetYieldMg: 33500,
		TargetSource: TargetSourceRatio, TargetRatioPm: 2000, TargetDoseMg: 18000, NtcStartMv: NtcNone,
		SampleCount: 8,
		Crc32:       r.Header.Crc32, // Decode has checked it
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if mg, outcome, ok := r.Header.Target(); !ok || mg != 36000 || outcome != "pressed" || !r.Header.StoppedByLogger() {
		t.Errorf("Target() = %d %q %v, stopped by logger %v", mg, outcome, ok, r.Header.StoppedByLogger())
	}
	if src, ratio, dose, doseOK, ok := r.Header.TargetOrigin(); !ok || src != "ratio" || ratio != 2 || dose != 18000 || !doseOK {
		t.Errorf("TargetOrigin() = %q %v %d %v %v", src, ratio, dose, doseOK, ok)
	}
	if len(r.Samples) != 8 {
		t.Fatalf("samples = %d, want 8", len(r.Samples))
	}
	for i, smp := range r.Samples {
		w := Sample{TMs: uint16(i * 100), WeightMg: int32(i*4500 - 200), InletPulses: uint16(i * 3), TempDc: TempNone}
		if smp != w {
			t.Errorf("sample %d = %+v, want %+v", i, smp, w)
		}
	}
	wantPulses := []uint16{100, 111, 122, 133, 144, 155, 166}
	if !slices.Equal(r.PrePulseMs, wantPulses) {
		t.Errorf("pre-pulses = %v, want %v", r.PrePulseMs, wantPulses)
	}
}

func TestDecodeHostWrittenWeighingV8(t *testing.T) {
	raw := load(t, "weighing-v8-host.bin")
	if len(raw) != headerLenV8 {
		t.Fatalf("length = %d, want one %d-byte header", len(raw), headerLenV8)
	}
	r, err := Decode(raw)
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x02})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 8, RecordType: TypeWeighing, HeaderLen: headerLenV8,
		BootID: 0x0badf00d, Seq: 1,
		StartedAtUnixMs: 1796731200250 - 38000, StartedAtMillis: 12000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 1, ScaleMac: mac,
		DetectorVersion: det, FirmwareVersion: fw,
		// What the firmware writes for "a weighing has none of this".
		PumpLeadMs: PumpLeadNone, PrePulseTotal: PrePulsesNone, SetpointDc: TempNone,
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		GramsMg: 18040, StableMs: 2600,
		Crc32: r.Header.Crc32,
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if _, _, ok := r.Header.Target(); ok {
		t.Error("a weighing says something about target")
	}
	if _, _, _, _, ok := r.Header.TargetOrigin(); ok {
		t.Error("a weighing says where a target came from")
	}
	if len(r.Samples) != 0 || len(r.PrePulseMs) != 0 {
		t.Errorf("samples = %d, pre-pulses = %d, want none", len(r.Samples), len(r.PrePulseMs))
	}
}

// The v9 pair, written by firmware 0.23.0's spool.cpp: Header is v9's
// layout, so these hold its field order against spool.h. The v8 pair above
// now goes through headerV8.
func TestDecodeHostWrittenShotV9(t *testing.T) {
	r, err := Decode(load(t, "shot-v9-host.bin"))
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x01})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 9, RecordType: TypeShot, HeaderLen: headerLenV9,
		BootID: 0x0badf00d, Seq: 0,
		StartedAtUnixMs: 1796731200250 - 30000, StartedAtMillis: 20000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 0, ScaleMac: mac,
		Flags:           FlagFlowTap | FlagDisturbed,
		DetectorVersion: det, FirmwareVersion: fw,
		StopMs: 27300, YieldAtStopMg: 35900, YieldFinalMg: 36800, SettleOffsetMg: 900,
		PeakFlowMgps: 2100, MeanFlowMgps: 1650, FlowWinStartMs: 6100, FlowWinEndMs: 24000,
		BoilerTempStartDc: 940, MachineTimerDl: 273,
		PumpLine: Pump2Cup, PumpLeadMs: 7400,
		PrePulseTotal: 9, PrePulseFlags: 0, PrePulseCount: 7,
		SetpointDc:  950,
		MachineOnMs: 1800000, MachineOnFlags: 1, PumpIdleMs: 600000,
		TargetMg: 36000, TargetLagMs: 500, TargetDripMg: 400,
		TargetOutcome: TargetPressed, TargetPressMs: 25100, TargetYieldMg: 33500,
		TargetSource: TargetSourceRatio, TargetRatioPm: 2000, TargetDoseMg: 18000, NtcStartMv: 1893,
		SampleCount: 8,
		Crc32:       r.Header.Crc32, // Decode has checked it
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if mg, outcome, ok := r.Header.Target(); !ok || mg != 36000 || outcome != "pressed" || !r.Header.StoppedByLogger() {
		t.Errorf("Target() = %d %q %v, stopped by logger %v", mg, outcome, ok, r.Header.StoppedByLogger())
	}
	if src, ratio, dose, doseOK, ok := r.Header.TargetOrigin(); !ok || src != "ratio" || ratio != 2 || dose != 18000 || !doseOK {
		t.Errorf("TargetOrigin() = %q %v %d %v %v", src, ratio, dose, doseOK, ok)
	}
	if len(r.Samples) != 8 {
		t.Fatalf("samples = %d, want 8", len(r.Samples))
	}
	for i, smp := range r.Samples {
		w := Sample{TMs: uint16(i * 100), WeightMg: int32(i*4500 - 200), InletPulses: uint16(i * 3), TempDc: TempNone}
		if smp != w {
			t.Errorf("sample %d = %+v, want %+v", i, smp, w)
		}
	}
	// The tap's reading per sample: none on the first, as on a replayed
	// sample, then falling.
	wantNtc := []int16{NtcNone, 1896, 1892, 1888, 1884, 1880, 1876, 1872}
	if !slices.Equal(r.NtcMv, wantNtc) {
		t.Errorf("NtcMv = %v, want %v", r.NtcMv, wantNtc)
	}
	if mv, ok := r.Header.NtcStart(); !ok || mv != 1893 {
		t.Errorf("NtcStart() = %d %v, want 1893", mv, ok)
	}
	wantPulses := []uint16{100, 111, 122, 133, 144, 155, 166}
	if !slices.Equal(r.PrePulseMs, wantPulses) {
		t.Errorf("pre-pulses = %v, want %v", r.PrePulseMs, wantPulses)
	}
}

func TestDecodeHostWrittenWeighingV9(t *testing.T) {
	raw := load(t, "weighing-v9-host.bin")
	if len(raw) != headerLenV9 {
		t.Fatalf("length = %d, want one %d-byte header", len(raw), headerLenV9)
	}
	r, err := Decode(raw)
	if err != nil {
		t.Fatal(err)
	}
	var mac [6]byte
	copy(mac[:], []byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x02})
	var det [8]byte
	copy(det[:], "0a.9")
	var fw [16]byte
	copy(fw[:], "host-test")
	want := Header{
		Magic: Magic, FormatVersion: 9, RecordType: TypeWeighing, HeaderLen: headerLenV9,
		BootID: 0x0badf00d, Seq: 1,
		StartedAtUnixMs: 1796731200250 - 38000, StartedAtMillis: 12000,
		TzOffsetMin: 60, TimeValid: 1, ScaleRole: 1, ScaleMac: mac,
		DetectorVersion: det, FirmwareVersion: fw,
		// What the firmware writes for "a weighing has none of this".
		PumpLeadMs: PumpLeadNone, PrePulseTotal: PrePulsesNone, SetpointDc: TempNone,
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone, NtcStartMv: NtcNone,
		GramsMg: 18040, StableMs: 2600,
		Crc32: r.Header.Crc32,
	}
	if r.Header != want {
		t.Errorf("header\n got %+v\nwant %+v", r.Header, want)
	}
	if _, _, ok := r.Header.Target(); ok {
		t.Error("a weighing says something about target")
	}
	if _, _, _, _, ok := r.Header.TargetOrigin(); ok {
		t.Error("a weighing says where a target came from")
	}
	if _, ok := r.Header.NtcStart(); ok {
		t.Error("a weighing has a boiler sensor reading")
	}
	if len(r.Samples) != 0 || len(r.PrePulseMs) != 0 {
		t.Errorf("samples = %d, pre-pulses = %d, want none", len(r.Samples), len(r.PrePulseMs))
	}
}

// Target() on older records says nothing; on v7 it names the outcome, "off"
// with no target, and "unknown" for a code this server does not know.
func TestTarget(t *testing.T) {
	old := Header{FormatVersion: 6, RecordType: TypeShot, TargetMg: 36000, TargetOutcome: TargetPressed}
	if _, _, ok := old.Target(); ok || old.StoppedByLogger() {
		t.Error("a v6 record reports a target")
	}
	off := Header{FormatVersion: 7, RecordType: TypeShot}
	if mg, o, ok := off.Target(); !ok || mg != 0 || o != "off" || off.StoppedByLogger() {
		t.Errorf("off = %d %q %v", mg, o, ok)
	}
	for code, want := range map[uint8]string{
		TargetNone: "none", TargetLate: "late", TargetPassed: "passed", 200: "unknown",
	} {
		h := Header{FormatVersion: 7, RecordType: TypeShot, TargetMg: 36000, TargetOutcome: code}
		if _, o, ok := h.Target(); !ok || o != want || h.StoppedByLogger() {
			t.Errorf("code %d = %q %v, want %q", code, o, ok, want)
		}
	}
}

// TargetOrigin() says nothing on a v7 record or with the target off; on v8
// it names the source, and "unknown" for a code this server does not know.
func TestTargetOrigin(t *testing.T) {
	v7 := Header{FormatVersion: 7, RecordType: TypeShot, TargetMg: 36000, TargetSource: TargetSourceRatio}
	if _, _, _, _, ok := v7.TargetOrigin(); ok {
		t.Error("a v7 record reports a target source")
	}
	off := Header{FormatVersion: 8, RecordType: TypeShot, TargetRatioPm: 2000, TargetDoseMg: TargetDoseNone}
	if _, _, _, _, ok := off.TargetOrigin(); ok {
		t.Error("target off reports a source")
	}
	for code, want := range map[uint8]string{
		TargetSourceFixed: "fixed", TargetSourceRatio: "ratio",
		TargetSourceFallbackDose: "fallback_no_dose", TargetSourceFallbackRange: "fallback_range", 200: "unknown",
	} {
		h := Header{FormatVersion: 8, RecordType: TypeShot, TargetMg: 36000, TargetSource: code, TargetDoseMg: TargetDoseNone}
		if src, _, _, doseOK, ok := h.TargetOrigin(); !ok || src != want || doseOK {
			t.Errorf("code %d = %q %v %v, want %q", code, src, doseOK, ok, want)
		}
	}
}

func TestDecodeRejectsCorruption(t *testing.T) {
	raw := load(t, "shot-fw040-timevalid.bin")

	flipped := append([]byte(nil), raw...)
	flipped[200] ^= 0xFF // a sample byte
	if _, err := Decode(flipped); err == nil {
		t.Error("corrupted sample passed CRC")
	}

	if _, err := Decode(raw[:80]); err == nil {
		t.Error("truncated header accepted")
	}
	if _, err := Decode(raw[:500]); err == nil {
		t.Error("truncated samples accepted")
	}
}

// buildV2 assembles a format-2 record the way the firmware does: header
// with crc zeroed, CRC over header+samples, crc written back.
func buildV2(t *testing.T, mutate func(*headerV2)) []byte {
	t.Helper()
	h := headerV2{
		Magic: Magic, FormatVersion: 2, RecordType: TypeShot, HeaderLen: headerLenV2,
		BootID: 0x11223344, Seq: 7, StartedAtMillis: 1000, TimeValid: 0,
		StopMs: 21000, YieldFinalMg: 36000, SampleCount: 2,
		BoilerTempStartDc: 952, MachineTimerDl: 210,
		Flags: FlagSetpointTouched,
	}
	copy(h.DetectorVersion[:], "0a.6")
	copy(h.FirmwareVersion[:], "0.8.0")
	if mutate != nil {
		mutate(&h)
	}
	samples := []Sample{
		{TMs: 0, WeightMg: 0, InletPulses: 0, TempDc: TempNone},
		{TMs: 100, WeightMg: 1500, InletPulses: 0, TempDc: 931},
	}
	var buf bytes.Buffer
	if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
		t.Fatal(err)
	}
	if err := binary.Write(&buf, binary.LittleEndian, samples); err != nil {
		t.Fatal(err)
	}
	raw := buf.Bytes()
	if len(raw) != headerLenV2+2*sampleLen {
		t.Fatalf("built %d bytes, want %d", len(raw), headerLenV2+2*sampleLen)
	}
	for i := headerLenV2 - 4; i < headerLenV2; i++ {
		raw[i] = 0
	}
	binary.LittleEndian.PutUint32(raw[headerLenV2-4:], crc32.ChecksumIEEE(raw))
	return raw
}

// The v2 header is 113 bytes: v1's 109 plus boiler_temp_start_dc and
// machine_timer_dl; v3 is 118, adding pump_line and pump_lead_ms. If any of
// these drifts from spool.h the device and the server disagree about every
// field after the first one that moved.
func TestHeaderLengths(t *testing.T) {
	if got := binary.Size(Header{}); got != headerLenV9 {
		t.Fatalf("binary.Size(Header) = %d, want %d", got, headerLenV9)
	}
	if got := binary.Size(headerV8{}); got != headerLenV8 {
		t.Fatalf("binary.Size(headerV8) = %d, want %d", got, headerLenV8)
	}
	if got := binary.Size(headerV7{}); got != headerLenV7 {
		t.Fatalf("binary.Size(headerV7) = %d, want %d", got, headerLenV7)
	}
	if got := binary.Size(headerV6{}); got != headerLenV6 {
		t.Fatalf("binary.Size(headerV6) = %d, want %d", got, headerLenV6)
	}
	if got := binary.Size(headerV5{}); got != headerLenV5 {
		t.Fatalf("binary.Size(headerV5) = %d, want %d", got, headerLenV5)
	}
	if got := binary.Size(headerV4{}); got != headerLenV4 {
		t.Fatalf("binary.Size(headerV4) = %d, want %d", got, headerLenV4)
	}
	if got := binary.Size(headerV3{}); got != headerLenV3 {
		t.Fatalf("binary.Size(headerV3) = %d, want %d", got, headerLenV3)
	}
	if got := binary.Size(headerV2{}); got != headerLenV2 {
		t.Fatalf("binary.Size(headerV2) = %d, want %d", got, headerLenV2)
	}
	if got := binary.Size(headerV1{}); got != headerLenV1 {
		t.Fatalf("binary.Size(headerV1) = %d, want %d", got, headerLenV1)
	}
}

func TestDecodeV2MachineFields(t *testing.T) {
	r, err := Decode(buildV2(t, nil))
	if err != nil {
		t.Fatal(err)
	}
	h := &r.Header
	if h.FormatVersion != 2 {
		t.Errorf("version = %d, want 2", h.FormatVersion)
	}
	if c, ok := h.BoilerTempStartC(); !ok || c != 95 {
		t.Errorf("boiler temp = %d (ok=%v), want 95 true", c, ok)
	}
	if h.MachineTimerDl != 210 {
		t.Errorf("machine timer = %d, want 210", h.MachineTimerDl)
	}
	if !h.SetpointTouched() {
		t.Error("setpoint-touched flag lost")
	}
	if r.Samples[1].TempDc != 931 {
		t.Errorf("sample temp = %d, want 931", r.Samples[1].TempDc)
	}
}

// buildV3 assembles a format-3 record — what firmware 0.10.0 writes.
func buildV3(t *testing.T, mutate func(*headerV3)) []byte {
	t.Helper()
	h := headerV3{
		Magic: Magic, FormatVersion: 3, RecordType: TypeShot, HeaderLen: headerLenV3,
		BootID: 0x11223344, Seq: 8, StartedAtMillis: 1000,
		StopMs: 21000, YieldFinalMg: 36000, SampleCount: 2,
		BoilerTempStartDc: 950, MachineTimerDl: 288,
		PumpLine: Pump2Cup, PumpLeadMs: 8200,
		Flags: FlagFlowTap,
	}
	copy(h.DetectorVersion[:], "0a.6")
	copy(h.FirmwareVersion[:], "0.10.0")
	if mutate != nil {
		mutate(&h)
	}
	samples := []Sample{
		{TMs: 0, WeightMg: 0, InletPulses: 0, TempDc: TempNone},
		{TMs: 100, WeightMg: 1500, InletPulses: 3, TempDc: TempNone},
	}
	var buf bytes.Buffer
	if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
		t.Fatal(err)
	}
	if err := binary.Write(&buf, binary.LittleEndian, samples); err != nil {
		t.Fatal(err)
	}
	raw := buf.Bytes()
	if len(raw) != headerLenV3+2*sampleLen {
		t.Fatalf("built %d bytes, want %d", len(raw), headerLenV3+2*sampleLen)
	}
	binary.LittleEndian.PutUint32(raw[headerLenV3-4:], crc32.ChecksumIEEE(raw))
	return raw
}

func TestDecodeV3PumpStart(t *testing.T) {
	r, err := Decode(buildV3(t, nil))
	if err != nil {
		t.Fatal(err)
	}
	h := &r.Header
	if line, lead, ok := h.PumpStart(); !ok || line != Pump2Cup || lead != 8200 {
		t.Errorf("pump start = %d %d %v, want 2Cup 8200 true", line, lead, ok)
	}
	// The v2 fields survive the insertion, and so do the fields after it.
	if h.MachineTimerDl != 288 || h.YieldFinalMg != 36000 || h.SampleCount != 2 {
		t.Errorf("fields around the insertion moved: timer=%d yield=%d samples=%d",
			h.MachineTimerDl, h.YieldFinalMg, h.SampleCount)
	}
	if r.Samples[1].InletPulses != 3 {
		t.Errorf("sample pulses = %d, want 3", r.Samples[1].InletPulses)
	}

	// No press seen: "not known", whichever field says so.
	for _, m := range []func(*headerV3){
		func(h *headerV3) { h.PumpLine = PumpNone },
		func(h *headerV3) { h.PumpLeadMs = PumpLeadNone },
	} {
		r, err := Decode(buildV3(t, m))
		if err != nil {
			t.Fatal(err)
		}
		if _, _, ok := r.Header.PumpStart(); ok {
			t.Error("a record with no press claims a pump start")
		}
	}
	// v3 predates the pulse train.
	if _, _, _, ok := r.PrePulses(); ok {
		t.Error("v3 record claims pre-drip pulses")
	}
	if r.Header.PrePulseTotal != PrePulsesNone {
		t.Errorf("v3 pre_pulse_total = %d, want PrePulsesNone", r.Header.PrePulseTotal)
	}
}

// buildV4 assembles a format-4 record — what firmware 0.11.0 writes: the
// header, the samples, then the pulse offsets as a tail padded with 0xFFFF
// to whole groups of 5. mutate may change the header and the offsets.
func buildV4(t *testing.T, mutate func(*headerV4, *[]uint16)) []byte {
	t.Helper()
	h := headerV4{
		Magic: Magic, FormatVersion: 4, RecordType: TypeShot, HeaderLen: headerLenV4,
		BootID: 0x11223344, Seq: 9, StartedAtMillis: 1000,
		StopMs: 21000, YieldFinalMg: 36000, SampleCount: 2,
		BoilerTempStartDc: 950, MachineTimerDl: 288,
		PumpLine: Pump2Cup, PumpLeadMs: 8200,
		PrePulseTotal: 3, PrePulseFlags: PrePulsesComplete, PrePulseCount: 3,
		Flags: FlagFlowTap,
	}
	offsets := []uint16{200, 300, 5000}
	copy(h.DetectorVersion[:], "0a.6")
	copy(h.FirmwareVersion[:], "0.11.0")
	if mutate != nil {
		mutate(&h, &offsets)
	}
	samples := []Sample{
		{TMs: 0, WeightMg: 0, InletPulses: 0, TempDc: TempNone},
		{TMs: 100, WeightMg: 1500, InletPulses: 3, TempDc: TempNone},
	}
	var buf bytes.Buffer
	if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
		t.Fatal(err)
	}
	if err := binary.Write(&buf, binary.LittleEndian, samples); err != nil {
		t.Fatal(err)
	}
	tail := make([]uint16, preTailBytes(len(offsets))/2)
	for i := range tail {
		tail[i] = 0xFFFF
	}
	copy(tail, offsets)
	if err := binary.Write(&buf, binary.LittleEndian, tail); err != nil {
		t.Fatal(err)
	}
	raw := buf.Bytes()
	binary.LittleEndian.PutUint32(raw[headerLenV4-4:], crc32.ChecksumIEEE(raw))
	return raw
}

func TestDecodeV4PrePulses(t *testing.T) {
	raw := buildV4(t, nil)
	if want := headerLenV4 + 2*sampleLen + 10; len(raw) != want {
		t.Fatalf("v4 record is %d bytes, want %d (3 offsets pad to one 10-byte group)", len(raw), want)
	}
	r, err := Decode(raw)
	if err != nil {
		t.Fatal(err)
	}
	ms, total, complete, ok := r.PrePulses()
	if !ok || total != 3 || !complete || len(ms) != 3 || ms[2] != 5000 {
		t.Errorf("pre pulses = %v %d %v %v, want [200 300 5000] 3 true true", ms, total, complete, ok)
	}
	if line, lead, ok := r.Header.PumpStart(); !ok || line != Pump2Cup || lead != 8200 {
		t.Errorf("pump start moved: %d %d %v", line, lead, ok)
	}
	if r.Header.YieldFinalMg != 36000 || r.Header.SampleCount != 2 || r.Samples[1].InletPulses != 3 {
		t.Error("fields after the pulse fields moved")
	}

	// Exactly 5 offsets fill one group with no padding; 0 offsets, no tail.
	for _, n := range []int{0, 5, 6, 256} {
		raw := buildV4(t, func(h *headerV4, o *[]uint16) {
			*o = make([]uint16, n)
			for i := range *o {
				(*o)[i] = uint16(i * 40)
			}
			h.PrePulseCount, h.PrePulseTotal = uint16(n), uint16(n)
		})
		r, err := Decode(raw)
		if err != nil {
			t.Fatalf("%d offsets: %v", n, err)
		}
		if ms, total, _, ok := r.PrePulses(); !ok || len(ms) != n || total != n {
			t.Errorf("%d offsets: got %d (total %d, ok %v)", n, len(ms), total, ok)
		}
	}

	// Not captured, no flow tap, and inconsistent fields all read as "not known".
	for _, m := range []func(*headerV4, *[]uint16){
		func(h *headerV4, o *[]uint16) { h.PrePulseTotal, h.PrePulseCount, *o = PrePulsesNone, 0, nil },
		func(h *headerV4, o *[]uint16) { h.Flags &^= FlagFlowTap },
		func(h *headerV4, o *[]uint16) { h.PrePulseTotal = 2 }, // more stored than in the window
	} {
		r, err := Decode(buildV4(t, m))
		if err != nil {
			t.Fatal(err)
		}
		if _, _, _, ok := r.PrePulses(); ok {
			t.Error("an uncaptured, untapped or inconsistent record claims pre-drip pulses")
		}
	}

	// A count that does not match the bytes is refused outright, and so is
	// a count beyond the array.
	// pre_pulse_count sits before grams_mg (4), stable_ms (4), sample_count
	// (2) and crc32 (4): at header_len - 16. The CRC is recomputed, so this
	// fails on the length check, not on the CRC.
	for _, count := range []uint16{9, PrePulsesMax + 1} {
		raw = buildV4(t, nil)
		binary.LittleEndian.PutUint16(raw[headerLenV4-16:], count)
		for i := headerLenV4 - 4; i < headerLenV4; i++ {
			raw[i] = 0
		}
		binary.LittleEndian.PutUint32(raw[headerLenV4-4:], crc32.ChecksumIEEE(raw))
		_, err := Decode(raw)
		if err == nil || strings.Contains(err.Error(), "crc") {
			t.Errorf("pulse count %d: err = %v, want a length/count error", count, err)
		}
	}
}

// A v5 record carries the setpoint dialled on the display; a v4 record, and
// a v5 one that saw no edit, say "not known" — never 0 degrees.
func TestDecodeV5Setpoint(t *testing.T) {
	build := func(setpointDc int16) []byte {
		h := headerV5{
			Magic: Magic, FormatVersion: 5, RecordType: TypeShot, HeaderLen: headerLenV5,
			StopMs: 21000, YieldFinalMg: 36000, SampleCount: 1,
			BoilerTempStartDc: 950, PumpLine: Pump2Cup, PumpLeadMs: 8200,
			PrePulseTotal: 3, PrePulseFlags: PrePulsesComplete, PrePulseCount: 3,
			SetpointDc: setpointDc, Flags: FlagFlowTap,
		}
		var buf bytes.Buffer
		if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
			t.Fatal(err)
		}
		if err := binary.Write(&buf, binary.LittleEndian, []Sample{{TempDc: TempNone}}); err != nil {
			t.Fatal(err)
		}
		if err := binary.Write(&buf, binary.LittleEndian, []uint16{200, 300, 5000, 0xFFFF, 0xFFFF}); err != nil {
			t.Fatal(err)
		}
		raw := buf.Bytes()
		binary.LittleEndian.PutUint32(raw[headerLenV5-4:], crc32.ChecksumIEEE(raw))
		return raw
	}
	r, err := Decode(build(930))
	if err != nil {
		t.Fatal(err)
	}
	if c, ok := r.Header.Setpoint(); !ok || c != 93 {
		t.Errorf("v5 setpoint = %v %v, want 93 true", c, ok)
	}
	if ms, _, _, ok := r.PrePulses(); !ok || len(ms) != 3 || ms[2] != 5000 {
		t.Errorf("v5 pre pulses = %v %v", ms, ok)
	}
	if r.Header.YieldFinalMg != 36000 {
		t.Error("fields after setpoint_dc moved")
	}
	r, err = Decode(build(TempNone))
	if err != nil {
		t.Fatal(err)
	}
	if _, ok := r.Header.Setpoint(); ok {
		t.Error("a v5 record with no edit seen claims a setpoint")
	}
	r, err = Decode(buildV4(t, nil))
	if err != nil {
		t.Fatal(err)
	}
	if _, ok := r.Header.Setpoint(); ok || r.Header.SetpointDc != TempNone {
		t.Errorf("a v4 record claims a setpoint (%d)", r.Header.SetpointDc)
	}
}

// A v2 record must still decode, its v2 fields intact and the v3 ones "not
// known" — v2 records can still sit in a board's spool (invariant 6).
func TestDecodeV2ReportsNoPumpStart(t *testing.T) {
	r, err := Decode(buildV2(t, nil))
	if err != nil {
		t.Fatal(err)
	}
	if _, _, ok := r.Header.PumpStart(); ok {
		t.Error("v2 record claims a pump start")
	}
	if r.Header.PumpLeadMs != PumpLeadNone {
		t.Errorf("v2 record's pump lead = %d, want PumpLeadNone", r.Header.PumpLeadMs)
	}
	if r.Header.PrePulseTotal != PrePulsesNone {
		t.Errorf("v2 pre_pulse_total = %d, want PrePulsesNone", r.Header.PrePulseTotal)
	}
}

// A v1 record must still decode, and must report the v2 fields as "the
// machine did not say" rather than as zero degrees. Losing an old shot to
// a format bump would violate invariant 6.
func TestDecodeV1StillWorksAndReportsNoMachineData(t *testing.T) {
	for _, name := range []string{"shot-fw040-timevalid.bin", "shot-fw040-notime.bin"} {
		r, err := Decode(load(t, name))
		if err != nil {
			t.Fatalf("%s: %v", name, err)
		}
		if r.Header.FormatVersion != 1 {
			t.Fatalf("%s: version = %d", name, r.Header.FormatVersion)
		}
		if _, ok := r.Header.BoilerTempStartC(); ok {
			t.Errorf("%s: v1 record claims a boiler temperature", name)
		}
		if r.Header.MachineTimerDl != 0 {
			t.Errorf("%s: v1 record claims a machine timer", name)
		}
		if r.Header.SetpointTouched() {
			t.Errorf("%s: v1 record claims the setpoint was touched", name)
		}
		if _, _, ok := r.Header.PumpStart(); ok {
			t.Errorf("%s: v1 record claims a pump start", name)
		}
		if r.Header.PrePulseTotal != PrePulsesNone {
			t.Errorf("%s: v1 pre_pulse_total = %d, want PrePulsesNone", name, r.Header.PrePulseTotal)
		}
	}
}

// An unknown version must be refused, not guessed at.
func TestDecodeRejectsUnknownVersion(t *testing.T) {
	raw := buildV2(t, nil)
	raw[4] = 99
	if _, err := Decode(raw); err == nil {
		t.Fatal("accepted format version 99")
	}
}

// A v2 header claiming v1's length is corrupt, not a v1 record.
func TestDecodeRejectsVersionLengthMismatch(t *testing.T) {
	raw := buildV2(t, func(h *headerV2) { h.HeaderLen = headerLenV1 })
	if _, err := Decode(raw); err == nil {
		t.Fatal("accepted v2 record declaring a v1 header length")
	}
}

// A v6 record carries the warm-up fields; a v5 record says "not known" for
// them -- never "on for 0 s".
func TestDecodeV6WarmUp(t *testing.T) {
	build := func(onMs uint32, flags uint8, idleMs uint32) []byte {
		h := headerV6{
			Magic: Magic, FormatVersion: 6, RecordType: TypeShot, HeaderLen: headerLenV6,
			StopMs: 21000, YieldFinalMg: 36000, SampleCount: 1, SetpointDc: TempNone,
			PumpLine: Pump2Cup, PumpLeadMs: 8200, PrePulseTotal: PrePulsesNone,
			MachineOnMs: onMs, MachineOnFlags: flags, PumpIdleMs: idleMs,
		}
		var buf bytes.Buffer
		if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
			t.Fatal(err)
		}
		if err := binary.Write(&buf, binary.LittleEndian, []Sample{{TempDc: TempNone}}); err != nil {
			t.Fatal(err)
		}
		raw := buf.Bytes()
		binary.LittleEndian.PutUint32(raw[headerLenV6-4:], crc32.ChecksumIEEE(raw))
		return raw
	}
	r, err := Decode(build(300000, 0, 25000))
	if err != nil {
		t.Fatal(err)
	}
	if d, lb, ok := r.Header.MachineOn(); !ok || lb || d != 300*time.Second {
		t.Errorf("v6 machine on = %v %v %v, want 5m0s exact", d, lb, ok)
	}
	if d, ok := r.Header.PumpIdle(); !ok || d != 25*time.Second {
		t.Errorf("v6 pump idle = %v %v, want 25s", d, ok)
	}
	if r.Header.YieldFinalMg != 36000 || r.Header.SampleCount != 1 {
		t.Error("fields after the v6 block moved")
	}
	r, err = Decode(build(119000, MachineOnLowerBound, PumpIdleNone))
	if err != nil {
		t.Fatal(err)
	}
	if _, lb, ok := r.Header.MachineOn(); !ok || !lb {
		t.Error("a lower bound lost its flag")
	}
	if _, ok := r.Header.PumpIdle(); ok {
		t.Error("PumpIdleNone read as known")
	}
	r, err = Decode(build(MachineOnNone, 0, PumpIdleNone))
	if err != nil {
		t.Fatal(err)
	}
	if _, _, ok := r.Header.MachineOn(); ok {
		t.Error("MachineOnNone read as known")
	}
	// And a v5 record -- no warm-up fields on the wire -- decodes them as
	// "not known", never "on for 0 s".
	v5 := headerV5{Magic: Magic, FormatVersion: 5, RecordType: TypeShot, HeaderLen: headerLenV5,
		StopMs: 21000, YieldFinalMg: 36000, SampleCount: 1, SetpointDc: TempNone,
		PrePulseTotal: PrePulsesNone}
	var buf bytes.Buffer
	if err := binary.Write(&buf, binary.LittleEndian, &v5); err != nil {
		t.Fatal(err)
	}
	if err := binary.Write(&buf, binary.LittleEndian, []Sample{{TempDc: TempNone}}); err != nil {
		t.Fatal(err)
	}
	raw := buf.Bytes()
	binary.LittleEndian.PutUint32(raw[headerLenV5-4:], crc32.ChecksumIEEE(raw))
	if r, err = Decode(raw); err != nil {
		t.Fatal(err)
	}
	if r.Header.MachineOnMs != MachineOnNone || r.Header.PumpIdleMs != PumpIdleNone {
		t.Errorf("v5 decoded warm-up fields %d / %d, want the None values", r.Header.MachineOnMs, r.Header.PumpIdleMs)
	}
	if _, _, ok := r.Header.MachineOn(); ok {
		t.Error("a v5 record claims an on-time")
	}
	if _, ok := r.Header.PumpIdle(); ok {
		t.Error("a v5 record claims an idle time")
	}
}

// A v9 record carries the J3 tap's reading in the header and in each
// sample's int16; an older record says "no reading" for both, and its
// sample slot stays a temperature.
func TestDecodeV9Ntc(t *testing.T) {
	build := func(startMv int16, slot []int16) []byte {
		h := Header{
			Magic: Magic, FormatVersion: 9, RecordType: TypeShot, HeaderLen: headerLenV9,
			StopMs: 21000, YieldFinalMg: 36000, SampleCount: uint16(len(slot)), SetpointDc: TempNone,
			PumpLine: Pump2Cup, PumpLeadMs: 8200, PrePulseTotal: PrePulsesNone,
			MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
			TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone, TargetDoseMg: TargetDoseNone,
			NtcStartMv: startMv,
		}
		var buf bytes.Buffer
		if err := binary.Write(&buf, binary.LittleEndian, &h); err != nil {
			t.Fatal(err)
		}
		for i, v := range slot {
			if err := binary.Write(&buf, binary.LittleEndian, Sample{TMs: uint16(i * 100), WeightMg: int32(i * 1500), TempDc: v}); err != nil {
				t.Fatal(err)
			}
		}
		raw := buf.Bytes()
		binary.LittleEndian.PutUint32(raw[headerLenV9-4:], crc32.ChecksumIEEE(raw))
		return raw
	}
	r, err := Decode(build(1893, []int16{NtcNone, 1890, 1874}))
	if err != nil {
		t.Fatal(err)
	}
	if mv, ok := r.Header.NtcStart(); !ok || mv != 1893 {
		t.Errorf("ntc start = %d %v, want 1893", mv, ok)
	}
	if want := []int16{NtcNone, 1890, 1874}; !reflect.DeepEqual(r.NtcMv, want) {
		t.Errorf("NtcMv = %v, want %v", r.NtcMv, want)
	}
	for i, s := range r.Samples {
		if s.TempDc != TempNone {
			t.Errorf("sample %d: millivolts left in TempDc (%d)", i, s.TempDc)
		}
	}
	if r.Header.YieldFinalMg != 36000 || r.Header.SampleCount != 3 || r.Samples[2].WeightMg != 3000 {
		t.Error("fields around the v9 field moved")
	}
	// No reading: the tap off.
	r, err = Decode(build(NtcNone, []int16{NtcNone}))
	if err != nil {
		t.Fatal(err)
	}
	if _, ok := r.Header.NtcStart(); ok {
		t.Error("NtcNone read as a reading")
	}
	if len(r.NtcMv) != 1 || r.NtcMv[0] != NtcNone {
		t.Errorf("NtcMv = %v, want one NtcNone", r.NtcMv)
	}
	// A weighing has no boiler.
	h := Header{FormatVersion: 9, RecordType: TypeWeighing, NtcStartMv: 1900}
	if _, ok := h.NtcStart(); ok {
		t.Error("a weighing claims an NTC reading")
	}
	// A v8 record: no NTC anywhere, and its sample slot is still temp_dc.
	v8 := headerV8{Magic: Magic, FormatVersion: 8, RecordType: TypeShot, HeaderLen: headerLenV8,
		StopMs: 21000, YieldFinalMg: 36000, SampleCount: 1, SetpointDc: TempNone,
		PrePulseTotal: PrePulsesNone}
	var buf bytes.Buffer
	if err := binary.Write(&buf, binary.LittleEndian, &v8); err != nil {
		t.Fatal(err)
	}
	if err := binary.Write(&buf, binary.LittleEndian, []Sample{{TempDc: 931}}); err != nil {
		t.Fatal(err)
	}
	raw := buf.Bytes()
	binary.LittleEndian.PutUint32(raw[headerLenV8-4:], crc32.ChecksumIEEE(raw))
	if r, err = Decode(raw); err != nil {
		t.Fatal(err)
	}
	if _, ok := r.Header.NtcStart(); ok || r.Header.NtcStartMv != NtcNone {
		t.Errorf("v8 decoded an NTC start (%d)", r.Header.NtcStartMv)
	}
	if r.NtcMv != nil {
		t.Errorf("v8 NtcMv = %v, want nil", r.NtcMv)
	}
	if r.Samples[0].TempDc != 931 {
		t.Errorf("v8 sample temp = %d, want 931", r.Samples[0].TempDc)
	}
}
