// Host test for stop_at_weight.h: when the stop press fires, and when not.
#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include "../../src/stop_at_weight.h"
#include <cstdio>
#include <cassert>
#include <initializer_list>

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
    assert(k.step(c, a) == Action::NONE);
    assert(k.step(c, b) == Action::PUMP_STOPPED);
    assert(k.step(c, pour(20200, 35200)) == Action::NONE);   // done for this shot
    Controller k2; k2.newShot();
    Inputs d = pour(20100, 35100); d.display_counting = false;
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

  // 8. A stale sample is skipped and breaks the streak.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 34700)) == Action::NONE);
    Inputs old = pour(20100, 34800); old.now_ms = old.sample_ms + MAX_SAMPLE_AGE_MS + 1;
    assert(k.step(c, old) == Action::NONE);
    assert(k.step(c, pour(20200, 34900)) == Action::NONE);
    assert(k.step(c, pour(20300, 35000)) == Action::FIRE);
    Controller k2; k2.newShot();             // exactly at the age limit is still fresh
    Inputs edge = pour(20000, 34700); edge.now_ms = edge.sample_ms + MAX_SAMPLE_AGE_MS;
    assert(k2.step(c, edge) == Action::NONE);
    assert(k2.step(c, pour(20100, 34800)) == Action::FIRE);
    printf("8. stale sample resets OK\n");
  }

  // 9. A new shot re-arms. 2Cup, hot water or no lever: never pressed.
  {
    Controller k; k.newShot();
    assert(k.step(c, pour(20000, 35000)) == Action::NONE);
    assert(k.step(c, pour(20100, 35000)) == Action::FIRE);
    k.newShot();
    assert(!k.finished());
    for (uint8_t lv : {0, 1, 3}) {
      Controller m; m.newShot();
      Inputs a = pour(20000, 35000), b = pour(20100, 35000);
      a.lever = b.lever = lv;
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
    assert(k.step(c, a) == Action::NONE);
    assert(k.step(c, b) == Action::PUMP_STOPPED);
    Controller m; m.newShot();
    assert(m.step(c, pour(MIN_POUR_MS, 35000)) == Action::NONE);
    assert(m.step(c, pour(MIN_POUR_MS + 100, 35000)) == Action::FIRE);
    Controller f; f.newShot();
    assert(f.step(c, pour(20000, 36000, MIN_FLOW_MGPS)) == Action::NONE);
    assert(f.step(c, pour(20100, 36000, JUMP_FLOW_MGPS)) == Action::FIRE);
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
    assert(!configSane(neg));                    // threshold below 5 g at 12 g/s
    Config dr = ok; dr.drip_mg = -1; assert(!configSane(dr));
    Config lg = ok; lg.lag_ms = 2001; assert(!configSane(lg));
    // Every sane setting keeps the threshold at or above MIN_THRESHOLD_MG.
    assert(Controller::threshold(ok, MAX_FLOW_MGPS) >= MIN_THRESHOLD_MG);
    printf("14. sane settings OK\n");
  }

  // 15. The 2Cup scale jump: 14 g at ~10 g/s 6 s in, then the flow window
  // falls back under 5 g/s while the weight sits at the top. A low target
  // must not fire on it; a real crossing after the hold still does.
  {
    Config low; low.target_mg = 18000;
    Controller k; k.newShot();
    assert(k.step(low, pour(6000, 9000 + 7000, 10000)) == Action::NONE);   // the jump, over the band
    assert(k.step(low, pour(6400, 23000, 4800)) == Action::NONE);         // top, flow back in band
    assert(k.step(low, pour(6500, 25500, 4500)) == Action::NONE);
    assert(k.step(low, pour(7000, 25000, 3000)) == Action::NONE);
    assert(!k.finished());
    assert(k.step(low, pour(7600, 25000, 1500)) == Action::NONE);         // hold over: first sample
    assert(k.step(low, pour(7700, 25200, 1500)) == Action::FIRE);
    // Without a jump the same samples fire at once.
    Controller j; j.newShot();
    assert(j.step(low, pour(6400, 23000, 4800)) == Action::NONE);
    assert(j.step(low, pour(6500, 25500, 4500)) == Action::FIRE);
  }
  {
    // A jump at 4.5 s, before MIN_POUR_MS, is still held off after 5 s.
    Config low; low.target_mg = 18000;
    Controller k; k.newShot();
    assert(k.step(low, pour(4500, 16000, 10000)) == Action::NONE);
    assert(k.step(low, pour(5100, 25500, 4500)) == Action::NONE);
    assert(k.step(low, pour(5200, 25500, 4400)) == Action::NONE);
    assert(!k.finished());
  }
  printf("15. scale jump held off OK\n");

  // 16. A fast pour (an empty basket: first drip 2.8 s, 4 to 9 g/s) is not
  // a jump: once over 5 g/s for SUSTAIN_MS it counts, and the stop press
  // comes earlier by flow x lag.
  {
    Controller k; k.newShot();
    uint32_t t = 0; int32_t w = 0;
    Action last = Action::NONE; uint32_t fired_at = 0; int32_t fired_w = 0;
    for (t = 0; t < 12000 && last == Action::NONE; t += 100) {
      int32_t flow = t < 1000 ? 3000 : 7000;
      w += flow / 10;
      last = k.step(c, pour(t, w, flow));
      if (last != Action::NONE) { fired_at = t; fired_w = w; }
    }
    assert(last == Action::FIRE);
    // threshold at 7 g/s: 36 - 0.4 - 3.5 = 32.1 g
    assert(fired_w >= 32100 && fired_w <= 32100 + 2 * 700);
    assert(fired_at > SUSTAIN_MS);
    // Over the ceiling it never counts, sustained or not.
    Controller h; h.newShot();
    for (t = 0; t <= 8000; t += 100) assert(h.step(c, pour(t, 30000 + (int32_t)t, MAX_FLOW_MGPS + 1)) == Action::NONE);
    // A high run of 2 s (the scale jump at its longest) stays a jump.
    Controller j; j.newShot();
    for (t = 6000; t < 8000; t += 100) assert(j.step(c, pour(t, 40000, 9000)) == Action::NONE);
    assert(j.step(c, pour(8000, 40000, 3000)) == Action::NONE);   // held
    assert(j.step(c, pour(9500, 40000, 2000)) == Action::NONE);   // hold over: first
    assert(j.step(c, pour(9600, 40000, 2000)) == Action::FIRE);
  }
  printf("16. fast pour counts OK\n");

  printf("stop_at_weight_test: all OK\n");
  return 0;
}
