/* eslint-disable react-hooks/refs -- The live buffer is a ref read during
   render, on purpose: frames land at 10 Hz and allocating a fresh curve array
   per frame is the cost this screen exists to avoid. forceRender guarantees a
   render per mutation, so the rendered output does track the ref, and without
   the React Compiler nothing memoizes a subtree past a state change.
   Two things would break it, and neither reports an error anywhere:
     - React.memo on LiveChart. It is handed the SAME array identity every
       frame (curve is mutated in place), so a memo would freeze the trace at
       two renders per shot. This is one line away and the 1 Hz idle clock
       below is exactly the observation that tempts someone into it. Don't:
       the geometry pass costs ~0.1 ms.
     - babel-plugin-react-compiler in vite.config.js, which would reach the
       same conclusion on its own. */
import { useEffect, useRef, useState } from "react";
import { T, MONO, SANS, paperBg } from "./tokens.js";
import { Eyebrow, Readout, Panel } from "./components.jsx";
import { fetchCurve } from "./api.js";

// Target box: yield range × time range the trace should exit through.
// Two variables, one glance. Ranges are editable and live in localStorage —
// they're a per-screen aiming aid, not data (the shot records what happened).
// The time band is POUR time, the live chart's clock (the scale, from the
// pour's start), not the machine's: a "25-30 s" recipe counts from pump
// start, ~10 s earlier with pre-infusion. A pump-time band for that recipe,
// such as 22-32, leaves normal shots short of the box on this clock. Saved
// targets (localStorage) win.
const DEFAULT_TARGETS = { y0: 34, y1: 38, t0: 16, t1: 24 };

function loadTargets() {
  try {
    const saved = JSON.parse(localStorage.getItem("pullTargets")) || {};
    // Every edit saves the whole object, so a browser that changed any
    // target before the default moved to pour time still holds the pump-time
    // band 22-32. Drop it once so the pour-time default shows; after that a
    // 22-32 someone types is kept.
    if (!localStorage.getItem("pullTargetsPourTime")) {
      if (saved.t0 === 22 && saved.t1 === 32) { delete saved.t0; delete saved.t1; }
      // Writes get their own try: a failed write must not throw away the
      // saved yield band read above (the outer catch returns the defaults).
      let wrote = false;
      try { localStorage.setItem("pullTargets", JSON.stringify(saved)); wrote = true; }
      catch { /* migrates again next load */ }
      if (wrote) {
        try { localStorage.setItem("pullTargetsPourTime", "1"); }
        catch { /* while the flag write keeps failing, a 22-32 band typed in later is cleared on every load */ }
      }
    }
    return { ...DEFAULT_TARGETS, ...saved };
  }
  catch { return { ...DEFAULT_TARGETS }; }
}

function LiveChart({ curve, ghost, running, targets }) {
  const TARGET_YIELD = [targets.y0, targets.y1];
  const TARGET_TIME = [targets.t0, targets.t1];
  const CW = 760, CH = 400, PAD = { l: 46, r: 16, t: 16, b: 34 };
  const lastT = curve.length ? curve[curve.length - 1].t : 0;
  const lastW = curve.length ? curve[curve.length - 1].w : 0;
  const maxT = Math.max(38, Math.ceil(lastT / 5) * 5 + 5);
  const maxW = Math.max(46, Math.ceil(lastW / 10) * 10 + 10);
  const xs = (t) => PAD.l + (t / maxT) * (CW - PAD.l - PAD.r);
  const ys = (w) => CH - PAD.b - (w / maxW) * (CH - PAD.t - PAD.b);
  const path = (pts) =>
    pts.length ? pts.map((p, i) => `${i ? "L" : "M"}${xs(p.t).toFixed(1)},${ys(p.w).toFixed(1)}`).join(" ") : "";

  const flowPts = [];
  for (let i = 7; i < curve.length; i++) {
    const a = curve[i - 7], b = curve[i];
    if (b.t > a.t) flowPts.push({ t: b.t, w: ((b.w - a.w) / (b.t - a.t)) * (maxW / 4) });
  }

  return (
    <svg viewBox={`0 0 ${CW} ${CH}`} style={{ display: "block", width: "100%" }}>
      <rect x={xs(TARGET_TIME[0])} y={ys(TARGET_YIELD[1])}
        width={xs(TARGET_TIME[1]) - xs(TARGET_TIME[0])}
        height={ys(TARGET_YIELD[0]) - ys(TARGET_YIELD[1])}
        fill={T.flow} opacity="0.09" stroke={T.flow} strokeOpacity="0.45"
        strokeDasharray="3 3" strokeWidth="1" />
      <text x={xs(TARGET_TIME[1]) - 5} y={ys(TARGET_YIELD[1]) - 7} textAnchor="end"
        style={{ fontFamily: MONO, fontSize: 9, fill: T.flow, letterSpacing: "0.1em" }}>TARGET</text>

      <line x1={PAD.l} y1={CH - PAD.b} x2={CW - PAD.r} y2={CH - PAD.b} stroke={T.ink} strokeWidth="1" />
      <line x1={PAD.l} y1={PAD.t} x2={PAD.l} y2={CH - PAD.b} stroke={T.ink} strokeWidth="1" />
      {Array.from({ length: Math.floor(maxT / 5) + 1 }, (_, i) => i * 5).map((t) => (
        <g key={`t${t}`}>
          <line x1={xs(t)} y1={CH - PAD.b} x2={xs(t)} y2={CH - PAD.b + 4} stroke={T.ink} />
          <text x={xs(t)} y={CH - PAD.b + 18} textAnchor="middle"
            style={{ fontFamily: MONO, fontSize: 10, fill: T.inkSoft }}>{t}</text>
        </g>
      ))}
      {Array.from({ length: Math.floor(maxW / 10) + 1 }, (_, i) => i * 10).map((w) => (
        <g key={`w${w}`}>
          <line x1={PAD.l - 4} y1={ys(w)} x2={PAD.l} y2={ys(w)} stroke={T.ink} />
          <text x={PAD.l - 9} y={ys(w) + 3.5} textAnchor="end"
            style={{ fontFamily: MONO, fontSize: 10, fill: T.inkSoft }}>{w}</text>
        </g>
      ))}
      <text x={PAD.l - 9} y={PAD.t + 4} textAnchor="end"
        style={{ fontFamily: MONO, fontSize: 9, fill: T.inkSoft, letterSpacing: "0.1em" }}>G</text>
      <text x={CW - PAD.r} y={CH - 6} textAnchor="end"
        style={{ fontFamily: MONO, fontSize: 9, fill: T.inkSoft, letterSpacing: "0.1em" }}>SECONDS</text>

      {/* ghost — the last shot on this bean, faint behind the live pen */}
      {ghost && <path d={path(ghost)} fill="none" stroke={T.trace} strokeOpacity="0.3"
        strokeWidth="1.5" strokeDasharray="5 4" />}
      <path d={path(flowPts)} fill="none" stroke={T.flow} strokeWidth="1.2" strokeOpacity="0.65" />
      <path d={path(curve)} fill="none" stroke={T.trace} strokeWidth="2.4"
        strokeLinecap="round" strokeLinejoin="round" />
      {running && curve.length > 0 && (
        <circle cx={xs(lastT)} cy={ys(lastW)} r="4.5" fill={T.trace} />
      )}
    </svg>
  );
}

export default function Pull({ shots, beans, activeBeanId, onIngested }) {
  const [, forceRender] = useState(0);
  const [wsUp, setWsUp] = useState(false);
  const [ghost, setGhost] = useState(null);
  const [lastEvent, setLastEvent] = useState(null);
  const [targets, setTargetsState] = useState(loadTargets);
  const setTarget = (key, val) => {
    const next = { ...targets, [key]: val };
    setTargetsState(next);
    // Private mode denies localStorage. Targets then live for this session
    // only, which is a fine outcome for an aiming aid.
    try { localStorage.setItem("pullTargets", JSON.stringify(next)); } catch { /* not persisted */ }
  };

  // A 1 Hz clock, in state. The freshness dots further down are a function of
  // "how long since the last frame", and once both scales go quiet NOTHING
  // else re-renders this screen — so computing them from Date.now() during
  // render would freeze them on their last value. The cup scale sleeps after
  // ~9 min and the panel would go on claiming "● cup scale · IDLE" until you
  // switched tabs. A clock that ticks is what makes a timeout observable.
  // 1 Hz against a 3 s threshold: the dot goes out somewhere between 3 and 4
  // seconds after the last frame, which is as much precision as a status dot
  // deserves.
  const [nowTs, setNowTs] = useState(() => Date.now());
  useEffect(() => {
    const t = setInterval(() => setNowTs(Date.now()), 1000);
    // The target is a tablet, and iPadOS freezes setInterval on screen lock.
    // Without this the dots read whatever they read a minute ago for the
    // first second after wake, which is the moment you are looking at them.
    const wake = () => { if (!document.hidden) setNowTs(Date.now()); };
    document.addEventListener("visibilitychange", wake);
    return () => { clearInterval(t); document.removeEventListener("visibilitychange", wake); };
  }, []);

  // Live buffers in refs: 10 Hz frames shouldn't churn React state objects.
  const live = useRef({
    curve: [], capturing: false, t0: 0,
    yield_mg: 0, state: "—", lastYieldAt: 0,
    dose_mg: 0, lastDoseAt: 0,
    machine: null, lastMachineAt: 0,
  });

  // ghost: last non-excluded shot on the active bean, else last overall
  useEffect(() => {
    const candidates = (shots || []).filter((s) => !s.excluded);
    const g = candidates.find((s) => s.bean_id === activeBeanId) || candidates[0];
    if (g) fetchCurve(g.id).then(setGhost).catch(() => {});
    // Reached only when there is no non-excluded shot at all — first run,
    // still loading, or the last one was just excluded. A bean with no shots
    // of its own still gets a ghost, via the candidates[0] fallback above.
    // eslint-disable-next-line react-hooks/set-state-in-effect
    else setGhost(null);
  }, [shots, activeBeanId]);

  useEffect(() => {
    let sock, closed = false, retry;
    const connect = () => {
      const proto = location.protocol === "https:" ? "wss" : "ws";
      sock = new WebSocket(`${proto}://${location.host}/api/v1/live`);
      sock.onopen = () => setWsUp(true);
      sock.onclose = () => {
        setWsUp(false);
        if (!closed) retry = setTimeout(connect, 3000);
      };
      sock.onmessage = (m) => {
        let f;
        try { f = JSON.parse(m.data); } catch { return; }
        const L = live.current;
        const now = Date.now();
        if (f.ev === "ingested") {
          onIngested();
          if (f.type === 1) setLastEvent("shot stored ✓");
          return;
        }
        if (f.ev === "shot") {
          setLastEvent(f.placement ? "not a shot — cup set down"
            : f.fault ? "scale lost mid-pour — kept but excluded; un-exclude it if the shot was good"
            : f.valid ? (f.disturbed ? "shot complete — disturbed (something on the scale, or the weight stalled while pumping), check the yield and flow" : "shot complete")
            : "rejected (<5 g)");
          return;
        }
        // The machine's own display, off the J5 tap. A screen, not a record:
        // the shot's machine facts come from the spool header. Sent on change
        // plus a 5 s heartbeat (firmware/src/live_display.h), so 15 s of
        // silence means the machine is off or the tap is gone.
        if (f.ev === "machine") {
          L.machine = f;
          L.lastMachineAt = now;
          forceRender((n) => n + 1);
          return;
        }
        if (f.r === 0) {
          L.yield_mg = f.w;
          L.state = f.s;
          L.lastYieldAt = now;
          const active = f.s === "POURING" || f.s === "SETTLING";
          if (active && !L.capturing) {
            L.capturing = true;
            L.t0 = f.t;
            L.curve = [];
            setLastEvent(null);
          }
          if (L.capturing) {
            L.curve.push({ t: (f.t - L.t0) / 1000, w: f.w / 1000 });
            if (!active) L.capturing = false;   // keep the finished curve on screen
          }
        } else if (f.r === 1) {
          L.dose_mg = f.w;
          L.lastDoseAt = now;
        }
        forceRender((n) => n + 1);
      };
    };
    connect();
    return () => { closed = true; clearTimeout(retry); sock?.close(); };
  }, [onIngested]);

  const L = live.current;
  const yieldFresh = nowTs - L.lastYieldAt < 3000;
  const doseFresh = nowTs - L.lastDoseAt < 5000;
  const machineFresh = L.machine && nowTs - L.lastMachineAt < 15000;
  // What the machine display shows, as a readout. At " 95" the display is
  // indistinguishable from the setpoint, so this is labelled as the display,
  // never as a measured boiler temperature.
  const machine = (() => {
    const m = L.machine;
    if (!machineFresh) return { value: "—", unit: "", label: "Machine", color: T.inkSoft };
    if (m.mode === "temp") return { value: String(m.c), unit: "°C", label: "Boiler · display", color: T.ink };
    if (m.mode === "setpoint") return { value: String(m.c), unit: "°C", label: "Setting setpoint", color: T.flow };
    // Steam's 165, or the 95 it is cooling back to: where the boiler is
    // heading, not where it is.
    if (m.mode === "target") return { value: String(m.c), unit: "°C", label: "Heading to · not there yet", color: T.inkSoft };
    if (m.mode === "timer") return { value: (m.dl / 10).toFixed(1), unit: "s", label: "Machine timer", color: T.trace };
    if (m.mode === "blank") return { value: "—", unit: "", label: "Machine display blank", color: T.inkSoft };
    return { value: m.text.trim() || "—", unit: "", label: "Machine display", color: T.trace };
  })();
  const bean = (beans || []).find((b) => b.id === activeBeanId);
  const flow = (() => {
    const c = L.curve;
    if (c.length < 8) return 0;
    const a = c[c.length - 8], b = c[c.length - 1];
    return b.t > a.t ? (b.w - a.w) / (b.t - a.t) : 0;
  })();

  return (
    <div style={{ display: "flex", flexWrap: "wrap", gap: 16, alignItems: "flex-start" }}>
      <Panel style={{ flex: "1 1 480px", minWidth: 0, padding: 10, ...paperBg }}>
        {/* curve is the same array every frame, mutated in place — see the
            top of this file. Do not memoize this component. */}
        <LiveChart curve={L.curve} ghost={ghost} running={L.capturing} targets={targets} />
      </Panel>

      <div style={{ display: "flex", flexDirection: "column", gap: 16, flex: "0 1 260px" }}>
        <Panel style={{ padding: 20 }}>
          <Readout value={(L.yield_mg / 1000).toFixed(1)} unit="g" label="Yield" size={54}
            color={L.capturing ? T.trace : yieldFresh ? T.ink : T.inkSoft} />
          <div style={{ display: "grid", gridTemplateColumns: "1fr 1fr", gap: 14, marginTop: 22 }}>
            <Readout value={L.curve.length ? L.curve[L.curve.length - 1].t.toFixed(1) : "0.0"} label="Sec" size={22} />
            <Readout value={flow.toFixed(2)} label="g/s" size={22} color={T.flow} />
          </div>
        </Panel>

        <Panel style={{ padding: 16 }}>
          <Readout value={machine.value} unit={machine.unit} label={machine.label} size={30}
            color={machine.color} />
        </Panel>

        <Panel style={{ padding: 16 }}>
          <Eyebrow>Status</Eyebrow>
          <div style={{ fontFamily: MONO, fontSize: 12, color: T.ink, lineHeight: 1.9, marginTop: 8 }}>
            <div>{wsUp ? "● server link up" : "○ server link down"}</div>
            <div style={{ color: yieldFresh ? T.ink : T.inkSoft }}>
              {yieldFresh ? `● cup scale · ${L.state}` : "○ cup scale quiet"}
            </div>
            <div style={{ color: doseFresh ? T.ink : T.inkSoft }}>
              {doseFresh ? `● grinder scale · ${(L.dose_mg / 1000).toFixed(1)} g` : "○ grinder scale quiet"}
            </div>
            <div style={{ color: machineFresh ? T.ink : T.inkSoft }}>
              {machineFresh ? "● machine display" : "○ machine display quiet"}
            </div>
            {lastEvent && <div style={{ color: T.flow }}>{lastEvent}</div>}
          </div>
        </Panel>

        <Panel style={{ padding: 16 }}>
          <Eyebrow>Target</Eyebrow>
          <div style={{ display: "grid", gridTemplateColumns: "auto 1fr auto 1fr", gap: 8, alignItems: "center", marginTop: 10 }}>
            {[["y0", "yield"], ["y1", "to"], ["t0", "pour"], ["t1", "to"]].map(([key, label]) => (
              <div key={key} style={{ display: "contents" }}>
                <span style={{ fontFamily: MONO, fontSize: 10, letterSpacing: "0.1em", textTransform: "uppercase", color: T.inkSoft }}>{label}</span>
                <input type="number" step={key.startsWith("y") ? 0.5 : 1} value={targets[key]}
                  onChange={(e) => setTarget(key, +e.target.value)}
                  style={{
                    width: "100%", padding: "6px 8px", fontFamily: MONO, fontSize: 13,
                    fontVariantNumeric: "tabular-nums", color: T.ink, background: T.paper,
                    border: `1px solid ${T.hair}`, borderRadius: 2, outline: "none",
                  }} />
              </div>
            ))}
          </div>
          <div style={{ marginTop: 6, fontFamily: MONO, fontSize: 9.5, color: T.inkSoft, letterSpacing: "0.06em" }}>
            G × SECONDS FROM POUR START — the box the trace should exit through
          </div>
        </Panel>

        <Panel style={{ padding: 16 }}>
          <Eyebrow>In the basket</Eyebrow>
          <div style={{ marginTop: 8, fontFamily: SANS, fontSize: 14, color: bean ? T.ink : T.inkSoft }}>
            {bean ? `${bean.roaster} — ${bean.name}` : "no bean loaded"}
          </div>
          {ghost && (
            <div style={{ marginTop: 6, fontFamily: MONO, fontSize: 10.5, color: T.inkSoft }}>
              ghost: previous shot{bean ? " on this bean" : ""}
            </div>
          )}
        </Panel>
      </div>
    </div>
  );
}
