#pragma once
#include <Arduino.h>
#include "detector.h"
#include "machine_context.h"

// The record header, on flash and on the wire: the upload POSTs the spool
// file as it is, so this struct is the wire format. It carries its own
// length and version and a CRC. docs/reference/record-format.md describes
// every field in every version.
//
// The derived shot fields do not break invariant 3 (store raw, not derived):
// the raw samples travel in the same record and detector_version makes the
// derived values recomputable.
//
// Format versions: v2 added the two display fields and a flag bit; v3 the
// lever press that started the pump (pump_line, pump_lead_ms); v4 the
// flowmeter pulse train from that press to pour confirmation (three header
// fields and a tail after the samples, SPOOL_PRE_TAIL_BYTES); v5
// setpoint_dc (firmware 0.12.0); v6 machine_on_ms, machine_on_flags and
// pump_idle_ms (firmware 0.15.0); v7 the stop at a target weight
// (target_*, firmware 0.21.0); v8 where that target came from, a brew
// ratio times the weighed dose or the fixed setting (target_source,
// target_ratio_pm, target_dose_mg, firmware 0.22.0); v9 the boiler-sensor
// tap (ntc_start_mv, and the samples' int16 becomes ntc_mv, firmware
// 0.23.0). Records of every version exist, so the server decodes them all
// (server/internal/record).
typedef struct __attribute__((packed)) {
  uint32_t magic;              // 'ESPL' = 0x4C505345
  uint8_t  format_version;     // SPOOL_FORMAT_VERSION
  uint8_t  record_type;        // 1 = shot, 2 = weighing
  uint16_t header_len;         // sizeof(spool_header_t); lets a reader skip a newer header
  uint32_t boot_id;            // + seq = idempotency key
  uint32_t seq;
  uint64_t started_at_unix_ms; // 0 until the clock is set
  uint32_t started_at_millis;  // always valid; relative ordering within boot
  int16_t  tz_offset_min;
  uint8_t  time_valid;         // 1 = unix_ms trustworthy
  uint8_t  scale_role;         // 0 yield, 1 dose
  uint8_t  scale_mac[6];       // → equipment.ble_address lookup
  uint8_t  flags;              // bit0 FAULT, bit1 TRUNCATED, bit2 REJECT,
                               // bit3 SETPOINT_TOUCHED, bit4 FLOW_TAP,
                               // bit5 PLACEMENT, bit6 SETPOINT_PENDING,
                               // bit7 DISTURBED. All eight are in use.
                               // Keep this list in step with the #defines
                               // below.
  char     detector_version[8];
  char     firmware_version[16];
  // shot-only (zero for weighing records):
  uint32_t stop_ms;
  int32_t  yield_at_stop_mg;
  int32_t  yield_final_mg;
  int32_t  settle_offset_mg;
  int32_t  peak_flow_mgps;
  int32_t  mean_flow_mgps;
  uint32_t flow_win_start_ms;
  uint32_t flow_win_end_ms;
  // --- format v2: read off the machine's front display ---
  // The temperature the display showed immediately before the pump started.
  // INT16_MIN = not available: the display tap was off or the reading was
  // stale. Not the same thing as the brew setpoint (setpoint_dc).
  int16_t  boiler_temp_start_dc;
  // The machine's own shot timer for this shot's pump run, in tenths of a
  // second (from firmware 0.16.1, with exceptions:
  // docs/reference/record-format.md, "Shot timer: machine_timer_dl").
  // 0 = not available. It does not say which lever ran: 1Cup and 2Cup look
  // the same on the display bus (pump_line says).
  uint16_t machine_timer_dl;
  // --- format v3: the lever press that started the pump ---
  // Which direction: PumpLine in machine_context.h — 0 not known, 1 1Cup,
  // 2 2Cup, 3 hot water. Steam never runs the pump and is never recorded.
  uint8_t  pump_line;
  // Milliseconds from that press to the detector's t=0 (the backdated first
  // drip). Raw: the difference of two millis() stamps. 0xFFFFFFFF = not
  // known: switches off, no press within 60 s before t=0, or a record
  // older than v3.
  uint32_t pump_lead_ms;
  // --- format v4: the pulse train from that press to pour confirmation ---
  // Every counted flowmeter pulse from the press until inlet_pulses' window
  // opens, as ms after the press, oldest first: the pre-infusion phase the
  // per-sample window never sees. Raw: analysis derives pump-on, pause and
  // resume from the gaps. pre_pulse_total is how many lay in the window,
  // 0xFFFF = not captured (no press, flow tap off, weighing record); the
  // first pre_pulse_count of them (at most 256) follow the samples as a
  // TAIL of uint16 offsets, padded with 0xFFFF to a multiple of 5 entries.
  // That way the record still ends on a 10-byte boundary after the header,
  // which, with the crc as the header's last field, is all a server needs to
  // recognise a newer format as intact. The offsets are a tail and not a
  // header field because a fixed 512 bytes on every record, weighings
  // included, would push those out of LittleFS's inline storage.
  uint16_t pre_pulse_total;
  uint8_t  pre_pulse_flags;    // bit0 COMPLETE: no pulse in the window was lost
  uint16_t pre_pulse_count;    // offsets in the tail
  // --- format v5: the brew setpoint, off the front display ---
  // The value last dialled in on the machine (a SETPOINT frame, 80-130 C)
  // while this board watched, in decidegrees, as it stood at pour start.
  // INT16_MIN = no confirmed edit seen since boot (or since the display tap
  // was switched), an edit not yet confirmed (SETPOINT_PENDING is then set),
  // the display not decoding at pour start, or a weighing. This is the
  // source of brew_temp_c when present; boiler_temp_start_dc is what the
  // display showed.
  int16_t  setpoint_dc;
  // --- format v6: warm-up ---
  // ms from the machine's first counted display frame -- ~4.1 s after it was
  // powered, which analysis adds -- to this shot's pump press; 0xFFFFFFFF =
  // not known (display tap off, no press, or the newest frame more than 10 s
  // before first drip). Rules and limits: MachineContextTracker, onFirstFrame
  // and onBusFrame. machine_on_flags bit 0: a LOWER BOUND only -- the first
  // frame after watch start came within 0.5 s of whole capture (a running
  // machine, or edges dropped too close before it). A later power cycle is
  // never flagged.
  uint32_t machine_on_ms;
  uint8_t  machine_on_flags;
  // ms from the previous pump run's last flowmeter pulse to this shot's pump
  // press: how long the pump stood idle; 0xFFFFFFFF = not known (flow tap
  // off, no earlier pulse logged, pulses lost in between, or under 1 s --
  // PulseLog::idleBefore).
  uint32_t pump_idle_ms;
  // --- format v7: the stop at a target weight (`target`) ---
  // The setting at pour start (it cannot change during a pour): target_mg
  // 0 = `target` off for this shot, and then the rest say nothing.
  // target_outcome is what the watch ended with (TargetOutcome);
  // TARGET_NONE with a target set means the pour ended before a decision:
  // most often the pump stopped before the yield reached the threshold (a
  // 1Cup shot, a short program), else a lift, the detector ending it or a
  // lost scale. target_press_ms is when the stop press drove the relay, ms
  // after t = 0; TARGET_PRESS_NONE when it did not (refused included). target_yield_mg is the cup's yield
  // on the sample the watch decided on; TARGET_YIELD_NONE without a
  // decision. A press of the logger's is target_outcome TARGET_PRESSED.
  int32_t  target_mg;
  uint16_t target_lag_ms;
  uint16_t target_drip_mg;
  uint8_t  target_outcome;
  uint32_t target_press_ms;
  int32_t  target_yield_mg;
  // --- format v8: where target_mg came from ---
  // target_source is a TargetSource. target_ratio_pm is the saved brew
  // ratio at pour start in thousandths (2000 = 1:2), 0 = none.
  // target_dose_mg is the dose-scale weighing the target was computed
  // from, or would have been had it passed the range check;
  // TARGET_DOSE_NONE when no recent dose was weighed. With `target` off
  // all three say nothing (TARGET_FIXED, 0, TARGET_DOSE_NONE).
  uint8_t  target_source;
  uint16_t target_ratio_pm;
  int32_t  target_dose_mg;
  // --- format v9: the boiler-sensor tap (J3) ---
  // The tap's voltage in the millivolts the ADC driver reports, as read
  // when the display frame behind boiler_temp_start_dc was seen, so the
  // two are a pair for the calibration. INT16_MIN = no reading: the tap
  // off (`ntc off`), no such frame, or a weighing. Not a temperature, and
  // above 3100 mV not a measurement (record-format.md, "Boiler sensor").
  int16_t  ntc_start_mv;
  // weighing-only (zero for shots):
  int32_t  grams_mg;
  uint32_t stable_ms;
  uint16_t sample_count;       // sample_t records following (0 for weighing)
  uint32_t crc32;              // over header (this field zeroed) + samples + v4 tail
} spool_header_t;

// The first 8 bytes are the same in every format version. A reader reads
// these first and then header_len bytes, never sizeof(spool_header_t): an
// older record has a shorter header (a v1 weighing is a bare 109 bytes), and
// a short read would quarantine it and lose that dose (invariant 6).
typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t  format_version;
  uint8_t  record_type;
  uint16_t header_len;
} spool_prelude_t;

#define SPOOL_MAGIC          0x4C505345
#define SPOOL_HEADER_LEN_V1  109
#define SPOOL_HEADER_LEN_V2  113
#define SPOOL_HEADER_LEN_V3  118
#define SPOOL_HEADER_LEN_V4  123
#define SPOOL_HEADER_LEN_V5  125
#define SPOOL_HEADER_LEN_V6  134
#define SPOOL_HEADER_LEN_V7  151
#define SPOOL_HEADER_LEN_V8  158
#define SPOOL_HEADER_LEN_V9  160   // == sizeof(spool_header_t)
#define SPOOL_FORMAT_VERSION 9
static_assert(sizeof(spool_header_t) == SPOOL_HEADER_LEN_V9,
              "spool_header_t drifted from the v9 wire length the server decodes");

// v7 target_outcome values. The numbers are on the wire: append only.
enum TargetOutcome : uint8_t {
  TARGET_NONE         = 0,   // target off, or no decision before the pour ended
  TARGET_PRESSED      = 1,   // the stop press went through (lever line seen);
                             // that it stopped the pump is inferred
  TARGET_NOT_SEEN     = 2,   // pressed, the lever line never read high
  TARGET_FAULT        = 3,   // the stop press faulted
  TARGET_REFUSED      = 4,   // the stop press was refused, nothing driven
  TARGET_HAND         = 5,   // a person pressed a lever during the pour
  TARGET_NOT_PINNED   = 6,   // not this run's 2Cup press: no press
  TARGET_LATE         = 7,   // the crossing was not caught in time: no press
  TARGET_PUMP_STOPPED = 8,   // the pump was not running on both signals: no press
  TARGET_PASSED       = 9,   // well past the target with no stop decided: no press
};
#define TARGET_PRESS_NONE 0xFFFFFFFFu
#define TARGET_YIELD_NONE INT32_MIN

// v8 target_source values. The numbers are on the wire: append only.
enum TargetSource : uint8_t {
  TARGET_FIXED         = 0,   // the fixed `target` setting; no ratio saved (or target off)
  TARGET_RATIO         = 1,   // ratio x the weighed dose
  TARGET_FALLBACK_DOSE = 2,   // a ratio is saved, no recent dose: the fixed setting
  TARGET_FALLBACK_RANGE = 3,  // ratio x dose fell outside the allowed range: the fixed setting
};
#define TARGET_DOSE_NONE INT32_MIN

// What a shot's record says about `target`; the defaults say "off".
struct TargetRecord {
  int32_t  target_mg = 0;
  uint16_t lag_ms = 0;
  uint16_t drip_mg = 0;
  uint8_t  outcome = TARGET_NONE;
  uint32_t press_ms = TARGET_PRESS_NONE;
  int32_t  yield_mg = TARGET_YIELD_NONE;
  uint8_t  source = TARGET_FIXED;
  uint16_t ratio_pm = 0;
  int32_t  dose_mg = TARGET_DOSE_NONE;
};
// The v4 tail's size in bytes for `count` offsets: rounded up to whole
// groups of 5 (10 bytes), padding entries 0xFFFF.
static inline size_t SPOOL_PRE_TAIL_BYTES(uint16_t count) {
  return (size_t)((count + 4) / 5) * 10;
}
// The server refuses a tail longer than 256 offsets (record.PrePulsesMax):
// raising this without it would have every such shot quarantined.
static_assert(PRE_PULSES_MAX == 256, "the server's PrePulsesMax is 256");

#define SPOOL_FLAG_FAULT     0x01
#define SPOOL_FLAG_TRUNCATED 0x02
#define SPOOL_FLAG_REJECT    0x04   // detected but <5 g: kept for visibility, excluded server-side
// v2. Someone entered temperature programming or edited a value while this
// shot was being recorded, which makes the shot not comparable with its
// neighbours. An edit is over long before anyone reads a level, so it is
// latched, not sampled.
#define SPOOL_FLAG_SETPOINT_TOUCHED 0x08
// v2. The flowmeter tap was live while this shot was recorded, so each
// sample's inlet_pulses is a measurement. Without the flag the field is a
// placeholder 0, and a reader could not tell "no water moved" from "nothing
// was counting".
//
// A flag and not a format bump: the field has always been in sample_t, so
// the layout did not change; what changed is whether the bytes mean
// anything.
#define SPOOL_FLAG_FLOW_TAP 0x10
// Firmware 0.11.1. The detector judged the "shot" a cup being set down
// (ShotResult::placement): its curve rose more than 20 g within 1 s, which
// espresso cannot. Kept, so a misjudged real shot is not lost; the server
// excludes it.
#define SPOOL_FLAG_PLACEMENT 0x20
// v5 (firmware 0.12.0). A brew-temperature edit had begun and not confirmed
// before this pour: still blinking at pour start, or cut off earlier by the
// pump's timer (MachineContext::setpoint_pending; it marks one shot). The
// setpoint is unknown, and the server must neither carry one onto this shot
// nor across it. Separate from SETPOINT_TOUCHED, which also stops the
// pre-infusion carry.
#define SPOOL_FLAG_SETPOINT_PENDING 0x40
// Detector 0a.7 (firmware 0.14.0). Something landed on the scale after the
// shot had substance: more than 5 g above the peak (ShotResult::disturbed
// has the exact rule for each phase). While settling after a confirmed stop
// its mass was kept out of the yield; during the pour, or after a forced
// stop, it is only flagged, and a reader should distrust that shot's yield
// and mean flow. The flag alone does not exclude. A clear bit means "not
// disturbed" only from 0a.7; older detectors never set it.
#define SPOOL_FLAG_DISTURBED 0x80


// LittleFS spool: one file per record under /spool, written only when no
// shot is in progress (invariant 2), deleted only on confirmed upload
// (invariant 6). Above 90 % full it refuses new writes and says so loudly:
// silently dropping the oldest record would also be losing a shot.
class Spool {
public:
  bool begin();
  // Both return the written path, or "" on refusal/failure.
  String writeShot(const ShotResult& r, const String& scale_mac,
                   const MachineContext& mc = MachineContext{},
                   bool flow_tap = false,
                   const TargetRecord& tr = TargetRecord{});
  String writeWeighing(uint8_t role, const WeighingDetector::Event& ev, const String& scale_mac);
  bool remove(const String& name);
  void list(Stream& out);
  bool dump(const String& name, Stream& out);   // header summary + sample CSV
  String oldest();                              // "" if empty; the upload order
  size_t pendingCount();
  // Records sitting in /spool/bad. They never upload and `format` destroys
  // them, so anything that asks "how much would I lose" must count these too.
  size_t quarantinedCount();
  bool nearlyFull();

private:
  uint32_t boot_id = 0;
  uint32_t seq = 0;
  bool macToBytes(const String& mac, uint8_t out[6]);
  void fillCommon(spool_header_t& h, uint8_t record_type, uint32_t started_at_ms,
                  uint8_t role, const String& scale_mac);
  String writeFile(char kind, const spool_header_t& h, const sample_t* samples,
                   const uint8_t* tail = nullptr, size_t tail_len = 0);
};
