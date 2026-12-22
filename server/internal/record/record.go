// Package record decodes the firmware's binary spool records — the exact
// bytes the ESP32 writes to flash and POSTs verbatim (see
// firmware/src/spool.h, which is the authoritative definition).
package record

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"hash/crc32"
	"regexp"
	"strconv"
	"time"
)

// ErrNewerFormat marks a record that looks well-formed but was written in a
// format version this server does not know yet — firmware flashed before the
// server was deployed. It is NOT a verdict on the record: the ingest handler
// answers it with a retryable status, so the device keeps the shot until the
// server catches up, instead of quarantining it (invariant 6). A plain
// error would become a 422, which the device treats as a one-way door into
// /spool/bad.
var ErrNewerFormat = errors.New("record format newer than this server")

// maxPlausibleFormat bounds what counts as "newer" rather than garbage: a
// corrupt version byte of 200 is not a future firmware.
const maxPlausibleFormat = 16

// newerLooksIntact says whether a record in an unknown (newer) format is
// nonetheless intact, using only what every version shares: the 8-byte
// prelude's header_len, a crc32 as the header's LAST field, and 10-byte
// samples after it. Without this, one flipped bit in a v3 record's version
// byte (3 -> 7 or 11) would make a CORRUPT record retryable for ever, and
// since the device uploads oldest-first it would stall every shot behind it.
// A record that fails this is corruption, and gets the 422 the device
// quarantines.
func newerLooksIntact(raw []byte) bool {
	if len(raw) < 8 {
		return false
	}
	hl := int(binary.LittleEndian.Uint16(raw[6:8]))
	if hl < headerLenV1 || len(raw) < hl || (len(raw)-hl)%sampleLen != 0 {
		return false
	}
	return recordCRC(raw, hl) == binary.LittleEndian.Uint32(raw[hl-4:hl])
}

const (
	Magic = 0x4C505345 // 'ESPL'
	// FormatVersion is the newest format this server decodes. The firmware
	// writes it or, between a server deploy and the firmware that follows
	// (v9 today), the one before. Decode accepts every
	// version in formats, because v1 records exist both spooled on
	// devices and as fixtures, and a format bump must never strand a shot
	// (invariant 6).
	FormatVersion = 9

	TypeShot     = 1
	TypeWeighing = 2

	FlagFault     = 0x01
	FlagTruncated = 0x02
	FlagReject    = 0x04 // detected but <5 g; stored for visibility, excluded
	// v2. Someone entered temperature programming or edited a value while
	// this shot was recorded. Latched by the firmware, because PrG is a
	// transient banner and the blink stops the moment they walk away.
	FlagSetpointTouched = 0x08
	// FlagFlowTap (firmware 0.9.0, on v2 and later): the flowmeter tap was live, so each sample's
	// InletPulses is a measurement. Absent, the field is the placeholder 0
	// it has carried since v1 and means "nothing was counting" — which is
	// not the same fact as "no water moved", and must not reach the archive
	// looking like it.
	FlagFlowTap = 0x10
	// FlagPlacement (firmware 0.11.1): the detector judged the "shot" a cup
	// being set down — its curve rose >20 g above its earlier peak within
	// 1 s, which espresso cannot. Kept, so a misjudged shot is not lost;
	// excluded at ingest. Read only from format v4 — but 0.11.0 also writes
	// v4 and never sets it, so on a v4 record a CLEAR bit means "not a
	// placement" only if firmware_version is 0.11.1 or later.
	FlagPlacement = 0x20
	// FlagSetpointPending (v5): a brew-temperature edit had begun and not
	// confirmed before this pour — still blinking, or cut off by the pump's
	// timer. The setpoint is unknown, and nothing may be carried onto the
	// shot or across it. Set on one shot per unconfirmed edit.
	FlagSetpointPending = 0x40
	// FlagDisturbed (detector 0a.7, firmware 0.14.0): something landed on
	// the scale after the shot had substance -- more than 5 g above the
	// peak. While settling after a confirmed stop the detector kept it out
	// of the yield; during the pour, or after a forced stop, it only flags it.
	// From detector 0a.9 it is also set, with nothing on the scale, when the
	// firmware held a shot open because the pump ran while the curve went
	// flat or sank: the yield is the cup's (except a knock held under the pump, whose few
	// grams stay in it, and a sink still there at pump-off, which ends as a
	// lift at the jump-inclusive peak), the mean flow is not the pour's.
	// A real shot; the flag alone never excludes. Not tied to a format version: the
	// layout did not change, so it is read off detector_version instead
	// (Disturbed()).
	FlagDisturbed = 0x80

	headerLenV1 = 109
	headerLenV2 = 113 // v1 + boiler_temp_start_dc (int16) + machine_timer_dl (uint16)
	headerLenV3 = 118 // v2 + pump_line (uint8) + pump_lead_ms (uint32)
	headerLenV4 = 123 // v3 + pre_pulse_total (u16) + flags (u8) + count (u16); offsets in a tail
	headerLenV5 = 125 // v4 + setpoint_dc (i16)
	headerLenV6 = 134 // v5 + machine_on_ms (u32) + machine_on_flags (u8) + pump_idle_ms (u32)
	headerLenV7 = 151 // v6 + target (i32) + lag (u16) + drip (u16) + outcome (u8) + press_ms (u32) + yield (i32)
	headerLenV8 = 158 // v7 + target_source (u8) + target_ratio_pm (u16) + target_dose_mg (i32)
	headerLenV9 = 160 // v8 + ntc_start_mv (i16); the samples' int16 becomes ntc_mv

	// TargetPressNone / TargetYieldNone: no stop press tried / no decision
	// (v7), and what an older record decodes to.
	TargetPressNone = 0xFFFFFFFF
	TargetYieldNone = -2147483648
	// TargetDoseNone: no recent dose weighed (v8), and what an older record
	// decodes to.
	TargetDoseNone = -2147483648

	// MachineOnNone / PumpIdleNone: "not known" (v6), and what an older
	// record decodes to.
	MachineOnNone = 0xFFFFFFFF
	PumpIdleNone  = 0xFFFFFFFF
	// MachineOnLowerBound (machine_on_flags bit 0): machine_on_ms is only a
	// lower bound -- the first display frame after the board started watching
	// came within 0.5 s of whole capture (a running machine, or edges dropped
	// too close before it). A later power cycle is never flagged (firmware
	// machine_context.h).
	MachineOnLowerBound = 0x01

	// PrePulsesNone is pre_pulse_total's "not captured".
	PrePulsesNone = 0xFFFF
	// PrePulsesComplete (pre_pulse_flags bit 0): the firmware's pulse log
	// lost none of the press-to-confirmation window, so the total is exact.
	PrePulsesComplete = 0x01
	// PrePulsesMax is the most offsets a v4 tail carries.
	PrePulsesMax = 256
	sampleLen    = 10

	// PumpLeadNone is pump_lead_ms's "not known": switches off, no press in
	// the window, or a pre-v3 record.
	PumpLeadNone = 0xFFFFFFFF

	// PumpLine values, as spool.h writes them (machine_context.h PumpLine).
	PumpNone  = 0
	Pump1Cup  = 1
	Pump2Cup  = 2
	PumpWater = 3

	// Target* are v7's target_outcome values, as spool.h writes them
	// (TargetOutcome). The numbers are on the wire: the firmware appends.
	TargetNone        = 0 // target off, or no decision before the pour ended
	TargetPressed     = 1 // the stop press went through: the logger stopped the shot
	TargetNotSeen     = 2
	TargetFault       = 3
	TargetRefused     = 4
	TargetHand        = 5
	TargetNotPinned   = 6
	TargetLate        = 7
	TargetPumpStopped = 8
	TargetPassed      = 9

	// TargetSource* are v8's target_source values (spool.h TargetSource).
	// On the wire: the firmware appends.
	TargetSourceFixed         = 0 // the fixed `target`; no ratio saved
	TargetSourceRatio         = 1 // ratio x the weighed dose
	TargetSourceFallbackDose  = 2 // a ratio saved, no recent dose: the fixed target
	TargetSourceFallbackRange = 3 // ratio x dose out of range: the fixed target

	// TempNone is INT16_MIN in the firmware: "no reading".
	TempNone = -32768
	// NtcNone is INT16_MIN too: no reading from the J3 boiler-NTC tap (v9),
	// and what an older record decodes to.
	NtcNone = -32768
)

// format is what Decode needs to know about one format version.
type format struct {
	headerLen int // on the wire
	// decode reads the version's header from the start of raw, which the
	// caller has checked is at least headerLen long, and returns it as the
	// current Header. A field the version did not have yet gets the value
	// the firmware writes when it has nothing to report, so nothing
	// downstream needs to know which version it is reading.
	decode func(raw []byte) (Header, error)
}

// formats has every format version Decode accepts.
var formats = map[uint8]format{
	1: {headerLenV1, decodeHeaderV1},
	2: {headerLenV2, decodeHeaderV2},
	3: {headerLenV3, decodeHeaderV3},
	4: {headerLenV4, decodeHeaderV4},
	5: {headerLenV5, decodeHeaderV5},
	6: {headerLenV6, decodeHeaderV6},
	7: {headerLenV7, decodeHeaderV7},
	8: {headerLenV8, decodeHeaderV8},
	9: {headerLenV9, decodeHeaderV9},
}

// headerV1 is the v1 layout, kept verbatim so old records still decode.
// v2 inserted two fields in the middle, so the two cannot share a struct.
type headerV1 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	GramsMg         int32
	StableMs        uint32
	SampleCount     uint16
	Crc32           uint32
}

// headerV2 is the v2 layout, kept verbatim so v2 records still decode. v3
// inserted two fields after machine_timer_dl, so the two cannot share a
// struct.
type headerV2 struct {
	Magic             uint32
	FormatVersion     uint8
	RecordType        uint8
	HeaderLen         uint16
	BootID            uint32
	Seq               uint32
	StartedAtUnixMs   uint64
	StartedAtMillis   uint32
	TzOffsetMin       int16
	TimeValid         uint8
	ScaleRole         uint8
	ScaleMac          [6]byte
	Flags             uint8
	DetectorVersion   [8]byte
	FirmwareVersion   [16]byte
	StopMs            uint32
	YieldAtStopMg     int32
	YieldFinalMg      int32
	SettleOffsetMg    int32
	PeakFlowMgps      int32
	MeanFlowMgps      int32
	FlowWinStartMs    uint32
	FlowWinEndMs      uint32
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	GramsMg           int32
	StableMs          uint32
	SampleCount       uint16
	Crc32             uint32
}

// headerV3 is the v3 layout, kept verbatim so v3 records still decode. v4
// inserted the pre-drip pulse block after pump_lead_ms.
type headerV3 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine    uint8
	PumpLeadMs  uint32
	GramsMg     int32
	StableMs    uint32
	SampleCount uint16
	Crc32       uint32
}

// headerV4 is the v4 layout, kept verbatim so v4 records still decode. v5
// inserted setpoint_dc after pre_pulse_count.
type headerV4 struct {
	Magic             uint32
	FormatVersion     uint8
	RecordType        uint8
	HeaderLen         uint16
	BootID            uint32
	Seq               uint32
	StartedAtUnixMs   uint64
	StartedAtMillis   uint32
	TzOffsetMin       int16
	TimeValid         uint8
	ScaleRole         uint8
	ScaleMac          [6]byte
	Flags             uint8
	DetectorVersion   [8]byte
	FirmwareVersion   [16]byte
	StopMs            uint32
	YieldAtStopMg     int32
	YieldFinalMg      int32
	SettleOffsetMg    int32
	PeakFlowMgps      int32
	MeanFlowMgps      int32
	FlowWinStartMs    uint32
	FlowWinEndMs      uint32
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	PumpLine          uint8
	PumpLeadMs        uint32
	PrePulseTotal     uint16
	PrePulseFlags     uint8
	PrePulseCount     uint16
	GramsMg           int32
	StableMs          uint32
	SampleCount       uint16
	Crc32             uint32
}

// headerV5 is the v5 layout (firmware 0.12.0-0.14.x), kept verbatim so v5
// records still decode; v6 appended warm-up fields after setpoint_dc.
type headerV5 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine   uint8
	PumpLeadMs uint32
	// v4. PrePulseTotal is PrePulsesNone on an older record — "not
	// captured", the same thing a v4 record says with no press or the flow
	// tap off.
	PrePulseTotal uint16
	PrePulseFlags uint8
	PrePulseCount uint16 // offsets in the record's tail, after the samples
	// v5. The brew setpoint last dialled in on the display, decidegrees;
	// TempNone on an older record or when the record does not say (Setpoint).
	SetpointDc  int16
	GramsMg     int32
	StableMs    uint32
	SampleCount uint16
	Crc32       uint32
}

// headerV6 is the v6 layout (firmware 0.15.0 to 0.20.x).
type headerV6 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine   uint8
	PumpLeadMs uint32
	// v4. PrePulseTotal is PrePulsesNone on an older record — "not
	// captured", the same thing a v4 record says with no press or the flow
	// tap off.
	PrePulseTotal uint16
	PrePulseFlags uint8
	PrePulseCount uint16 // offsets in the record's tail, after the samples
	// v5. The brew setpoint last dialled in on the display, decidegrees;
	// TempNone on an older record or when the record does not say (Setpoint).
	SetpointDc int16
	// v6 (firmware 0.15.0): ms from the machine's first counted display frame
	// -- raw; it was powered ~4.1 s before that -- to this shot's pump press,
	// flags (MachineOnLowerBound), and ms the pump had
	// stood idle before it. MachineOnNone / PumpIdleNone on an older record
	// or when the board could not say (MachineOn, PumpIdle).
	MachineOnMs    uint32
	MachineOnFlags uint8
	PumpIdleMs     uint32
	GramsMg        int32
	StableMs       uint32
	SampleCount    uint16
	Crc32          uint32
}

// headerV7 is the v7 layout (firmware 0.21.x).
type headerV7 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine   uint8
	PumpLeadMs uint32
	// v4. PrePulseTotal is PrePulsesNone on an older record — "not
	// captured", the same thing a v4 record says with no press or the flow
	// tap off.
	PrePulseTotal uint16
	PrePulseFlags uint8
	PrePulseCount uint16 // offsets in the record's tail, after the samples
	// v5. The brew setpoint last dialled in on the display, decidegrees;
	// TempNone on an older record or when the record does not say (Setpoint).
	SetpointDc int16
	// v6 (firmware 0.15.0): ms from the machine's first counted display frame
	// -- raw; it was powered ~4.1 s before that -- to this shot's pump press,
	// flags (MachineOnLowerBound), and ms the pump had
	// stood idle before it. MachineOnNone / PumpIdleNone on an older record
	// or when the board could not say (MachineOn, PumpIdle).
	MachineOnMs    uint32
	MachineOnFlags uint8
	PumpIdleMs     uint32
	// v7 (firmware 0.21.0): the stop at a target weight. TargetMg 0 =
	// `target` off for the shot, or an older record (FormatVersion says
	// which). TargetOutcome is a Target* value; TargetPressMs is
	// TargetPressNone when no stop press was tried, TargetYieldMg
	// TargetYieldNone without a decision (Target()).
	TargetMg      int32
	TargetLagMs   uint16
	TargetDripMg  uint16
	TargetOutcome uint8
	TargetPressMs uint32
	TargetYieldMg int32
	GramsMg       int32
	StableMs      uint32
	SampleCount   uint16
	Crc32         uint32
}

// headerV8 is the v8 layout (firmware 0.22.x).
type headerV8 struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine   uint8
	PumpLeadMs uint32
	// v4. PrePulseTotal is PrePulsesNone on an older record — "not
	// captured", the same thing a v4 record says with no press or the flow
	// tap off.
	PrePulseTotal uint16
	PrePulseFlags uint8
	PrePulseCount uint16 // offsets in the record's tail, after the samples
	// v5. The brew setpoint last dialled in on the display, decidegrees;
	// TempNone on an older record or when the record does not say (Setpoint).
	SetpointDc int16
	// v6 (firmware 0.15.0): ms from the machine's first counted display frame
	// -- raw; it was powered ~4.1 s before that -- to this shot's pump press,
	// flags (MachineOnLowerBound), and ms the pump had
	// stood idle before it. MachineOnNone / PumpIdleNone on an older record
	// or when the board could not say (MachineOn, PumpIdle).
	MachineOnMs    uint32
	MachineOnFlags uint8
	PumpIdleMs     uint32
	// v7 (firmware 0.21.0): the stop at a target weight. TargetMg 0 =
	// `target` off for the shot, or an older record (FormatVersion says
	// which). TargetOutcome is a Target* value; TargetPressMs is
	// TargetPressNone when no stop press was tried, TargetYieldMg
	// TargetYieldNone without a decision (Target()).
	TargetMg      int32
	TargetLagMs   uint16
	TargetDripMg  uint16
	TargetOutcome uint8
	TargetPressMs uint32
	TargetYieldMg int32
	// v8 (firmware 0.22.0): where TargetMg came from. TargetSource is a
	// TargetSource* value, TargetRatioPm the saved brew ratio in
	// thousandths (0 = none), TargetDoseMg the dose-scale weighing used or
	// considered, TargetDoseNone when none (TargetOrigin()). An older
	// record decodes to TargetSourceFixed, 0, TargetDoseNone.
	TargetSource  uint8
	TargetRatioPm uint16
	TargetDoseMg  int32
	GramsMg       int32
	StableMs      uint32
	SampleCount   uint16
	Crc32         uint32
}

// Header mirrors spool_header_t of the newest format field-for-field (v9,
// which firmware/src/spool.h does not have yet), and is also the
// canonical in-memory form: an older record decodes into it with the fields
// it predates left at their "not available" values. binary.Read consumes it
// sequentially, so Go struct alignment never enters into it.
type Header struct {
	Magic           uint32
	FormatVersion   uint8
	RecordType      uint8
	HeaderLen       uint16
	BootID          uint32
	Seq             uint32
	StartedAtUnixMs uint64
	StartedAtMillis uint32
	TzOffsetMin     int16
	TimeValid       uint8
	ScaleRole       uint8
	ScaleMac        [6]byte
	Flags           uint8
	DetectorVersion [8]byte
	FirmwareVersion [16]byte
	StopMs          uint32
	YieldAtStopMg   int32
	YieldFinalMg    int32
	SettleOffsetMg  int32
	PeakFlowMgps    int32
	MeanFlowMgps    int32
	FlowWinStartMs  uint32
	FlowWinEndMs    uint32
	// v2. BoilerTempStartDc is TempNone and MachineTimerDl is 0 on a v1
	// record — the same values the firmware writes when the display bus is
	// off, so a consumer needs no version check of its own.
	BoilerTempStartDc int16
	MachineTimerDl    uint16
	// v3. PumpLine is PumpNone and PumpLeadMs is PumpLeadNone on a v1 or v2
	// record — the same values the firmware writes when it saw no press.
	PumpLine   uint8
	PumpLeadMs uint32
	// v4. PrePulseTotal is PrePulsesNone on an older record — "not
	// captured", the same thing a v4 record says with no press or the flow
	// tap off.
	PrePulseTotal uint16
	PrePulseFlags uint8
	PrePulseCount uint16 // offsets in the record's tail, after the samples
	// v5. The brew setpoint last dialled in on the display, decidegrees;
	// TempNone on an older record or when the record does not say (Setpoint).
	SetpointDc int16
	// v6 (firmware 0.15.0): ms from the machine's first counted display frame
	// -- raw; it was powered ~4.1 s before that -- to this shot's pump press,
	// flags (MachineOnLowerBound), and ms the pump had
	// stood idle before it. MachineOnNone / PumpIdleNone on an older record
	// or when the board could not say (MachineOn, PumpIdle).
	MachineOnMs    uint32
	MachineOnFlags uint8
	PumpIdleMs     uint32
	// v7 (firmware 0.21.0): the stop at a target weight. TargetMg 0 =
	// `target` off for the shot, or an older record (FormatVersion says
	// which). TargetOutcome is a Target* value; TargetPressMs is
	// TargetPressNone when no stop press was tried, TargetYieldMg
	// TargetYieldNone without a decision (Target()).
	TargetMg      int32
	TargetLagMs   uint16
	TargetDripMg  uint16
	TargetOutcome uint8
	TargetPressMs uint32
	TargetYieldMg int32
	// v8 (firmware 0.22.0): where TargetMg came from. TargetSource is a
	// TargetSource* value, TargetRatioPm the saved brew ratio in
	// thousandths (0 = none), TargetDoseMg the dose-scale weighing used or
	// considered, TargetDoseNone when none (TargetOrigin()). An older
	// record decodes to TargetSourceFixed, 0, TargetDoseNone.
	TargetSource  uint8
	TargetRatioPm uint16
	TargetDoseMg  int32
	// v9: the J3 boiler-NTC tap's reading, in the millivolts the board's
	// ADC driver reports, taken with the display frame BoilerTempStartDc
	// comes from, so the two are a pair. NtcNone when the tap is off, when
	// there is no such frame, and on an older record (NtcStart()).
	NtcStartMv  int16
	GramsMg     int32
	StableMs    uint32
	SampleCount uint16
	Crc32       uint32
}

// Sample mirrors sample_t on the wire. Its last field is one int16 slot
// with two meanings: `temp_dc` up to v8, which every record left at
// TempNone, and `ntc_mv` from v9. Decode moves a v9 value to Record.NtcMv
// and leaves TempNone here, so TempDc is never millivolts after Decode.
type Sample struct {
	TMs         uint16
	WeightMg    int32
	InletPulses uint16
	TempDc      int16
}

type Record struct {
	Header  Header
	Samples []Sample
	// v4: the pulse offsets from the record's tail (ms after the press),
	// PrePulseCount of them, padding dropped. Empty for older records.
	PrePulseMs []uint16
	// v9: the J3 boiler-NTC tap's reading at each sample, in millivolts,
	// one per sample; NtcNone where there was none (the tap off, or a
	// sample replayed from before the pour was confirmed). Nil on an older
	// record.
	NtcMv []int16
}

// preTailBytes is the v4 tail's size for count offsets: whole groups of 5
// uint16 (10 bytes), padded with 0xFFFF — so a record still ends on a
// 10-byte boundary after its header, as every format's does.
func preTailBytes(count int) int { return (count + 4) / 5 * 10 }

func cstr(b []byte) string {
	if i := bytes.IndexByte(b, 0); i >= 0 {
		b = b[:i]
	}
	return string(b)
}

func (h *Header) Detector() string { return cstr(h.DetectorVersion[:]) }
func (h *Header) Firmware() string { return cstr(h.FirmwareVersion[:]) }

// ScaleMacString renders the BLE address the way equipment.ble_address
// stores it: lowercase, colon-separated.
func (h *Header) ScaleMacString() string {
	m := h.ScaleMac
	return fmt.Sprintf("%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5])
}

func (h *Header) Fault() bool           { return h.Flags&FlagFault != 0 }
func (h *Header) Truncated() bool       { return h.Flags&FlagTruncated != 0 }
func (h *Header) SetpointTouched() bool { return h.Flags&FlagSetpointTouched != 0 }
func (h *Header) FlowTap() bool         { return h.Flags&FlagFlowTap != 0 }
func (h *Header) Placement() bool {
	return h.FormatVersion >= 4 && h.Flags&FlagPlacement != 0
}

// BoilerTempStartC returns the boiler temperature just before the pump
// started, in whole degrees, and false when the machine did not say — a v1
// record, the display bus off, or no fresh reading. NOT the PID setpoint.
func (h *Header) BoilerTempStartC() (int, bool) {
	if h.BoilerTempStartDc == TempNone {
		return 0, false
	}
	return int(h.BoilerTempStartDc) / 10, true
}
func (h *Header) Reject() bool { return h.Flags&FlagReject != 0 }

// NtcStart is the J3 tap's reading that belongs to BoilerTempStartDc, in
// millivolts (v9). ok is false on an older record, on a weighing, and when
// the record has no reading.
func (h *Header) NtcStart() (mv int, ok bool) {
	if h.FormatVersion < 9 || h.RecordType != TypeShot || h.NtcStartMv == NtcNone {
		return 0, false
	}
	return int(h.NtcStartMv), true
}

// SetpointPending reports a brew-temperature edit begun and not confirmed
// before this pour (v5); see FlagSetpointPending.
func (h *Header) SetpointPending() bool {
	return h.FormatVersion >= 5 && h.Flags&FlagSetpointPending != 0
}

// ScaleLost reports a FAULT record from detector 0a.8 or later, whose only
// fault is a yield scale that went quiet mid-pour (ShotDetector::tick()):
// the shot was spooled at the peak the scale saw before it was lost. Older
// detectors set FAULT for a cup removed mid-pour (none since 0a.4).
func (h *Header) ScaleLost() bool {
	return h.Fault() && detectorAtLeast(h.Detector(), 8)
}

// Disturbed reports the detector's disturbance flag. known is false for a
// detector older than 0a.7, which never set the bit, so a clear bit there
// says nothing.
func (h *Header) Disturbed() (disturbed, known bool) {
	if !detectorAtLeast(h.Detector(), 7) {
		return false, false
	}
	return h.Flags&FlagDisturbed != 0, true
}

// detectorVersionRe matches the detector versions this firmware writes,
// "<major><series letter>.<n>" ("0a.7"), with any suffix after n ignored.
var detectorVersionRe = regexp.MustCompile(`^(\d+)([a-z])\.(\d+)`)

// detectorAtLeast reports whether detector version v is 0a.min or later.
// Every detector so far is "0a.N"; a later series ("0b.1", "1a.0") counts
// as newer, so a renumbering cannot silently turn the flag into NULL, and a
// suffix after N ("0a.8-rc") is ignored. Anything that does not look like a
// detector version ("", "dev", "test") is unknown, i.e. not at least.
func detectorAtLeast(v string, min int) bool {
	m := detectorVersionRe.FindStringSubmatch(v)
	if m == nil {
		return false
	}
	major, _ := strconv.Atoi(m[1])
	n, _ := strconv.Atoi(m[3])
	if major != 0 || m[2] != "a" {
		return major > 0 || m[2] > "a"
	}
	return n >= min
}

// MachineOn returns how long the machine had been on at this shot's pump
// press (v6), raw from its first counted display frame (add ~4.1 s for the
// time since power-on), and whether that is only a lower bound. ok is false when the
// record does not say -- older than v6, the display tap off, no press.
func (h *Header) MachineOn() (d time.Duration, lowerBound, ok bool) {
	if h.FormatVersion < 6 || h.RecordType != TypeShot || h.MachineOnMs == MachineOnNone {
		return 0, false, false
	}
	return time.Duration(h.MachineOnMs) * time.Millisecond, h.MachineOnFlags&MachineOnLowerBound != 0, true
}

// PumpIdle returns how long the pump had stood idle before this shot's
// press (v6). ok is false when the record does not say.
func (h *Header) PumpIdle() (time.Duration, bool) {
	if h.FormatVersion < 6 || h.RecordType != TypeShot || h.PumpIdleMs == PumpIdleNone {
		return 0, false
	}
	return time.Duration(h.PumpIdleMs) * time.Millisecond, true
}

// Setpoint returns the brew setpoint the machine's display last showed being
// dialled in (format v5), in whole degrees as the display renders it. ok is
// false when the record does not say: older than v5, no confirmed edit seen
// since the board booted, an edit not yet confirmed (the record is then
// SetpointPending), the display not decoding, or a weighing.
func (h *Header) Setpoint() (c float64, ok bool) {
	if h.FormatVersion < 5 || h.RecordType != TypeShot || h.SetpointDc == TempNone {
		return 0, false
	}
	return float64(h.SetpointDc) / 10, true
}

// PrePulses returns the flowmeter pulse train from the lever press to pour
// confirmation — ms after the press, oldest first — with how many pulses
// lay in that window in all (more than len(ms) if the firmware's 256-entry
// array filled) and whether none of them was lost. ok is false when not
// captured (no press, flow tap off, a pre-v4 record), when the record does
// not claim a live flow tap, or when the fields are inconsistent — none of
// which any firmware writes as a measurement.
func (r *Record) PrePulses() (ms []uint16, total int, complete bool, ok bool) {
	h := &r.Header
	if h.PrePulseTotal == PrePulsesNone || !h.FlowTap() ||
		int(h.PrePulseCount) > PrePulsesMax || h.PrePulseCount > h.PrePulseTotal ||
		len(r.PrePulseMs) != int(h.PrePulseCount) {
		return nil, 0, false, false
	}
	return r.PrePulseMs, int(h.PrePulseTotal), h.PrePulseFlags&PrePulsesComplete != 0, true
}

// PumpLeadMaxMs mirrors the firmware's PUMP_LEAD_MAX_MS window: a lead
// beyond it is not a press the firmware would have attributed.
const PumpLeadMaxMs = 60000

// targetOutcomeNames maps Target* to what ingest stores.
var targetOutcomeNames = map[uint8]string{
	TargetNone: "none", TargetPressed: "pressed", TargetNotSeen: "not_seen",
	TargetFault: "fault", TargetRefused: "refused", TargetHand: "hand",
	TargetNotPinned: "not_pinned", TargetLate: "late",
	TargetPumpStopped: "pump_stopped", TargetPassed: "passed",
}

// Target is what the record says about `target` (v7). ok is false on an
// older record, which cannot say. With the target off, targetMg is 0 and
// outcome "off". An outcome code this server does not know reads
// "unknown", so a newer firmware's code is stored, not refused.
func (h *Header) Target() (targetMg int32, outcome string, ok bool) {
	if h.FormatVersion < 7 || h.RecordType != TypeShot {
		return 0, "", false
	}
	if h.TargetMg <= 0 {
		return 0, "off", true
	}
	name, known := targetOutcomeNames[h.TargetOutcome]
	if !known {
		name = "unknown"
	}
	return h.TargetMg, name, true
}

// targetSourceNames maps TargetSource* to what ingest stores.
var targetSourceNames = map[uint8]string{
	TargetSourceFixed: "fixed", TargetSourceRatio: "ratio",
	TargetSourceFallbackDose: "fallback_no_dose", TargetSourceFallbackRange: "fallback_range",
}

// TargetOrigin is where the shot's target came from (v8): source, the
// saved ratio (0 = none) and the dose it was computed from or would have
// been (doseOK false when no recent dose was weighed). ok is false on an
// older record or with the target off. A source code this server does not
// know reads "unknown".
func (h *Header) TargetOrigin() (source string, ratio float64, doseMg int32, doseOK, ok bool) {
	if h.FormatVersion < 8 || h.RecordType != TypeShot || h.TargetMg <= 0 {
		return "", 0, 0, false, false
	}
	name, known := targetSourceNames[h.TargetSource]
	if !known {
		name = "unknown"
	}
	return name, float64(h.TargetRatioPm) / 1000, h.TargetDoseMg, h.TargetDoseMg != TargetDoseNone, true
}

// StoppedByLogger says the logger's stop press went through on this shot
// (v7): the 2Cup line read high after it. That it stopped the pump is
// inferred: a press landing just after the machine stopped by itself would
// read the same (docs/reference/drive.md).
func (h *Header) StoppedByLogger() bool {
	_, outcome, ok := h.Target()
	return ok && outcome == "pressed"
}

// PumpStart returns the lever press that started the pump for this shot and
// its lead, in ms, over the detector's t=0 (first drip) — and false when the
// record does not know: switches off, no press within the firmware's
// window, a pre-v3 record, or values no firmware writes (a line outside
// 1-3, a lead beyond the window). The CRC makes those a firmware bug rather
// than corruption; they are refused rather than stored.
func (h *Header) PumpStart() (line uint8, leadMs uint32, ok bool) {
	if h.PumpLine < Pump1Cup || h.PumpLine > PumpWater || h.PumpLeadMs > PumpLeadMaxMs {
		return PumpNone, 0, false
	}
	return h.PumpLine, h.PumpLeadMs, true
}

// Decode parses and validates one complete record, in any format version
// the firmware has ever written.
func Decode(raw []byte) (*Record, error) {
	if len(raw) < 6 {
		return nil, fmt.Errorf("record too short: %d bytes", len(raw))
	}
	magic := binary.LittleEndian.Uint32(raw[0:4])
	if magic != Magic {
		return nil, fmt.Errorf("bad magic %08x", magic)
	}
	version := raw[4]
	f, ok := formats[version]
	hLen := f.headerLen
	if !ok {
		if version > FormatVersion && version <= maxPlausibleFormat && newerLooksIntact(raw) {
			return nil, fmt.Errorf("%w: version %d", ErrNewerFormat, version)
		}
		return nil, fmt.Errorf("unsupported format version %d", version)
	}
	if len(raw) < hLen {
		return nil, fmt.Errorf("record too short for v%d: %d bytes", version, len(raw))
	}

	h, err := f.decode(raw)
	if err != nil {
		return nil, fmt.Errorf("header v%d: %w", version, err)
	}
	if int(h.HeaderLen) != hLen {
		return nil, fmt.Errorf("unexpected header length %d for v%d", h.HeaderLen, version)
	}
	tail := 0
	if version >= 4 {
		if int(h.PrePulseCount) > PrePulsesMax {
			return nil, fmt.Errorf("pre_pulse_count %d exceeds %d", h.PrePulseCount, PrePulsesMax)
		}
		tail = preTailBytes(int(h.PrePulseCount))
	}
	want := hLen + int(h.SampleCount)*sampleLen + tail
	if len(raw) != want {
		return nil, fmt.Errorf("length mismatch: %d bytes for %d samples and %d pulse offsets (want %d)",
			len(raw), h.SampleCount, h.PrePulseCount, want)
	}
	if got := recordCRC(raw, hLen); got != h.Crc32 {
		return nil, fmt.Errorf("crc mismatch: got %08x want %08x", got, h.Crc32)
	}

	r := &Record{Header: h, Samples: make([]Sample, h.SampleCount)}
	if h.SampleCount > 0 {
		if err := binary.Read(bytes.NewReader(raw[hLen:]), binary.LittleEndian, &r.Samples); err != nil {
			return nil, fmt.Errorf("samples: %w", err)
		}
	}
	if version >= 9 {
		r.NtcMv = make([]int16, len(r.Samples))
		for i := range r.Samples {
			r.NtcMv[i] = r.Samples[i].TempDc
			r.Samples[i].TempDc = TempNone
		}
	}
	if tail > 0 {
		off := hLen + int(h.SampleCount)*sampleLen
		r.PrePulseMs = make([]uint16, h.PrePulseCount)
		for i := range r.PrePulseMs {
			r.PrePulseMs[i] = binary.LittleEndian.Uint16(raw[off+2*i:])
		}
	}
	return r, nil
}

// recordCRC is the checksum the firmware computes: over the whole record,
// with the crc field, the last four bytes of the header in every version,
// taken as zero.
func recordCRC(raw []byte, hLen int) uint32 {
	c := crc32.Update(0, crc32.IEEETable, raw[:hLen-4])
	c = crc32.Update(c, crc32.IEEETable, []byte{0, 0, 0, 0})
	return crc32.Update(c, crc32.IEEETable, raw[hLen:])
}

// readHeader reads one fixed-layout header struct from the start of raw.
func readHeader[T any](raw []byte) (T, error) {
	var h T
	err := binary.Read(bytes.NewReader(raw), binary.LittleEndian, &h)
	return h, err
}

func decodeHeaderV1(raw []byte) (Header, error) {
	v1, err := readHeader[headerV1](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v1.Magic, FormatVersion: v1.FormatVersion, RecordType: v1.RecordType,
		HeaderLen: v1.HeaderLen, BootID: v1.BootID, Seq: v1.Seq,
		StartedAtUnixMs: v1.StartedAtUnixMs, StartedAtMillis: v1.StartedAtMillis,
		TzOffsetMin: v1.TzOffsetMin, TimeValid: v1.TimeValid, ScaleRole: v1.ScaleRole,
		ScaleMac: v1.ScaleMac, Flags: v1.Flags,
		DetectorVersion: v1.DetectorVersion, FirmwareVersion: v1.FirmwareVersion,
		StopMs: v1.StopMs, YieldAtStopMg: v1.YieldAtStopMg, YieldFinalMg: v1.YieldFinalMg,
		SettleOffsetMg: v1.SettleOffsetMg, PeakFlowMgps: v1.PeakFlowMgps,
		MeanFlowMgps: v1.MeanFlowMgps, FlowWinStartMs: v1.FlowWinStartMs,
		FlowWinEndMs: v1.FlowWinEndMs,
		// v1 predates the display bus.
		BoilerTempStartDc: TempNone,
		MachineTimerDl:    0,
		PumpLine:          PumpNone,
		PumpLeadMs:        PumpLeadNone,
		PrePulseTotal:     PrePulsesNone,
		SetpointDc:        TempNone,
		MachineOnMs:       MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v1.GramsMg, StableMs: v1.StableMs,
		SampleCount: v1.SampleCount, Crc32: v1.Crc32,
	}, nil
}

func decodeHeaderV2(raw []byte) (Header, error) {
	v2, err := readHeader[headerV2](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v2.Magic, FormatVersion: v2.FormatVersion, RecordType: v2.RecordType,
		HeaderLen: v2.HeaderLen, BootID: v2.BootID, Seq: v2.Seq,
		StartedAtUnixMs: v2.StartedAtUnixMs, StartedAtMillis: v2.StartedAtMillis,
		TzOffsetMin: v2.TzOffsetMin, TimeValid: v2.TimeValid, ScaleRole: v2.ScaleRole,
		ScaleMac: v2.ScaleMac, Flags: v2.Flags,
		DetectorVersion: v2.DetectorVersion, FirmwareVersion: v2.FirmwareVersion,
		StopMs: v2.StopMs, YieldAtStopMg: v2.YieldAtStopMg, YieldFinalMg: v2.YieldFinalMg,
		SettleOffsetMg: v2.SettleOffsetMg, PeakFlowMgps: v2.PeakFlowMgps,
		MeanFlowMgps: v2.MeanFlowMgps, FlowWinStartMs: v2.FlowWinStartMs,
		FlowWinEndMs:      v2.FlowWinEndMs,
		BoilerTempStartDc: v2.BoilerTempStartDc, MachineTimerDl: v2.MachineTimerDl,
		// v2 predates v3's pump-start fields: "the machine did not say".
		PumpLine:      PumpNone,
		PumpLeadMs:    PumpLeadNone,
		PrePulseTotal: PrePulsesNone,
		SetpointDc:    TempNone,
		MachineOnMs:   MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v2.GramsMg, StableMs: v2.StableMs,
		SampleCount: v2.SampleCount, Crc32: v2.Crc32,
	}, nil
}

func decodeHeaderV3(raw []byte) (Header, error) {
	v3, err := readHeader[headerV3](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v3.Magic, FormatVersion: v3.FormatVersion, RecordType: v3.RecordType,
		HeaderLen: v3.HeaderLen, BootID: v3.BootID, Seq: v3.Seq,
		StartedAtUnixMs: v3.StartedAtUnixMs, StartedAtMillis: v3.StartedAtMillis,
		TzOffsetMin: v3.TzOffsetMin, TimeValid: v3.TimeValid, ScaleRole: v3.ScaleRole,
		ScaleMac: v3.ScaleMac, Flags: v3.Flags,
		DetectorVersion: v3.DetectorVersion, FirmwareVersion: v3.FirmwareVersion,
		StopMs: v3.StopMs, YieldAtStopMg: v3.YieldAtStopMg, YieldFinalMg: v3.YieldFinalMg,
		SettleOffsetMg: v3.SettleOffsetMg, PeakFlowMgps: v3.PeakFlowMgps,
		MeanFlowMgps: v3.MeanFlowMgps, FlowWinStartMs: v3.FlowWinStartMs,
		FlowWinEndMs:      v3.FlowWinEndMs,
		BoilerTempStartDc: v3.BoilerTempStartDc, MachineTimerDl: v3.MachineTimerDl,
		PumpLine: v3.PumpLine, PumpLeadMs: v3.PumpLeadMs,
		// v3 predates the pre-drip pulse train: "not captured".
		PrePulseTotal: PrePulsesNone,
		SetpointDc:    TempNone,
		MachineOnMs:   MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v3.GramsMg, StableMs: v3.StableMs,
		SampleCount: v3.SampleCount, Crc32: v3.Crc32,
	}, nil
}

func decodeHeaderV4(raw []byte) (Header, error) {
	v4, err := readHeader[headerV4](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v4.Magic, FormatVersion: v4.FormatVersion, RecordType: v4.RecordType,
		HeaderLen: v4.HeaderLen, BootID: v4.BootID, Seq: v4.Seq,
		StartedAtUnixMs: v4.StartedAtUnixMs, StartedAtMillis: v4.StartedAtMillis,
		TzOffsetMin: v4.TzOffsetMin, TimeValid: v4.TimeValid, ScaleRole: v4.ScaleRole,
		ScaleMac: v4.ScaleMac, Flags: v4.Flags,
		DetectorVersion: v4.DetectorVersion, FirmwareVersion: v4.FirmwareVersion,
		StopMs: v4.StopMs, YieldAtStopMg: v4.YieldAtStopMg, YieldFinalMg: v4.YieldFinalMg,
		SettleOffsetMg: v4.SettleOffsetMg, PeakFlowMgps: v4.PeakFlowMgps,
		MeanFlowMgps: v4.MeanFlowMgps, FlowWinStartMs: v4.FlowWinStartMs,
		FlowWinEndMs:      v4.FlowWinEndMs,
		BoilerTempStartDc: v4.BoilerTempStartDc, MachineTimerDl: v4.MachineTimerDl,
		PumpLine: v4.PumpLine, PumpLeadMs: v4.PumpLeadMs,
		PrePulseTotal: v4.PrePulseTotal, PrePulseFlags: v4.PrePulseFlags,
		PrePulseCount: v4.PrePulseCount,
		// v4 predates the display setpoint: "not seen".
		SetpointDc:  TempNone,
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v4.GramsMg, StableMs: v4.StableMs,
		SampleCount: v4.SampleCount, Crc32: v4.Crc32,
	}, nil
}

func decodeHeaderV5(raw []byte) (Header, error) {
	v5, err := readHeader[headerV5](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v5.Magic, FormatVersion: v5.FormatVersion, RecordType: v5.RecordType,
		HeaderLen: v5.HeaderLen, BootID: v5.BootID, Seq: v5.Seq,
		StartedAtUnixMs: v5.StartedAtUnixMs, StartedAtMillis: v5.StartedAtMillis,
		TzOffsetMin: v5.TzOffsetMin, TimeValid: v5.TimeValid, ScaleRole: v5.ScaleRole,
		ScaleMac: v5.ScaleMac, Flags: v5.Flags,
		DetectorVersion: v5.DetectorVersion, FirmwareVersion: v5.FirmwareVersion,
		StopMs: v5.StopMs, YieldAtStopMg: v5.YieldAtStopMg, YieldFinalMg: v5.YieldFinalMg,
		SettleOffsetMg: v5.SettleOffsetMg, PeakFlowMgps: v5.PeakFlowMgps,
		MeanFlowMgps: v5.MeanFlowMgps, FlowWinStartMs: v5.FlowWinStartMs,
		FlowWinEndMs:      v5.FlowWinEndMs,
		BoilerTempStartDc: v5.BoilerTempStartDc, MachineTimerDl: v5.MachineTimerDl,
		PumpLine: v5.PumpLine, PumpLeadMs: v5.PumpLeadMs,
		PrePulseTotal: v5.PrePulseTotal, PrePulseFlags: v5.PrePulseFlags,
		PrePulseCount: v5.PrePulseCount, SetpointDc: v5.SetpointDc,
		// v5 predates the warm-up fields: "not known".
		MachineOnMs: MachineOnNone, PumpIdleMs: PumpIdleNone,
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v5.GramsMg, StableMs: v5.StableMs,
		SampleCount: v5.SampleCount, Crc32: v5.Crc32,
	}, nil
}

func decodeHeaderV6(raw []byte) (Header, error) {
	v6, err := readHeader[headerV6](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v6.Magic, FormatVersion: v6.FormatVersion, RecordType: v6.RecordType,
		HeaderLen: v6.HeaderLen, BootID: v6.BootID, Seq: v6.Seq,
		StartedAtUnixMs: v6.StartedAtUnixMs, StartedAtMillis: v6.StartedAtMillis,
		TzOffsetMin: v6.TzOffsetMin, TimeValid: v6.TimeValid, ScaleRole: v6.ScaleRole,
		ScaleMac: v6.ScaleMac, Flags: v6.Flags,
		DetectorVersion: v6.DetectorVersion, FirmwareVersion: v6.FirmwareVersion,
		StopMs: v6.StopMs, YieldAtStopMg: v6.YieldAtStopMg, YieldFinalMg: v6.YieldFinalMg,
		SettleOffsetMg: v6.SettleOffsetMg, PeakFlowMgps: v6.PeakFlowMgps,
		MeanFlowMgps: v6.MeanFlowMgps, FlowWinStartMs: v6.FlowWinStartMs,
		FlowWinEndMs:      v6.FlowWinEndMs,
		BoilerTempStartDc: v6.BoilerTempStartDc, MachineTimerDl: v6.MachineTimerDl,
		PumpLine: v6.PumpLine, PumpLeadMs: v6.PumpLeadMs,
		PrePulseTotal: v6.PrePulseTotal, PrePulseFlags: v6.PrePulseFlags,
		PrePulseCount: v6.PrePulseCount, SetpointDc: v6.SetpointDc,
		MachineOnMs: v6.MachineOnMs, MachineOnFlags: v6.MachineOnFlags, PumpIdleMs: v6.PumpIdleMs,
		// v6 predates the target fields: "not recorded".
		TargetPressMs: TargetPressNone, TargetYieldMg: TargetYieldNone,
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v6.GramsMg, StableMs: v6.StableMs,
		SampleCount: v6.SampleCount, Crc32: v6.Crc32,
	}, nil
}

func decodeHeaderV7(raw []byte) (Header, error) {
	v7, err := readHeader[headerV7](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v7.Magic, FormatVersion: v7.FormatVersion, RecordType: v7.RecordType,
		HeaderLen: v7.HeaderLen, BootID: v7.BootID, Seq: v7.Seq,
		StartedAtUnixMs: v7.StartedAtUnixMs, StartedAtMillis: v7.StartedAtMillis,
		TzOffsetMin: v7.TzOffsetMin, TimeValid: v7.TimeValid, ScaleRole: v7.ScaleRole,
		ScaleMac: v7.ScaleMac, Flags: v7.Flags,
		DetectorVersion: v7.DetectorVersion, FirmwareVersion: v7.FirmwareVersion,
		StopMs: v7.StopMs, YieldAtStopMg: v7.YieldAtStopMg, YieldFinalMg: v7.YieldFinalMg,
		SettleOffsetMg: v7.SettleOffsetMg, PeakFlowMgps: v7.PeakFlowMgps,
		MeanFlowMgps: v7.MeanFlowMgps, FlowWinStartMs: v7.FlowWinStartMs,
		FlowWinEndMs:      v7.FlowWinEndMs,
		BoilerTempStartDc: v7.BoilerTempStartDc, MachineTimerDl: v7.MachineTimerDl,
		PumpLine: v7.PumpLine, PumpLeadMs: v7.PumpLeadMs,
		PrePulseTotal: v7.PrePulseTotal, PrePulseFlags: v7.PrePulseFlags,
		PrePulseCount: v7.PrePulseCount, SetpointDc: v7.SetpointDc,
		MachineOnMs: v7.MachineOnMs, MachineOnFlags: v7.MachineOnFlags, PumpIdleMs: v7.PumpIdleMs,
		TargetMg: v7.TargetMg, TargetLagMs: v7.TargetLagMs, TargetDripMg: v7.TargetDripMg,
		TargetOutcome: v7.TargetOutcome, TargetPressMs: v7.TargetPressMs,
		TargetYieldMg: v7.TargetYieldMg,
		// v7 predates the target's source: the fixed target, no dose.
		TargetDoseMg: TargetDoseNone,
		NtcStartMv:   NtcNone,
		GramsMg:      v7.GramsMg, StableMs: v7.StableMs,
		SampleCount: v7.SampleCount, Crc32: v7.Crc32,
	}, nil
}

func decodeHeaderV8(raw []byte) (Header, error) {
	v8, err := readHeader[headerV8](raw)
	if err != nil {
		return Header{}, err
	}
	return Header{
		Magic: v8.Magic, FormatVersion: v8.FormatVersion, RecordType: v8.RecordType,
		HeaderLen: v8.HeaderLen, BootID: v8.BootID, Seq: v8.Seq,
		StartedAtUnixMs: v8.StartedAtUnixMs, StartedAtMillis: v8.StartedAtMillis,
		TzOffsetMin: v8.TzOffsetMin, TimeValid: v8.TimeValid, ScaleRole: v8.ScaleRole,
		ScaleMac: v8.ScaleMac, Flags: v8.Flags,
		DetectorVersion: v8.DetectorVersion, FirmwareVersion: v8.FirmwareVersion,
		StopMs: v8.StopMs, YieldAtStopMg: v8.YieldAtStopMg, YieldFinalMg: v8.YieldFinalMg,
		SettleOffsetMg: v8.SettleOffsetMg, PeakFlowMgps: v8.PeakFlowMgps,
		MeanFlowMgps: v8.MeanFlowMgps, FlowWinStartMs: v8.FlowWinStartMs,
		FlowWinEndMs:      v8.FlowWinEndMs,
		BoilerTempStartDc: v8.BoilerTempStartDc, MachineTimerDl: v8.MachineTimerDl,
		PumpLine: v8.PumpLine, PumpLeadMs: v8.PumpLeadMs,
		PrePulseTotal: v8.PrePulseTotal, PrePulseFlags: v8.PrePulseFlags,
		PrePulseCount: v8.PrePulseCount, SetpointDc: v8.SetpointDc,
		MachineOnMs: v8.MachineOnMs, MachineOnFlags: v8.MachineOnFlags, PumpIdleMs: v8.PumpIdleMs,
		TargetMg: v8.TargetMg, TargetLagMs: v8.TargetLagMs, TargetDripMg: v8.TargetDripMg,
		TargetOutcome: v8.TargetOutcome, TargetPressMs: v8.TargetPressMs,
		TargetYieldMg: v8.TargetYieldMg,
		TargetSource:  v8.TargetSource, TargetRatioPm: v8.TargetRatioPm,
		TargetDoseMg: v8.TargetDoseMg,
		// v8 predates the NTC tap: "no reading".
		NtcStartMv: NtcNone,
		GramsMg:    v8.GramsMg, StableMs: v8.StableMs,
		SampleCount: v8.SampleCount, Crc32: v8.Crc32,
	}, nil
}

// Header is the v9 layout, so v9 is read straight into it. Before a v10
// changes Header, copy today's Header to a headerV9 and map from it here,
// as the older versions do: read into a longer Header, a v9 record would
// take its last fields from its samples without an error.
func decodeHeaderV9(raw []byte) (Header, error) {
	return readHeader[Header](raw)
}
