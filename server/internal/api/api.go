// Package api is the HTTP surface: binary ingest from the ESP32 and JSON
// reads for the PWA (and curl).
package api

import (
	"database/sql"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"math"
	"net/http"
	"strconv"
	"strings"
	"time"

	"espressolog/internal/live"
	"espressolog/internal/record"
	"espressolog/internal/store"
	"espressolog/internal/web"
)

const maxRecordBytes = 64 << 10 // header + 2048 samples is ~20 KB; 64 KB is generous

// IngestMarker is set on the ingest handler's two success paths and on its
// 422, i.e. on every response the DEVICE acts upon irreversibly (delete, or
// quarantine). It is set nowhere else. The device requires it before deleting its only copy of a
// shot, because a 2xx alone does not prove the record reached this handler:
// any unmatched path falls through to the SPA, which answers 200 with
// index.html. The /api/ 404 guard closes that for API paths; this closes it
// for an endpoint misconfigured to the site root, which that guard cannot
// see. Belt and braces on the one path where being wrong is silent and
// permanent.
const IngestMarker = "X-Espressolog-Ingest"

func New(st *store.Store, hub *live.Hub) http.Handler {
	hub.SetDeviceConfig(func() ([]byte, error) { return deviceConfig(st) })
	mux := http.NewServeMux()
	mux.HandleFunc("POST /api/v1/ingest", ingest(st, hub))
	mux.HandleFunc("GET /api/v1/live", hub.BrowserHandler())
	mux.HandleFunc("GET /api/v1/live/device", hub.DeviceHandler())
	mux.HandleFunc("GET /api/v1/shots", listShots(st))
	mux.HandleFunc("GET /api/v1/shots/{id}", getShot(st))
	mux.HandleFunc("PATCH /api/v1/shots/{id}", patchShot(st))
	mux.HandleFunc("DELETE /api/v1/shots/{id}", deleteShot(st))
	mux.HandleFunc("POST /api/v1/shots/{id}/tasting", postTasting(st))
	mux.HandleFunc("GET /api/v1/beans", listBeans(st))
	mux.HandleFunc("POST /api/v1/beans", postBean(st))
	mux.HandleFunc("PATCH /api/v1/beans/{id}", patchBean(st, hub))
	mux.HandleFunc("POST /api/v1/beans/{id}/load", loadBean(st, hub))
	mux.HandleFunc("GET /healthz", func(w http.ResponseWriter, r *http.Request) {
		if err := st.Healthy(); err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		w.Write([]byte("ok\n"))
	})
	// UNKNOWN /api/ PATHS MUST 404, NOT FALL THROUGH TO THE SPA.
	//
	// Without this, mux.Handle("/", …) below catches every unmatched request
	// INCLUDING POSTs, and web.Handler()'s SPA fallback rewrites an unknown
	// path to index.html and serves it with **200 OK**. A device posting to a
	// mistyped or stale ingest route therefore reads 2xx, concludes the shot
	// was stored, and deletes its only copy — at one record every ~2 s until
	// the whole spool is gone, with no error logged anywhere.
	//
	// That is invariant 6 defeated by a typo in a config string.
	//
	// NOTE THIS GUARD COVERS /api/<typo> ONLY. A POST to
	// /espressolog/api/v1/ingest, for example, does NOT begin with /api/ and
	// still returns 200 with an HTML body. What covers that is IngestMarker
	// below; these are two different holes and need both guards.
	mux.HandleFunc("/api/", func(w http.ResponseWriter, r *http.Request) {
		http.Error(w, "no such API endpoint", http.StatusNotFound)
	})

	mux.Handle("/", web.Handler())
	return mux
}

func ingest(st *store.Store, hub *live.Hub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		raw, err := io.ReadAll(io.LimitReader(r.Body, maxRecordBytes+1))
		if err != nil {
			// 503, NOT 400. This fires when the connection drops mid-body —
			// a WiFi hiccup next to a vibratory pump and a triac — which says
			// nothing about the record and will succeed on retry. A 400 would
			// call the record malformed, and a status the device reads as a
			// verdict would bin the shot into /spool/bad, where nothing
			// re-uploads it: invariant 6, on an ordinary network glitch.
			//
			// 422 is the only status this handler uses as a verdict on the
			// record's content, and it is the only one the device quarantines.
			http.Error(w, "read: "+err.Error(), http.StatusServiceUnavailable)
			return
		}
		if len(raw) > maxRecordBytes {
			http.Error(w, "record too large", http.StatusRequestEntityTooLarge)
			return
		}

		rec, err := record.Decode(raw)
		if errors.Is(err, record.ErrNewerFormat) {
			// The firmware is ahead of this server. Retryable on purpose: the
			// device keeps the record and re-sends it once the server is
			// deployed, rather than quarantining a good shot (invariant 6).
			// "Deploy the server before flashing a format bump" stays the
			// rule; this is what stops breaking it from losing shots.
			log.Printf("ingest: %s sent a newer record format: %v — deploy the server", r.Header.Get("X-Device-Id"), err)
			http.Error(w, "decode: "+err.Error()+" — deploy the server", http.StatusServiceUnavailable)
			return
		}
		if err != nil {
			// 422 on purpose, with the marker: the firmware quarantines the
			// file instead of retrying a record the server will never accept.
			log.Printf("ingest: reject from %s: %v", r.Header.Get("X-Device-Id"), err)
			// The marker goes on this one too: 422 is the only status the
			// device treats as a verdict, and quarantine is a one-way door.
			// Without it, a 422 from anything else — a different service on
			// that port, a future proxy — bins a good shot.
			w.Header().Set(IngestMarker, "1")
			http.Error(w, "decode: "+err.Error(), http.StatusUnprocessableEntity)
			return
		}

		deviceID := strings.ToLower(strings.ReplaceAll(r.Header.Get("X-Device-Id"), "-", ":"))
		if deviceID == "" {
			deviceID = "unknown"
		}

		res, err := st.Ingest(deviceID, rec, raw, time.Now())
		if err != nil {
			log.Printf("ingest: store error: %v", err)
			http.Error(w, "store: "+err.Error(), http.StatusInternalServerError)
			return
		}
		if res.Duplicate {
			log.Printf("ingest: duplicate %s %08x-%d", deviceID, rec.Header.BootID, rec.Header.Seq)
			w.Header().Set(IngestMarker, "1")
			w.WriteHeader(http.StatusOK) // a retried lost 200 — already stored
			return
		}
		log.Printf("ingest: %s %08x-%d type=%d -> shot=%d weighing=%d (%d samples, final %.2fg)",
			deviceID, rec.Header.BootID, rec.Header.Seq, rec.Header.RecordType,
			res.ShotID, res.WeighingID, rec.Header.SampleCount,
			float64(rec.Header.YieldFinalMg)/1000)
		// Let open browsers refresh instead of waiting for the next poll.
		note, _ := json.Marshal(map[string]any{"ev": "ingested", "type": rec.Header.RecordType,
			"shot_id": res.ShotID, "weighing_id": res.WeighingID})
		hub.Broadcast(note)
		w.Header().Set(IngestMarker, "1")
		w.WriteHeader(http.StatusCreated)
	}
}

func listShots(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		limit := 50
		if q := r.URL.Query().Get("limit"); q != "" {
			if n, err := strconv.Atoi(q); err == nil && n > 0 && n <= 1000 {
				limit = n
			}
		}
		rows, err := st.Shots(limit)
		if err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		writeJSONRows(w, rows)
	}
}

func getShot(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, err := strconv.ParseInt(r.PathValue("id"), 10, 64)
		if err != nil {
			http.Error(w, "bad id", http.StatusBadRequest)
			return
		}
		shot, samples, err := st.Shot(id)
		if err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		if shot == nil {
			http.Error(w, "not found", http.StatusNotFound)
			return
		}
		if samples == nil {
			samples = []map[string]any{}
		}
		w.Header().Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(map[string]any{"shot": shot, "samples": samples})
	}
}

func readJSONBody(w http.ResponseWriter, r *http.Request) (map[string]any, bool) {
	var fields map[string]any
	if err := json.NewDecoder(io.LimitReader(r.Body, 64<<10)).Decode(&fields); err != nil {
		http.Error(w, "bad json: "+err.Error(), http.StatusBadRequest)
		return nil, false
	}
	return fields, true
}

func pathID(w http.ResponseWriter, r *http.Request) (int64, bool) {
	id, err := strconv.ParseInt(r.PathValue("id"), 10, 64)
	if err != nil {
		http.Error(w, "bad id", http.StatusBadRequest)
		return 0, false
	}
	return id, true
}

func patchShot(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, ok := pathID(w, r)
		if !ok {
			return
		}
		fields, ok := readJSONBody(w, r)
		if !ok {
			return
		}
		if err := st.UpdateShot(id, fields); err != nil {
			code := http.StatusInternalServerError
			if err == sql.ErrNoRows {
				code = http.StatusNotFound
			}
			http.Error(w, err.Error(), code)
			return
		}
		w.WriteHeader(http.StatusNoContent)
	}
}

func deleteShot(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, ok := pathID(w, r)
		if !ok {
			return
		}
		if err := st.DeleteShot(id); err != nil {
			code := http.StatusInternalServerError
			if err == sql.ErrNoRows {
				code = http.StatusNotFound
			}
			http.Error(w, err.Error(), code)
			return
		}
		log.Printf("shot %d deleted (raw record kept in ingest_record)", id)
		w.WriteHeader(http.StatusNoContent)
	}
}

func postTasting(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, ok := pathID(w, r)
		if !ok {
			return
		}
		fields, ok := readJSONBody(w, r)
		if !ok {
			return
		}
		tid, err := st.InsertTasting(id, fields)
		if err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(http.StatusCreated)
		json.NewEncoder(w).Encode(map[string]any{"id": tid})
	}
}

func listBeans(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		rows, err := st.Beans()
		if err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		writeJSONRows(w, rows)
	}
}

// RatioMin / RatioMax bound bean.ratio: what the board accepts
// (firmware stop_at_weight.h, RATIO_MIN_PM / RATIO_MAX_PM) and what
// migration 019's CHECK allows.
const (
	RatioMin = 1.0
	RatioMax = 4.0
)

// checkRatio refuses a bean's ratio that is neither null nor a number in
// [RatioMin, RatioMax], with a 400 rather than the CHECK's 500.
func checkRatio(w http.ResponseWriter, fields map[string]any) bool {
	v, present := fields["ratio"]
	if !present || v == nil {
		return true
	}
	if f, ok := v.(float64); ok && f >= RatioMin && f <= RatioMax {
		return true
	}
	http.Error(w, fmt.Sprintf("ratio must be null or a number from %g to %g", RatioMin, RatioMax), http.StatusBadRequest)
	return false
}

// deviceConfig is the frame the board is sent on the live socket:
// the loaded bag's brew ratio in thousandths, 0 = none (the board then
// stops at its fixed target). The board range-checks it again.
func deviceConfig(st *store.Store) ([]byte, error) {
	_, ratio, ok, _, err := st.LoadedBean()
	if err != nil {
		return nil, err
	}
	pm := 0
	if ok {
		pm = int(math.Round(ratio * 1000))
	}
	return json.Marshal(map[string]any{"ev": "config", "ratio_pm": pm})
}

// A new bag is not loaded, so it changes nothing the board is sent.
func postBean(st *store.Store) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		fields, ok := readJSONBody(w, r)
		if !ok || !checkRatio(w, fields) {
			return
		}
		id, err := st.InsertBean(fields)
		if err != nil {
			http.Error(w, err.Error(), http.StatusBadRequest)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(http.StatusCreated)
		json.NewEncoder(w).Encode(map[string]any{"id": id})
	}
}

// Marks a bag as the one in the hopper. Ingest attributes it to every shot
// that follows, which is what lets a shot be pulled and simply left alone.
func loadBean(st *store.Store, hub *live.Hub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, ok := pathID(w, r)
		if !ok {
			return
		}
		if err := st.LoadBean(id); err != nil {
			// Only a genuinely missing row is a 404. Mapping every error
			// here would let a broken database report itself as "no such
			// bean", which is the wrong thing to go debugging.
			code := http.StatusInternalServerError
			if errors.Is(err, store.ErrNotFound) {
				code = http.StatusNotFound
			}
			http.Error(w, err.Error(), code)
			return
		}
		hub.NotifyDevices()
		w.WriteHeader(http.StatusNoContent)
	}
}

func patchBean(st *store.Store, hub *live.Hub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		id, ok := pathID(w, r)
		if !ok {
			return
		}
		fields, ok := readJSONBody(w, r)
		if !ok || !checkRatio(w, fields) {
			return
		}
		if err := st.UpdateBean(id, fields); err != nil {
			code := http.StatusInternalServerError
			if err == sql.ErrNoRows {
				code = http.StatusNotFound
			}
			http.Error(w, err.Error(), code)
			return
		}
		// Only a ratio edit on the loaded bag changes what the board is
		// sent: any other push would overwrite a ratio typed at the board.
		if _, edited := fields["ratio"]; edited {
			if loadedID, _, _, loaded, err := st.LoadedBean(); err == nil && loaded && loadedID == id {
				hub.NotifyDevices()
			}
		}
		w.WriteHeader(http.StatusNoContent)
	}
}

func writeJSONRows(w http.ResponseWriter, rows []map[string]any) {
	body, err := store.MarshalJSONRows(rows)
	if err != nil {
		http.Error(w, err.Error(), http.StatusInternalServerError)
		return
	}
	w.Header().Set("Content-Type", "application/json")
	w.Write(body)
}
