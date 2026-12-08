#pragma once
#include <stdint.h>

// What to do with an upload response. Pure logic, no Arduino: net.cpp owns
// HTTPClient and LittleFS, this owns the decision
// (test/host/upload_policy_test.cpp).
//
// The table is strict because each loose reading of a status code can lose
// a shot:
//   * a 2xx alone does not mean "stored": the server answers 200 with the web
//     app's index.html for any unmatched path outside /api/ (the site
//     root, say), so a wrong endpoint would delete the whole spool, record
//     by record;
//   * a 4xx alone does not mean "bad record": a 404 after a redeploy, a 429
//     or a proxy's 401 says nothing about the record, and nothing undoes a
//     quarantine;
//   * a 422 is a verdict on the record only when the ingest handler sent it.
enum class UploadVerdict : uint8_t {
  Delete,       // stored, confirmed by this server's ingest handler
  Quarantine,   // this server refused THIS record's content; retrying is futile
  KeepAndWarn,  // 2xx from something that is not the ingest endpoint
  Retry,        // transient, or about the path/proxy rather than the record
};

// `from_ingest` is whether the response carried the ingest handler's marker
// header. A 2xx alone does not prove the record reached that handler.
UploadVerdict classifyResponse(int code, bool from_ingest);

// Is this failure permanent (about the record, the route or the proxy) and
// not the server or network being down? Only a permanent failure justifies
// telling the operator that a record is blocking the queue: that message
// invites `rm`, and aimed at a good shot during an ordinary outage it would
// cause the loss it exists to prevent.
//
// It needs the code as well as the verdict: 401, 403, 404 and 413 all land
// in Retry, and none of them clears by waiting. 413 is the case this exists
// for: the server sends it, unmarked, for a record over 64 KB, and a reverse
// proxy in front can send it at a lower limit of its own.
bool failureIsPermanent(int code, UploadVerdict v);
