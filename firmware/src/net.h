#pragma once
#include <Arduino.h>

class Spool;

// WiFi, SNTP and spool upload. Everything here is best-effort and non-fatal:
// the spool absorbs any outage, so the radio being down never costs a shot.
// tick() uploads only when the caller says the machine is quiet: no upload
// and no flash work during a pour.
class Net {
public:
  void begin(Spool* spool);
  void tick(uint32_t now_ms, bool detector_quiet);
  bool wifiUp() const;
  bool timeValid() const;
  void status(Stream& out);

  // Live stream: fire-and-forget frames over WebSocket to the server's
  // fan-out. Drops silently when disconnected. Nothing may depend on it:
  // the spool is the record, this is only the live picture.
  bool sendLive(const char* json);   // false = not sent (link down)
  bool liveUp() const;
  // The brew ratio (thousandths, 0 = none) the server last sent on the live
  // socket, {"ev":"config","ratio_pm":N}, until cleared. Unchecked: the
  // caller range-checks it and saves it only when quiet.
  bool peekRatio(uint16_t& pm) const;
  void clearRatio();

private:
  Spool* spool = nullptr;
  String endpoint;
  bool have_creds = false;
  bool tz_configured = false;
  uint32_t next_upload_ms = 0;
  uint32_t backoff_ms = 5000;
  // Consecutive failures on the SAME record. Only a marked 422 quarantines,
  // so a record the server will never accept otherwise (a 413, or a 2xx
  // without the ingest marker) stays at the head of the queue:
  // Spool::oldest() returns it every time and every record behind it waits,
  // until the spool fills and new shots are refused at 90 % (invariant 6,
  // slowly). This counter makes that visible. It does not skip ahead:
  // skipping would upload out of order, and a human should look.
  uint32_t stuck_n = 0;
  String   stuck_path;
  // Was the most recent failure a verdict on THIS record (a misdirected
  // endpoint, a refusal) rather than the network being down? Only the former
  // justifies telling the operator that the record is blocking the queue.
  bool     last_failure_was_about_the_record = false;

  static constexpr uint32_t BACKOFF_MIN_MS = 5000;
  static constexpr uint32_t BACKOFF_MAX_MS = 60000;

  // One attempt on the oldest spooled record. true = uploaded (try the next
  // one immediately), false = nothing to do or failed (back off).
  bool tryUploadOldest();
};
