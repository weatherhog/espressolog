// Package live fans the device's real-time sample stream out to browsers.
// Strictly ephemeral: nothing here is stored, and nothing downstream may
// depend on it — the spool is the record, the tablet is a screen.
package live

import (
	"context"
	"fmt"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"sync"
	"time"

	"github.com/coder/websocket"
)

type Hub struct {
	mu      sync.Mutex
	clients map[chan []byte]bool

	// Raw-stream journal: every device frame appended to <logDir>/YYYY-MM-DD.ndjson
	// with a server timestamp. The scales only stream while awake (~30 min a
	// day), so this is ~1 MB/day — and it turns "a shot went missing, why?"
	// from guesswork into a replay (firmware/test/host/replay). Best-effort:
	// a journal write failure never touches the live fan-out.
	//
	// The machine-display frames (firmware/src/live_display.h: on change, at
	// most 4 Hz, plus a 5 s heartbeat) are journalled too, for as long as the
	// machine is on. Their share of that figure is not measured.
	logDir  string
	logDay  string
	logFile *os.File

	// now is time.Now, except in the tests of the day rotation.
	now func() time.Time
}

// New creates a hub. logDir "" disables the raw-stream journal.
func New(logDir string) *Hub {
	if logDir != "" {
		if err := os.MkdirAll(logDir, 0o755); err != nil {
			log.Printf("live: journal disabled, cannot create %s: %v", logDir, err)
			logDir = ""
		}
	}
	return &Hub{clients: make(map[chan []byte]bool), logDir: logDir, now: time.Now}
}

// journal appends one device frame; rotates the file at the day boundary.
func (h *Hub) journal(frame []byte) {
	if h.logDir == "" {
		return
	}
	now := h.now()
	day := now.Format("2006-01-02")
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.logFile == nil || day != h.logDay {
		if h.logFile != nil {
			h.logFile.Close()
		}
		f, err := os.OpenFile(filepath.Join(h.logDir, day+".ndjson"), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o644)
		if err != nil {
			log.Printf("live: journal open failed: %v", err)
			h.logFile = nil
			return
		}
		h.logFile = f
		h.logDay = day
	}
	// {"ts":<unix ms>,"f":<frame>} — frame is already JSON from the device.
	fmt.Fprintf(h.logFile, "{\"ts\":%d,\"f\":%s}\n", now.UnixMilli(), frame)
}

// Broadcast sends one frame to every connected browser. Slow clients get
// their frame dropped rather than stalling the fan-out — this is a live
// view, a missed sample is meaningless.
func (h *Hub) Broadcast(msg []byte) {
	h.mu.Lock()
	defer h.mu.Unlock()
	for ch := range h.clients {
		select {
		case ch <- msg:
		default:
		}
	}
}

func (h *Hub) subscribe() chan []byte {
	ch := make(chan []byte, 64)
	h.mu.Lock()
	h.clients[ch] = true
	h.mu.Unlock()
	return ch
}

func (h *Hub) unsubscribe(ch chan []byte) {
	h.mu.Lock()
	delete(h.clients, ch)
	h.mu.Unlock()
}

// DeviceHandler accepts the ESP32's connection and rebroadcasts each frame
// verbatim. One device; a second connection simply also broadcasts.
func (h *Hub) DeviceHandler() http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		c, err := websocket.Accept(w, r, &websocket.AcceptOptions{InsecureSkipVerify: true})
		if err != nil {
			return
		}
		defer c.CloseNow()
		log.Printf("live: device connected from %s", r.RemoteAddr)
		c.SetReadLimit(1024)
		for {
			_, data, err := c.Read(r.Context())
			if err != nil {
				log.Printf("live: device disconnected: %v", err)
				return
			}
			h.journal(data)
			h.Broadcast(data)
		}
	}
}

// BrowserHandler streams broadcast frames to one viewer.
func (h *Hub) BrowserHandler() http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		c, err := websocket.Accept(w, r, &websocket.AcceptOptions{InsecureSkipVerify: true})
		if err != nil {
			return
		}
		defer c.CloseNow()
		ch := h.subscribe()
		defer h.unsubscribe(ch)

		ctx, cancel := context.WithCancel(r.Context())
		defer cancel()
		go func() {
			// Read pump: when the tab goes, cancel ctx so the write loop
			// below ends and the tab is unsubscribed at once, not at its
			// next failed write, which with the machine off and the scales
			// asleep may be hours away.
			defer cancel()
			for {
				if _, _, err := c.Read(ctx); err != nil {
					return
				}
			}
		}()
		for {
			select {
			case <-ctx.Done():
				return
			case msg := <-ch:
				wctx, wcancel := context.WithTimeout(ctx, 2*time.Second)
				err := c.Write(wctx, websocket.MessageText, msg)
				wcancel()
				if err != nil {
					return
				}
			}
		}
	}
}
