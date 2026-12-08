package web

import (
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"testing/fstest"
)

const indexHTML = "<!doctype html><title>espressolog</title>"

func built() fstest.MapFS {
	return fstest.MapFS{
		"index.html":         {Data: []byte(indexHTML)},
		"assets/index-ab.js": {Data: []byte("console.log(1)")},
		"manifest.json":      {Data: []byte("{}")},
	}
}

func get(t *testing.T, h http.Handler, method, path string) *httptest.ResponseRecorder {
	t.Helper()
	w := httptest.NewRecorder()
	h.ServeHTTP(w, httptest.NewRequest(method, path, nil))
	return w
}

func TestRootServesIndex(t *testing.T) {
	w := get(t, handler(built()), http.MethodGet, "/")
	if w.Code != http.StatusOK || w.Body.String() != indexHTML {
		t.Fatalf("GET /: %d %q", w.Code, w.Body.String())
	}
	if ct := w.Header().Get("Content-Type"); !strings.HasPrefix(ct, "text/html") {
		t.Errorf("Content-Type %q, want text/html", ct)
	}
}

func TestAssetsServeThemselves(t *testing.T) {
	h := handler(built())
	w := get(t, h, http.MethodGet, "/assets/index-ab.js")
	if w.Code != http.StatusOK || w.Body.String() != "console.log(1)" {
		t.Fatalf("asset: %d %q", w.Code, w.Body.String())
	}
	if ct := w.Header().Get("Content-Type"); !strings.Contains(ct, "javascript") {
		t.Errorf("Content-Type %q, want javascript", ct)
	}
	if w := get(t, h, http.MethodGet, "/manifest.json"); w.Body.String() != "{}" {
		t.Errorf("manifest: %d %q", w.Code, w.Body.String())
	}
}

// An unknown path is a client-side route: the app gets index.html and
// decides. That holds for a missing asset too, which is why a stale cached
// index.html shows a blank page instead of a 404.
func TestUnknownPathFallsBackToIndex(t *testing.T) {
	h := handler(built())
	for _, path := range []string{"/beans", "/shots/12", "/assets/gone.js", "/a/b/c"} {
		w := get(t, h, http.MethodGet, path)
		if w.Code != http.StatusOK || w.Body.String() != indexHTML {
			t.Errorf("GET %s: %d %q, want index.html", path, w.Code, w.Body.String())
		}
	}
}

// The fallback does not look at the method. internal/api relies on this
// being known: a POST that misses /api/ answers 200 with HTML, which is
// why the ingest reply carries a marker header.
func TestFallbackAnswersAPostToo(t *testing.T) {
	w := get(t, handler(built()), http.MethodPost, "/api-typo/ingest")
	if w.Code != http.StatusOK || w.Body.String() != indexHTML {
		t.Fatalf("POST: %d %q", w.Code, w.Body.String())
	}
}

func TestBinaryBuiltWithoutThePWASaysSo(t *testing.T) {
	h := handler(fstest.MapFS{".keep": {}})
	for _, path := range []string{"/", "/beans", "/.keep"} {
		w := get(t, h, http.MethodGet, path)
		if w.Code != http.StatusNotFound || !strings.Contains(w.Body.String(), "make web") {
			t.Errorf("GET %s: %d %q, want 404 naming `make web`", path, w.Code, w.Body.String())
		}
	}
}

// The embedded tree itself: Handler must not panic whether or not the PWA
// was built into it.
func TestHandlerOnTheEmbeddedTree(t *testing.T) {
	w := get(t, Handler(), http.MethodGet, "/")
	if w.Code != http.StatusOK && w.Code != http.StatusNotFound {
		t.Fatalf("GET /: %d", w.Code)
	}
}
