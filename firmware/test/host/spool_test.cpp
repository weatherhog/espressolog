#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "../../src/spool.h"
#include <LittleFS.h>
#include <esp_rom_crc.h>

// The spool against an in-memory file system (shim/LittleFS.h). spool.cpp is
// compiled unchanged; the shim supplies the Arduino side.
//
// Two records written here are also committed as files, and the Go decoder
// has two tests on the same files (server/internal/record,
// TestDecodeHostWrittenShotV9 and TestDecodeHostWrittenWeighingV9): that is the
// one place the firmware's struct and the server's decoder are held against
// each other field by field. After a deliberate change to what a v9 record
// holds, run `./spool_test --write-golden` and update those two tests.

const char* FIRMWARE_VERSION = "host-test";
const char* DETECTOR_VERSION = "0a.9";

// A new format version gets golden files of its own. The v6 pair stays for
// the Go decoder, which reads v6 for ever, and so do the v7 and v8 pairs;
// none may be written over.
static_assert(SPOOL_FORMAT_VERSION == 9, "name new golden files for the new format");
static const char* GOLDEN_SHOT     = "../../../server/internal/record/testdata/shot-v9-host.bin";
static const char* GOLDEN_WEIGHING = "../../../server/internal/record/testdata/weighing-v9-host.bin";
static const char* REAL_V1         = "../../../server/internal/record/testdata/shot-fw040-notime.bin";

static const char* MAC = "aa:bb:cc:dd:ee:01";
static const uint32_t BOOT = 0x0badf00d;

// A board just booted: empty file system, clock never set (it reads
// seconds since boot).
static Spool fresh() {
  host::fs.reset();
  host::millis_now = 0;
  host::wall = {50, 0};
  host::random_value = BOOT;
  Serial.text.clear();
  Spool s;
  assert(s.begin());
  return s;
}

static std::string bytes(const String& path) {
  assert(host::fs.files.count(path.c_str()));
  return host::fs.files[path.c_str()];
}

static spool_header_t header(const std::string& raw) {
  spool_header_t h;
  assert(raw.size() >= sizeof(h));
  memcpy(&h, raw.data(), sizeof(h));
  return h;
}

// The crc as a reader checks it: over the whole record with the crc field
// zeroed. Not the way spool.cpp builds it (three chained calls).
static bool crcHolds(std::string raw) {
  const size_t at = sizeof(spool_header_t) - 4;
  uint32_t stored;
  memcpy(&stored, raw.data() + at, 4);
  memset(&raw[at], 0, 4);
  return esp_rom_crc32_le(0, (const uint8_t*)raw.data(), raw.size()) == stored;
}

static bool has(const std::string& text, const char* part) {
  return text.find(part) != std::string::npos;
}

static sample_t g_samples[8];

// A plausible, accepted shot of n samples.
static ShotResult shot(uint16_t n) {
  assert(n <= 8);
  for (uint16_t i = 0; i < n; i++)
    // The first sample has no boiler-sensor reading, as a replayed one has
    // none; the rest fall, as the tap does while the heater is on.
    g_samples[i] = {(uint16_t)(i * 100), (int32_t)(i * 4500 - 200), (uint16_t)(i * 3),
                    i == 0 ? (int16_t)INT16_MIN : (int16_t)(1900 - i * 4)};
  ShotResult r = {};
  r.valid = true;
  r.started_at_ms = 20000;
  r.stop_ms = 27300;
  r.yield_at_stop_mg = 35900;
  r.yield_final_mg = 36800;
  r.settle_offset_mg = 900;
  r.peak_flow_mgps = 2100;
  r.mean_flow_mgps = 1650;
  r.flow_win_start_ms = 6100;
  r.flow_win_end_ms = 24000;
  r.sample_count = n;
  r.samples = g_samples;
  return r;
}

// Machine data with every field set. `pulses` offsets are stored out of
// two more that were counted, and the two flag bytes differ, so that fields
// of the same size never hold the same value and a mix-up shows.
static MachineContext machine(uint16_t pulses) {
  MachineContext mc;
  mc.boiler_temp_start_dc = 940;
  mc.ntc_start_mv = 1893;
  mc.machine_timer_dl = 273;
  mc.pump_line = PUMP_2CUP;
  mc.pump_lead_ms = 7400;
  mc.pre_pulse_total = pulses + 2;
  mc.pre_pulse_flags = 0;   // not COMPLETE
  mc.pre_pulse_count = pulses;
  for (uint16_t i = 0; i < PRE_PULSES_MAX; i++) mc.pre_pulse_ms[i] = (uint16_t)(100 + i * 11);
  mc.setpoint_dc = 950;
  mc.machine_on_ms = 1800000;
  mc.machine_on_flags = MACHINE_ON_LOWER_BOUND;
  mc.pump_idle_ms = 600000;
  return mc;
}

static std::string readHostFile(const char* path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { fprintf(stderr, "cannot read %s (run from firmware/test/host)\n", path); assert(false); }
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// The two golden records. A set clock and a fixed zone, so that between
// the two every header field but seq is something other than zero
// somewhere, and seq is 0 in one and 1 in the other.
static void writeGoldenRecords(std::string& shot_raw, std::string& weighing_raw) {
  Spool s = fresh();
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  host::wall = {1796731200, 250000};   // 2026-12-08 12:00:00.25 UTC
  host::millis_now = 50000;
  ShotResult r = shot(8);
  r.disturbed = true;
  TargetRecord tr;
  tr.target_mg = 36000;
  tr.lag_ms = 500;
  tr.drip_mg = 400;
  tr.outcome = TARGET_PRESSED;
  tr.press_ms = 25100;
  tr.yield_mg = 33500;
  tr.source = TARGET_RATIO;
  tr.ratio_pm = 2000;
  tr.dose_mg = 18000;
  String sp = s.writeShot(r, MAC, machine(7), true, tr);
  WeighingDetector::Event ev = {12000, 18040, 2600};
  String wp = s.writeWeighing(1, ev, "aa:bb:cc:dd:ee:02");
  shot_raw = bytes(sp);
  weighing_raw = bytes(wp);
}

int main(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "--write-golden") == 0) {
    std::string a, b;
    writeGoldenRecords(a, b);
    std::ofstream sf(GOLDEN_SHOT, std::ios::binary), wf(GOLDEN_WEIGHING, std::ios::binary);
    sf << a;
    wf << b;
    sf.close();
    wf.close();
    if (!sf || !wf) {
      fprintf(stderr, "could not write the golden files (run from firmware/test/host)\n");
      return 1;
    }
    printf("wrote %s (%zu bytes) and %s (%zu bytes)\n", GOLDEN_SHOT, a.size(),
           GOLDEN_WEIGHING, b.size());
    return 0;
  }

  // 1. The shim's CRC is the IEEE one: the standard check value, and a
  //    chained call continues where the last one stopped.
  {
    const uint8_t* d = (const uint8_t*)"123456789";
    assert(esp_rom_crc32_le(0, d, 9) == 0xCBF43926);
    assert(esp_rom_crc32_le(esp_rom_crc32_le(0, d, 4), d + 4, 5) == 0xCBF43926);
    printf("1. the shim's crc is the IEEE checksum and chains OK\n");
  }

  // 2. begin() makes /spool, accepts one that exists (mkdir alone would
  //    fail there), and reports a directory it could not make.
  {
    host::fs.reset();
    Spool s;
    assert(s.begin());
    assert(host::fs.dirs.count("/spool"));
    assert(s.begin());
    host::fs.reset();
    host::fs.fail_mkdir = true;
    assert(!s.begin());
    printf("2. begin creates the spool directory or says it could not OK\n");
  }

  // 3. A weighing: one header and nothing else, the shot and machine fields
  //    at "not known", the name built from boot id and sequence number.
  {
    Spool s = fresh();
    WeighingDetector::Event ev = {12000, 18040, 2600};
    String p = s.writeWeighing(1, ev, MAC);
    assert(p == "/spool/w-0badf00d-0000.bin");
    std::string raw = bytes(p);
    assert(raw.size() == SPOOL_HEADER_LEN_V9);
    spool_header_t h = header(raw);
    assert(h.magic == SPOOL_MAGIC && h.format_version == 9 && h.record_type == 2);
    assert(h.header_len == SPOOL_HEADER_LEN_V9);
    assert(h.boot_id == BOOT && h.seq == 0);
    assert(h.started_at_millis == 12000);
    assert(h.scale_role == 1);
    const uint8_t mac[6] = {0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0x01};
    assert(memcmp(h.scale_mac, mac, 6) == 0);
    assert(strcmp(h.detector_version, "0a.9") == 0);
    assert(strcmp(h.firmware_version, "host-test") == 0);
    assert(h.grams_mg == 18040 && h.stable_ms == 2600);
    assert(h.sample_count == 0 && h.flags == 0);
    assert(h.pump_lead_ms == PUMP_LEAD_NONE && h.pump_line == 0);
    assert(h.pre_pulse_total == PRE_PULSES_NONE && h.pre_pulse_count == 0);
    assert(h.setpoint_dc == INT16_MIN);
    assert(h.machine_on_ms == MACHINE_ON_NONE && h.pump_idle_ms == PUMP_IDLE_NONE);
    assert(h.target_mg == 0 && h.target_lag_ms == 0 && h.target_drip_mg == 0);
    assert(h.target_outcome == TARGET_NONE && h.target_press_ms == TARGET_PRESS_NONE);
    assert(h.target_yield_mg == TARGET_YIELD_NONE);
    assert(h.target_source == TARGET_FIXED && h.target_ratio_pm == 0 && h.target_dose_mg == TARGET_DOSE_NONE);
    assert(h.ntc_start_mv == INT16_MIN);
    // 0 and not INT16_MIN: docs/reference/record-format.md, "Weighings".
    assert(h.boiler_temp_start_dc == 0 && h.machine_timer_dl == 0);
    assert(h.stop_ms == 0 && h.yield_final_mg == 0);
    assert(crcHolds(raw));
    printf("3. a weighing is one header with the shot fields unset OK\n");
  }

  // 4. A shot: header, then the samples as they are in RAM, then the pulse
  //    tail padded with 0xFFFF to a whole 10 bytes.
  {
    Spool s = fresh();
    ShotResult r = shot(8);
    MachineContext mc = machine(7);
    String p = s.writeShot(r, MAC, mc, true);
    assert(p == "/spool/s-0badf00d-0000.bin");
    std::string raw = bytes(p);
    assert(raw.size() == SPOOL_HEADER_LEN_V9 + 8 * sizeof(sample_t) + 20);
    spool_header_t h = header(raw);
    assert(h.record_type == 1 && h.scale_role == 0 && h.started_at_millis == 20000);
    assert(h.flags == SPOOL_FLAG_FLOW_TAP);
    assert(h.stop_ms == 27300);
    assert(h.yield_at_stop_mg == 35900 && h.yield_final_mg == 36800 && h.settle_offset_mg == 900);
    assert(h.peak_flow_mgps == 2100 && h.mean_flow_mgps == 1650);
    assert(h.flow_win_start_ms == 6100 && h.flow_win_end_ms == 24000);
    assert(h.boiler_temp_start_dc == 940 && h.machine_timer_dl == 273);
    assert(h.pump_line == PUMP_2CUP && h.pump_lead_ms == 7400);
    assert(h.pre_pulse_total == 9 && h.pre_pulse_flags == 0 && h.pre_pulse_count == 7);
    assert(h.setpoint_dc == 950);
    assert(h.machine_on_ms == 1800000 && h.machine_on_flags == MACHINE_ON_LOWER_BOUND);
    assert(h.pump_idle_ms == 600000);
    // No target given: the record says "off".
    assert(h.target_mg == 0 && h.target_outcome == TARGET_NONE);
    assert(h.target_press_ms == TARGET_PRESS_NONE && h.target_yield_mg == TARGET_YIELD_NONE);
    assert(h.target_source == TARGET_FIXED && h.target_ratio_pm == 0 && h.target_dose_mg == TARGET_DOSE_NONE);
    assert(h.grams_mg == 0 && h.stable_ms == 0);
    assert(h.sample_count == 8);
    assert(memcmp(raw.data() + sizeof(h), g_samples, 8 * sizeof(sample_t)) == 0);
    uint16_t tail[10];
    memcpy(tail, raw.data() + sizeof(h) + 8 * sizeof(sample_t), sizeof(tail));
    for (int i = 0; i < 7; i++) assert(tail[i] == mc.pre_pulse_ms[i]);
    for (int i = 7; i < 10; i++) assert(tail[i] == 0xFFFF);
    assert(crcHolds(raw));
    printf("4. a shot is header, samples and a padded pulse tail OK\n");
  }

  // 5. The tail's length at its edges: none, one full group, and more
  //    offsets than fit, which are cut to PRE_PULSES_MAX while
  //    pre_pulse_total keeps the true number.
  {
    struct { uint16_t count; uint16_t stored; size_t tail_bytes; } cases[] = {
      {0, 0, 0}, {1, 1, 10}, {5, 5, 10}, {6, 6, 20}, {256, 256, 520}, {300, 256, 520},
    };
    for (auto& c : cases) {
      Spool s = fresh();
      MachineContext mc = machine(c.count);
      std::string raw = bytes(s.writeShot(shot(2), MAC, mc));
      spool_header_t h = header(raw);
      assert(h.pre_pulse_total == c.count + 2 && h.pre_pulse_count == c.stored);
      assert(raw.size() == SPOOL_HEADER_LEN_V9 + 2 * sizeof(sample_t) + c.tail_bytes);
      assert(crcHolds(raw));
    }
    // No machine data at all (the default argument): no tail, "not known".
    Spool s = fresh();
    std::string raw = bytes(s.writeShot(shot(2), MAC));
    spool_header_t h = header(raw);
    assert(raw.size() == SPOOL_HEADER_LEN_V9 + 2 * sizeof(sample_t));
    assert(h.flags == 0 && h.pre_pulse_total == PRE_PULSES_NONE);
    assert(h.boiler_temp_start_dc == INT16_MIN && h.setpoint_dc == INT16_MIN);
    assert(h.ntc_start_mv == INT16_MIN);
    assert(h.pump_lead_ms == PUMP_LEAD_NONE && h.machine_on_ms == MACHINE_ON_NONE);
    printf("5. the pulse tail is whole groups of five, at most 256 offsets OK\n");
  }

  // 6. Each flag bit from its one source. A fault is not also a reject.
  {
    struct Case { const char* what; uint8_t want; void (*set)(ShotResult&, MachineContext&, bool&); };
    Case cases[] = {
      {"fault", SPOOL_FLAG_FAULT, [](ShotResult& r, MachineContext&, bool&) { r.valid = false; r.fault = true; }},
      {"truncated", SPOOL_FLAG_TRUNCATED, [](ShotResult& r, MachineContext&, bool&) { r.truncated = true; }},
      {"reject", SPOOL_FLAG_REJECT, [](ShotResult& r, MachineContext&, bool&) { r.valid = false; }},
      {"setpoint touched", SPOOL_FLAG_SETPOINT_TOUCHED, [](ShotResult&, MachineContext& m, bool&) { m.setpoint_touched = true; }},
      {"flow tap", SPOOL_FLAG_FLOW_TAP, [](ShotResult&, MachineContext&, bool& tap) { tap = true; }},
      {"placement", SPOOL_FLAG_PLACEMENT, [](ShotResult& r, MachineContext&, bool&) { r.placement = true; }},
      {"setpoint pending", SPOOL_FLAG_SETPOINT_PENDING, [](ShotResult&, MachineContext& m, bool&) { m.setpoint_pending = true; }},
      {"disturbed", SPOOL_FLAG_DISTURBED, [](ShotResult& r, MachineContext&, bool&) { r.disturbed = true; }},
    };
    uint8_t seen = 0;
    for (auto& c : cases) {
      Spool s = fresh();
      ShotResult r = shot(1);
      MachineContext mc;
      bool tap = false;
      c.set(r, mc, tap);
      uint8_t got = header(bytes(s.writeShot(r, MAC, mc, tap))).flags;
      if (got != c.want) { fprintf(stderr, "flag %s: got %02x\n", c.what, got); assert(false); }
      seen |= got;
    }
    assert(seen == 0xFF);   // the table above has all eight bits
    printf("6. every flag bit is set by its own condition and no other OK\n");
  }

  // 7. Identity. The sequence number counts shots and weighings together
  //    from 0 each boot, and the boot id is drawn once in begin(): the
  //    shim's esp_random() gives a new value on every call.
  {
    Spool s = fresh();
    WeighingDetector::Event ev = {1000, 18000, 2000};
    assert(s.writeShot(shot(1), MAC) == "/spool/s-0badf00d-0000.bin");
    assert(s.writeWeighing(1, ev, MAC) == "/spool/w-0badf00d-0001.bin");
    assert(s.writeShot(shot(1), MAC) == "/spool/s-0badf00d-0002.bin");
    assert(header(bytes("/spool/s-0badf00d-0002.bin")).seq == 2);
    host::random_value = 0x12345678;
    assert(s.begin());
    assert(s.writeShot(shot(1), MAC) == "/spool/s-12345678-0000.bin");
    assert(s.pendingCount() == 4);
    printf("7. boot id and one running sequence number name the record OK\n");
  }

  // 8. The wall clock. Never set, up to and including 1600000000 s:
  //    time_valid 0 and no timestamp. Set: the
  //    start is the clock now less the time since the event, and the zone
  //    offset is the local one on that date. millis() may have wrapped in
  //    between.
  {
    Spool s = fresh();
    spool_header_t h = header(bytes(s.writeShot(shot(1), MAC)));
    assert(h.time_valid == 0 && h.started_at_unix_ms == 0 && h.tz_offset_min == 0);
    host::wall = {1600000000, 999999};
    assert(header(bytes(s.writeShot(shot(1), MAC))).time_valid == 0);
    host::wall = {1600000001, 0};
    assert(header(bytes(s.writeShot(shot(1), MAC))).time_valid == 1);

    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    host::wall = {1796731200, 250000};   // 2026-12-08 12:00:00.25 UTC
    host::millis_now = 50000;            // the shot began 30 s ago
    h = header(bytes(s.writeShot(shot(1), MAC)));
    assert(h.time_valid == 1);
    assert(h.started_at_unix_ms == 1796731200250ull - 30000);
    assert(h.tz_offset_min == 60);

    host::wall = {1783512000, 0};        // 2026-07-08 12:00:00 UTC, summer time
    h = header(bytes(s.writeShot(shot(1), MAC)));
    assert(h.tz_offset_min == 120);

    ShotResult r = shot(1);
    r.started_at_ms = 0xFFFFFF00u;       // 256 ms before the wrap
    host::millis_now = 0x100;            // 256 ms after it
    h = header(bytes(s.writeShot(r, MAC)));
    assert(h.started_at_unix_ms == 1783512000000ull - 512);
    printf("8. the timestamp is anchored to the event, with the local offset OK\n");
  }

  // 9. The scale address. Anything that is not 17 characters is stored as
  //    zeros, and the record is still written.
  {
    Spool s = fresh();
    const uint8_t zero[6] = {0};
    const uint8_t upper[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x0F};
    assert(memcmp(header(bytes(s.writeShot(shot(1), "AA:BB:CC:DD:EE:0F"))).scale_mac, upper, 6) == 0);
    assert(memcmp(header(bytes(s.writeShot(shot(1), ""))).scale_mac, zero, 6) == 0);
    assert(memcmp(header(bytes(s.writeShot(shot(1), "aa:bb:cc"))).scale_mac, zero, 6) == 0);
    assert(memcmp(header(bytes(s.writeShot(shot(1), "aa:bb:cc:dd:ee:011"))).scale_mac, zero, 6) == 0);
    printf("9. a missing scale address is zeros, not a lost record OK\n");
  }

  // 10. Above 90 % full nothing is written and the serial log says so,
  //     and what is already spooled stays. At exactly 90 % it still
  //     writes. A refusal uses no sequence number.
  {
    Spool s = fresh();
    WeighingDetector::Event ev = {1000, 18000, 2000};
    s.writeShot(shot(1), MAC);
    s.writeWeighing(1, ev, MAC);
    const auto before = host::fs.files;
    host::fs.total = 1000;
    host::fs.used = 901;
    assert(s.nearlyFull());
    assert(s.writeShot(shot(1), MAC) == "");
    assert(has(Serial.text, "SPOOL >90% FULL"));
    Serial.text.clear();
    assert(s.writeWeighing(1, ev, MAC) == "");
    assert(has(Serial.text, "SPOOL >90% FULL"));
    assert(host::fs.files == before);
    assert(s.oldest() == "/spool/s-0badf00d-0000.bin" && s.pendingCount() == 2);
    host::fs.used = 900;
    assert(!s.nearlyFull());
    assert(s.writeShot(shot(1), MAC) == "/spool/s-0badf00d-0002.bin");
    printf("10. a nearly full spool refuses loudly and drops nothing OK\n");
  }

  // 11. A write that comes up short leaves no file: half a record would
  //     upload, fail its crc and be quarantined. An open that fails leaves
  //     none either. Both return "".
  {
    Spool s = fresh();
    host::fs.write_budget = SPOOL_HEADER_LEN_V9 + 5;   // dies inside the samples
    assert(s.writeShot(shot(4), MAC, machine(3)) == "");
    assert(host::fs.files.empty());
    assert(has(Serial.text, "short write"));
    host::fs.write_budget = SIZE_MAX;

    host::fs.fail_open_for_write = true;
    assert(s.writeShot(shot(4), MAC) == "");
    assert(host::fs.files.empty());
    assert(has(Serial.text, "open failed"));
    host::fs.fail_open_for_write = false;

    // The next record is whole.
    String p = s.writeShot(shot(4), MAC);
    assert(p != "" && s.pendingCount() == 1);
    assert(crcHolds(bytes(p)));
    printf("11. a short or failed write leaves no partial record OK\n");
  }

  // 12. The queue. The quarantine directory is never picked or counted as
  //     pending, in whatever order the directory is walked, and its files
  //     are counted on their own.
  {
    Spool s = fresh();
    WeighingDetector::Event ev = {1000, 18000, 2000};
    assert(s.oldest() == "" && s.pendingCount() == 0 && s.quarantinedCount() == 0);
    s.writeWeighing(1, ev, MAC);   // w-...-0000
    s.writeShot(shot(1), MAC);     // s-...-0001
    s.writeShot(shot(1), MAC);     // s-...-0002
    host::fs.dirs.insert("/spool/bad");
    host::fs.files["/spool/bad/s-00000001-0000.bin"] = "x";
    host::fs.files["/spool/bad/s-00000001-0001.bin"] = "y";
    host::fs.dirs.insert("/spool/bad/sub");   // a directory is not a record
    for (bool reverse : {false, true}) {
      host::fs.reverse = reverse;
      assert(s.oldest() == "/spool/s-0badf00d-0001.bin");
      assert(s.pendingCount() == 3);
      assert(s.quarantinedCount() == 2);
    }
    // remove() takes a full path, as oldest() returns it, or a bare name.
    assert(s.remove(s.oldest()));
    assert(s.oldest() == "/spool/s-0badf00d-0002.bin");
    assert(s.remove("s-0badf00d-0002.bin"));
    assert(s.oldest() == "/spool/w-0badf00d-0000.bin");
    assert(!s.remove("s-0badf00d-0002.bin"));
    assert(s.remove(s.oldest()));
    // Only the quarantine left: the queue is empty, the count is not.
    assert(s.oldest() == "" && s.pendingCount() == 0 && s.quarantinedCount() == 2);
    printf("12. the upload queue skips the quarantine and counts it apart OK\n");
  }

  // 13. list: one line per record, the quarantine called out, the totals.
  {
    Spool s = fresh();
    WeighingDetector::Event ev = {1000, 18000, 2000};
    s.writeWeighing(1, ev, MAC);
    s.writeShot(shot(2), MAC);
    host::fs.total = 2048 * 1024;
    host::fs.used = 16 * 1024;
    Stream out;
    s.list(out);
    assert(has(out.text, "# w-0badf00d-0000.bin  160 bytes\n"));
    assert(has(out.text, "# s-0badf00d-0001.bin  180 bytes\n"));
    assert(!has(out.text, "QUARANTINED"));
    assert(has(out.text, "# 2 record(s), 340 bytes; fs 16/2048 KB\n"));

    host::fs.dirs.insert("/spool/bad");
    host::fs.files["/spool/bad/s-00000001-0000.bin"] = "x";
    host::fs.dirs.insert("/spool/bad/sub");
    Stream again;
    s.list(again);
    assert(has(again.text, "# 1 QUARANTINED record(s) in /spool/bad"));
    assert(has(again.text, "# 2 record(s), 340 bytes"));
    printf("13. list shows each record, the quarantine and the totals OK\n");
  }

  // 14. dump reads back what writeShot wrote and finds the crc intact.
  {
    Spool s = fresh();
    String p = s.writeShot(shot(3), MAC, machine(7), true);
    Stream out;
    assert(s.dump(p, out));
    assert(has(out.text, "# /spool/s-0badf00d-0000.bin: type=1 boot=0badf00d seq=0 flags=10 det=0a.9 fw=host-test\n"));
    assert(has(out.text, "# stop_ms=27300 at_stop=35900 final=36800 settle=900 peak=2100 mean=1650 samples=3\n"));
    assert(has(out.text, "# pump_line=2 pump_lead_ms=7400\n"));
    assert(has(out.text, "# setpoint=95 C"));
    assert(has(out.text, "# ntc_start=1893 mV (boiler sensor tap, with the display's 94 C)\n"));
    assert(has(out.text, "# machine_on=1800 s (at least)\n"));
    assert(has(out.text, "# pump_idle=600 s\n"));
    assert(has(out.text, "# target=off\r\n"));
    assert(has(out.text, "# pre_pulses total=9 stored=7 (log overflowed: total is a lower bound)\n"));
    assert(has(out.text, "# t_ms,weight_mg,ntc_mv\r\n0,-200,\n100,4300,1896\n200,8800,1892\n"));
    assert(has(out.text, "# pre_pulse_ms\r\n100\n111\n122\n133\n144\n155\n166\n# crc ok\n"));
    assert(!has(out.text, "65535"));   // the padding is not listed

    // By bare name, and a shot with no machine data.
    String q = s.writeShot(shot(1), MAC);
    Stream bare;
    assert(s.dump("s-0badf00d-0001.bin", bare));
    assert(has(bare.text, "pump_lead=unknown"));
    assert(has(bare.text, "# setpoint=not seen\r\n"));
    assert(has(bare.text, "# ntc_start=no reading\r\n"));
    assert(has(bare.text, "# machine_on=unknown\r\n"));
    assert(has(bare.text, "# pump_idle=unknown\r\n"));
    assert(has(bare.text, "# pre_pulses=not captured\r\n"));
    assert(!has(bare.text, "# pre_pulse_ms"));
    assert(has(bare.text, "# crc ok\n"));

    // A weighing prints no pump lines.
    WeighingDetector::Event ev = {1000, 18000, 2000};
    Stream w;
    assert(s.dump(s.writeWeighing(1, ev, MAC), w));
    assert(has(w.text, "type=2") && !has(w.text, "pump_line") && has(w.text, "# crc ok\n"));
    (void)q;
    printf("14. dump prints a written record back and its crc holds OK\n");
  }

  // 15. dump on damage: a flipped byte, a file cut inside the samples, a
  //     file cut inside the tail. Each is named, none is "crc ok".
  {
    Spool s = fresh();
    String p = s.writeShot(shot(3), MAC, machine(7), true);
    const std::string whole = bytes(p);

    std::string flipped = whole;
    flipped[SPOOL_HEADER_LEN_V9 + 4] ^= 0x01;
    host::fs.files[p.c_str()] = flipped;
    Stream a;
    assert(s.dump(p, a));
    assert(has(a.text, "# crc MISMATCH\n"));

    host::fs.files[p.c_str()] = whole.substr(0, SPOOL_HEADER_LEN_V9 + 15);
    Stream b;
    assert(s.dump(p, b));
    assert(has(b.text, "# TRUNCATED FILE\r\n") && has(b.text, "# crc MISMATCH\n"));

    host::fs.files[p.c_str()] = whole.substr(0, whole.size() - 7);
    Stream c;
    assert(s.dump(p, c));
    assert(has(c.text, "# TRUNCATED TAIL\r\n") && has(c.text, "# crc MISMATCH\n"));
    assert(!has(c.text, "TRUNCATED FILE"));
    printf("15. dump names a damaged record and never calls it intact OK\n");
  }

  // 16. dump on what it cannot read: no such file, a file that is not a
  //     record, and a record of an older format, which it refuses without
  //     a word about corruption (it does not check that record's crc). The
  //     v1 file is one the board wrote with firmware 0.4.0
  //     (server/internal/record/testdata).
  {
    Spool s = fresh();
    Stream a;
    assert(!s.dump("nothing.bin", a));
    assert(has(a.text, "# no such record: /spool/nothing.bin\n"));

    host::fs.files["/spool/junk.bin"] = "not a record at all";
    Stream b;
    assert(!s.dump("junk.bin", b));
    assert(has(b.text, "not a record"));
    host::fs.files["/spool/tiny.bin"] = "ESP";
    Stream t;
    assert(!s.dump("tiny.bin", t));
    assert(has(t.text, "not a record"));

    host::fs.dirs.insert("/spool/bad");
    host::fs.files["/spool/bad/old.bin"] = readHostFile(REAL_V1);
    Stream c;
    assert(!s.dump("bad/old.bin", c));
    assert(has(c.text, "format v1, header 109 bytes"));
    assert(has(c.text, "The record is intact and will upload"));
    assert(!has(c.text, "MISMATCH"));
    // And the format the board wrote until this firmware: a v8 record left
    // in the spool at the flash.
    host::fs.files["/spool/v8.bin"] = readHostFile("../../../server/internal/record/testdata/shot-v8-host.bin");
    Stream c8;
    assert(!s.dump("v8.bin", c8));
    assert(has(c8.text, "format v8, header 158 bytes"));
    assert(has(c8.text, "The record is intact and will upload"));
    assert(!has(c8.text, "MISMATCH"));
    printf("16. dump refuses an older format without calling it corrupt OK\n");
  }

  // 16b. A target record goes into the header as given.
  {
    Spool s = fresh();
    TargetRecord tr;
    tr.target_mg = 36000; tr.lag_ms = 950; tr.drip_mg = 400;
    tr.outcome = TARGET_LATE; tr.yield_mg = 35100;
    String p = s.writeShot(shot(2), MAC, MachineContext{}, false, tr);
    spool_header_t h = header(bytes(p));
    assert(h.target_mg == 36000 && h.target_lag_ms == 950 && h.target_drip_mg == 400);
    assert(h.target_outcome == TARGET_LATE && h.target_press_ms == TARGET_PRESS_NONE);
    assert(h.target_yield_mg == 35100);
    assert(h.target_source == TARGET_FIXED && h.target_ratio_pm == 0 && h.target_dose_mg == TARGET_DOSE_NONE);
    assert(crcHolds(bytes(p)));
    Stream out;
    assert(s.dump(p, out));
    assert(has(out.text, "# target=36000 mg lag=950 ms drip=400 mg outcome=7 at=35100 mg\n"));
    assert(has(out.text, "# target_source=0 ratio=0.000\n"));
    tr.outcome = TARGET_PRESSED; tr.press_ms = 25100;
    String q = s.writeShot(shot(2), MAC, MachineContext{}, false, tr);
    Stream out2;
    assert(s.dump(q, out2));
    assert(has(out2.text, "outcome=1 at=35100 mg press_ms=25100\n"));
    // The source, the ratio and the dose (v8).
    tr.source = TARGET_FALLBACK_RANGE; tr.ratio_pm = 2500; tr.dose_mg = 21000;
    String r8 = s.writeShot(shot(2), MAC, MachineContext{}, false, tr);
    spool_header_t h8 = header(bytes(r8));
    assert(h8.target_source == TARGET_FALLBACK_RANGE && h8.target_ratio_pm == 2500 && h8.target_dose_mg == 21000);
    Stream out3;
    assert(s.dump(r8, out3));
    assert(has(out3.text, "# target_source=3 ratio=2.500 dose=21000 mg\n"));
    printf("16b. a target record is written as given OK\n");
  }

  // 16c. The boiler-sensor tap (v9): the start reading in the header, each
  //      sample's reading in its int16, and "no reading" kept apart from 0.
  {
    Spool s = fresh();
    std::string raw = bytes(s.writeShot(shot(3), MAC, machine(0), true));
    spool_header_t h = header(raw);
    assert(h.ntc_start_mv == 1893 && h.boiler_temp_start_dc == 940);
    const sample_t* smp = (const sample_t*)(raw.data() + SPOOL_HEADER_LEN_V9);
    assert(smp[0].ntc_mv == INT16_MIN && smp[1].ntc_mv == 1896 && smp[2].ntc_mv == 1892);
    assert(crcHolds(raw));
    printf("16c. the boiler sensor readings are written as given OK\n");
  }

  // 17. The golden records: byte for byte what is committed, which the Go
  //     decoder's test reads too.
  {
    std::string a, b;
    writeGoldenRecords(a, b);
    assert(crcHolds(a) && crcHolds(b));
    if (a != readHostFile(GOLDEN_SHOT) || b != readHostFile(GOLDEN_WEIGHING)) {
      fprintf(stderr, "the records differ from the committed golden files.\n"
                      "If the layout changed on purpose: ./spool_test --write-golden,\n"
                      "then update TestDecodeHostWrittenShotV9 and ...WeighingV9 in\n"
                      "server/internal/record.\n");
      assert(false);
    }
    printf("17. the records match the golden files the Go decoder tests OK\n");
  }

  printf("spool: all OK\n");
  return 0;
}
