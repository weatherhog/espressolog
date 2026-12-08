#include "upload_policy.h"

UploadVerdict classifyResponse(int code, bool from_ingest) {
  // A 2xx without the marker is not success: the server answers any
  // unmatched path outside /api/ with index.html and 200, which is what a
  // wrong endpoint looks like. Deleting is unrecoverable, so keep the
  // record and warn.
  if (code >= 200 && code < 300)
    return from_ingest ? UploadVerdict::Delete : UploadVerdict::KeepAndWarn;

  // 422 is the only verdict on content the ingest handler issues.
  // Quarantine is one-way (nothing re-uploads from /spool/bad and `format`
  // destroys it), so it is guarded like deletion: a 422 from anything else
  // is not a statement about this record.
  if (code == 422) return from_ingest ? UploadVerdict::Quarantine
                                      : UploadVerdict::Retry;

  // Everything else retries: 400, 401 and 403 (an auth proxy), 404 (a wrong
  // route), 408, 413, 429 and every 5xx. The server answers 503, not 400,
  // for a dropped connection; 400 is retried all the same. A good shot kept
  // behind a visible stall is better than one quarantined.
  return UploadVerdict::Retry;
}

bool failureIsPermanent(int code, UploadVerdict v) {
  // A refusal of this record's content, or a 2xx from the wrong endpoint:
  // both are configuration or content, neither clears on its own.
  if (v == UploadVerdict::Quarantine || v == UploadVerdict::KeepAndWarn)
    return true;
  if (v == UploadVerdict::Delete) return false;   // not a failure at all

  // Retrying. 408 (timeout), 429 (rate limit) and every 5xx are transient,
  // including the 503 the server returns for a dropped connection. Every
  // other 4xx is permanent for this request: 401 and 403 an auth proxy, 404
  // a wrong route, 413 a body limit, an unmarked 422 a foreign service.
  return code >= 400 && code < 500 && code != 408 && code != 429;
}
