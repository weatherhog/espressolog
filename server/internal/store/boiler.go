package store

import "math"

// The boiler sensor's millivolts as a temperature. The database keeps
// millivolts (shot_sample.ntc_mv); the temperature is worked out here, when
// a shot is served, and stored nowhere, so a better calibration changes
// only these constants.
//
// The model is an NTC against a pull-up: V = supply * R / (R + pull-up),
// R = R25 * exp(beta * (1/T - 1/298.15 K)). Its three constants are fitted,
// not read off parts, and are not the parts' real values: what they are
// fitted to and how far to trust the result is in
// docs/reference/record-format.md, "Boiler sensor: an approximate
// temperature".
const (
	ntcSupplyMV = 3420.0 // fitted
	ntcRatio25  = 29.0   // fitted: R25 over the pull-up
	ntcBeta     = 4960.0 // fitted, kelvin

	// Above this the ADC is out of range and the value is not a measurement
	// (NTC_RANGE_MV in firmware/src/app.h).
	ntcRangeMV = 3100.0
)

// BoilerCelsius converts a boiler-sensor reading to degrees Celsius. ok is
// false for a reading that is not a measurement: above the ADC's range, or
// not positive.
func BoilerCelsius(mv float64) (c float64, ok bool) {
	if mv <= 0 || mv > ntcRangeMV {
		return 0, false
	}
	x := mv / ntcSupplyMV
	r := x / (1 - x) // the NTC's resistance over the pull-up
	return 1/(math.Log(r/ntcRatio25)/ntcBeta+1/298.15) - 273.15, true
}

// addBoilerC gives every sample a boiler_c beside its ntc_mv: the
// temperature rounded to 0.1 °C, or nil where there is no usable reading.
func addBoilerC(samples []map[string]any) {
	for _, s := range samples {
		s["boiler_c"] = nil
		mv, ok := s["ntc_mv"].(int64)
		if !ok {
			continue
		}
		if c, ok := BoilerCelsius(float64(mv)); ok {
			s["boiler_c"] = math.Round(c*10) / 10
		}
	}
}
