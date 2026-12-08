// sample fills a NEW database with made-up shots, so the web app and the
// analysis scripts have something to show without a board or a machine.
//
// Everything goes in the way real data does: the records are packed v6
// binaries posted to the ingest handler, the bean is created and loaded
// through the API, and bean, grind setting and tastings are set by the same
// requests the web app sends. Nothing is written to the database directly,
// so what comes out is what the server makes of such records.
//
// The curves are drawn, not measured. They are plausible and no more: do
// not read anything about espresso out of them. Every record is ingested
// under the device id "sample".
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"hash/crc32"
	"io"
	"log"
	"math"
	"math/rand"
	"net"
	"net/http"
	"os"
	"time"

	espressolog "espressolog"
	"espressolog/internal/api"
	"espressolog/internal/live"
	"espressolog/internal/record"
	"espressolog/internal/store"
)

func main() {
	dbPath := flag.String("db", "sample.db", "database file to create; must not exist")
	days := flag.Int("days", 12, "how many days of shots, two a day")
	flag.Parse()
	log.SetOutput(io.Discard) // the ingest handler logs every record
	n, err := run(*dbPath, *days, time.Now())
	if err != nil {
		fmt.Fprintln(os.Stderr, "sample:", err)
		os.Exit(1)
	}
	fmt.Printf("%s: %d shots with dose, bean and grind setting, %d tasted.\n", *dbPath, n.shots, n.tasted)
	fmt.Printf("Look at them:  go run ./cmd/espressolog -db %s   then http://localhost:8080\n", *dbPath)
}

type counts struct{ shots, tasted int }

// run creates dbPath and fills it with two shots a day for `days` days, the
// last of them yesterday as seen from now.
func run(dbPath string, days int, now time.Time) (counts, error) {
	var n counts
	// Never into a database that exists: it might be the real one.
	if _, err := os.Stat(dbPath); err == nil {
		return n, fmt.Errorf("%s exists; sample data only goes into a new file", dbPath)
	} else if !errors.Is(err, os.ErrNotExist) {
		return n, err
	}
	if days < 1 {
		return n, errors.New("-days must be at least 1")
	}

	st, err := store.Open(dbPath, espressolog.Migrations)
	if err != nil {
		return n, err
	}
	defer st.Close()
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		return n, err
	}
	srv := &http.Server{Handler: api.New(st, live.New(""))}
	go srv.Serve(ln)
	defer srv.Close()
	c := client{base: "http://" + ln.Addr().String()}

	var bean struct {
		ID int64 `json:"id"`
	}
	if err := c.json("POST", "/api/v1/beans", map[string]any{
		"roaster": "Sample Roasters", "name": "Sample Espresso",
		"notes": "Made-up data from `make sample`.",
	}, &bean); err != nil {
		return n, err
	}

	// The same numbers every run, so two people looking at sample data see
	// the same shots.
	rng := rand.New(rand.NewSource(1))
	day0 := time.Date(now.Year(), now.Month(), now.Day(), 7, 30, 0, 0, time.UTC).AddDate(0, 0, -days)
	for d := 0; d < days; d++ {
		bootID := uint32(0x5a000000 + d) // the board is switched on once a day
		seq := uint32(0)
		// The grinder was set one step finer after the fourth day.
		flow := 1.9
		if d >= 4 {
			flow = 1.6
		}
		for s := 0; s < 2; s++ {
			at := day0.AddDate(0, 0, d).Add(time.Duration(s) * 5 * time.Minute)
			dose := 18000 + int32(rng.Intn(21)-10)*10
			w := weighing(bootID, seq, at.Add(-70*time.Second), dose)
			seq++
			warm := time.Duration(25+5*s) * time.Minute
			sh := shot(rng, bootID, seq, at, flow*(1+rng.NormFloat64()*0.06), warm)
			seq++
			for _, raw := range [][]byte{w, sh} {
				if err := c.ingest(raw); err != nil {
					return n, err
				}
			}
		}
	}

	// What the person at the machine enters afterwards.
	var list []struct {
		ID        int64  `json:"id"`
		StartedAt string `json:"started_at"`
	}
	if err := c.json("GET", fmt.Sprintf("/api/v1/shots?limit=%d", days*2+10), nil, &list); err != nil {
		return n, err
	}
	changed := day0.AddDate(0, 0, 4).Format(time.RFC3339)
	for i, sh := range list {
		dial := 7.9
		if sh.StartedAt >= changed {
			dial = 7.6
		}
		if err := c.json("PATCH", fmt.Sprintf("/api/v1/shots/%d", sh.ID),
			map[string]any{"bean_id": bean.ID, "grind_dial": dial}, nil); err != nil {
			return n, err
		}
		n.shots++
		if i%3 == 0 {
			if err := c.json("POST", fmt.Sprintf("/api/v1/shots/%d/tasting", sh.ID), map[string]any{
				"overall": 6 + (i/3)%3, "balance": "balanced", "drink": "straight",
				"notes": "Sample tasting.",
			}, nil); err != nil {
				return n, err
			}
			n.tasted++
		}
	}
	// Loaded last: a bag counts for the shots after its loading, and these
	// are all before it. From here on a new shot gets this bean by itself.
	if err := c.json("POST", fmt.Sprintf("/api/v1/beans/%d/load", bean.ID), nil, nil); err != nil {
		return n, err
	}
	return n, nil
}

type client struct{ base string }

func (c client) ingest(raw []byte) error {
	req, err := http.NewRequest("POST", c.base+"/api/v1/ingest", bytes.NewReader(raw))
	if err != nil {
		return err
	}
	req.Header.Set("X-Device-Id", "sample")
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusCreated {
		body, _ := io.ReadAll(resp.Body)
		return fmt.Errorf("ingest: %s: %s", resp.Status, bytes.TrimSpace(body))
	}
	return nil
}

func (c client) json(method, path string, in, out any) error {
	var body io.Reader
	if in != nil {
		b, err := json.Marshal(in)
		if err != nil {
			return err
		}
		body = bytes.NewReader(b)
	}
	req, err := http.NewRequest(method, c.base+path, body)
	if err != nil {
		return err
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	b, _ := io.ReadAll(resp.Body)
	if resp.StatusCode/100 != 2 {
		return fmt.Errorf("%s %s: %s: %s", method, path, resp.Status, bytes.TrimSpace(b))
	}
	if out != nil {
		return json.Unmarshal(b, out)
	}
	return nil
}

// header is what every sample record shares: a v6 record from a board with
// a set clock in UTC+1.
func header(recordType uint8, bootID, seq uint32, at time.Time, mac byte) record.Header {
	h := record.Header{
		Magic: record.Magic, FormatVersion: 6, RecordType: recordType,
		HeaderLen: uint16(binary.Size(record.Header{})),
		BootID:    bootID, Seq: seq,
		StartedAtUnixMs: uint64(at.UnixMilli()), StartedAtMillis: uint32(at.UnixMilli() % 86400000),
		TzOffsetMin: 60, TimeValid: 1,
		ScaleMac: [6]byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, mac},
		// "Not known", as the firmware writes it where a field does not apply.
		PumpLeadMs: record.PumpLeadNone, PrePulseTotal: record.PrePulsesNone,
		SetpointDc: record.TempNone, MachineOnMs: record.MachineOnNone, PumpIdleMs: record.PumpIdleNone,
	}
	copy(h.DetectorVersion[:], "0a.9")
	copy(h.FirmwareVersion[:], "0.17.0")
	return h
}

// pack lays a record out as the board does: header, samples, and the crc of
// both in the header's last four bytes.
func pack(h record.Header, samples []record.Sample) []byte {
	var buf bytes.Buffer
	binary.Write(&buf, binary.LittleEndian, &h)
	binary.Write(&buf, binary.LittleEndian, samples)
	raw := buf.Bytes()
	binary.LittleEndian.PutUint32(raw[int(h.HeaderLen)-4:], crc32.ChecksumIEEE(raw))
	return raw
}

// weighing is a dose on the second scale.
func weighing(bootID, seq uint32, at time.Time, grams int32) []byte {
	h := header(record.TypeWeighing, bootID, seq, at, 0x02)
	h.ScaleRole = 1
	h.GramsMg = grams
	h.StableMs = 2500
	return pack(h, nil)
}

// shot draws one pour at ten samples a second: the flow rises over the
// first four seconds to flowGps and creeps up from there until about 36 g
// are in the cup, the pump stops, a few drips follow, and the curve runs on
// flat for the seven seconds the detector waits before it calls a shot
// finished.
//
// The display and lever taps are on (boiler temperature, shot timer, lever,
// time since power-up) and the flowmeter tap is off: no pulse counts.
func shot(rng *rand.Rand, bootID, seq uint32, at time.Time, flowGps float64, warm time.Duration) []byte {
	const dt = 0.1
	target := 36.0 + rng.NormFloat64()*0.4
	var samples []record.Sample
	var w, peak float64 // grams, grams per second
	var stopMs uint32
	var atStop int32
	for i := 0; ; i++ {
		ms := uint32(i * 100)
		t := float64(i) * dt
		f := 0.0
		switch {
		case stopMs == 0:
			f = flowGps * math.Min(1, t/4) * (0.9 + t/100)
			if w >= target {
				stopMs = ms
				atStop = int32(math.Round(w*100)) * 10
			}
		case ms-stopMs < 1500:
			f = 0.25 // drips
		}
		if stopMs != 0 && ms-stopMs > 7000 {
			break
		}
		peak = math.Max(peak, f)
		// The scale reads in steps of 0.01 g.
		mg := int32(math.Round((w+rng.NormFloat64()*0.01)*100)) * 10
		if stopMs != 0 && ms == stopMs {
			mg = atStop
		}
		samples = append(samples, record.Sample{TMs: uint16(ms), WeightMg: mg, TempDc: record.TempNone})
		w += f * dt
	}
	final := samples[len(samples)-1].WeightMg

	h := header(record.TypeShot, bootID, seq, at, 0x01)
	h.StopMs = stopMs
	h.YieldAtStopMg = atStop
	h.YieldFinalMg = final
	h.SettleOffsetMg = final - atStop
	h.PeakFlowMgps = int32(peak * 1000)
	// Mean flow from 5 g in the cup to 80 % of the final weight.
	var t0, t1 uint16
	var w0, w1 int32
	for _, s := range samples {
		if t0 == 0 && s.WeightMg >= 5000 {
			t0, w0 = s.TMs, s.WeightMg
		}
		if t1 == 0 && s.WeightMg >= final/5*4 {
			t1, w1 = s.TMs, s.WeightMg
		}
	}
	h.FlowWinStartMs, h.FlowWinEndMs = uint32(t0), uint32(t1)
	h.MeanFlowMgps = int32(float64(w1-w0) / float64(t1-t0) * 1000)
	h.SampleCount = uint16(len(samples))

	lead := uint32(6500 + rng.Intn(1500)) // lever press to first drip
	h.BoilerTempStartDc = 950
	h.MachineTimerDl = uint16((lead + stopMs + 50) / 100) // the machine's own count of the pump run
	h.PumpLine = record.Pump2Cup
	h.PumpLeadMs = lead
	h.MachineOnMs = uint32(warm.Milliseconds())
	return pack(h, samples)
}
