// sample fills a NEW database with made-up shots, so the web app and the
// analysis scripts have something to show without a board or a machine.
//
// Everything goes in through the server's own handlers: the records are
// packed binaries in the newest format (record.FormatVersion) posted to the ingest endpoint, and the bean, each
// shot's grind setting and the tastings go through the API endpoints the
// web app uses. Nothing is written to the database directly, so what comes
// out is what the server makes of such records.
//
// The curves are drawn, not measured, and the header fields a detector
// would have computed are worked out from the drawn curve by the detector's
// rules (firmware/src/detector.h). They are plausible and no more: do not
// read anything about espresso out of them. Every record is ingested under
// the device id "sample".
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
	"strings"
	"time"

	espressolog "espressolog"
	"espressolog/internal/api"
	"espressolog/internal/live"
	"espressolog/internal/record"
	"espressolog/internal/store"
)

func main() {
	dbPath := flag.String("db", "sample.db", "database file to create; must not exist")
	days := flag.Int("days", 12, fmt.Sprintf("how many days of shots, two a day; 1 to %d", maxDays))
	flag.Parse()
	log.SetOutput(io.Discard) // the ingest handler logs every record
	n, err := run(*dbPath, *days, time.Now())
	if err != nil {
		fmt.Fprintln(os.Stderr, "sample:", err)
		os.Exit(1)
	}
	fmt.Printf("%s: %d shots, each with dose, bean, grind setting and a tasting.\n", *dbPath, n)
	fmt.Printf("Look at them:  go run ./cmd/espressolog -db %s   then http://localhost:8080\n", *dbPath)
}

// The shot list is read back in one request and the API serves at most 1000
// shots in one, so the number of days is kept well under that.
const maxDays = 100

// run creates dbPath and fills it with two shots a day for `days` days, the
// last of them on the UTC day before now. It returns how many shots it
// made. If it fails, it removes the file again.
func run(dbPath string, days int, now time.Time) (shots int, err error) {
	if days < 1 || days > maxDays {
		return 0, fmt.Errorf("-days must be 1 to %d", maxDays)
	}
	// Never into a database that exists: it might be the real one. The
	// SQLite driver cuts a name at a "?" and reads "file:" as a URI, so
	// with either the file it opens is not the one claimed here.
	if strings.Contains(dbPath, "?") || strings.HasPrefix(dbPath, "file:") {
		return 0, fmt.Errorf("%s: give a plain file name", dbPath)
	}
	claim, err := os.OpenFile(dbPath, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0o644)
	if errors.Is(err, os.ErrExist) {
		return 0, fmt.Errorf("%s exists; sample data only goes into a new file (delete it to start again)", dbPath)
	}
	if err != nil {
		return 0, err
	}
	claim.Close()
	st, err := store.Open(dbPath, espressolog.Migrations)
	if err != nil {
		os.Remove(dbPath)
		return 0, err
	}
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		st.Close()
		os.Remove(dbPath)
		return 0, err
	}
	srv := &http.Server{Handler: api.New(st, live.New(""))}
	go srv.Serve(ln)
	defer func() {
		srv.Close()
		st.Close()
		if err != nil {
			// This run made the file, so a half-filled one is its to remove.
			for _, suffix := range []string{"", "-wal", "-shm"} {
				os.Remove(dbPath + suffix)
			}
		}
	}()
	c := client{base: "http://" + ln.Addr().String()}

	// The file was empty when it was claimed, and so is the database. Checked
	// all the same, because everything below edits every shot it finds.
	var before []struct{}
	if err := c.json("GET", "/api/v1/shots?limit=1", nil, &before); err != nil {
		return 0, err
	}
	if len(before) != 0 {
		return 0, fmt.Errorf("%s already holds shots", dbPath)
	}

	var bean struct {
		ID int64 `json:"id"`
	}
	if err := c.json("POST", "/api/v1/beans", map[string]any{
		"roaster": "Sample Roasters", "name": "Sample Espresso",
		"notes": "Made-up data from `make sample`.",
	}, &bean); err != nil {
		return 0, err
	}

	// The same numbers every run, so two people looking at sample data see
	// the same shots.
	rng := rand.New(rand.NewSource(1))
	u := now.UTC()
	day0 := time.Date(u.Year(), u.Month(), u.Day(), 0, 0, 0, 0, time.UTC).AddDate(0, 0, -days)
	for d := 0; d < days; d++ {
		// Each morning the board starts at 07:00 and the machine is
		// switched on at 07:05. Shots at 07:30 and 07:35.
		day := day0.AddDate(0, 0, d)
		m := morning{bootID: uint32(0x5a000000 + d), boardOn: day.Add(7 * time.Hour),
			machineOn: day.Add(7*time.Hour + 5*time.Minute)}
		// The grinder was set finer after the fourth day.
		flow := 1.9
		if d >= 4 {
			flow = 1.6
		}
		for i := 0; i < 2; i++ {
			at := day.Add(7*time.Hour + time.Duration(30+5*i)*time.Minute)
			dose := 18000 + int32(rng.Intn(21)-10)*10
			w := m.weighing(at.Add(-70*time.Second), dose)
			// Within three standard deviations: the pour has to end.
			vary := math.Max(-3, math.Min(3, rng.NormFloat64()))
			sh, err := m.shot(rng, at, flow*(1+vary*0.06))
			if err != nil {
				return 0, err
			}
			for _, raw := range [][]byte{w, sh} {
				if err := c.ingest(raw); err != nil {
					return 0, err
				}
			}
		}
	}

	// What the person at the machine enters afterwards, for every shot.
	var list []struct {
		ID        int64  `json:"id"`
		StartedAt string `json:"started_at"`
	}
	if err := c.json("GET", fmt.Sprintf("/api/v1/shots?limit=%d", days*2+1), nil, &list); err != nil {
		return 0, err
	}
	if len(list) != days*2 {
		return 0, fmt.Errorf("the server lists %d shots, want the %d just sent", len(list), days*2)
	}
	changed := day0.AddDate(0, 0, 4).Format(time.RFC3339)
	for i, sh := range list {
		dial := 7.9
		if sh.StartedAt >= changed {
			dial = 7.6
		}
		if err := c.json("PATCH", fmt.Sprintf("/api/v1/shots/%d", sh.ID),
			map[string]any{"bean_id": bean.ID, "grind_dial": dial}, nil); err != nil {
			return 0, err
		}
		if err := c.json("POST", fmt.Sprintf("/api/v1/shots/%d/tasting", sh.ID), map[string]any{
			"overall": 6 + i%3, "balance": "balanced", "notes": "Sample tasting.",
		}, nil); err != nil {
			return 0, err
		}
	}
	// The bag in the hopper: a shot that arrives from now on gets this bean
	// without anyone naming it. The loading is stamped with the time of the
	// request, which is after every shot above, so it gives none of them
	// their bean; the requests above did.
	if err := c.json("POST", fmt.Sprintf("/api/v1/beans/%d/load", bean.ID), nil, nil); err != nil {
		return 0, err
	}
	return len(list), nil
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

// morning is one day's session: one boot of the board, one power-up of the
// machine, one run of sequence numbers.
type morning struct {
	bootID    uint32
	seq       uint32
	boardOn   time.Time
	machineOn time.Time
}

// header is what every sample record shares: a record in the newest format
// the server decodes, with the NTC tap off, from a board with a set clock
// in UTC+1. Format v9 has no firmware yet; the version string below is
// the release planned to write it.
func (m *morning) header(recordType uint8, at time.Time, mac byte) record.Header {
	h := record.Header{
		Magic: record.Magic, FormatVersion: record.FormatVersion, RecordType: recordType,
		HeaderLen: uint16(binary.Size(record.Header{})),
		BootID:    m.bootID, Seq: m.seq,
		StartedAtUnixMs: uint64(at.UnixMilli()), StartedAtMillis: uint32(at.Sub(m.boardOn).Milliseconds()),
		TzOffsetMin: 60, TimeValid: 1,
		ScaleMac: [6]byte{0xaa, 0xbb, 0xcc, 0xdd, 0xee, mac},
		// "Not known", as the firmware writes it where a field does not apply.
		PumpLeadMs: record.PumpLeadNone, PrePulseTotal: record.PrePulsesNone,
		SetpointDc: record.TempNone, MachineOnMs: record.MachineOnNone, PumpIdleMs: record.PumpIdleNone,
		TargetPressMs: record.TargetPressNone, TargetYieldMg: record.TargetYieldNone,
		TargetDoseMg: record.TargetDoseNone, NtcStartMv: record.NtcNone,
	}
	m.seq++
	copy(h.DetectorVersion[:], "0a.9")
	copy(h.FirmwareVersion[:], "0.23.0")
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
func (m *morning) weighing(at time.Time, grams int32) []byte {
	h := m.header(record.TypeWeighing, at, 0x02)
	h.ScaleRole = 1
	h.GramsMg = grams
	h.StableMs = 2500
	return pack(h, nil)
}

// The detector's constants this file works with (firmware/src/detector.h).
const (
	sampleMs     = 100  // the scale reports ten times a second
	stopWindowMs = 2000 // STOP_WINDOW_MS
	stopDeltaMg  = 300  // STOP_DELTA_MG
	settleMs     = 5000 // SETTLE_MS
	flowWindowMs = 700  // FLOW_WINDOW_MS
	pourFlowMgps = 300  // POUR_FLOW_MGPS
)

// shot draws one pour and fills the header in from it.
//
// The curve, at ten samples a second: an empty cup for a second, then the
// flow sets in, climbs for four seconds towards flowGps and creeps up from
// there, until about 36 g are in the cup. Then the pump stops: the flow
// runs out over one second and a few drips follow.
//
// The record, by the detector's rules: it begins at the first sample where
// the weight has risen faster than 0.3 g/s over 0.7 s; the stop is where
// the weight first stays within 0.3 g for 2 s, dated at the start of those
// 2 s; the record ends 5 s after that was seen, so 7 s after the stop, and
// its last weight is the final yield; the mean flow runs from 5 g to 80 %
// of the final yield, and the peak is the steepest 0.7 s. Three of these
// curves, run through the firmware's detector (firmware/test/host, `make
// replay`), came back with the same start, stop, yields, flows and window.
//
// The display and lever taps are on (boiler temperature, shot timer, lever,
// time since power-up) and the flowmeter tap is off: no pulse counts.
func (m *morning) shot(rng *rand.Rand, at time.Time, flowGps float64) ([]byte, error) {
	const dt = sampleMs / 1000.0
	const empty = 10 // samples of an empty cup before the flow sets in
	target := 36.0 + rng.NormFloat64()*0.4
	var mg []int32
	w, pumpOff, stop := 0.0, -1, -1
	for i := 0; stop < 0 || i <= stop+(stopWindowMs+settleMs)/sampleMs; i++ {
		// A shot the detector does not cut short: it forces a stop at 60 s.
		if i > 500 {
			return nil, fmt.Errorf("a sample shot at %.2f g/s ran past 50 s", flowGps)
		}
		t := float64(i-empty) * dt
		f := 0.0
		switch {
		case i < empty:
		case pumpOff < 0:
			f = flowGps * (0.3 + 0.7*math.Min(1, t/4)) * (0.9 + t/100)
			if w >= target {
				pumpOff = i
			}
		case i-pumpOff < 10:
			f = flowGps * (1 - float64(i-pumpOff)/10)
		case i-pumpOff < 25:
			f = 0.1 // drips
		}
		// The scale reads in steps of 0.01 g.
		mg = append(mg, int32(math.Round((w+rng.NormFloat64()*0.01)*100))*10)
		w += f * dt
		back := i - stopWindowMs/sampleMs
		if stop < 0 && pumpOff >= 0 && back >= 0 && abs32(mg[i]-mg[back]) < stopDeltaMg {
			stop = back
		}
	}

	// Where the record begins.
	first := -1
	for i := flowWindowMs / sampleMs; i < len(mg) && first < 0; i++ {
		if (mg[i]-mg[i-flowWindowMs/sampleMs])*1000/flowWindowMs > pourFlowMgps {
			first = i
		}
	}
	if first < 0 || first >= stop {
		return nil, fmt.Errorf("a sample shot at %.2f g/s has no pour onset", flowGps)
	}
	mg, stop = mg[first:], stop-first

	samples := make([]record.Sample, len(mg))
	final := mg[len(mg)-1]
	var peak int32
	for i, v := range mg {
		samples[i] = record.Sample{TMs: uint16(i * sampleMs), WeightMg: v, TempDc: record.TempNone}
		if back := i - flowWindowMs/sampleMs; back >= 0 {
			peak = max(peak, (v-mg[back])*1000/flowWindowMs)
		}
	}
	h := m.header(record.TypeShot, at, 0x01)
	h.StopMs = uint32(stop * sampleMs)
	h.YieldAtStopMg = mg[stop]
	h.YieldFinalMg = final
	h.SettleOffsetMg = final - mg[stop]
	h.PeakFlowMgps = peak
	i0, i1 := -1, -1
	for i, v := range mg {
		if i0 < 0 && v >= 5000 {
			i0 = i
		}
		if i1 < 0 && v >= final*8/10 {
			i1 = i
		}
	}
	if i0 < 0 || i1 <= i0 {
		return nil, fmt.Errorf("a sample shot of %d mg has no flow window", final)
	}
	h.FlowWinStartMs, h.FlowWinEndMs = uint32(i0*sampleMs), uint32(i1*sampleMs)
	h.MeanFlowMgps = (mg[i1] - mg[i0]) * 1000 / int32((i1-i0)*sampleMs)
	h.SampleCount = uint16(len(samples))

	lead := uint32(6500 + rng.Intn(1500)) // lever press to first drip
	h.BoilerTempStartDc = 950
	h.MachineTimerDl = uint16((lead + h.StopMs + 50) / 100) // the machine's own count of the pump run
	h.PumpLine = record.Pump2Cup
	h.PumpLeadMs = lead
	h.MachineOnMs = uint32(at.Sub(m.machineOn).Milliseconds()) - lead // power-up to the press
	return pack(h, samples), nil
}

func abs32(v int32) int32 {
	if v < 0 {
		return -v
	}
	return v
}
