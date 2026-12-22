#include "spool.h"
#include "spool_pick.h"
#include <LittleFS.h>
#include <esp_random.h>
#include <esp_rom_crc.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>

extern const char* FIRMWARE_VERSION;
extern const char* DETECTOR_VERSION;

static const char* DIR = "/spool";

bool Spool::begin() {
  boot_id = esp_random();
  seq = 0;
  if (!LittleFS.exists(DIR) && !LittleFS.mkdir(DIR)) return false;
  return true;
}

bool Spool::nearlyFull() {
  return LittleFS.usedBytes() * 10 > LittleFS.totalBytes() * 9;
}

size_t Spool::quarantinedCount() {
  size_t n = 0;
  File d = LittleFS.open(String(DIR) + "/bad");
  if (!d || !d.isDirectory()) return 0;
  for (File f = d.openNextFile(); f; f = d.openNextFile())
    if (!f.isDirectory()) n++;
  return n;
}

size_t Spool::pendingCount() {
  // Counted by the same object that picks, so the two cannot disagree about
  // what a record is.
  OldestPicker pick;
  File d = LittleFS.open(DIR);
  for (File f = d.openNextFile(); f; f = d.openNextFile())
    pick.consider(f.name(), f.isDirectory());
  return pick.records();
}

bool Spool::macToBytes(const String& mac, uint8_t out[6]) {
  memset(out, 0, 6);
  if (mac.length() != 17) return false;
  for (int i = 0; i < 6; i++) {
    out[i] = (uint8_t)strtoul(mac.substring(i * 3, i * 3 + 2).c_str(), nullptr, 16);
  }
  return true;
}

void Spool::fillCommon(spool_header_t& h, uint8_t record_type, uint32_t started_at_ms,
                       uint8_t role, const String& scale_mac) {
  h.magic = 0x4C505345;
  h.format_version = SPOOL_FORMAT_VERSION;
  h.record_type = record_type;
  h.header_len = sizeof(h);
  h.boot_id = boot_id;
  h.seq = seq++;
  h.started_at_millis = started_at_ms;
  // Wall clock, if SNTP has synced this boot. The event started in the past,
  // so anchor: now_unix − (millis-now − millis-at-start).
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec > 1600000000) {
    uint64_t now_ms = (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
    h.started_at_unix_ms = now_ms - (millis() - started_at_ms);
    h.time_valid = 1;
    struct tm g;
    time_t t = tv.tv_sec;
    gmtime_r(&t, &g);
    g.tm_isdst = -1;
    h.tz_offset_min = (int16_t)((t - mktime(&g)) / 60);
  }
  h.scale_role = role;
  macToBytes(scale_mac, h.scale_mac);
  strlcpy(h.detector_version, DETECTOR_VERSION, sizeof(h.detector_version));
  strlcpy(h.firmware_version, FIRMWARE_VERSION, sizeof(h.firmware_version));
}

String Spool::writeFile(char kind, const spool_header_t& h, const sample_t* samples,
                        const uint8_t* tail, size_t tail_len) {
  char name[48];
  snprintf(name, sizeof(name), "%s/%c-%08lx-%04lu.bin", DIR, kind,
           (unsigned long)h.boot_id, (unsigned long)h.seq);
  File f = LittleFS.open(name, "w");
  if (!f) { Serial.printf("# spool: open failed: %s\n", name); return ""; }
  size_t want = sizeof(h) + (size_t)h.sample_count * sizeof(sample_t) + tail_len;
  size_t ok = f.write((const uint8_t*)&h, sizeof(h));
  if (h.sample_count) ok += f.write((const uint8_t*)samples, (size_t)h.sample_count * sizeof(sample_t));
  if (tail_len) ok += f.write(tail, tail_len);
  f.close();
  if (ok != want) {
    Serial.printf("# spool: short write, removing %s\n", name);
    LittleFS.remove(name);
    return "";
  }
  return String(name);
}

String Spool::writeShot(const ShotResult& r, const String& scale_mac,
                        const MachineContext& mc, bool flow_tap, const TargetRecord& tr) {
  if (nearlyFull()) {
    // Refusing is deliberate: dropping the oldest silently is also losing a
    // shot. About 90 % full means months of failed uploads, which needs a
    // human.
    Serial.println("# SPOOL >90% FULL — record NOT written. Fix the uploads.");
    return "";
  }

  spool_header_t h = {};
  fillCommon(h, 1, r.started_at_ms, 0, scale_mac);
  h.flags = (r.fault ? SPOOL_FLAG_FAULT : 0) | (r.truncated ? SPOOL_FLAG_TRUNCATED : 0)
          | ((!r.valid && !r.fault) ? SPOOL_FLAG_REJECT : 0)
          | (mc.setpoint_touched ? SPOOL_FLAG_SETPOINT_TOUCHED : 0)
          | (flow_tap ? SPOOL_FLAG_FLOW_TAP : 0)
          | (r.placement ? SPOOL_FLAG_PLACEMENT : 0)
          | (mc.setpoint_pending ? SPOOL_FLAG_SETPOINT_PENDING : 0)
          | (r.disturbed ? SPOOL_FLAG_DISTURBED : 0);
  h.boiler_temp_start_dc = mc.boiler_temp_start_dc;
  h.machine_timer_dl     = mc.machine_timer_dl;
  h.pump_line            = mc.pump_line;
  h.pump_lead_ms         = mc.pump_lead_ms;
  h.pre_pulse_total      = mc.pre_pulse_total;
  h.pre_pulse_flags      = mc.pre_pulse_flags;
  h.pre_pulse_count      = mc.pre_pulse_count > PRE_PULSES_MAX ? PRE_PULSES_MAX : mc.pre_pulse_count;
  h.setpoint_dc          = mc.setpoint_dc;
  h.machine_on_ms        = mc.machine_on_ms;
  h.machine_on_flags     = mc.machine_on_flags;
  h.pump_idle_ms         = mc.pump_idle_ms;
  h.target_mg            = tr.target_mg;
  h.target_lag_ms        = tr.lag_ms;
  h.target_drip_mg       = tr.drip_mg;
  h.target_outcome       = tr.outcome;
  h.target_press_ms      = tr.press_ms;
  h.target_yield_mg      = tr.yield_mg;
  h.target_source        = tr.source;
  h.target_ratio_pm      = tr.ratio_pm;
  h.target_dose_mg       = tr.dose_mg;
  h.ntc_start_mv         = mc.ntc_start_mv;
  // The tail: the offsets, then 0xFFFF padding to a whole 10 bytes. Static,
  // not on the loop task's stack. Little-endian, like every other field.
  static uint16_t tail[PRE_PULSES_MAX + 4];
  size_t tail_len = SPOOL_PRE_TAIL_BYTES(h.pre_pulse_count);
  for (size_t i = 0; i < tail_len / 2; i++)
    tail[i] = i < h.pre_pulse_count ? mc.pre_pulse_ms[i] : 0xFFFF;
  h.stop_ms = r.stop_ms;
  h.yield_at_stop_mg = r.yield_at_stop_mg;
  h.yield_final_mg = r.yield_final_mg;
  h.settle_offset_mg = r.settle_offset_mg;
  h.peak_flow_mgps = r.peak_flow_mgps;
  h.mean_flow_mgps = r.mean_flow_mgps;
  h.flow_win_start_ms = r.flow_win_start_ms;
  h.flow_win_end_ms = r.flow_win_end_ms;
  h.sample_count = r.sample_count;

  h.crc32 = 0;
  uint32_t crc = esp_rom_crc32_le(0, (const uint8_t*)&h, sizeof(h));
  crc = esp_rom_crc32_le(crc, (const uint8_t*)r.samples, (size_t)r.sample_count * sizeof(sample_t));
  crc = esp_rom_crc32_le(crc, (const uint8_t*)tail, tail_len);
  h.crc32 = crc;

  return writeFile('s', h, r.samples, (const uint8_t*)tail, tail_len);
}

String Spool::writeWeighing(uint8_t role, const WeighingDetector::Event& ev, const String& scale_mac) {
  if (nearlyFull()) {
    Serial.println("# SPOOL >90% FULL — weighing NOT written.");
    return "";
  }
  spool_header_t h = {};
  fillCommon(h, 2, ev.started_at_ms, role, scale_mac);
  h.pump_lead_ms = PUMP_LEAD_NONE;   // a weighing has no pump start; never "0 ms"
  h.pre_pulse_total = PRE_PULSES_NONE;
  h.setpoint_dc = INT16_MIN;
  h.machine_on_ms = MACHINE_ON_NONE;
  h.pump_idle_ms  = PUMP_IDLE_NONE;
  h.target_press_ms = TARGET_PRESS_NONE;   // a weighing has no target; never "at 0 ms"
  h.target_yield_mg = TARGET_YIELD_NONE;
  h.target_dose_mg  = TARGET_DOSE_NONE;
  h.ntc_start_mv    = INT16_MIN;           // a weighing has no boiler; never "0 mV"
  h.grams_mg = ev.grams_mg;
  h.stable_ms = ev.stable_ms;
  h.sample_count = 0;

  h.crc32 = 0;
  h.crc32 = esp_rom_crc32_le(0, (const uint8_t*)&h, sizeof(h));

  return writeFile('w', h, nullptr);
}

bool Spool::remove(const String& name) {
  String path = name.startsWith("/") ? name : String(DIR) + "/" + name;
  return LittleFS.remove(path);
}

String Spool::oldest() {
  // The walk is here; the choice is in spool_pick.h, where it is tested
  // over a stream of (name, is_dir) pairs. Streaming, so a pass has no
  // bound on how many entries it considers.
  OldestPicker pick;
  File d = LittleFS.open(DIR);
  for (File f = d.openNextFile(); f; f = d.openNextFile())
    pick.consider(f.name(), f.isDirectory());   // name() is the basename here

  return pick.have() ? String(DIR) + "/" + pick.best() : String();
}

void Spool::list(Stream& out) {
  size_t n = 0, bytes = 0, quarantined = 0;
  File d = LittleFS.open(DIR);
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    if (f.isDirectory()) {
      // Almost certainly /spool/bad. Count it separately and say so: a
      // quarantined record is invisible otherwise.
      File q = LittleFS.open(String(DIR) + "/" + f.name());
      // Filter directories here too, so this agrees with quarantinedCount().
      for (File qf = q.openNextFile(); qf; qf = q.openNextFile())
        if (!qf.isDirectory()) quarantined++;
      continue;
    }
    out.printf("# %s  %u bytes\n", f.name(), (unsigned)f.size());
    n++; bytes += f.size();
  }
  if (quarantined)
    out.printf("# %u QUARANTINED record(s) in %s/bad — these will never upload."
               " Inspect with 'dump bad/<name>', then delete them.\n",
               (unsigned)quarantined, DIR);
  out.printf("# %u record(s), %u bytes; fs %u/%u KB\n", (unsigned)n, (unsigned)bytes,
             (unsigned)(LittleFS.usedBytes() / 1024), (unsigned)(LittleFS.totalBytes() / 1024));
}

bool Spool::dump(const String& name, Stream& out) {
  String path = name.startsWith("/") ? name : String(DIR) + "/" + name;
  File f = LittleFS.open(path, "r");
  if (!f) { out.printf("# no such record: %s\n", path.c_str()); return false; }

  spool_prelude_t p;
  if (f.read((uint8_t*)&p, sizeof(p)) != sizeof(p) || p.magic != SPOOL_MAGIC) {
    out.printf("# %s: not a record\n", path.c_str());
    f.close(); return false;
  }
  if (p.header_len != SPOOL_HEADER_LEN_V9) {
    // Refuse rather than misread. Parsing an older file with the current
    // struct shifts every field past the first one that moved and reports a
    // CRC mismatch, which looks like corruption and not like a version
    // difference.
    out.printf("# %s: format v%u, header %u bytes — this firmware dumps v%u only.\n",
               path.c_str(), (unsigned)p.format_version, (unsigned)p.header_len,
               (unsigned)SPOOL_FORMAT_VERSION);
    out.println("# The record is intact and will upload; the server decodes every version.");
    f.close(); return false;
  }
  f.seek(0);

  spool_header_t h;
  if (f.read((uint8_t*)&h, sizeof(h)) != sizeof(h) || h.magic != 0x4C505345) {
    out.println("# bad header");
    f.close();
    return false;
  }
  out.printf("# %s: type=%u boot=%08lx seq=%lu flags=%02x det=%s fw=%s\n",
             path.c_str(), h.record_type, (unsigned long)h.boot_id,
             (unsigned long)h.seq, h.flags, h.detector_version, h.firmware_version);
  out.printf("# stop_ms=%lu at_stop=%ld final=%ld settle=%ld peak=%ld mean=%ld samples=%u\n",
             (unsigned long)h.stop_ms, (long)h.yield_at_stop_mg, (long)h.yield_final_mg,
             (long)h.settle_offset_mg, (long)h.peak_flow_mgps, (long)h.mean_flow_mgps,
             h.sample_count);
  if (h.record_type == 1) {
    if (h.pump_lead_ms == PUMP_LEAD_NONE)
      out.printf("# pump_line=%u pump_lead=unknown\n", (unsigned)h.pump_line);
    else
      out.printf("# pump_line=%u pump_lead_ms=%lu\n", (unsigned)h.pump_line,
                 (unsigned long)h.pump_lead_ms);
    if (h.setpoint_dc == INT16_MIN) out.println("# setpoint=not seen");
    else out.printf("# setpoint=%d C (dialled on the display)\n", h.setpoint_dc / 10);
    if (h.ntc_start_mv == INT16_MIN) out.println("# ntc_start=no reading");
    else out.printf("# ntc_start=%d mV (boiler sensor tap, with the display's %d C)%s\n",
                    (int)h.ntc_start_mv, h.boiler_temp_start_dc / 10,
                    h.ntc_start_mv > 3100 ? "  above the ADC range: not a valid reading" : "");
    if (h.machine_on_ms == MACHINE_ON_NONE) out.println("# machine_on=unknown");
    else out.printf("# machine_on=%lu s%s\n", (unsigned long)(h.machine_on_ms / 1000),
                    (h.machine_on_flags & MACHINE_ON_LOWER_BOUND) ? " (at least)" : "");
    if (h.pump_idle_ms == PUMP_IDLE_NONE) out.println("# pump_idle=unknown");
    else out.printf("# pump_idle=%lu s\n", (unsigned long)(h.pump_idle_ms / 1000));
    if (h.pre_pulse_total == PRE_PULSES_NONE)
      out.println("# pre_pulses=not captured");
    else
      out.printf("# pre_pulses total=%u stored=%u%s\n", (unsigned)h.pre_pulse_total,
                 (unsigned)h.pre_pulse_count,
                 (h.pre_pulse_flags & PRE_PULSES_COMPLETE) ? "" : " (log overflowed: total is a lower bound)");
    if (h.target_mg == 0) out.println("# target=off");
    else {
      char at[24] = "", pr[24] = "";
      if (h.target_yield_mg != TARGET_YIELD_NONE)
        snprintf(at, sizeof at, " at=%ld mg", (long)h.target_yield_mg);
      if (h.target_press_ms != TARGET_PRESS_NONE)
        snprintf(pr, sizeof pr, " press_ms=%lu", (unsigned long)h.target_press_ms);
      out.printf("# target=%ld mg lag=%u ms drip=%u mg outcome=%u%s%s\n", (long)h.target_mg,
                 (unsigned)h.target_lag_ms, (unsigned)h.target_drip_mg,
                 (unsigned)h.target_outcome, at, pr);
      char dose[24] = "";
      if (h.target_dose_mg != TARGET_DOSE_NONE)
        snprintf(dose, sizeof dose, " dose=%ld mg", (long)h.target_dose_mg);
      out.printf("# target_source=%u ratio=%u.%03u%s\n", (unsigned)h.target_source,
                 (unsigned)(h.target_ratio_pm / 1000), (unsigned)(h.target_ratio_pm % 1000), dose);
    }
  }
  out.println("# t_ms,weight_mg,ntc_mv");
  uint32_t crc = 0;
  { spool_header_t hz = h; hz.crc32 = 0; crc = esp_rom_crc32_le(0, (const uint8_t*)&hz, sizeof(hz)); }
  for (uint16_t i = 0; i < h.sample_count; i++) {
    sample_t s;
    if (f.read((uint8_t*)&s, sizeof(s)) != sizeof(s)) { out.println("# TRUNCATED FILE"); break; }
    crc = esp_rom_crc32_le(crc, (const uint8_t*)&s, sizeof(s));
    if (s.ntc_mv == INT16_MIN) out.printf("%u,%ld,\n", s.t_ms, (long)s.weight_mg);
    else out.printf("%u,%ld,%d\n", s.t_ms, (long)s.weight_mg, (int)s.ntc_mv);
  }
  // v4's pulse tail, after the samples: covered by the crc, listed here.
  size_t tail_len = SPOOL_PRE_TAIL_BYTES(h.pre_pulse_count);
  if (tail_len) out.println("# pre_pulse_ms");
  for (size_t i = 0; i < tail_len / 2; i++) {
    uint16_t ms;
    if (f.read((uint8_t*)&ms, sizeof(ms)) != sizeof(ms)) { out.println("# TRUNCATED TAIL"); break; }
    crc = esp_rom_crc32_le(crc, (const uint8_t*)&ms, sizeof(ms));
    if (i < h.pre_pulse_count) out.printf("%u\n", ms);
  }
  f.close();
  out.printf("# crc %s\n", crc == h.crc32 ? "ok" : "MISMATCH");
  return true;
}
