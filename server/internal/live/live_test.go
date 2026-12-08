package live

import (
	"context"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/coder/websocket"
)

// serve starts a hub behind the two paths the API mounts it on.
func serve(t *testing.T, logDir string) (*Hub, string) {
	t.Helper()
	h := New(logDir)
	mux := http.NewServeMux()
	mux.Handle("/device", h.DeviceHandler())
	mux.Handle("/browser", h.BrowserHandler())
	srv := httptest.NewServer(mux)
	t.Cleanup(srv.Close)
	return h, "ws" + strings.TrimPrefix(srv.URL, "http")
}

func dial(t *testing.T, ctx context.Context, url string) *websocket.Conn {
	t.Helper()
	c, _, err := websocket.Dial(ctx, url, nil)
	if err != nil {
		t.Fatalf("dial %s: %v", url, err)
	}
	t.Cleanup(func() { c.CloseNow() })
	return c
}

func (h *Hub) clientCount() int {
	h.mu.Lock()
	defer h.mu.Unlock()
	return len(h.clients)
}

// waitClients blocks until the hub has n subscribers: a browser is
// subscribed some time after its dial returns, and a frame broadcast before
// that is lost by design.
func waitClients(t *testing.T, h *Hub, n int) {
	t.Helper()
	deadline := time.Now().Add(5 * time.Second)
	for h.clientCount() != n {
		if time.Now().After(deadline) {
			t.Fatalf("hub has %d clients, want %d", h.clientCount(), n)
		}
		time.Sleep(2 * time.Millisecond)
	}
}

func TestDeviceFrameReachesEveryBrowserVerbatim(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	h, url := serve(t, "")

	a := dial(t, ctx, url+"/browser")
	b := dial(t, ctx, url+"/browser")
	waitClients(t, h, 2)

	device := dial(t, ctx, url+"/device")
	frames := []string{`{"t":1,"w":18000}`, `{"t":2,"w":18250}`}
	for _, f := range frames {
		if err := device.Write(ctx, websocket.MessageText, []byte(f)); err != nil {
			t.Fatal(err)
		}
	}
	for _, c := range []*websocket.Conn{a, b} {
		for _, want := range frames {
			typ, got, err := c.Read(ctx)
			if err != nil {
				t.Fatal(err)
			}
			if typ != websocket.MessageText || string(got) != want {
				t.Errorf("browser got %v %q, want text %q", typ, got, want)
			}
		}
	}
}

func TestBrowserThatLeavesIsUnsubscribed(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	h, url := serve(t, "")

	a := dial(t, ctx, url+"/browser")
	dial(t, ctx, url+"/browser")
	waitClients(t, h, 2)

	// The handler notices a closed tab when its next write fails.
	a.Close(websocket.StatusNormalClosure, "")
	deadline := time.Now().Add(5 * time.Second)
	for h.clientCount() != 1 {
		if time.Now().After(deadline) {
			t.Fatalf("hub still has %d clients", h.clientCount())
		}
		h.Broadcast([]byte(`{}`))
		time.Sleep(5 * time.Millisecond)
	}
}

// A subscriber that never reads must not stall the fan-out: its buffer
// fills and further frames are dropped for it alone.
func TestSlowClientIsDroppedNotWaitedFor(t *testing.T) {
	h := New("")
	slow, fast := h.subscribe(), h.subscribe()
	done := make(chan struct{})
	go func() {
		defer close(done)
		for i := 0; i < 500; i++ {
			h.Broadcast([]byte(fmt.Sprint(i)))
			<-fast
		}
	}()
	select {
	case <-done:
	case <-time.After(5 * time.Second):
		t.Fatal("Broadcast blocked on a client that does not read")
	}
	if got := len(slow); got != cap(slow) {
		t.Errorf("slow client holds %d frames, want its full buffer of %d", got, cap(slow))
	}
	if first := string(<-slow); first != "0" {
		t.Errorf("slow client's oldest frame is %q, want the first one sent", first)
	}
}

// For the race detector: broadcast, subscribe, unsubscribe and journal from
// many goroutines at once.
func TestConcurrentUse(t *testing.T) {
	h := New(t.TempDir())
	var wg sync.WaitGroup
	for g := 0; g < 8; g++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for i := 0; i < 200; i++ {
				ch := h.subscribe()
				h.Broadcast([]byte(`{"t":1}`))
				h.journal([]byte(`{"t":1}`))
				h.unsubscribe(ch)
			}
		}()
	}
	wg.Wait()
	if n := h.clientCount(); n != 0 {
		t.Errorf("%d clients left", n)
	}
}

func TestJournalKeepsEveryDeviceFrame(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	dir := filepath.Join(t.TempDir(), "live") // New creates it
	h, url := serve(t, dir)

	browser := dial(t, ctx, url+"/browser")
	waitClients(t, h, 1)
	device := dial(t, ctx, url+"/device")
	start := time.Now()
	before := start.UnixMilli()
	frames := []string{`{"t":1,"w":18000}`, `{"display":" 95"}`}
	for _, f := range frames {
		if err := device.Write(ctx, websocket.MessageText, []byte(f)); err != nil {
			t.Fatal(err)
		}
		// A frame is journalled before it is broadcast, so once the
		// browser has it the line is in the file.
		if _, _, err := browser.Read(ctx); err != nil {
			t.Fatal(err)
		}
	}
	after := time.Now().UnixMilli()

	files, err := filepath.Glob(filepath.Join(dir, "*.ndjson"))
	if err != nil || len(files) != 1 {
		t.Fatalf("journal files: %v %v", files, err)
	}
	// Named for the day; either day, should the test straddle midnight.
	name := filepath.Base(files[0])
	if name != start.Format("2006-01-02")+".ndjson" && name != time.Now().Format("2006-01-02")+".ndjson" {
		t.Errorf("journal file %q is not named for today", name)
	}
	data, err := os.ReadFile(files[0])
	if err != nil {
		t.Fatal(err)
	}
	lines := strings.Split(strings.TrimSuffix(string(data), "\n"), "\n")
	if len(lines) != len(frames) {
		t.Fatalf("journal has %d lines, want %d:\n%s", len(lines), len(frames), data)
	}
	for i, line := range lines {
		var rec struct {
			TS int64           `json:"ts"`
			F  json.RawMessage `json:"f"`
		}
		if err := json.Unmarshal([]byte(line), &rec); err != nil {
			t.Fatalf("line %d is not JSON: %v: %s", i, err, line)
		}
		if string(rec.F) != frames[i] {
			t.Errorf("line %d holds %s, want %s", i, rec.F, frames[i])
		}
		if rec.TS < before || rec.TS > after {
			t.Errorf("line %d: ts %d outside [%d, %d]", i, rec.TS, before, after)
		}
	}
}

func TestNoJournalWithoutADirectory(t *testing.T) {
	h := New("")
	h.journal([]byte(`{}`)) // must not panic or create anything
	if h.logFile != nil {
		t.Error("a journal file was opened")
	}
}

// A directory that cannot be created turns the journal off; the hub still
// fans out.
func TestUnusableJournalDirectoryDisablesTheJournal(t *testing.T) {
	file := filepath.Join(t.TempDir(), "plain-file")
	if err := os.WriteFile(file, nil, 0o644); err != nil {
		t.Fatal(err)
	}
	h := New(filepath.Join(file, "live"))
	if h.logDir != "" {
		t.Fatalf("logDir %q, want the journal disabled", h.logDir)
	}
	ch := h.subscribe()
	h.Broadcast([]byte("x"))
	if got := string(<-ch); got != "x" {
		t.Errorf("got %q", got)
	}
}

// A device frame over the read limit ends the device's connection; it is
// neither journalled nor broadcast.
func TestOversizedDeviceFrameIsRefused(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	dir := t.TempDir()
	h, url := serve(t, dir)
	ch := h.subscribe()

	device := dial(t, ctx, url+"/device")
	big := `{"pad":"` + strings.Repeat("x", 2000) + `"}`
	if err := device.Write(ctx, websocket.MessageText, []byte(big)); err != nil {
		t.Fatal(err)
	}
	if _, _, err := device.Read(ctx); err == nil {
		t.Fatal("the connection stayed open after an oversized frame")
	}
	select {
	case msg := <-ch:
		t.Errorf("an oversized frame was broadcast (%d bytes)", len(msg))
	default:
	}
	if files, _ := filepath.Glob(filepath.Join(dir, "*.ndjson")); len(files) != 0 {
		t.Errorf("an oversized frame was journalled: %v", files)
	}
}
