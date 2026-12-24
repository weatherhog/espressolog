// The boiler-temperature scale for a curve ([{t, w, c}], api.js): whole
// fives around its readings and at least 10 °C tall, or whole tens when it
// spans more than 40 °C, so every tick from lo to hi lands on the scale.
// null when the curve has fewer than two readings, which is every shot
// recorded without the tap.
export function tempScale(curve) {
  const cs = curve.map((p) => p.c).filter((c) => c != null);
  if (cs.length < 2) return null;
  const min = Math.min(...cs), max = Math.max(...cs);
  let lo = Math.floor(min / 5) * 5;
  let hi = Math.ceil(max / 5) * 5;
  if (hi - lo < 10) hi += 5;
  if (hi - lo < 10) lo -= 5;
  if (hi - lo <= 40) return { lo, hi, step: 5 };
  return { lo: Math.floor(min / 10) * 10, hi: Math.ceil(max / 10) * 10, step: 10 };
}

// The temperature line as an SVG path, through the scaling functions x(t)
// and y(c). The pen lifts where a sample has no reading, and a reading with
// none on either side is left out: a lone point draws nothing.
export function tempPath(curve, x, y) {
  let d = "";
  let pen = false;
  curve.forEach((p, i) => {
    if (p.c == null) { pen = false; return; }
    if (!pen && curve[i + 1]?.c == null) return;
    d += `${pen ? "L" : "M"}${x(p.t).toFixed(1)},${y(p.c).toFixed(1)} `;
    pen = true;
  });
  return d.trim();
}
