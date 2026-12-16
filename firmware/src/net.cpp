#include "net.h"
#include "upload_policy.h"
#include "spool.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <time.h>

#if __has_include("secrets.h")
  #include "secrets.h"
#endif

// Local time zone as a POSIX TZ string; override in secrets.h.
#ifndef TIMEZONE_POSIX
  #define TIMEZONE_POSIX "CET-1CEST,M3.5.0,M10.5.0/3"
#endif

static Preferences net_prefs;
static WebSocketsClient ws;
static bool ws_up = false;
// A config frame from the server (peekRatio). Set in ws.loop(), on loopTask.
static bool ratio_pending = false;
static uint16_t ratio_pending_pm = 0;

// The server's frames to the board. Only {"ev":"config","ratio_pm":N} so
// far; anything else is ignored.
static void onServerFrame(const uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len) || doc["ev"] != "config" || !doc["ratio_pm"].is<uint32_t>()) {
    Serial.printf("# net: frame from the server ignored (not a config frame): %.*s\n",
                  (int)(len > 80 ? 80 : len), (const char*)data);
    return;
  }
  const uint32_t pm = doc["ratio_pm"].as<uint32_t>();
  ratio_pending_pm = pm > 0xFFFF ? 0xFFFF : (uint16_t)pm;   // 0xFFFF fails the range check
  ratio_pending = true;
}

// Pull "espressolog.lan" and 8080 out of "http://espressolog.lan:8080".
static bool parseEndpoint(const String& url, String& host, uint16_t& port) {
  String s = url;
  if (s.startsWith("http://")) s = s.substring(7);
  else if (s.startsWith("https://")) return false;   // ESP side stays plain HTTP/WS
  int slash = s.indexOf('/');
  if (slash >= 0) s = s.substring(0, slash);
  int colon = s.indexOf(':');
  port = 80;
  if (colon >= 0) {
    port = (uint16_t)s.substring(colon + 1).toInt();
    s = s.substring(0, colon);
  }
  host = s;
  return !host.isEmpty();
}

void Net::begin(Spool* sp) {
  spool = sp;

  net_prefs.begin("espl", false);
  String ssid = net_prefs.getString("wifi_ssid", "");
  String pass = net_prefs.getString("wifi_pass", "");
  endpoint    = net_prefs.getString("endpoint", "");
#ifdef WIFI_SSID
  if (ssid.isEmpty()) { ssid = WIFI_SSID; net_prefs.putString("wifi_ssid", ssid); }
#endif
#ifdef WIFI_PASS
  if (pass.isEmpty()) { pass = WIFI_PASS; net_prefs.putString("wifi_pass", pass); }
#endif
#ifdef ENDPOINT_URL
  if (endpoint.isEmpty()) { endpoint = ENDPOINT_URL; net_prefs.putString("endpoint", endpoint); }
#endif

  have_creds = !ssid.isEmpty();
  if (!have_creds) {
    Serial.println("# net: no WiFi credentials (set wifi_ssid via CLI or secrets.h)");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("# net: connecting to '%s', uploads -> %s\n", ssid.c_str(), endpoint.c_str());

  String host;
  uint16_t port;
  if (parseEndpoint(endpoint, host, port)) {
    ws.begin(host, port, "/api/v1/live/device");
    ws.setReconnectInterval(5000);
    ws.onEvent([](WStype_t type, uint8_t* data, size_t len) {
      if (type == WStype_CONNECTED) { ws_up = true; Serial.println("# net: live stream connected"); }
      else if (type == WStype_DISCONNECTED) ws_up = false;
      else if (type == WStype_TEXT) onServerFrame(data, len);
    });
  }
}

bool Net::wifiUp() const { return WiFi.status() == WL_CONNECTED; }

bool Net::timeValid() const { return time(nullptr) > 1600000000; }

bool Net::sendLive(const char* json) {
  return ws_up && ws.sendTXT(json);
}

bool Net::liveUp() const { return ws_up; }

bool Net::peekRatio(uint16_t& pm) const {
  if (!ratio_pending) return false;
  pm = ratio_pending_pm;
  return true;
}

void Net::clearRatio() { ratio_pending = false; }

void Net::tick(uint32_t now, bool detector_quiet) {
  if (!have_creds) return;
  // The live socket always runs: streaming during the pour is its purpose,
  // and it is radio only, no flash. Everything below is gated on quiet.
  ws.loop();
  if (!detector_quiet) return;

  if (wifiUp() && !tz_configured) {
    // tz_offset_min in spool headers derives from this.
    configTzTime(TIMEZONE_POSIX, "pool.ntp.org", "time.cloudflare.com");
    tz_configured = true;
    Serial.printf("# net: WiFi up, %s — SNTP started\n", WiFi.localIP().toString().c_str());
  }

  if (!wifiUp() || endpoint.isEmpty()) return;
  if ((int32_t)(now - next_upload_ms) < 0) return;

  if (spool->oldest().isEmpty()) {
    // Nothing pending is the normal state, not a failure: check again soon
    // and do not let it inflate the failure backoff.
    //
    // The stuck state is cleared here too. tryUploadOldest() is the only
    // other place that clears it and this branch returns before reaching
    // it, so a head record that was quarantined, removed or formatted away
    // would otherwise be reported as blocking an empty queue for ever.
    stuck_n = 0;
    stuck_path = "";
    backoff_ms = BACKOFF_MIN_MS;
    next_upload_ms = now + 2000;
    return;
  }
  if (tryUploadOldest()) {
    stuck_n = 0;
    stuck_path = "";
    backoff_ms = BACKOFF_MIN_MS;
    next_upload_ms = now;            // more pending? next pass takes it
  } else {
    next_upload_ms = now + backoff_ms;
    backoff_ms = min(backoff_ms * 2, BACKOFF_MAX_MS);
    // Only blame the record when the failure was about the record.
    //
    // stuck_n counts consecutive failures of any kind: a 503, a server that
    // is down, LittleFS.open failing. (Not WiFi being down: tick() returns
    // above when !wifiUp().) Announcing all of them as "this record blocks
    // the queue, inspect it" would tell the operator during an ordinary
    // outage that a good shot is the problem, and the likely next action
    // is `rm`.
    if (stuck_path.length() && ++stuck_n % 20 == 0) {
      if (last_failure_was_about_the_record)
        Serial.printf("# net: STUCK — %s has failed %lu times in a row and the"
                      " server keeps refusing THIS record, so it is blocking the"
                      " %u behind it. Inspect it with 'dump %s'.\n",
                      stuck_path.c_str(), (unsigned long)stuck_n,
                      (unsigned)(spool ? spool->pendingCount() : 0),
                      stuck_path.c_str());
      else
        Serial.printf("# net: %u record(s) pending, %lu consecutive upload"
                      " failures — still retrying. Nothing is wrong with %s;"
                      " the server or the network is unreachable.\n",
                      (unsigned)(spool ? spool->pendingCount() : 0),
                      (unsigned long)stuck_n, stuck_path.c_str());
    }
  }
}

bool Net::tryUploadOldest() {
  String path = spool->oldest();
  // Head-of-line tracking.
  if (path != stuck_path) { stuck_path = path; stuck_n = 0; }
  last_failure_was_about_the_record = false;
  if (path.isEmpty()) return false;

  File f = LittleFS.open(path, "r");
  if (!f) return false;

  // Validate from the prelude, not by reading sizeof(spool_header_t). A
  // record written by older firmware is shorter than the current struct and
  // must still upload: the server decodes every version, and the file is
  // POSTed as it is.
  spool_prelude_t p;
  if (f.read((uint8_t*)&p, sizeof(p)) != sizeof(p) || p.magic != SPOOL_MAGIC ||
      p.header_len < SPOOL_HEADER_LEN_V1 || f.size() < p.header_len) {
    f.close();
    Serial.printf("# net: %s is not a valid record, quarantining\n", path.c_str());
    last_failure_was_about_the_record = true;
    LittleFS.mkdir("/spool/bad");
    LittleFS.rename(path, "/spool/bad/" + path.substring(path.lastIndexOf('/') + 1));
    return false;
  }
  // boot_id and seq sit at offsets 8 and 12, below every field any format
  // bump has inserted, so they are safe to read from any version.
  uint32_t boot_id = 0, seq = 0;
  f.seek(8);  f.read((uint8_t*)&boot_id, 4);
  f.seek(12); f.read((uint8_t*)&seq, 4);
  f.seek(0);

  char record_id[32];
  snprintf(record_id, sizeof(record_id), "%08lx-%lu",
           (unsigned long)boot_id, (unsigned long)seq);

  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(5000);
  http.begin(endpoint + "/api/v1/ingest");
  http.addHeader("Content-Type", "application/octet-stream");
  http.addHeader("X-Device-Id", WiFi.macAddress());
  http.addHeader("X-Record", record_id);
  // A 2xx alone does not prove the record was stored, so collect the marker
  // the ingest handler sets and require it before deleting anything. The
  // server answers an unmatched path outside /api/ with 200 and index.html,
  // so an endpoint pointed at the site root reads as success, and the
  // delete below would erase the only copy of each shot, one record per
  // retry.
  static const char* kIngestMarker = "X-Espressolog-Ingest";
  const char* collect[] = { kIngestMarker };
  http.collectHeaders(collect, 1);
  int code = http.sendRequest("POST", &f, f.size());
  bool from_ingest = http.header(kIngestMarker).length() > 0;
  http.end();
  f.close();

  // The decision is one table, tested as a table: upload_policy.h holds it
  // and upload_policy_test.cpp sweeps all 1000 (code, marker) cells.
  UploadVerdict verdict = classifyResponse(code, from_ingest);
  last_failure_was_about_the_record = failureIsPermanent(code, verdict);

  switch (verdict) {
    case UploadVerdict::Delete:
      // Delete only now: a lost 200 means a retry, and the server dedupes on
      // (device, boot_id, seq). Never the other way round.
      LittleFS.remove(path);
      Serial.printf("# net: uploaded %s (%s) -> %d, deleted\n",
                    path.c_str(), record_id, code);
      return true;

    case UploadVerdict::KeepAndWarn:
      Serial.printf("# net: %s got %d from something that is NOT the ingest"
                    " endpoint — check `endpoint`. Record KEPT.\n",
                    path.c_str(), code);
      return false;

    case UploadVerdict::Quarantine:
      Serial.printf("# net: %s rejected with %d, quarantining\n",
                    path.c_str(), code);
      LittleFS.mkdir("/spool/bad");
      LittleFS.rename(path, "/spool/bad/" +
                            path.substring(path.lastIndexOf('/') + 1));
      return false;

    case UploadVerdict::Retry:
      break;
  }

  Serial.printf("# net: upload %s failed (%d), will retry\n", path.c_str(), code);
  return false;
}

void Net::status(Stream& out) {
  out.printf("# net: wifi=%s ip=%s rssi=%d time=%s live=%s endpoint=%s\n",
             wifiUp() ? "up" : "down",
             wifiUp() ? WiFi.localIP().toString().c_str() : "-",
             wifiUp() ? WiFi.RSSI() : 0,
             timeValid() ? "synced" : "not synced",
             ws_up ? "connected" : "down",
             endpoint.c_str());
  // Show the head-of-line condition here, not only as a periodic Serial
  // line: with the console detached a stalled queue is invisible, the
  // device looks healthy and simply stops delivering shots.
  // The floor is lower than the periodic line's on purpose. That one speaks
  // at 20 consecutive failures, about 19 minutes at BACKOFF_MAX_MS; this is
  // a command the operator typed, so it answers sooner.
  if (stuck_n >= 5)
    out.printf("# net: %s has failed %lu times in a row — %s\n",
               stuck_path.c_str(), (unsigned long)stuck_n,
               last_failure_was_about_the_record
                 ? "the server keeps refusing THIS record; it is blocking the queue"
                 : "still retrying; the server or network is unreachable");
}
