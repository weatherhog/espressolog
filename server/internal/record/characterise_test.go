package record

import (
	"encoding/binary"
	"errors"
	"flag"
	"fmt"
	"hash/crc32"
	"os"
	"strings"
	"testing"
)

var updateGolden = flag.Bool("update", false, "rewrite testdata/decode-golden.txt from what Decode returns now")

// patterned builds a record of the given version in which every header
// byte differs from its neighbours, so a field read from the wrong offset,
// or left out of the copy into Header, shows up in the decoded value.
func patterned(version uint8, samples, prePulses int) []byte {
	hLen := headerLens[version]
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

func describe(raw []byte) string {
	r, err := Decode(raw)
	if err != nil {
		return fmt.Sprintf("error: %v (newer format: %v)", err, errors.Is(err, ErrNewerFormat))
	}
	return fmt.Sprintf("%+v", *r)
}

// TestDecodeIsUnchanged pins what Decode returns, value for value and
// error for error, for every format version and every way a record is
// turned down. It guards a change to how Decode is written, not what the
// format is: when the format changes on purpose, run
// `go test ./internal/record -run TestDecodeIsUnchanged -update` and read
// the diff of testdata/decode-golden.txt.
func TestDecodeIsUnchanged(t *testing.T) {
	type c struct {
		name string
		raw  []byte
	}
	var cases []c
	add := func(name string, raw []byte) { cases = append(cases, c{name, raw}) }

	for v := uint8(1); v <= FormatVersion; v++ {
		add(fmt.Sprintf("v%d, 3 samples, 7 pulse offsets", v), patterned(v, 3, 7))
		add(fmt.Sprintf("v%d, no samples, no pulse offsets", v), patterned(v, 0, 0))

		raw := patterned(v, 3, 7)
		add(fmt.Sprintf("v%d cut inside the header", v), raw[:headerLens[v]-1])
		add(fmt.Sprintf("v%d one byte short", v), raw[:len(raw)-1])
		add(fmt.Sprintf("v%d one sample too many", v), append(append([]byte(nil), raw...), make([]byte, sampleLen)...))

		raw = patterned(v, 3, 7)
		raw[len(raw)-1] ^= 0xFF
		add(fmt.Sprintf("v%d last byte flipped", v), raw)

		raw = patterned(v, 3, 7)
		binary.LittleEndian.PutUint16(raw[6:], uint16(headerLens[v]+1))
		seal(raw, headerLens[v])
		add(fmt.Sprintf("v%d header_len wrong", v), raw)

		if v >= 4 {
			add(fmt.Sprintf("v%d, 5 pulse offsets (a full group)", v), patterned(v, 2, 5))
			add(fmt.Sprintf("v%d, 256 pulse offsets", v), patterned(v, 1, PrePulsesMax))
			raw = patterned(v, 1, PrePulsesMax)
			binary.LittleEndian.PutUint16(raw[107:], PrePulsesMax+1)
			seal(raw, headerLens[v])
			add(fmt.Sprintf("v%d, 257 pulse offsets", v), raw)
		}
	}

	add("empty", nil)
	add("five bytes", patterned(1, 0, 0)[:5])
	add("six bytes", patterned(1, 0, 0)[:6])
	bad := patterned(6, 1, 0)
	bad[0] ^= 1
	add("bad magic", bad)

	for _, v := range []uint8{0, FormatVersion + 1, maxPlausibleFormat, maxPlausibleFormat + 1, 200} {
		raw := patterned(FormatVersion, 2, 0)
		raw[4] = v
		seal(raw, headerLens[FormatVersion])
		add(fmt.Sprintf("version %d, intact", v), raw)
		raw = append([]byte(nil), raw...)
		raw[len(raw)-1] ^= 0xFF
		add(fmt.Sprintf("version %d, corrupt", v), raw)
		add(fmt.Sprintf("version %d, seven bytes", v), raw[:7])
	}
	// A newer format whose header is longer than any known one.
	longer := make([]byte, 150+2*sampleLen)
	for i := range longer {
		longer[i] = byte(i * 5)
	}
	binary.LittleEndian.PutUint32(longer[0:], Magic)
	longer[4] = FormatVersion + 1
	binary.LittleEndian.PutUint16(longer[6:], 150)
	seal(longer, 150)
	add("newer version, longer header, intact", longer)
	short := append([]byte(nil), longer...)
	binary.LittleEndian.PutUint16(short[6:], headerLenV1-1)
	add("newer version, header_len below any format's", short)
	add("newer version, not a whole number of samples", longer[:len(longer)-3])

	for _, name := range []string{"shot-fw040-timevalid.bin", "shot-fw040-notime.bin", "shot-v6-host.bin", "weighing-v6-host.bin"} {
		add(name, load(t, name))
	}

	var b strings.Builder
	for _, c := range cases {
		fmt.Fprintf(&b, "== %s\n%s\n", c.name, describe(c.raw))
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
	if got == string(want) {
		return
	}
	gl, wl := strings.Split(got, "\n"), strings.Split(string(want), "\n")
	for i := 0; i < len(gl) && i < len(wl); i++ {
		if gl[i] != wl[i] {
			t.Fatalf("Decode changed at line %d of %s (%s)\n got: %.300s\nwant: %.300s",
				i+1, golden, gl[max(i-1, 0)], gl[i], wl[i])
		}
	}
	t.Fatalf("Decode output has %d lines, %s has %d", len(gl), golden, len(wl))
}
