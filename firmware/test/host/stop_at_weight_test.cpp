// Host test for stop_at_weight.h: when the stop press fires, and when not.
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/stop_at_weight.h"
#include "shot_346.h"
#include "shot_curves.h"
#include <cstdio>
#include <cassert>
#include <initializer_list>
#include <cstdint>
#include <vector>

using namespace saw;

static Inputs pour(uint32_t t_ms, int32_t yield_mg, int32_t flow = 2000) {
  Inputs in{};
  in.now_ms = t_ms + 50;
  in.sample_ms = t_ms;
  in.pouring = true;
  in.pour_start_ms = 0;
  in.yield_mg = yield_mg;
  in.flow_mgps = flow;
  in.lever = 2;
  in.lever_known = true;
  in.lead_ms = 12000;
  in.run_known = true;
  in.press_vs_run_ms = 200;
  in.hand_pressed = false;
  in.display_counting = true;
  in.flow_counting = true;
  return in;
}

int main() {
  Config c;
  c.target_mg = 36000;          // drip 400, lag 500 by default
  // threshold at 2 g/s: 36000 - (1000 + 400) = 34600
  assert(Controller::threshold(c, 2000) == 34600);
  printf("1. threshold OK\n");

  // 2. A normal shot: fires once, on the second sample over the threshold.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 30000)) == Action::NONE);
    assert(k.step(c, pour(20100, 34600)) == Action::NONE);   // first over
    assert(k.step(c, pour(20200, 34800)) == Action::FIRE);   // confirmed
    assert(k.finished());
    assert(k.step(c, pour(20300, 35000)) == Action::NONE);   // never twice
    printf("2. fires once, confirmed OK\n");
  }

  // 3. One sample over, then under: the streak resets.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k.step(c, pour(20000, 34700)) == Action::NONE);
    assert(k.step(c, pour(20100, 34000)) == Action::NONE);
    assert(k.step(c, pour(20200, 34700)) == Action::NONE);
    assert(k.step(c, pour(20300, 34800)) == Action::FIRE);
    printf("3. a single spike does not fire OK\n");
  }

  // 4. The pump not running on both signals: no press, and nothing more.
  {
    Controller k; k.newShot();
    Inputs a = pour(20000, 35000), b = pour(20100, 35100);
    b.flow_counting = false;
    assert(k.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k.step(c, a) == Action::NONE);
    assert(k.step(c, b) == Action::PUMP_STOPPED);
    assert(k.step(c, pour(20200, 35200)) == Action::NONE);   // done for this shot
    Controller k2; k2.newShot();
    Inputs d = pour(20100, 35100); d.display_counting = false;
    assert(k2.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k2.step(c, pour(20000, 35000)) == Action::NONE);
    assert(k2.step(c, d) == Action::PUMP_STOPPED);
    printf("4. pump-running check OK\n");
  }

  // 5. Nothing in the first MIN_POUR_MS (a knock at the start).
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(1000, 40000)) == Action::NONE);
    assert(k.step(c, pour(1100, 40000)) == Action::NONE);
    assert(k.step(c, pour(MIN_POUR_MS - 1, 40000)) == Action::NONE);
    assert(!k.finished());
    printf("5. early pour ignored OK\n");
  }

  // 6. No lever seen, a hot-water draw, target off, not pouring: nothing.
  {
    Controller k; k.newShot();
    Config off; off.target_mg = 0;
    Inputs ok = pour(20000, 40000);
    assert(k.step(off, ok) == Action::NONE && k.step(off, ok) == Action::NONE);
    ok.pouring = false;
    assert(k.step(c, ok) == Action::NONE && k.step(c, ok) == Action::NONE);
    assert(!k.finished());
    printf("6. preconditions OK\n");
  }

  // 7. Flow outside the pour band (a lift, a knock): no press.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 36000, MIN_FLOW_MGPS - 1)) == Action::NONE);
    assert(k.step(c, pour(20100, 36000, MIN_FLOW_MGPS - 1)) == Action::NONE);
    assert(k.step(c, pour(20200, 36000, MAX_FLOW_MGPS + 1)) == Action::NONE);
    assert(k.step(c, pour(20300, 36000, MAX_FLOW_MGPS + 1)) == Action::NONE);
    assert(!k.finished());
    printf("7. flow band OK\n");
  }

  // 8. A stale sample over the threshold is skipped: the crossing's
  // confirming sample may still follow within the window.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k.step(c, pour(20000, 34700)) == Action::NONE);
    Inputs old = pour(20100, 34800); old.now_ms = old.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(k.step(c, old) == Action::NONE);
    assert(k.step(c, pour(20200, 34900)) == Action::FIRE);
    Controller k2; k2.newShot();             // exactly at the age limit is still fresh
    assert(k2.step(c, pour(19900, 30000)) == Action::NONE);
    Inputs edge = pour(20000, 34700); edge.now_ms = edge.sample_ms + MAX_SAMPLE_AGE_MS;
    assert(k2.step(c, edge) == Action::NONE);
    assert(k2.step(c, pour(20100, 34800)) == Action::FIRE);
    printf("8. stale sample skipped OK\n");
  }

  // 9. A new shot re-arms. 2Cup, hot water or no lever: never pressed.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k.step(c, pour(20000, 35000)) == Action::NONE);
    assert(k.step(c, pour(20100, 35000)) == Action::FIRE);
    k.newShot();
    assert(!k.finished());
    for (uint8_t lv : {0, 1, 3}) {
      Controller m; m.newShot();
      Inputs a = pour(20000, 35000), b = pour(20100, 35000);
      a.lever = b.lever = lv;
      assert(m.step(c, pour(19900, 30000)) == Action::NONE);
      assert(m.step(c, a) == Action::NONE);
      assert(m.step(c, b) == Action::NOT_PINNED);
    }
    printf("9. new shot, 2Cup only OK\n");
  }

  // 10. Higher flow presses earlier.
  assert(Controller::threshold(c, 4000) < Controller::threshold(c, 1000));
  printf("10. flow-scaled lead OK\n");

  // 11. Pinning: an old press, or one that does not match the run.
  {
    struct { bool known; uint32_t lead; bool run; int32_t d; bool ok; } cases[] = {
      { true, 12000, true, 200, true },
      { true, LEAD_MAX_MS, true, RUN_MATCH_MS, true },
      { true, LEAD_MAX_MS, true, -RUN_MATCH_MS, true },
      { true, LEAD_MAX_MS + 1, true, 0, false },       // a flush's press long before
      { false, 12000, true, 0, false },
      { true, 12000, false, 0, false },                 // no counting run
      { true, 12000, true, RUN_MATCH_MS + 1, false },   // press does not start this run
      { true, 12000, true, -RUN_MATCH_MS - 1, false },
    };
    for (auto& t : cases) {
      Controller k; k.newShot();
      Inputs a = pour(20000, 35000), b = pour(20100, 35000);
      a.lever_known = b.lever_known = t.known; a.lead_ms = b.lead_ms = t.lead;
      a.run_known = b.run_known = t.run; a.press_vs_run_ms = b.press_vs_run_ms = t.d;
      assert(k.step(c, pour(19900, 30000)) == Action::NONE);
      assert(k.step(c, a) == Action::NONE);
      assert(k.step(c, b) == (t.ok ? Action::FIRE : Action::NOT_PINNED));
    }
    printf("11. pinned to this shot's press OK\n");
  }

  // 12. A hand press during the pour ends it at once, before the threshold.
  {
    Controller k; k.newShot();
    Inputs h = pour(15000, 20000); h.hand_pressed = true;
    assert(k.step(c, h) == Action::HAND);
    assert(k.finished());
    assert(k.step(c, pour(20000, 36000)) == Action::NONE);
    assert(k.step(c, pour(20100, 36000)) == Action::NONE);
    printf("12. hand press OK\n");
  }

  // 13. Both pump signals off; boundaries of the pour time and the flow band.
  {
    Controller k; k.newShot();
    Inputs a = pour(20000, 35000), b = pour(20100, 35000);
    b.display_counting = b.flow_counting = false;
    assert(k.step(c, pour(19900, 30000)) == Action::NONE);
    assert(k.step(c, a) == Action::NONE);
    assert(k.step(c, b) == Action::PUMP_STOPPED);
    Controller m; m.newShot();
    assert(m.step(c, pour(MIN_POUR_MS, 30000)) == Action::NONE);   // judged from 5 s on
    assert(m.step(c, pour(MIN_POUR_MS + 100, 35000)) == Action::NONE);
    assert(m.step(c, pour(MIN_POUR_MS + 200, 35000)) == Action::FIRE);
    Controller g; g.newShot();             // crossed before 5 s opens: LATE
    assert(g.step(c, pour(MIN_POUR_MS - 400, 34000)) == Action::NONE);   // last below: 400 ms back
    assert(g.step(c, pour(MIN_POUR_MS - 200, 35000)) == Action::NONE);   // over, too early
    assert(g.step(c, pour(MIN_POUR_MS, 36000)) == Action::NONE);        // no below before
    assert(g.step(c, pour(MIN_POUR_MS + 100, 36200)) == Action::LATE);
    Controller g2; g2.newShot();           // crossed right at 5 s: in time
    assert(g2.step(c, pour(MIN_POUR_MS - 100, 34000)) == Action::NONE);
    assert(g2.step(c, pour(MIN_POUR_MS, 34700)) == Action::NONE);
    assert(g2.step(c, pour(MIN_POUR_MS + 100, 34900)) == Action::FIRE);
    Controller f; f.newShot();
    // Both edges of the flow band count (thresholds 35.5 g and 32.1 g).
    assert(f.step(c, pour(19900, 35400, MIN_FLOW_MGPS)) == Action::NONE);
    assert(f.step(c, pour(20000, 35600, MIN_FLOW_MGPS)) == Action::NONE);
    assert(f.step(c, pour(20100, 35700, MIN_FLOW_MGPS)) == Action::FIRE);
    Controller h; h.newShot();
    assert(h.step(c, pour(19900, 32000, MAX_FLOW_MGPS)) == Action::NONE);
    assert(h.step(c, pour(20000, 32500, MAX_FLOW_MGPS)) == Action::NONE);
    assert(h.step(c, pour(20100, 33000, MAX_FLOW_MGPS)) == Action::FIRE);
    printf("13. boundaries OK\n");
  }

  // 14. Settings that could press at a nonsense weight are refused.
  {
    Config ok; ok.target_mg = 36000;
    assert(configSane(ok));
    Config off; off.target_mg = 0; assert(configSane(off));
    Config low = ok; low.target_mg = 9999; assert(!configSane(low));
    Config big = ok; big.target_mg = 100001; assert(!configSane(big));
    Config neg = ok; neg.target_mg = 10000; neg.drip_mg = 5000; neg.lag_ms = 2000;
    assert(!configSane(neg));                    // threshold below 5 g at 7 g/s
    Config dr = ok; dr.drip_mg = -1; assert(!configSane(dr));
    Config lg = ok; lg.lag_ms = 2001; assert(!configSane(lg));
    // Every sane setting keeps the threshold at or above MIN_THRESHOLD_MG.
    assert(Controller::threshold(ok, MAX_FLOW_MGPS) >= MIN_THRESHOLD_MG);
    printf("14. sane settings OK\n");
  }

  // 15. The 2Cup scale jump: 14 g at ~10 g/s 6 s in, then the flow window
  // falls back while the weight sits at the top. A low target must not fire
  // on it: the crossing was hidden by the jump. Past the target by 3 g in the
  // hold, under PASSED_HOLD_MS, it is still LATE after the hold.
  {
    Config low; low.target_mg = 18000;
    Controller k; k.newShot();
    assert(k.step(low, pour(5800, 9000)) == Action::NONE);
    assert(k.step(low, pour(6000, 9000 + 7000, 10000)) == Action::NONE);   // the jump
    assert(k.step(low, pour(6400, 23000, 4800)) == Action::NONE);         // top, 5 g past
    assert(k.step(low, pour(7600, 25000, 1500)) == Action::NONE);         // hold over: not caught
    assert(k.step(low, pour(7700, 25100, 1500)) == Action::LATE);
    Config mid; mid.target_mg = 23000;
    Controller jm; jm.newShot();
    assert(jm.step(mid, pour(5800, 9000)) == Action::NONE);
    assert(jm.step(mid, pour(6000, 9000 + 7000, 10000)) == Action::NONE);
    assert(jm.step(mid, pour(6400, 23000, 4800)) == Action::NONE);
    assert(jm.step(mid, pour(6500, 25500, 4500)) == Action::NONE);
    assert(jm.step(mid, pour(7000, 25000, 3000)) == Action::NONE);
    assert(!jm.finished());
    assert(jm.step(mid, pour(7600, 25000, 1500)) == Action::NONE);         // hold over: not caught
    assert(jm.step(mid, pour(7700, 25100, 1500)) == Action::LATE);         // twice: not caught in time
    // A jump that leaves the weight below the threshold: a real crossing
    // after the hold still fires.
    Config hi; hi.target_mg = 36000;
    Controller m; m.newShot();
    assert(m.step(hi, pour(6000, 20000, 10000)) == Action::NONE);
    assert(m.step(hi, pour(7600, 30000)) == Action::NONE);
    assert(m.step(hi, pour(7700, 34700)) == Action::NONE);
    assert(m.step(hi, pour(7800, 34800)) == Action::FIRE);
    // Without a jump, a steady crossing at the same flow fires
    // (threshold 15.2 g at 4.8 g/s).
    Controller j; j.newShot();
    assert(j.step(low, pour(6300, 15100, 4800)) == Action::NONE);
    assert(j.step(low, pour(6400, 15300, 4800)) == Action::NONE);
    assert(j.step(low, pour(6500, 15700, 4500)) == Action::FIRE);
  }
  {
    // A jump at 4.5 s, before MIN_POUR_MS, is still held off after 5 s (a
    // target the jump carries the weight past by under 3 g: no PASSED).
    Config low; low.target_mg = 24000;
    Controller k; k.newShot();
    assert(k.step(low, pour(4500, 16000, 10000)) == Action::NONE);
    assert(k.step(low, pour(5100, 25500, 4500)) == Action::NONE);
    assert(k.step(low, pour(5200, 25500, 4400)) == Action::NONE);
    assert(!k.finished());
  }
  printf("15. scale jump held off OK\n");

  // 16. Shot 346, the empty basket 0.20.0 never stopped, replayed with the
  // detector's flow (computeFlow: weight now minus the newest sample at or
  // before 700 ms ago). The pump runs 4.3 to 6.25 g/s on it: under the 7 g/s
  // ceiling, so it presses near the threshold, ~33-34 g.
  {
    const size_t n = sizeof(SHOT_346) / sizeof(SHOT_346[0]);
    Controller k; k.newShot();
    Action got = Action::NONE; size_t at = 0;
    for (size_t i = 0; i < n && got == Action::NONE; i++) {
      const uint32_t t = SHOT_346[i].t_ms; const int32_t w = SHOT_346[i].weight_mg;
      size_t b = 0;
      for (size_t q = i; q-- > 0;) { b = q; if ((int32_t)(SHOT_346[q].t_ms - (t - 700)) <= 0) break; }
      const uint32_t dt = t - SHOT_346[b].t_ms;
      const int32_t flow = (i == 0 || dt == 0) ? 0 : (int32_t)((int64_t)(w - SHOT_346[b].weight_mg) * 1000 / dt);
      got = k.step(c, pour(t, w, flow)); at = i;
    }
    assert(got == Action::FIRE);
    printf("    shot 346: press at %u ms on %.1f g\n", (unsigned)SHOT_346[at].t_ms, SHOT_346[at].weight_mg / 1000.0);
    assert(SHOT_346[at].weight_mg >= 32000 && SHOT_346[at].weight_mg <= 35000);
  }
  printf("16. empty basket replay OK\n");

  // 17. Caught in time: the first sample over the threshold counts only if
  // the last sample below was at most CATCH_MS earlier; the confirming one
  // must follow within CATCH_MS + CONFIRM_WINDOW_MS of that below sample.
  {
    // A Bluetooth gap: 34.0 g, 2 s of silence, then 38 g twice. No press.
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 34000)) == Action::NONE);
    assert(k.step(c, pour(22000, 38000)) == Action::NONE);
    assert(k.step(c, pour(22100, 38200)) == Action::LATE);
    assert(k.finished());
    // A 300 ms gap at the crossing is still in time; 301 ms is not.
    Controller e; e.newShot();
    assert(e.step(c, pour(20000, 34500)) == Action::NONE);
    assert(e.step(c, pour(20300, 35400)) == Action::NONE);
    assert(e.step(c, pour(20400, 35600)) == Action::FIRE);
    Controller e2; e2.newShot();
    assert(e2.step(c, pour(20000, 34500)) == Action::NONE);
    assert(e2.step(c, pour(20301, 35400)) == Action::NONE);
    assert(e2.step(c, pour(20400, 35600)) == Action::LATE);
    // The confirming sample within 600 ms of the last below presses; after
    // it, the sample is a first sample with no below before it: twice is LATE.
    Controller f; f.newShot();
    assert(f.step(c, pour(19900, 34000)) == Action::NONE);
    assert(f.step(c, pour(20000, 34700)) == Action::NONE);
    assert(f.step(c, pour(20300, 35700)) == Action::FIRE);
    Controller w0; w0.newShot();            // a 400 ms gap before the confirmation
    assert(w0.step(c, pour(19900, 34000)) == Action::NONE);
    assert(w0.step(c, pour(20000, 34700)) == Action::NONE);
    assert(w0.step(c, pour(20400, 35500)) == Action::FIRE);
    Controller w; w.newShot();
    assert(w.step(c, pour(19900, 34000)) == Action::NONE);
    assert(w.step(c, pour(20000, 34700)) == Action::NONE);
    assert(w.step(c, pour(20501, 35500)) == Action::NONE);
    assert(w.step(c, pour(20600, 35700)) == Action::LATE);
    // A single spike only resets: the shot still stops.
    Controller sp; sp.newShot();
    assert(sp.step(c, pour(20000, 33000)) == Action::NONE);
    assert(sp.step(c, pour(20100, 37000)) == Action::NONE);   // spike
    assert(sp.step(c, pour(20200, 33400)) == Action::NONE);
    assert(sp.step(c, pour(20300, 34700)) == Action::NONE);
    assert(sp.step(c, pour(20400, 34900)) == Action::FIRE);
    // Flow rising sharply lowers the threshold: judged by time, it is in time.
    Controller fr; fr.newShot();
    assert(fr.step(c, pour(19900, 34000, 2000)) == Action::NONE);
    assert(fr.step(c, pour(20000, 34700, 2000)) == Action::NONE);
    assert(fr.step(c, pour(20100, 34900, 6000)) == Action::FIRE);
    // A rise whose first over-sample lands well past a lowered threshold,
    // right after a below sample: in time (it was the moving threshold).
    Controller rr; rr.newShot();
    assert(rr.step(c, pour(19900, 34000, 2000)) == Action::NONE);    // thr 34.6
    assert(rr.step(c, pour(20000, 34400, 6000)) == Action::NONE);    // thr 32.6: 1.8 past
    assert(rr.step(c, pour(20100, 34900, 6000)) == Action::FIRE);
    // Stale samples over the threshold until the confirm window has passed:
    // the next fresh one is a first sample with no below before it.
    Controller st; st.newShot();
    assert(st.step(c, pour(19900, 34000)) == Action::NONE);
    assert(st.step(c, pour(20000, 34700)) == Action::NONE);
    Inputs old = pour(20100, 34800); old.now_ms = old.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    Inputs old2 = pour(20400, 34900); old2.now_ms = old2.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(st.step(c, old) == Action::NONE);
    assert(st.step(c, old2) == Action::NONE);
    assert(st.step(c, pour(20550, 35000)) == Action::NONE);   // 650 ms after the below
    assert(st.step(c, pour(20650, 35200)) == Action::LATE);
    // A stale sample BELOW the threshold still marks the weight as below:
    // the crossing right after it is in time.
    Controller sb; sb.newShot();
    Inputs oldb = pour(20000, 34300); oldb.now_ms = oldb.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(sb.step(c, oldb) == Action::NONE);
    assert(sb.step(c, pour(20100, 34700)) == Action::NONE);
    assert(sb.step(c, pour(20200, 34900)) == Action::FIRE);
    // A jump between them: held, then not in time.
    Controller jm; jm.newShot();
    assert(jm.step(c, pour(19900, 34000)) == Action::NONE);
    assert(jm.step(c, pour(20000, 34700)) == Action::NONE);
    assert(jm.step(c, pour(20100, 44000, MAX_FLOW_MGPS + 1)) == Action::NONE);
    assert(jm.step(c, pour(21600, 38000)) == Action::NONE);
    assert(jm.step(c, pour(21700, 38200)) == Action::LATE);
    // ...or, 3 g past the target after it, PASSED.
    Controller jp; jp.newShot();
    assert(jp.step(c, pour(19900, 34000)) == Action::NONE);
    assert(jp.step(c, pour(20000, 34700)) == Action::NONE);
    assert(jp.step(c, pour(20100, 44000, MAX_FLOW_MGPS + 1)) == Action::NONE);
    assert(jp.step(c, pour(21600, 45000)) == Action::PASSED);
    // Not pinned and not in time twice: NOT_PINNED.
    Controller n; n.newShot();
    Inputs np = pour(20000, 37000); np.lever = 0;
    Inputs np2 = pour(20100, 37200); np2.lever = 0;
    assert(n.step(c, np) == Action::NONE);
    assert(n.step(c, np2) == Action::NOT_PINNED);
  }
  printf("17. caught in time OK\n");

  // 18. The threshold's flow is clamped to the band (defensive: step()
  // gates out-of-band flow first). A low or negative flow sample is gated,
  // not judged, so it cannot count as a crossing.
  {
    assert(Controller::threshold(c, -2000) == c.target_mg - c.drip_mg);
    assert(Controller::threshold(c, 50000) == Controller::threshold(c, MAX_FLOW_MGPS));
    Config t22; t22.target_mg = 23000; t22.lag_ms = 2000;
    // A jump's sink at -2 g/s, then 25.5 g at 2 g/s: 18.6 g threshold, far
    // past it twice: LATE, no press.
    Controller k; k.newShot();
    assert(k.step(t22, pour(20000, 25300, -2000)) == Action::NONE);
    assert(k.step(t22, pour(20100, 25500, 2000)) == Action::NONE);
    assert(k.step(t22, pour(20200, 25700, 2000)) == Action::LATE);
  }
  printf("18. flow clamp OK\n");

  // 19. Boundaries: the hold ends at exactly JUMP_HOLD_MS; a stale sample
  // over the ceiling still starts a hold; configSane at exactly 5 g.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 30000, MAX_FLOW_MGPS + 1)) == Action::NONE);
    assert(k.step(c, pour(20000 + JUMP_HOLD_MS - 1, 34700)) == Action::NONE);   // held
    assert(k.step(c, pour(20000 + JUMP_HOLD_MS, 34400)) == Action::NONE);       // first judged, below
    assert(k.step(c, pour(20000 + JUMP_HOLD_MS + 100, 34700)) == Action::NONE);
    assert(k.step(c, pour(20000 + JUMP_HOLD_MS + 200, 34800)) == Action::FIRE);
    Controller s2; s2.newShot();
    Inputs st = pour(20000, 30000, MAX_FLOW_MGPS + 1); st.now_ms = st.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(s2.step(c, st) == Action::NONE);
    assert(s2.step(c, pour(20100, 34700)) == Action::NONE);   // held, not counted
    assert(s2.step(c, pour(20200, 34800)) == Action::NONE);
    assert(!s2.finished());
    Config edge; edge.target_mg = 10000; edge.drip_mg = 1500; edge.lag_ms = 500;
    assert(Controller::threshold(edge, MAX_FLOW_MGPS) == MIN_THRESHOLD_MG && configSane(edge));
    edge.drip_mg = 1501; assert(!configSane(edge));
  }
  printf("19. boundaries of hold and sanity OK\n");

  // 20. Real shots replayed with the detector's flow over a sweep of
  // targets: puck shots 205 and 81 (14 to 36.5 g) and the empty basket 346
  // (30 to 60 g), lag 500 to 2000 ms. Count crossings not caught in time.
  {
    struct C { const CurvePoint* p; size_t n; const char* name; int32_t lo, hi; } curves[] = {
      { SHOT_205, sizeof(SHOT_205) / sizeof(SHOT_205[0]), "205", 14000, 36500 },
      { SHOT_81,  sizeof(SHOT_81)  / sizeof(SHOT_81[0]),  "81",  14000, 36500 },
      { reinterpret_cast<const CurvePoint*>(SHOT_346), sizeof(SHOT_346) / sizeof(SHOT_346[0]), "346", 30000, 60000 },
    };
    static_assert(sizeof(CurvePoint) == sizeof(Shot346Point), "same layout");
    // drop_pct: share of samples dropped (seeded), to see the LATE rate with
    // Bluetooth loss; 0 = the curve as recorded.
    uint32_t seed = 12345;
    auto rnd = [&seed]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) % 100; };
    for (uint32_t drop_pct : {0u, 5u, 10u}) {
    for (uint32_t lag : {500u, 750u, 1000u, 1500u, 2000u}) {
      for (auto& cv : curves) {
        int late = 0, fired = 0, total = 0; uint32_t worst = 0;
        for (int32_t tg = cv.lo; tg <= cv.hi; tg += 50) {
          Config cc; cc.target_mg = tg; cc.lag_ms = lag;
          if (!configSane(cc)) continue;
          Controller k; k.newShot();
          Action got = Action::NONE;
          uint32_t last_below = 0, at = 0;
          std::vector<size_t> kept;
          for (size_t i = 0; i < cv.n && got == Action::NONE; i++) {
            if (drop_pct && i > 0 && rnd() < drop_pct) continue;
            const uint32_t t = cv.p[i].t_ms; const int32_t w = cv.p[i].weight_mg;
            // The detector's flow, over the samples it received.
            size_t b = SIZE_MAX;
            for (size_t q = kept.size(); q-- > 0;) { b = kept[q]; if ((int32_t)(cv.p[b].t_ms - (t - 700)) <= 0) break; }
            kept.push_back(i);
            const uint32_t dt = b == SIZE_MAX ? 0 : t - cv.p[b].t_ms;
            const int32_t flow = dt == 0 ? 0 : (int32_t)((int64_t)(w - cv.p[b].weight_mg) * 1000 / dt);
            if (flow >= MIN_FLOW_MGPS && flow <= MAX_FLOW_MGPS && w < Controller::threshold(cc, flow)) last_below = t;
            got = k.step(cc, pour(t, w, flow)); at = t;
          }
          if (got == Action::NONE) continue;   // never reached: the target is over the shot
          total++;
          if (got == Action::LATE) late++;
          assert(got != Action::PASSED);
          if (got == Action::FIRE) { fired++; if (at - last_below > worst) worst = at - last_below; }
        }
        printf("    drop %u%% shot %s lag %u: %d fired, %d LATE of %d, press <= %u ms after the last below\n",
               (unsigned)drop_pct, cv.name, (unsigned)lag, fired, late, total, (unsigned)worst);
        assert(total > 50);
        assert(worst <= CATCH_MS + CONFIRM_WINDOW_MS);
        if (drop_pct == 0) assert(late == 0 && fired == total);
        else assert(late * 100 <= total * (drop_pct >= 10 ? 6 : 2));   // loss makes gaps over CATCH_MS
      }
    }
    }
  }
  printf("20. real shots caught in time OK\n");


  // 21. PASSED: only with nothing pending, after 5 s, 3 g past the target
  // on every sample for 1.5 s; terminal, so the advice to stop by hand is
  // never followed by a press.
  {
    Config c; c.target_mg = 36000; c.lag_ms = 500; c.drip_mg = 0;
    // A normal crossing far past the target in one step: decided, no PASSED.
    Config z; z.target_mg = 36000; z.lag_ms = 0; z.drip_mg = 0;
    Controller zz; zz.newShot();
    assert(zz.step(z, pour(20000, 35900, 2000)) == Action::NONE);
    assert(zz.step(z, pour(20100, 39000, 6400)) == Action::NONE);
    assert(zz.step(z, pour(20200, 39500, 6400)) == Action::FIRE);
    // A crossing pending confirmation, then a stale sample far past: no PASSED.
    Controller p; p.newShot();
    assert(p.step(c, pour(20000, 34500)) == Action::NONE);
    assert(p.step(c, pour(20100, 35000)) == Action::NONE);
    Inputs st = pour(20150, 39500); st.now_ms = st.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(p.step(c, st) == Action::NONE);
    assert(p.step(c, pour(20250, 35400)) == Action::FIRE);
    // A caught crossing, then only stale samples far past: PASSED after
    // 1.5 s, not silence (the pending confirm window closed long before).
    Controller ps; ps.newShot();
    assert(ps.step(c, pour(20000, 34500)) == Action::NONE);
    assert(ps.step(c, pour(20100, 35000)) == Action::NONE);
    Action pa = Action::NONE;
    for (uint32_t t = 20200; t <= 21700 && pa == Action::NONE; t += 100) {
      Inputs sti = pour(t, 39000 + (int32_t)(t - 20200)); sti.now_ms = t + MAX_SAMPLE_AGE_MS + 1;
      pa = ps.step(c, sti);
      if (t < 21700) assert(pa == Action::NONE);
    }
    assert(pa == Action::PASSED);
    // An early knock past the target (before 5 s): the shot goes on and stops.
    Controller e; e.newShot();
    assert(e.step(c, pour(2000, 40000, 9000)) == Action::NONE);
    assert(e.step(c, pour(19900, 34000)) == Action::NONE);
    assert(e.step(c, pour(20000, 35100)) == Action::NONE);
    assert(e.step(c, pour(20100, 35300)) == Action::FIRE);
    // A knock after 5 s, 14 g for two samples at 25 g: held, then the real
    // crossing still fires.
    Config d; d.target_mg = 36000;
    Controller k; k.newShot();
    assert(k.step(d, pour(17300, 25000)) == Action::NONE);
    assert(k.step(d, pour(17400, 39000, 20000)) == Action::NONE);
    assert(k.step(d, pour(17500, 39100, 20000)) == Action::NONE);
    assert(k.step(d, pour(17600, 25300, -15000)) == Action::NONE);
    uint32_t t = 19200; int32_t w = 28000; Action got = Action::NONE;
    while (got == Action::NONE && t < 30000) { got = k.step(d, pour(t, w)); t += 100; w += 200; }
    assert(got == Action::FIRE);
    // Flow above the band all the way past the target: PASSED after 1.5 s at
    // 3 g past, then nothing.
    Controller f; f.newShot();
    assert(f.step(c, pour(20000, 30000, 9000)) == Action::NONE);
    assert(f.step(c, pour(20100, 39000, 9000)) == Action::NONE);
    assert(f.step(c, pour(21000, 45000, 9000)) == Action::NONE);
    assert(f.step(c, pour(21599, 48000, 9000)) == Action::NONE);
    assert(f.step(c, pour(21600, 48100, 9000)) == Action::PASSED);
    assert(f.finished());
    assert(f.step(c, pour(21700, 34000)) == Action::NONE);
    assert(f.step(c, pour(21800, 36000)) == Action::NONE);
    // A sample back under the margin restarts the wait.
    Controller r; r.newShot();
    assert(r.step(c, pour(20000, 39000, 9000)) == Action::NONE);
    assert(r.step(c, pour(21000, 38900, 9000)) == Action::NONE);
    assert(r.step(c, pour(21100, 39000, 9000)) == Action::NONE);
    assert(r.step(c, pour(22599, 40000, 9000)) == Action::NONE);
    assert(r.step(c, pour(22600, 40000, 9000)) == Action::PASSED);
    // Not this shot's 2Cup press: NOT_PINNED instead.
    Controller q; q.newShot();
    Inputs q1 = pour(20000, 39000, 9000); q1.lever = 0;
    Inputs q2 = pour(21500, 39500, 9000); q2.lever = 0;
    assert(q.step(c, q1) == Action::NONE);
    assert(q.step(c, q2) == Action::NOT_PINNED);
  }
  printf("21. passed only with nothing pending OK\n");

  // 22. The confirmation's bound: exactly CATCH_MS + CONFIRM_WINDOW_MS after
  // the last below fires; one more is not a confirmation.
  {
    Config c; c.target_mg = 36000; c.lag_ms = 500;
    Controller a; a.newShot();
    assert(a.step(c, pour(20000, 34000)) == Action::NONE);
    assert(a.step(c, pour(20300, 34800)) == Action::NONE);
    assert(a.step(c, pour(20600, 35000)) == Action::FIRE);
    Controller b; b.newShot();
    assert(b.step(c, pour(20000, 34000)) == Action::NONE);
    assert(b.step(c, pour(20300, 34800)) == Action::NONE);
    assert(b.step(c, pour(20601, 35000)) == Action::NONE);
  }
  printf("22. confirmation bound OK\n");

  // 23. The target from a brew ratio: dose x ratio when the dose is
  // plausible and recent, else the fixed target, saying why.
  {
    Config c; c.target_mg = 36000;
    const uint32_t t0 = 1000000;
    Dose d; d.have = true; d.mg = 18200; d.at_ms = t0 - 60000;
    // No ratio: the fixed target, nothing about the dose.
    Resolved r = resolve(c, 0, d, t0);
    assert(r.source == Source::FIXED && r.cfg.target_mg == 36000 && !r.dose_used && r.ratio_pm == 0);
    // 18.2 g x 2.0 = 36.4 g; drip and lag carried.
    r = resolve(c, 2000, d, t0);
    assert(r.source == Source::RATIO && r.cfg.target_mg == 36400 && r.dose_used && r.dose_mg == 18200);
    assert(r.cfg.drip_mg == c.drip_mg && r.cfg.lag_ms == c.lag_ms && r.ratio_pm == 2000);
    // Rounded to the milligram: 16.333 g x 2.5 = 40.8325 g.
    d.mg = 16333;
    assert(resolve(c, 2500, d, t0).cfg.target_mg == 40833);
    d.mg = 18200;
    // Target off: a ratio does nothing, says nothing.
    Config off;
    r = resolve(off, 2000, d, t0);
    assert(r.source == Source::FIXED && r.cfg.target_mg == 0 && !r.dose_used && r.ratio_pm == 0);
    // No dose, too old, from the future, or not a dose: the fixed target.
    Dose none;
    assert(resolve(c, 2000, none, t0).source == Source::FALLBACK_DOSE);
    Dose old = d; old.at_ms = t0 - DOSE_MAX_AGE_MS;
    assert(resolve(c, 2000, old, t0).source == Source::RATIO);       // exactly 10 min: still a dose
    old.at_ms = t0 - DOSE_MAX_AGE_MS - 1;
    r = resolve(c, 2000, old, t0);
    assert(r.source == Source::FALLBACK_DOSE && r.cfg.target_mg == 36000 && !r.dose_used);
    Dose late = d; late.at_ms = t0 + 1;
    assert(resolve(c, 2000, late, t0).source == Source::FALLBACK_DOSE);
    Dose small = d; small.mg = DOSE_MIN_MG - 1;
    assert(resolve(c, 2000, small, t0).source == Source::FALLBACK_DOSE);
    Dose big = d; big.mg = DOSE_MAX_MG + 1;
    assert(resolve(c, 2000, big, t0).source == Source::FALLBACK_DOSE);
    // Across the millis() wrap.
    Dose wrap = d; wrap.at_ms = 0xFFFFFFFFu - 1000;
    assert(resolve(c, 2000, wrap, 5000).source == Source::RATIO);
    // Out of the range: the fixed target, the dose recorded.
    Dose lo = d; lo.mg = 12000;                 // 12 g x 2 = 24 g < 25 g
    r = resolve(c, 2000, lo, t0);
    assert(r.source == Source::FALLBACK_RANGE && r.cfg.target_mg == 36000 && r.dose_used && r.dose_mg == 12000);
    Dose hi = d; hi.mg = 21001;                 // x 2 = 42.002 g > 42 g
    assert(resolve(c, 2000, hi, t0).source == Source::FALLBACK_RANGE);
    hi.mg = 21000;                              // exactly 42 g
    assert(resolve(c, 2000, hi, t0).source == Source::RATIO);
    hi.mg = 18200;                              // x 2.5 = 45.5 g: over the cap
    assert(resolve(c, 2500, hi, t0).source == Source::FALLBACK_RANGE);
    // A ratio out of range is no ratio.
    assert(resolve(c, 999, d, t0).source == Source::FIXED);
    assert(resolve(c, 4001, d, t0).source == Source::FIXED);
    assert(ratioSane(0) && ratioSane(1000) && ratioSane(4000) && !ratioSane(999) && !ratioSane(4001));
    // Any product in the range passes configSane with the largest drip and
    // lag it allows (the static_assert beside RATIO_TARGET_MIN_MG).
    Config lagged = c; lagged.lag_ms = 2000; lagged.drip_mg = 5000;
    Dose mid = d; mid.mg = 12500;                // x 2 = 25 g
    assert(resolve(lagged, 2000, mid, t0).source == Source::RATIO);
  }
  printf("23. ratio target OK\n");

  // 24. The dose book: only the dose scale, only a plausible dose; kept
  // through a fragment, a placement or a reject; used up by a real shot;
  // forgotten after DOSE_MAX_AGE_MS, also across the millis() wrap.
  {
    DoseBook b;
    b.weighed(false, 18000, 1000);              // the cup scale: never a dose
    assert(!b.dose.have);
    b.weighed(true, 30000, 1000);               // not a dose
    assert(!b.dose.have);
    b.weighed(true, 18200, 1000);
    assert(b.dose.have && b.dose.mg == 18200 && b.dose.at_ms == 1000);
    b.shotDone(true, false, 5200);              // a knock or a split piece
    b.shotDone(true, true, 36000);              // a cup set down
    b.shotDone(false, false, 36000);            // a reject or a fault
    assert(b.dose.have);
    Config c; c.target_mg = 36000;
    assert(resolve(c, 2000, b.dose, 9000).source == Source::RATIO);   // the real shot still gets it
    b.shotDone(true, false, REAL_SHOT_MIN_MG);
    assert(!b.dose.have);
    b.weighed(true, 18200, 1000);
    b.expire(1000 + DOSE_MAX_AGE_MS);
    assert(b.dose.have);
    b.expire(1000 + DOSE_MAX_AGE_MS + 1);
    assert(!b.dose.have);
    b.weighed(true, 18200, 0xFFFFFFFFu - 1000);  // across the wrap
    b.expire(5000);
    assert(b.dose.have);
    b.expire((uint32_t)(0xFFFFFFFFu - 1000 + DOSE_MAX_AGE_MS + 1));
    assert(!b.dose.have);
  }
  printf("24. dose book OK\n");

  printf("stop_at_weight_test: all OK\n");
  return 0;
}
