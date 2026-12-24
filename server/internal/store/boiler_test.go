package store

import (
	"math"
	"testing"
)

func TestBoilerCelsius(t *testing.T) {
	// The points the fit rests on (docs/reference/record-format.md): the
	// mean reading at rest at a setpoint of 95, and two heat-up pairs.
	for _, tc := range []struct {
		mv, want, tol float64
	}{
		{1887, 95, 0.5},
		{2355, 79, 1.0},
		{2649, 70, 2.0},
	} {
		got, ok := BoilerCelsius(tc.mv)
		if !ok || math.Abs(got-tc.want) > tc.tol {
			t.Errorf("BoilerCelsius(%v) = %.2f, %v; want %v within %v", tc.mv, got, ok, tc.want, tc.tol)
		}
	}
	// The voltage falls as the boiler heats.
	prev := math.Inf(1)
	for mv := 1500.0; mv <= 3100; mv += 50 {
		c, ok := BoilerCelsius(mv)
		if !ok || c >= prev {
			t.Fatalf("BoilerCelsius(%v) = %.2f, %v after %.2f: not falling", mv, c, ok, prev)
		}
		prev = c
	}
	for _, mv := range []float64{3101, 3176, 0, -5} {
		if c, ok := BoilerCelsius(mv); ok {
			t.Errorf("BoilerCelsius(%v) = %.2f, want no value", mv, c)
		}
	}
}

func TestAddBoilerC(t *testing.T) {
	samples := []map[string]any{
		{"t_ms": int64(0), "ntc_mv": nil},
		{"t_ms": int64(100), "ntc_mv": int64(1887)},
		{"t_ms": int64(200), "ntc_mv": int64(3176)},
		{"t_ms": int64(300)},
	}
	addBoilerC(samples)
	if samples[0]["boiler_c"] != nil || samples[2]["boiler_c"] != nil || samples[3]["boiler_c"] != nil {
		t.Errorf("no reading, a reading above the range and a missing column must give nil: %v", samples)
	}
	c, ok := samples[1]["boiler_c"].(float64)
	if !ok || c != math.Round(c*10)/10 || math.Abs(c-95) > 0.5 {
		t.Errorf("boiler_c = %v, want about 95 rounded to 0.1", samples[1]["boiler_c"])
	}
}
