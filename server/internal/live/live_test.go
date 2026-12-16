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

// A closed tab is unsubscribed when it closes, with no frame needed to
// find out, and the other browser stays. That holds for a clean close and
// for a connection that just goes away.
func TestBrowserThatLeavesIsUnsubscribed(t *testing.T) {
	leave := map[string]func(*websocket.Conn){
		"close handshake":    func(c *websocket.Conn) { c.Close(websocket.StatusNormalClosure, "") },
		"connection dropped": func(c *websocket.Conn) { c.CloseNow() },
	}
	for name, gone := range leave {
		t.Run(name, func(t *testing.T) {
			ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
			defer cancel()
			h, url := serve(t, "")

			a := dial(t, ctx, url+"/browser")
			b := dial(t, ctx, url+"/browser")
			waitClients(t, h, 2)

			gone(a)
			waitClients(t, h, 1)

			h.Broadcast([]byte(`{"t":1}`))
			if _, got, err := b.Read(ctx); err != nil || string(got) != `{"t":1}` {
				t.Fatalf("the browser that stayed got %q, %v", got, err)
			}
		})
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

// journalLines reads the journal back: one or two files, should the test
// straddle midnight.
func journalLines(t *testing.T, dir string) []string {
	t.Helper()
	files, err := filepath.Glob(filepath.Join(dir, "*.ndjson"))
	if err != nil || len(files) < 1 || len(files) > 2 {
		t.Fatalf("journal files: %v %v", files, err)
	}
	var lines []string
	for _, f := range files { // Glob sorts, and the names sort by day
		data, err := os.ReadFile(f)
		if err != nil {
			t.Fatal(err)
		}
		lines = append(lines, strings.Split(strings.TrimSuffix(string(data), "\n"), "\n")...)
	}
	return lines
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
	frames := []string{`{"t":1,"w":18000}`, `{"ev":"machine","mode":"temp","c":95}`}
	for _, f := range frames {
		if err := device.Write(ctx, websocket.MessageText, []byte(f)); err != nil {
			t.Fatal(err)
		}
		// Waiting for the browser makes the read below safe: the handler
		// writes the journal line, unbuffered, before it broadcasts.
		if _, _, err := browser.Read(ctx); err != nil {
			t.Fatal(err)
		}
	}
	end := time.Now()

	files, _ := filepath.Glob(filepath.Join(dir, "*.ndjson"))
	for _, f := range files {
		name := filepath.Base(f)
		if name != start.Format("2006-01-02")+".ndjson" && name != end.Format("2006-01-02")+".ndjson" {
			t.Errorf("journal file %q is not named for the local day", name)
		}
	}
	lines := journalLines(t, dir)
	if len(lines) != len(frames) {
		t.Fatalf("journal has %d lines, want %d: %q", len(lines), len(frames), lines)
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
		if rec.TS < start.UnixMilli() || rec.TS > end.UnixMilli() {
			t.Errorf("line %d: ts %d outside [%d, %d]", i, rec.TS, start.UnixMilli(), end.UnixMilli())
		}
	}
}

// A frame after midnight goes to the next day's file, and the first day's
// file keeps its lines. The day is the one in the clock's own zone, which
// outside this test is the server's local time: the zone here is far from
// UTC so that naming the file for the UTC day would show.
func TestJournalRotatesAtTheDayBoundary(t *testing.T) {
	dir := t.TempDir()
	h := New(dir)
	t.Cleanup(func() { h.logFile.Close() })
	clock := time.Date(2026, 3, 1, 23, 59, 59, 0, time.FixedZone("UTC+13", 13*3600))
	h.now = func() time.Time { return clock }
	h.journal([]byte(`{"t":1}`))
	h.journal([]byte(`{"t":2}`))
	clock = clock.Add(2 * time.Second)
	h.journal([]byte(`{"t":3}`))

	for name, want := range map[string]int{"2026-03-01.ndjson": 2, "2026-03-02.ndjson": 1} {
		data, err := os.ReadFile(filepath.Join(dir, name))
		if err != nil {
			t.Fatal(err)
		}
		if got := strings.Count(string(data), "\n"); got != want {
			t.Errorf("%s has %d lines, want %d", name, got, want)
		}
	}
	lines := journalLines(t, dir)
	if len(lines) != 3 {
		t.Fatalf("journal has %d lines, want 3: %q", len(lines), lines)
	}
	if !strings.HasPrefix(lines[2], fmt.Sprintf(`{"ts":%d,`, clock.UnixMilli())) {
		t.Errorf("the line after midnight does not carry the clock's time")
	}
}

// A restarted server appends to the day's file; it does not start it again.
func TestJournalAppendsAcrossRestarts(t *testing.T) {
	dir := t.TempDir()
	New(dir).journal([]byte(`{"t":1}`))
	New(dir).journal([]byte(`{"t":2}`))
	if lines := journalLines(t, dir); len(lines) != 2 {
		t.Fatalf("journal has %d lines after a restart, want 2: %q", len(lines), lines)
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

// The device's read limit is 1024 bytes: a frame of exactly that passes, one
// byte more ends the connection and is neither journalled nor broadcast.
// The firmware's frames are far smaller.
func TestDeviceReadLimit(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	dir := t.TempDir()
	h, url := serve(t, dir)
	ch := h.subscribe()
	frame := func(n int) []byte { return []byte(`"` + strings.Repeat("x", n-2) + `"`) }
	next := func() []byte {
		t.Helper()
		select {
		case msg := <-ch:
			return msg
		case <-time.After(5 * time.Second):
			t.Fatal("no frame was broadcast")
			return nil
		}
	}

	device := dial(t, ctx, url+"/device")
	if err := device.Write(ctx, websocket.MessageText, frame(1024)); err != nil {
		t.Fatal(err)
	}
	if got := next(); len(got) != 1024 {
		t.Fatalf("a 1024-byte frame arrived as %d bytes", len(got))
	}

	if err := device.Write(ctx, websocket.MessageText, frame(1025)); err != nil {
		t.Fatal(err)
	}
	// The server never writes to the device, so the only thing this read
	// can return is the close.
	rctx, rcancel := context.WithTimeout(ctx, 5*time.Second)
	defer rcancel()
	_, _, err := device.Read(rctx)
	if got := websocket.CloseStatus(err); got != websocket.StatusMessageTooBig {
		t.Fatalf("after a 1025-byte frame: %v, want close status %d", err, websocket.StatusMessageTooBig)
	}

	// The next frame anyone receives is the next valid one.
	again := dial(t, ctx, url+"/device")
	if err := again.Write(ctx, websocket.MessageText, []byte(`{"t":1}`)); err != nil {
		t.Fatal(err)
	}
	if got := string(next()); got != `{"t":1}` {
		t.Errorf("the oversized frame was broadcast: got %d bytes", len(got))
	}
	if lines := journalLines(t, dir); len(lines) != 2 {
		t.Errorf("journal has %d lines, want the two accepted frames", len(lines))
	}
}

// A device is sent its config on connect and again on every NotifyDevices;
// a config that fails to build is skipped and the connection kept.
func TestDeviceGetsConfigOnConnectAndOnNotify(t *testing.T) {
	h, url := serve(t, "")
	var mu sync.Mutex
	n := 0
	h.SetDeviceConfig(func() ([]byte, error) {
		mu.Lock()
		defer mu.Unlock()
		n++
		if n == 2 {
			return nil, fmt.Errorf("database away")
		}
		return []byte(fmt.Sprintf(`{"ev":"config","n":%d}`, n)), nil
	})
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	dev := dial(t, ctx, url+"/device")
	read := func() string {
		t.Helper()
		_, data, err := dev.Read(ctx)
		if err != nil {
			t.Fatal(err)
		}
		return string(data)
	}
	if got := read(); got != `{"ev":"config","n":1}` {
		t.Fatalf("on connect: %s", got)
	}
	h.NotifyDevices() // n == 2 fails: nothing sent
	// Wait for the failed build before the next notify, or the two
	// coalesce into one.
	deadline := time.Now().Add(5 * time.Second)
	for {
		mu.Lock()
		done := n >= 2
		mu.Unlock()
		if done {
			break
		}
		if time.Now().After(deadline) {
			t.Fatal("the second build never ran")
		}
		time.Sleep(2 * time.Millisecond)
	}
	h.NotifyDevices()
	if got := read(); got != `{"ev":"config","n":3}` {
		t.Fatalf("after notify: %s", got)
	}
}
