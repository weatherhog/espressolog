package record

import (
	"encoding/binary"
	"errors"
	"flag"
	"fmt"
	"hash/crc32"
	"os"
	"reflect"
	"strings"
	"testing"
)

var updateGolden = flag.Bool("update", false, "rewrite testdata/decode-golden.txt from what Decode returns now")

// patterned builds a record of the given version in which every header
// byte differs from its neighbours, so a field read from the wrong offset,
// or left out of the copy into Header, shows up in the decoded value.
func patterned(version uint8, samples, prePulses int) []byte {
	hLen := formats[version].headerLen
	tail := 0
	if version >= 4 {
		tail = preTailBytes(prePulses)
	}
	raw := make([]byte, hLen+samples*sampleLen+tail)
	for i := range raw {
		raw[i] = byte(i*7 + 3 + int(version))
	}
	binary.LittleEndian.PutUint32(raw[0:], Magic)
	raw[4] = version
	raw[5] = TypeShot
	binary.LittleEndian.PutUint16(raw[6:], uint16(hLen))
	if version >= 4 {
		binary.LittleEndian.PutUint16(raw[107:], uint16(prePulses))
	}
	binary.LittleEndian.PutUint16(raw[hLen-6:], uint16(samples))
	seal(raw, hLen)
	return raw
}

// seal writes the CRC the way the firmware does.
func seal(raw []byte, hLen int) {
	for i := hLen - 4; i < hLen; i++ {
		raw[i] = 0
	}
	binary.LittleEndian.PutUint32(raw[hLen-4:], crc32.ChecksumIEEE(raw))
}

// describe writes what Decode returns, one header field to a line so that
// a change shows as a readable diff, and says whether each slice is nil.
func describe(raw []byte) string {
	r, err := Decode(raw)
	if err != nil {
		return fmt.Sprintf("error: %v (newer format: %v)\n", err, errors.Is(err, ErrNewerFormat))
	}
	var b strings.Builder
	h := reflect.ValueOf(r.Header)
	for i := 0; i < h.NumField(); i++ {
		fmt.Fprintf(&b, "%s %v\n", h.Type().Field(i).Name, h.Field(i).Interface())
	}
	fmt.Fprintf(&b, "Samples nil=%v len=%d\n", r.Samples == nil, len(r.Samples))
	for _, s := range r.Samples {
		fmt.Fprintf(&b, "  %+v\n", s)
	}
	fmt.Fprintf(&b, "NtcMv nil=%v len=%d %v\n", r.NtcMv == nil, len(r.NtcMv), r.NtcMv)
	fmt.Fprintf(&b, "PrePulseMs nil=%v len=%d\n", r.PrePulseMs == nil, len(r.PrePulseMs))
	for i := 0; i < len(r.PrePulseMs); i += 16 {
		fmt.Fprintf(&b, "  %v\n", r.PrePulseMs[i:min(i+16, len(r.PrePulseMs))])
	}
	return b.String()
}

// TestDecodeIsUnchanged pins what Decode returns, value for value and
// error for error, for every format version and every way a record is
// turned down that is listed below. It guards a change to how Decode is
// written, not what the format is: when the format changes on purpose, run
// `go test ./internal/record -run TestDecodeIsUnchanged -update` in server/
// and read the diff of testdata/decode-golden.txt.
func TestDecodeIsUnchanged(t *testing.T) {
	type c struct {
		name string
		raw  []byte
	}
	var cases []c
	add := func(name string, raw []byte) { cases = append(cases, c{name, raw}) }

	for v := uint8(1); v <= FormatVersion; v++ {
		// Below v4 a record has no pulse offsets and patterned ignores them.
		add(fmt.Sprintf("v%d, 3 samples (and 7 pulse offsets from v4)", v), patterned(v, 3, 7))
		add(fmt.Sprintf("v%d, no samples, no pulse offsets", v), patterned(v, 0, 0))

		// Every other record here is a shot, which in v1 is the same
		// number as the version.
		raw := patterned(v, 1, 0)
		raw[5] = TypeWeighing
		seal(raw, formats[v].headerLen)
		add(fmt.Sprintf("v%d, a weighing", v), raw)

		raw = patterned(v, 3, 7)
		add(fmt.Sprintf("v%d cut inside the header", v), raw[:formats[v].headerLen-1])
		add(fmt.Sprintf("v%d one byte short", v), raw[:len(raw)-1])
		add(fmt.Sprintf("v%d ten trailing bytes", v), append(append([]byte(nil), raw...), make([]byte, sampleLen)...))

		raw = patterned(v, 3, 7)
		raw[len(raw)-1] ^= 0xFF
		add(fmt.Sprintf("v%d last byte flipped", v), raw)

		raw = patterned(v, 3, 7)
		binary.LittleEndian.PutUint16(raw[6:], uint16(formats[v].headerLen+1))
		seal(raw, formats[v].headerLen)
		add(fmt.Sprintf("v%d header_len wrong", v), raw)
		// Two things wrong: which one is reported is part of the behaviour.
		add(fmt.Sprintf("v%d header_len wrong and one byte short", v), raw[:len(raw)-1])

		if v >= 4 {
			add(fmt.Sprintf("v%d, 5 pulse offsets (a full group)", v), patterned(v, 2, 5))
			add(fmt.Sprintf("v%d, 256 pulse offsets", v), patterned(v, 1, PrePulsesMax))
			raw = patterned(v, 1, PrePulsesMax)
			binary.LittleEndian.PutUint16(raw[107:], PrePulsesMax+1)
			seal(raw, formats[v].headerLen)
			add(fmt.Sprintf("v%d, 257 pulse offsets", v), raw)
			binary.LittleEndian.PutUint16(raw[107:], 300)
			seal(raw, formats[v].headerLen)
			add(fmt.Sprintf("v%d, 300 pulse offsets in a record sized for 256", v), raw)
		}
	}

	add("empty", nil)
	add("five bytes", patterned(1, 0, 0)[:5])
	add("six bytes", patterned(1, 0, 0)[:6])
	bad := patterned(6, 1, 0)
	bad[0] ^= 1
	add("bad magic", bad)

	// Versions this server does not know. Written as numbers, not
	// FormatVersion, so that a format bump adds cases and renames none; a
	// number that becomes known (9, with format v9) leaves the list.
	for _, v := range []uint8{0, maxPlausibleFormat, maxPlausibleFormat + 1, 200} {
		raw := patterned(6, 2, 0)
		raw[4] = v
		seal(raw, headerLenV6)
		add(fmt.Sprintf("version %d, intact", v), raw)
		raw = append([]byte(nil), raw...)
		raw[len(raw)-1] ^= 0xFF
		add(fmt.Sprintf("version %d, corrupt", v), raw)
		add(fmt.Sprintf("version %d, seven bytes", v), raw[:7])
	}
	// A newer format, with a header longer than any known one. Each of the
	// records after the first fails one of the checks and passes the rest.
	newer := func(hLen, total int) []byte {
		raw := make([]byte, total)
		for i := range raw {
			raw[i] = byte(i * 5)
		}
		binary.LittleEndian.PutUint32(raw[0:], Magic)
		raw[4] = FormatVersion + 1
		binary.LittleEndian.PutUint16(raw[6:], uint16(hLen))
		return raw
	}
	raw := newer(200, 200+2*sampleLen)
	seal(raw, 200)
	add("newer version, longer header, intact", raw)
	raw = newer(headerLenV1-9, headerLenV1-9+2*sampleLen)
	seal(raw, headerLenV1-9)
	add("newer version, header_len below any format's", raw)
	raw = newer(200, 200+2*sampleLen+3)
	seal(raw, 200)
	add("newer version, not a whole number of samples", raw)
	raw = newer(200, 200+2*sampleLen)
	seal(raw, 200)
	binary.LittleEndian.PutUint16(raw[6:], uint16(len(raw)+10))
	add("newer version, header_len beyond the record", raw)
	raw = newer(200, 200+2*sampleLen)
	seal(raw, 200)
	raw[len(raw)-1] ^= 0xFF
	add("newer version, crc wrong", raw)

	for _, name := range []string{"shot-fw040-timevalid.bin", "shot-fw040-notime.bin", "shot-v6-host.bin", "weighing-v6-host.bin", "shot-v9-host.bin", "weighing-v9-host.bin"} {
		add(name, load(t, name))
	}

	var b strings.Builder
	for _, c := range cases {
		fmt.Fprintf(&b, "== %s\n%s", c.name, describe(c.raw))
	}
	got := b.String()

	const golden = "testdata/decode-golden.txt"
	if *updateGolden {
		if err := os.WriteFile(golden, []byte(got), 0o644); err != nil {
			t.Fatal(err)
		}
		return
	}
	want, err := os.ReadFile(golden)
	if err != nil {
		t.Fatal(err)
	}
	// A checkout that turned the line ends into CRLF still compares.
	want = []byte(strings.ReplaceAll(string(want), "\r\n", "\n"))
	if got == string(want) {
		return
	}
	gl, wl := strings.Split(got, "\n"), strings.Split(string(want), "\n")
	name := ""
	for i := 0; i < len(gl) && i < len(wl); i++ {
		if strings.HasPrefix(gl[i], "== ") {
			name = gl[i]
		}
		if gl[i] != wl[i] {
			t.Fatalf("Decode changed at line %d of %s (%.100s)\n got: %.300s\nwant: %.300s",
				i+1, golden, name, gl[i], wl[i])
		}
	}
	t.Fatalf("Decode output has %d lines, %s has %d", len(gl), golden, len(wl))
}
