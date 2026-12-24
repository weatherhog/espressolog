// The boiler-temperature scale for a curve ([{t, w, c}], api.js): whole
// fives around its readings, at least 10 °C tall. null when the curve has
// fewer than two readings, which is every shot recorded without the tap.
export function tempScale(curve) {
  const cs = curve.map((p) => p.c).filter((c) => c != null);
  if (cs.length < 2) return null;
  let lo = Math.floor(Math.min(...cs) / 5) * 5;
  let hi = Math.ceil(Math.max(...cs) / 5) * 5;
  if (hi - lo < 10) hi += 5;
  if (hi - lo < 10) lo -= 5;
  return { lo, hi, step: hi - lo > 40 ? 10 : 5 };
}
