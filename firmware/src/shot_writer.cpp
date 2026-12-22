// From a finished shot to a record on flash.
#include "app.h"

const char* stateName(ShotState s) {
  switch (s) {
    case ShotState::IDLE:     return "IDLE";
    case ShotState::ARMED:    return "ARMED";
    case ShotState::POURING:  return "POURING";
    case ShotState::SETTLING: return "SETTLING";
  }
  return "?";
}

static void printShotSummary(const ShotResult& r) {
  if (r.placement)
    Serial.println("# NOT A SHOT: rose >20 g above its earlier peak within 1 s — a cup set down. Recorded, flagged, excluded.");
  if (r.disturbed)
    Serial.println("# DISTURBED: something landed on the scale (>5 g above the peak) -- kept out of the yield if it landed while settling, only flagged mid-pour or after a forced stop -- or (0a.9) the curve went flat or sank while the pump ran and the shot was held open. Check the yield and the flow. Recorded.");
  Serial.println("# ---- shot complete ----");
  Serial.printf("# valid=%d fault=%d truncated=%d detector=%s fw=%s\n",
                r.valid, r.fault, r.truncated, DETECTOR_VERSION, FIRMWARE_VERSION);
  Serial.printf("# stop_ms=%lu yield_at_stop_mg=%ld yield_final_mg=%ld settle_offset_mg=%ld\n",
                (unsigned long)r.stop_ms, (long)r.yield_at_stop_mg,
                (long)r.yield_final_mg, (long)r.settle_offset_mg);
  Serial.printf("# peak_flow_mgps=%ld mean_flow_mgps=%ld flow_win=%lu..%lu ms samples=%u\n",
                (long)r.peak_flow_mgps, (long)r.mean_flow_mgps,
                (unsigned long)r.flow_win_start_ms, (unsigned long)r.flow_win_end_ms,
                r.sample_count);
}

// A FINISHED SHOT IS HELD, THEN WRITTEN BY serviceHeldShots(), IN THE SAME
// loop() ITERATION WHEN THE MACHINE IS QUIET. Writing LittleFS at every
// completion (the end of settling, a lift, the forced stop at 60 s, a quiet
// scale) would put a flash write under a running pump whenever a flush
// starts inside the 5 s settle window or a lever-B draw runs past a forced
// stop (invariant 2). Completions happen inside the sample drain, BEFORE
// this iteration's machine polls, so deciding there would read last
// iteration's switches. serviceHeldShots() runs after the polls, with
// `quiet`, the test weighings use: no shot in progress and the brew guard
// idle. Quiet: written in that same iteration, so a shot is in RAM only
// for the rest of one loop() pass. Busy: held until the first quiet pass,
// oldest first.
//
// A held shot is copied out (samples into PSRAM, since the detector's
// buffer is the next shot's) with the machine context and tap state as
// they stood at completion. HOLD_SLOTS of them, so a second shot finishing
// while the pump still runs is held too. Escape hatches, all choosing
// invariant 6 over invariant 2: past HOLD_MAX_MS a held shot is written
// whatever the guard says with the detector IDLE, and past
// HOLD_MAX_ARMED_MS with it ARMED too. ARMED with a busy guard may be a
// running pump (pre-infusion, a flush), but a cup left on the scale keeps
// the detector ARMED most of the day, so IDLE alone would let a guard
// stuck busy hold a shot until the power goes; no pump run lasts 30 min.
// With every slot full the oldest is written at once. A slot is freed only
// when its write succeeded; a failed one is retried every HOLD_RETRY_MS,
// logged once, not every loop() pass. A held shot is lost if the board
// loses power before it is written; `reboot` writes them first and refuses
// while any is still held, unless forced.
static constexpr uint32_t HOLD_MAX_MS       = 5UL * 60 * 1000;
static constexpr uint32_t HOLD_MAX_ARMED_MS = 30UL * 60 * 1000;
static constexpr uint32_t HOLD_RETRY_MS     = 30UL * 1000;
HeldShot held_shots[HOLD_SLOTS];

// True only when the record reached the spool.
static bool writeShotRecord(const ShotResult& r, const MachineContext& mc,
                            bool flow_tap, const String& mac, const TargetRecord& tr) {
  if (!spool_ok) {
    Serial.println("# spool unavailable — record NOT persisted");
    return false;
  }
  String path = spool.writeShot(r, mac, mc, flow_tap, tr);
  if (!path.length()) {
    Serial.println("# spool write FAILED — record NOT persisted");
    return false;
  }
  Serial.printf("# spooled %s%s\n", path.c_str(), r.valid ? "" : " (reject)");
  return true;
}

// Frees the slot only on success: a failed write keeps the shot in RAM, and
// the slot is not tried again for HOLD_RETRY_MS (force: try now, e.g.
// `reboot`).
static bool writeHeld(HeldShot& h, const char* why, bool force = false) {
  if (!h.used) return true;
  uint32_t now = millis();
  if (h.failing && !force && (int32_t)(now - h.retry_at) < 0) return false;
  if (!h.failing)
    Serial.printf("# writing a held shot (%s, held %lu ms)\n", why,
                  (unsigned long)(now - h.at));
  if (!spool_ok || !writeShotRecord(h.r, h.mc, h.flow_tap, h.mac, h.target)) {
    if (!h.failing)
      Serial.printf("# held shot NOT written (%s) -- kept in RAM, retrying every %lu s\n",
                    spool_ok ? "spool write failed" : "spool unavailable",
                    (unsigned long)(HOLD_RETRY_MS / 1000));
    h.failing = true;
    h.retry_at = now + HOLD_RETRY_MS;
    return false;
  }
  if (h.failing) Serial.println("# held shot written after earlier failures");
  h.used = false;
  h.failing = false;
  return true;
}

// Oldest first, so the spool keeps the order the shots were pulled in.
static HeldShot* oldestHeld() {
  HeldShot* o = nullptr;
  for (HeldShot& h : held_shots)
    if (h.used && (!o || (int32_t)(h.at - o->at) < 0)) o = &h;
  return o;
}

// Returns how many are still held (a failure stops it: order is kept).
int writeAllHeld(const char* why) {
  while (HeldShot* h = oldestHeld())
    if (!writeHeld(*h, why, true)) break;
  int n = 0;
  for (HeldShot& h : held_shots) if (h.used) n++;
  return n;
}

// From loop(), after the machine polls, once `quiet` is known.
void serviceHeldShots(bool quiet) {
  ShotState st = detector.state();
  while (HeldShot* h = oldestHeld()) {
    uint32_t age = millis() - h->at;
    bool ok;
    if (quiet) ok = writeHeld(*h, "machine quiet");
    else if ((st == ShotState::IDLE && age >= HOLD_MAX_MS)
             || (st == ShotState::ARMED && age >= HOLD_MAX_ARMED_MS))
      ok = writeHeld(*h, "held too long, writing regardless");
    else break;
    if (!ok) break;
  }
}

void handleShotComplete(const ShotResult& r) {
  printShotSummary(r);
  // Everything the detector finishes is spooled, including rejects (<5 g),
  // flagged so the server excludes them. Without that, a missed shot that
  // may have been a reject leaves no trace and cannot be diagnosed; a few
  // bytes of flash per false trigger buys that visibility.
  //
  // Pour start already picked the press; this only fills it in if the
  // press was confirmed after the POURING transition. Done now, not at the
  // write: the next pour resets the context.
  machine_ctx.resolvePumpIfUnknown(r.started_at_ms);
  if (flow_tap_shot && !machine_ctx.prePulsesCaptured())
    machine_ctx.capturePrePulses(pulse_log, r.started_at_ms);
  if (machine_ctx.context().setpoint_dc != INT16_MIN)
    Serial.printf("# setpoint %d C (last dialled on the display)\n",
                  machine_ctx.context().setpoint_dc / 10);
  else if (machine_ctx.context().setpoint_pending)
    Serial.println("# setpoint edit not confirmed before this pour — recorded as unknown; no brew temperature carried onto or across this shot");
  else
    Serial.println("# setpoint not known (no confirmed edit seen, or the display was not decoding) — the server may carry an earlier one");

  // No PSRAM: nowhere to hold it, so write now, at completion, even with
  // the pump running. Without PSRAM there is no invariant-2 hold.
  if (!held_shots[0].samples) {
    writeShotRecord(r, machine_ctx.context(), flow_tap_shot, scales.slotMac(ScaleRole::YIELD), saw_rec);
    Serial.println("# ---- end shot ----");
    return;
  }
  HeldShot* slot = nullptr;
  for (HeldShot& h : held_shots) if (!h.used) { slot = &h; break; }
  if (!slot) {                        // every slot full: the oldest goes now
    HeldShot* o = oldestHeld();
    if (writeHeld(*o, "every hold slot full", true)) {
      slot = o;
    } else {
      // The spool is down and RAM is full: this shot cannot be kept either.
      Serial.println("# every hold slot full and the spool will not take one — this shot is NOT persisted");
      Serial.println("# ---- end shot ----");
      return;
    }
  }
  uint16_t n = r.sample_count <= ShotDetector::MAX_SAMPLES ? r.sample_count
                                                          : (uint16_t)ShotDetector::MAX_SAMPLES;
  memcpy(slot->samples, r.samples, (size_t)n * sizeof(sample_t));
  slot->r = r;
  slot->r.samples = slot->samples;
  slot->r.sample_count = n;
  slot->mc = machine_ctx.context();
  slot->flow_tap = flow_tap_shot;
  slot->target = saw_rec;
  slot->mac = scales.slotMac(ScaleRole::YIELD);
  slot->at = millis();
  slot->failing = false;
  slot->retry_at = 0;
  slot->used = true;
  Serial.println("# shot held -- written once the machine is quiet (this pass, if it is)");
  Serial.println("# ---- end shot ----");
}

// Synthetic record straight into the spool — lets the spool/CLI/upload path
// be exercised without brewing. Clearly marked via detector fields being
// plausible-but-fake: dump it, then rm it.
void spoolFakeShot(Stream& out) {
  static sample_t fake[220];
  for (int i = 0; i < 220; i++) {
    uint16_t t = i * 100;
    int32_t w = (i < 40) ? i * 25 : 1000 + (i - 40) * 200;   // slow start, then 2 g/s
    fake[i] = { t, w, 0, INT16_MIN };   // no boiler sensor reading
  }
  ShotResult r = {};
  r.valid = true;
  r.started_at_ms = millis();
  r.stop_ms = 20000;
  r.yield_at_stop_mg = fake[219].weight_mg;
  r.yield_final_mg = fake[219].weight_mg;
  r.peak_flow_mgps = 2000;
  r.mean_flow_mgps = 1900;
  r.flow_win_start_ms = 3000;
  r.flow_win_end_ms = 18000;
  r.sample_count = 220;
  r.samples = fake;
  String path = spool.writeShot(r, scales.slotMac(ScaleRole::YIELD));
  out.printf("# fake shot: %s\n", path.length() ? path.c_str() : "WRITE FAILED");
}
