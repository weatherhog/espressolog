package api

import (
	"bytes"
	"context"
	"encoding/binary"
	"espressolog/internal/record"
	"hash/crc32"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	espressolog "espressolog"
	"espressolog/internal/live"
	"espressolog/internal/store"

	"github.com/coder/websocket"
)

// What these tests guard against: `mux.Handle("/", web.Handler())` catches
// every unmatched request INCLUDING POSTs, and the SPA fallback answers an
// unknown path with index.html and 200 OK. A device that reads a bare 2xx as
// "stored" deletes its only copy of the shot, so a typo in one config string
// would silently destroy the whole spool at one record every couple of
// seconds, with nothing logged. Hence the /api/ guard and the ingest marker.

func newTestHandler(t *testing.T) http.Handler {
	t.Helper()
	st, err := store.Open(filepath.Join(t.TempDir(), "test.db"), espressolog.Migrations)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { st.Close() })
	return New(st, live.New(t.TempDir()))
}

func do(t *testing.T, h http.Handler, method, path string, body []byte) *httptest.ResponseRecorder {
	t.Helper()
	var r *http.Request
	if body != nil {
		r = httptest.NewRequest(method, path, bytes.NewReader(body))
	} else {
		r = httptest.NewRequest(method, path, nil)
	}
	w := httptest.NewRecorder()
	h.ServeHTTP(w, r)
	return w
}

// A request that is not the ingest endpoint must never answer 2xx, because the
// device treats 2xx as permission to delete.
func TestUnknownAPIPathsDoNotLookLikeSuccess(t *testing.T) {
	h := newTestHandler(t)
	for _, c := range []struct{ method, path string }{
		{"POST", "/api/v1/ingestt"},  // typo
		{"POST", "/api/v1/"},         // truncated
		{"POST", "/api/v1/nope"},     // wrong route
		{"GET", "/api/v1/ingest"},    // right path, wrong method
		{"DELETE", "/api/v1/ingest"}, // ditto
	} {
		w := do(t, h, c.method, c.path, []byte("x"))
		if w.Code >= 200 && w.Code < 300 {
			t.Errorf("%s %s returned %d — the device reads 2xx as stored and deletes the shot",
				c.method, c.path, w.Code)
		}
		if w.Header().Get(IngestMarker) != "" {
			t.Errorf("%s %s carried %s; only the ingest handler may set it",
				c.method, c.path, IngestMarker)
		}
	}
}

// The /api/ guard covers paths under /api/ only. An endpoint misconfigured to
// the site root still reaches the SPA and still answers 200 with HTML — which
// is exactly why the marker exists and why the device must require it rather
// than trust 2xx.
//
// It asserts the 200 its name promises; a test ending on a condition the
// /api/ guard makes unreachable could not fail.
func TestSiteRootAnswers200WithoutTheMarker(t *testing.T) {
	h := newTestHandler(t)
	for _, path := range []string{"/espressolog/api/v1/ingest", "/", "/anything"} {
		w := do(t, h, "POST", path, []byte("x"))
		if w.Code != http.StatusOK {
			t.Errorf("POST %s returned %d, want 200 — if the SPA fallback stops "+
				"answering 2xx here the marker is no longer load-bearing and this "+
				"test should be revisited, not deleted", path, w.Code)
		}
		if w.Header().Get(IngestMarker) != "" {
			t.Errorf("POST %s carried %s — the device would delete the shot", path, IngestMarker)
		}
	}
}

// Registered routes must still reach their handlers — a catch-all that
// shadowed them would be worse than the bug it fixes.
func TestRegisteredRoutesStillRoute(t *testing.T) {
	h := newTestHandler(t)
	for _, c := range []struct{ method, path string }{
		{"GET", "/api/v1/shots"},
		{"GET", "/api/v1/beans"},
		{"GET", "/healthz"},
	} {
		w := do(t, h, c.method, c.path, nil)
		if w.Code == http.StatusNotFound {
			t.Errorf("%s %s 404s — the /api/ catch-all is shadowing a real route",
				c.method, c.path)
		}
	}
}

// A truncated upload is a dropped TCP connection, not a verdict on the record.
// It must get a retryable status: a status the device reads as a verdict
// would send a good shot to /spool/bad, where nothing ever re-uploads, on one
// WiFi hiccup beside a vibratory pump.
type erroringBody struct{ n int }

func (e *erroringBody) Read(p []byte) (int, error) {
	if e.n > 0 {
		e.n--
		p[0] = 0x4C
		return 1, nil
	}
	return 0, io.ErrUnexpectedEOF
}

func TestTruncatedUploadIsNotAVerdictOnTheRecord(t *testing.T) {
	h := newTestHandler(t)
	r := httptest.NewRequest("POST", "/api/v1/ingest", &erroringBody{n: 4})
	w := httptest.NewRecorder()
	h.ServeHTTP(w, r)

	if w.Code >= 400 && w.Code < 500 {
		t.Errorf("truncated body returned %d; a 4xx tells the device to quarantine "+
			"a record that would upload fine on retry", w.Code)
	}
	if w.Header().Get(IngestMarker) != "" {
		t.Errorf("a read failure carried %s — the device would treat it as a verdict",
			IngestMarker)
	}
}

// 422 is the one status the device acts on irreversibly besides 2xx, so it
// must carry the marker: quarantine is a one-way door.
func TestUndecodableRecordIs422AndMarked(t *testing.T) {
	h := newTestHandler(t)
	w := do(t, h, "POST", "/api/v1/ingest", []byte("not a record at all"))
	if w.Code != http.StatusUnprocessableEntity {
		t.Fatalf("undecodable record returned %d, want 422", w.Code)
	}
	if w.Header().Get(IngestMarker) == "" {
		t.Errorf("422 did not carry %s; the device requires it before quarantining, "+
			"so a 422 from any other service would bin a good shot", IngestMarker)
	}
}

// Firmware flashed before the server is deployed sends a well-formed record
// in a format this server does not know. That is not a verdict on the
// record: answering 422 binned every such shot into /spool/bad. It must be a
// retryable status, so the device keeps it until the server catches up.
func TestNewerFormatRecordIsRetryable(t *testing.T) {
	h := newTestHandler(t)
	// A well-formed record one version ahead: a 130-byte header ending in a
	// crc32 over the record, then two 10-byte samples.
	const hl = 130
	newer := func(version uint8) []byte {
		raw := make([]byte, hl+2*10)
		binary.LittleEndian.PutUint32(raw[0:4], record.Magic)
		raw[4] = version
		raw[5] = record.TypeShot
		binary.LittleEndian.PutUint16(raw[6:8], hl)
		binary.LittleEndian.PutUint32(raw[hl-4:hl], crc32.ChecksumIEEE(raw))
		return raw
	}
	w := do(t, h, "POST", "/api/v1/ingest", newer(record.FormatVersion+1))
	if w.Code != http.StatusServiceUnavailable {
		t.Fatalf("newer-format record returned %d, want 503", w.Code)
	}

	// The same record with its CRC broken is corruption, not a newer
	// firmware: it must get the 422 the device quarantines, or a single
	// flipped version bit (3 -> 7) would stall the upload queue for ever.
	bad := newer(record.FormatVersion + 4)
	bad[hl+3] ^= 0x01
	if w := do(t, h, "POST", "/api/v1/ingest", bad); w.Code != http.StatusUnprocessableEntity {
		t.Errorf("newer version with a bad CRC returned %d, want 422", w.Code)
	}

	// A garbage version byte is still corruption, still a verdict.
	if w := do(t, h, "POST", "/api/v1/ingest", newer(200)); w.Code != http.StatusUnprocessableEntity {
		t.Errorf("version 200 returned %d, want 422", w.Code)
	}
}

// An oversize body must not be mistaken for success either.
func TestOversizeRecordIsRefused(t *testing.T) {
	h := newTestHandler(t)
	w := do(t, h, "POST", "/api/v1/ingest", bytes.Repeat([]byte{0}, maxRecordBytes+2))
	if w.Code >= 200 && w.Code < 300 {
		t.Errorf("oversize body returned %d", w.Code)
	}
}

// The empty-PATCH 500 is load-bearing: the capture screen relies on it being
// an error, which is why it skips the request when nothing was touched.
func TestEmptyPatchIsAnError(t *testing.T) {
	h := newTestHandler(t)
	w := do(t, h, "PATCH", "/api/v1/shots/1", []byte(`{}`))
	if w.Code >= 200 && w.Code < 300 {
		t.Errorf("PATCH with no fields returned %d; web/src/Capture.jsx guards "+
			"against this and the guard would be dead code", w.Code)
	}
	if strings.Contains(w.Body.String(), "<html") {
		t.Error("PATCH to a real route fell through to the SPA")
	}
}

// THE CONTRACT THE FIRMWARE DEPENDS ON: a SUCCESSFUL ingest must carry the
// marker. Only this test covers it: with the header deleted from the 201
// path, the seven tests that existed then stayed green (checked by mutation).
//
// If it is ever lost (a refactor, middleware, a proxy that strips unknown
// response headers), 0.9.3 takes the `2xx && !from_ingest` branch, keeps the
// record, and head-of-line blocks the queue until the spool fills and
// writeShot starts refusing. Invariant 6, from one deleted line.
func TestSuccessfulIngestCarriesTheMarker(t *testing.T) {
	raw, err := os.ReadFile("../record/testdata/shot-fw040-timevalid.bin")
	if err != nil {
		t.Fatal(err)
	}
	h := newTestHandler(t)

	w := do(t, h, "POST", "/api/v1/ingest", raw)
	if w.Code != http.StatusCreated {
		t.Fatalf("first ingest returned %d, want 201", w.Code)
	}
	if w.Header().Get(IngestMarker) == "" {
		t.Errorf("a 201 did not carry %s — the device keeps the record and the "+
			"queue stalls behind it", IngestMarker)
	}

	// The duplicate path too: a retried upload after a lost response must also
	// be deletable, or the record can never leave the spool.
	w2 := do(t, h, "POST", "/api/v1/ingest", raw)
	if w2.Code != http.StatusOK {
		t.Fatalf("duplicate ingest returned %d, want 200", w2.Code)
	}
	if w2.Header().Get(IngestMarker) == "" {
		t.Errorf("a duplicate 200 did not carry %s", IngestMarker)
	}
}

// A bean's ratio is null or 1 to 4, refused with a 400 otherwise, and the
// device's config carries the loaded bag's ratio in thousandths.
func TestBeanRatioIsCheckedAndSentToTheDevice(t *testing.T) {
	st, err := store.Open(filepath.Join(t.TempDir(), "test.db"), espressolog.Migrations)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { st.Close() })
	h := New(st, live.New(""))
	config := func() string {
		t.Helper()
		b, err := deviceConfig(st)
		if err != nil {
			t.Fatal(err)
		}
		return string(b)
	}
	for _, body := range []string{
		`{"roaster":"r","name":"n","ratio":5}`,
		`{"roaster":"r","name":"n","ratio":0.5}`,
		`{"roaster":"r","name":"n","ratio":"2"}`,
	} {
		if w := do(t, h, "POST", "/api/v1/beans", []byte(body)); w.Code != http.StatusBadRequest {
			t.Errorf("%s: %d, want 400", body, w.Code)
		}
	}
	if got := config(); got != `{"ev":"config","ratio_pm":0}` {
		t.Errorf("no bag: %s", got)
	}
	if w := do(t, h, "POST", "/api/v1/beans", []byte(`{"roaster":"r","name":"n","ratio":2}`)); w.Code != http.StatusCreated {
		t.Fatalf("post: %d %s", w.Code, w.Body.String())
	}
	if got := config(); got != `{"ev":"config","ratio_pm":0}` {
		t.Errorf("not loaded: %s", got)
	}
	if w := do(t, h, "POST", "/api/v1/beans/1/load", nil); w.Code != http.StatusNoContent {
		t.Fatalf("load: %d", w.Code)
	}
	if got := config(); got != `{"ev":"config","ratio_pm":2000}` {
		t.Errorf("loaded 1:2: %s", got)
	}
	if w := do(t, h, "PATCH", "/api/v1/beans/1", []byte(`{"ratio":2.25}`)); w.Code != http.StatusNoContent {
		t.Fatalf("patch: %d", w.Code)
	}
	if got := config(); got != `{"ev":"config","ratio_pm":2250}` {
		t.Errorf("1:2.25: %s", got)
	}
	if w := do(t, h, "PATCH", "/api/v1/beans/1", []byte(`{"ratio":4.5}`)); w.Code != http.StatusBadRequest {
		t.Errorf("patch 4.5: %d, want 400", w.Code)
	}
	if w := do(t, h, "PATCH", "/api/v1/beans/1", []byte(`{"ratio":null}`)); w.Code != http.StatusNoContent {
		t.Fatalf("patch null: %d", w.Code)
	}
	if got := config(); got != `{"ev":"config","ratio_pm":0}` {
		t.Errorf("ratio cleared: %s", got)
	}
}

// The board's socket is sent the config on connect, and again only when the
// loaded bag's ratio can have changed: loading a bag, or editing the loaded
// bag's ratio. A new bag or an edit of another bag sends nothing, or the
// next frame read here would be that one.
func TestDeviceIsSentTheRatioOnlyWhenItCanChange(t *testing.T) {
	st, err := store.Open(filepath.Join(t.TempDir(), "test.db"), espressolog.Migrations)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { st.Close() })
	srv := httptest.NewServer(New(st, live.New("")))
	t.Cleanup(srv.Close)
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	dev, _, err := websocket.Dial(ctx, "ws"+strings.TrimPrefix(srv.URL, "http")+"/api/v1/live/device", nil)
	if err != nil {
		t.Fatal(err)
	}
	defer dev.CloseNow()
	read := func() string {
		t.Helper()
		_, b, err := dev.Read(ctx)
		if err != nil {
			t.Fatal(err)
		}
		return string(b)
	}
	call := func(method, path, body string, want int) {
		t.Helper()
		req, _ := http.NewRequest(method, srv.URL+path, strings.NewReader(body))
		res, err := http.DefaultClient.Do(req)
		if err != nil {
			t.Fatal(err)
		}
		res.Body.Close()
		if res.StatusCode != want {
			t.Fatalf("%s %s: %d, want %d", method, path, res.StatusCode, want)
		}
	}
	if got := read(); got != `{"ev":"config","ratio_pm":0}` {
		t.Fatalf("on connect: %s", got)
	}
	call("POST", "/api/v1/beans", `{"roaster":"r","name":"a","ratio":2}`, http.StatusCreated)
	call("POST", "/api/v1/beans", `{"roaster":"r","name":"b","ratio":2.5}`, http.StatusCreated)
	call("PATCH", "/api/v1/beans/2", `{"ratio":3}`, http.StatusNoContent) // not loaded: nothing sent
	call("POST", "/api/v1/beans/1/load", "", http.StatusNoContent)
	if got := read(); got != `{"ev":"config","ratio_pm":2000}` {
		t.Fatalf("after loading bag 1: %s", got)
	}
	call("PATCH", "/api/v1/beans/2", `{"ratio":2.5}`, http.StatusNoContent) // not loaded: nothing sent
	call("PATCH", "/api/v1/beans/1", `{"notes":"x"}`, http.StatusNoContent) // no ratio: nothing sent
	call("PATCH", "/api/v1/beans/1", `{"ratio":2.2}`, http.StatusNoContent)
	if got := read(); got != `{"ev":"config","ratio_pm":2200}` {
		t.Fatalf("after editing the loaded bag: %s", got)
	}
}
