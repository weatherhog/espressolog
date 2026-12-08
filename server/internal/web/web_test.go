package web

import (
	"io/fs"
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
// decides. That holds for a missing asset too: a request for a script that
// is gone answers 200 with HTML, not 404.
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

// No directory listing is reachable, and FileServer's own redirect of
// /index.html to the directory stays.
func TestDirectoriesAndIndexRedirect(t *testing.T) {
	h := handler(built())
	if w := get(t, h, http.MethodGet, "/assets/"); w.Code != http.StatusOK || w.Body.String() != indexHTML {
		t.Errorf("GET /assets/: %d %q, want index.html", w.Code, w.Body.String())
	}
	w := get(t, h, http.MethodGet, "/index.html")
	if w.Code != http.StatusMovedPermanently || w.Header().Get("Location") != "./" {
		t.Errorf("GET /index.html: %d Location %q, want 301 to ./", w.Code, w.Header().Get("Location"))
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

// The embedded tree itself. With the PWA built into it (`make web`, as CI
// does) the root is that build's index.html; without, the 404 above.
func TestHandlerOnTheEmbeddedTree(t *testing.T) {
	w := get(t, Handler(), http.MethodGet, "/")
	index, err := fs.ReadFile(dist, "dist/index.html")
	if err != nil {
		if w.Code != http.StatusNotFound {
			t.Fatalf("GET / without a built PWA: %d, want 404", w.Code)
		}
		return
	}
	if w.Code != http.StatusOK || w.Body.String() != string(index) {
		t.Fatalf("GET /: %d, body is not the embedded index.html", w.Code)
	}
}
