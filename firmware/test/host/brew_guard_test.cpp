#undef NDEBUG   // these suites assert with bare assert(); see the Makefile
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../../src/brew_guard.h"

// Every case here is a failure this logic has had, or a property a fix
// depends on.

using L = SwitchBank;

static BrewGuard::Inputs bothTapsIdle() {
  BrewGuard::Inputs in;
  in.switches_on = true;
  in.display_usable = true;
  in.display_timer = false;      // showing boiler temperature
  return in;
}

int main() {
  // 1. THE HOT-WATER HOLE. The display is perfectly alive during a lever-B draw —
  //    showing temperature at 41 ms a frame — and never shows a timer for one.
  //    Returning false early on "display is fresh" would make this branch
  //    dead code in the deployed configuration.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 1000);
    auto in = bothTapsIdle();                 // display fresh, NOT timer
    assert(g.busy(2000, in));
    printf("1. a water draw is busy even while the display is fresh OK\n");
  }

  // 2. ...and the brew lines must NOT behave that way, or every 1Cup press
  //    blocks flash and uploads for the full 75 s while the display sits there
  //    reporting that the timer stopped ~10 s in.
  {
    BrewGuard g;
    g.onRelease(L::ONE_CUP, 1000);
    auto in = bothTapsIdle();
    assert(!g.busy(2000, in));
    printf("2. a fresh non-TIMER display releases the 1Cup guard at once OK\n");
  }

  // 3. ...but with no usable display the press guard is all there is.
  {
    BrewGuard g;
    g.onRelease(L::ONE_CUP, 1000);
    auto in = bothTapsIdle();
    in.display_usable = false;
    assert(g.busy(2000, in));
    assert(!g.busy(1000 + BrewGuard::BREW_GUARD_MS + 1, in));   // and it expires
    printf("3. without a usable display the 1Cup press guard applies, and expires OK\n");
  }

  // 4. A SYNTHETIC PRESS MUST NEVER ARM ANYTHING. A level adopted at the first
  //    poll was never witnessed going high — a floating unwired line, a reboot
  //    with a lever held. Trusted with no upper bound it would latch busy
  //    forever: no flash, no uploads, and no SNTP, so every spooled record
  //    would get time_valid = 0. Silently.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::ONE_CUP] = true;
    in.synthetic[L::ONE_CUP] = true;
    in.held_ms[L::ONE_CUP] = 10;
    assert(!g.busy(2000, in));
    printf("4. a synthetic (adopted) level never makes the guard busy OK\n");
  }

  // 5. A genuine held lever IS busy: the event path knows nothing until
  //    release. Logged press widths range from 80 to 480 ms across sessions
  //    (docs/reference/switches-j2.md, "Press widths"); the scenario only
  //    needs a press long enough to be seen.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::ONE_CUP] = true;
    in.held_ms[L::ONE_CUP] = 400;
    assert(g.busy(2000, in));
    printf("5. a lever held right now is busy, before any event fires OK\n");
  }

  // 6. ...bounded, so a stuck line cannot latch it.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::ONE_CUP] = true;
    in.held_ms[L::ONE_CUP] = BrewGuard::BREW_GUARD_MS + 1;
    assert(!g.busy(2000, in));
    printf("6. a line held past BREW_GUARD_MS stops counting OK\n");
  }

  // 7. STEAM drives the heater, not the pump, so it is not an invariant-2
  //    hazard and must not block uploads.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::STEAM] = true;
    in.held_ms[L::STEAM] = 400;
    assert(!g.busy(2000, in));
    printf("7. steam does not make the guard busy OK\n");
  }

  // 8. TIMER is busy, and DELIBERATELY unbounded. Capping it would declare the
  //    machine idle mid-cycle, which is the breach this class prevents; a
  //    reprogrammed 2Cup can legitimately run longer than BREW_GUARD_MS.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.display_timer = true;
    assert(g.busy(2000, in));
    assert(g.busy(10 * BrewGuard::BREW_GUARD_MS, in));
    printf("8. a TIMER reading is busy, with no upper bound (deliberate) OK\n");
  }

  // 9. ASKING MUST NOT CHANGE THE ANSWER. If a press guard were cleared as
  //    a side effect of being asked, a 2 s window of apparent display
  //    freshness — the uint32_t micros() alias, once every 71.58 min —
  //    would permanently erase the guard for the rest of a brew.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 1000);
    auto in = bothTapsIdle();
    for (int i = 0; i < 1000; i++) (void)g.busy(2000, in);
    assert(g.busy(2000, in));
    printf("9. busy() has no side effects — 1000 calls, same answer OK\n");
  }

  // 10. A press at millis() == 0 still arms. Using 0 as "no press" loses the
  //     first millisecond after boot; this file's neighbours use a flag.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 0);
    auto in = bothTapsIdle();
    assert(g.busy(1, in));
    printf("10. a press at millis()==0 arms the guard OK\n");
  }

  // 11. The guard survives a millis() wrap.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 0xFFFFF000);
    auto in = bothTapsIdle();
    assert(g.busy(0x00000100, in));      // 4.3 s later in real time
    printf("11. the press guard is correct across a millis() wrap OK\n");
  }

  // 12. WITH NO TAP ENABLED AND NOTHING EVER WITNESSED, the guard is always
  //     false — which means the invariant-2 fix is CONDITIONAL on hardware the
  //     firmware does not require. display_on and switches_on are
  //     NVS-persisted and default OFF, so a fresh board restores the full
  //     pre-fix behaviour. Documented in the deploy note; pinned here so
  //     nobody reads the guard as unconditional.
  {
    BrewGuard g;
    BrewGuard::Inputs in;                 // both taps off, no press recorded
    assert(!g.busy(2000, in));
    printf("12. with no tap enabled and no press seen, never busy (by design) OK\n");
  }

  // 13. BUT A PRESS ALREADY WITNESSED OUTLIVES THE TAP BEING DISABLED, and
  //     that is deliberate rather than an oversight. main.cpp only calls
  //     onRelease from pollSwitches, which returns early when the tap is off,
  //     so a recorded press means the lever really was seen. The pump it
  //     started does not stop because someone typed `switches off`.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 1000);      // witnessed while the tap was live
    BrewGuard::Inputs in;                 // ...then the tap is disabled
    assert(g.busy(2000, in));
    assert(!g.busy(1000 + BrewGuard::BREW_GUARD_MS + 1, in));   // still expires
    printf("13. a witnessed press outlives the tap being disabled OK\n");
  }

  // 14. 2CUP IS A PUMP LINE TOO, held right now. Without this case,
  //     dropping TWO_CUP from pump_lines[] survives every one of the
  //     thirteen tests above. 2Cup is the shot lever on lever A, the line
  //     this class most exists for.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::TWO_CUP] = true;
    in.held_ms[L::TWO_CUP] = 400;
    assert(g.busy(2000, in));
    printf("14. a 2Cup lever held right now is busy OK\n");
  }

  // 15. ...and its press guard applies when there is no usable display —
  //     which is the DEPLOYED configuration, since display_on is NVS-
  //     persisted and defaults off. Dropping this branch also survived.
  {
    BrewGuard g;
    g.onRelease(L::TWO_CUP, 1000);
    auto in = bothTapsIdle();
    in.display_usable = false;
    assert(g.busy(2000, in));
    assert(!g.busy(1000 + BrewGuard::BREW_GUARD_MS + 1, in));
    printf("15. the 2Cup press guard applies without a usable display OK\n");
  }

  // 16. Hot water held RIGHT NOW, via the live level rather than onRelease.
  //     Every earlier water case went through onRelease, so dropping
  //     HOT_WATER from pump_lines[] survived too.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::HOT_WATER] = true;
    in.held_ms[L::HOT_WATER] = 400;
    assert(g.busy(2000, in));
    printf("16. a water lever held right now is busy OK\n");
  }

  // 17. THE TAP-ENABLE GATE on branch 1. Without it the guard would read
  //     switch levels the firmware is not polling.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.switches_on = false;
    in.pressed[L::ONE_CUP] = true;
    in.held_ms[L::ONE_CUP] = 400;
    assert(!g.busy(2000, in));
    printf("17. a held level is ignored when the switch tap is off OK\n");
  }

  // 18. The held_ms cap is exclusive at the boundary, both sides of it.
  {
    BrewGuard g;
    auto in = bothTapsIdle();
    in.pressed[L::ONE_CUP] = true;
    in.held_ms[L::ONE_CUP] = BrewGuard::BREW_GUARD_MS - 1;
    assert(g.busy(2000, in));
    in.held_ms[L::ONE_CUP] = BrewGuard::BREW_GUARD_MS;
    assert(!g.busy(2000, in));
    printf("18. the held_ms cap is exclusive, pinned either side OK\n");
  }

  // 19. onRelease ignores an out-of-range line rather than writing past the
  //     array. STEAM is filtered by main.cpp, not here, so this bound is the
  //     only thing standing between a future caller and memory corruption.
  {
    BrewGuard g;
    g.onRelease(SwitchBank::N_LINES, 1000);       // out of range
    g.onRelease(SwitchBank::N_LINES + 7, 1000);
    BrewGuard::Inputs in;
    assert(!g.busy(2000, in));
    printf("19. onRelease ignores an out-of-range line OK\n");
  }

  // 20. THE FLOWMETER COVERS A LONG HOT-WATER DRAW. The press guard has
  //     expired, the display shows a temperature, and the pump still runs.
  {
    BrewGuard g;
    g.onRelease(L::HOT_WATER, 1000);
    auto in = bothTapsIdle();
    in.flow_on = true;
    uint32_t t = 1000;
    for (; t < 200000; t += 100) g.onFlowPulse(t);      // a 200 s draw
    assert(g.busy(t, in));
    assert(g.busy(t - 100 + BrewGuard::FLOW_RECENT_MS - 1, in));
    assert(!g.busy(t - 100 + BrewGuard::FLOW_RECENT_MS, in));   // and it ends with the pulses
    printf("20. a draw past BREW_GUARD_MS is busy while the meter counts, and clears after OK\n");
  }

  // 21. ...with no press seen at all (the poller missed it), and with no
  //     switch or display tap.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    g.onFlowPulse(5000);
    assert(g.busy(5500, in));
    printf("21. pulses alone make the guard busy OK\n");
  }

  // 22. With the tap off the pulses are not believed: flow_on gates the
  //     branch, and forgetFlow() (called when the tap is switched) drops
  //     them.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    g.onFlowPulse(5000);
    assert(!g.busy(5500, in));
    in.flow_on = true;
    g.forgetFlow();
    assert(!g.busy(5500, in));
    printf("22. flow off, or forgotten pulses, do not make the guard busy OK\n");
  }

  // 23. A FLOATING J4 MUST NOT LATCH BUSY FOR EVER: nothing would reach
  //     flash or upload. Past FLOW_RUN_MAX_MS of unbroken counting the meter
  //     is ignored, until it has paused.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    uint32_t t = 0;
    for (; t < BrewGuard::FLOW_RUN_MAX_MS; t += 500) g.onFlowPulse(t);
    assert(g.busy(t - 400, in));                 // still believed just under the bound
    assert(!g.flowIgnored(t - 400));
    g.onFlowPulse(t);                            // the run reaches the bound
    assert(!g.busy(t + 1, in));
    assert(g.flowIgnored(t + 1));
    uint32_t u = t;
    for (; u < t + 60000; u += 500) g.onFlowPulse(u);
    assert(!g.busy(u, in));                      // and stays ignored while it goes on
    uint32_t later = u - 500 + BrewGuard::FLOW_RECENT_MS;
    g.onFlowPulse(later);                        // a pause, then a new run is believed
    assert(g.busy(later + 1, in));
    assert(!g.flowIgnored(later + 1));
    printf("23. an unbroken run past FLOW_RUN_MAX_MS is ignored until the meter pauses OK\n");
  }

  // 24. The first pulse at millis()==0 counts, and a run across the
  //     millis() wrap stays one run.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    g.onFlowPulse(0);
    assert(g.busy(1, in));
    BrewGuard w;
    uint32_t t = 0u - BrewGuard::FLOW_RUN_MAX_MS / 2;   // the run starts before the wrap
    uint32_t n = BrewGuard::FLOW_RUN_MAX_MS / 500;
    for (uint32_t i = 0; i < n; i++) w.onFlowPulse(t + i * 500);
    assert(w.busy(t + n * 500 - 400, in));            // past the wrap, under the bound
    w.onFlowPulse(t + n * 500);                       // ...and it reaches the bound as ONE run
    assert(w.flowIgnored(t + n * 500 + 1));
    printf("24. a pulse at 0, and a run across the millis() wrap stays one run OK\n");
  }

  // 25. IT ONLY ADDS. A silent meter must never clear what a lever or the
  //     display says: tap off, a pump that draws nothing.
  {
    BrewGuard g;
    g.onFlowPulse(1000);
    g.onRelease(L::HOT_WATER, 20000);
    auto in = bothTapsIdle();
    in.flow_on = true;
    assert(g.busy(40000, in));                    // old pulse, press guard holds
    in.display_timer = true;
    assert(g.busy(200000, in));                   // old pulse and old press, TIMER holds
    BrewGuard h;
    h.onFlowPulse(1000);
    h.onRelease(L::HOT_WATER, 1000);
    auto off = bothTapsIdle();                    // flow_on false, recent pulses
    assert(h.busy(1500, off));
    printf("25. a silent or switched-off meter does not clear the other signals OK\n");
  }

  // 26. THE PRE-INFUSION PAUSE. The machine stops the pump for about 3 s
  //     with hardly a count; the guard must hold through it, and the run
  //     must go on as one.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    for (uint32_t t = 0; t < 6000; t += 60) g.onFlowPulse(t);
    assert(g.busy(5940 + 3100, in));
    assert(g.busy(5940 + BrewGuard::FLOW_RECENT_MS - 1, in));
    assert(!g.busy(5940 + BrewGuard::FLOW_RECENT_MS, in));
    printf("26. the guard holds through a 3.1 s pause, to FLOW_RECENT_MS exactly OK\n");
  }

  // 27. What ends a run: a gap of FLOW_RECENT_MS, not a millisecond less.
  {
    BrewGuard::Inputs in;
    in.flow_on = true;
    for (uint32_t gap : {BrewGuard::FLOW_RECENT_MS - 1, BrewGuard::FLOW_RECENT_MS}) {
      BrewGuard g;
      uint32_t t = 0;
      for (; t < BrewGuard::FLOW_RUN_MAX_MS - 1000; t += 500) g.onFlowPulse(t);
      t = t - 500 + gap;
      g.onFlowPulse(t);                           // the gap
      g.onFlowPulse(t + 2000);                    // would pass the bound if still one run
      bool one_run = g.flowIgnored(t + 2001);
      assert(one_run == (gap < BrewGuard::FLOW_RECENT_MS));
    }
    printf("27. a gap one ms under FLOW_RECENT_MS keeps the run, the full gap ends it OK\n");
  }

  // 28. forgetFlow() mid-run: the next pulse starts a new run.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    uint32_t t = 0;
    for (; t <= BrewGuard::FLOW_RUN_MAX_MS; t += 500) g.onFlowPulse(t);
    assert(g.flowIgnored(t));
    g.forgetFlow();
    assert(!g.busy(t, in));
    g.onFlowPulse(t);
    assert(g.busy(t + 1, in) && !g.flowIgnored(t + 1));
    printf("28. forgetFlow() mid-run, then a pulse, starts a new run OK\n");
  }

  // 29. A FLOATING INPUT MUST NOT WIN A FRESH RUN. Past the bound, neither
  //     a timestamp that steps back (two clocks) nor a stall of loop()
  //     that overflowed the interrupt's ring may restart the run.
  {
    BrewGuard g;
    BrewGuard::Inputs in;
    in.flow_on = true;
    uint32_t t = 0;
    for (; t <= BrewGuard::FLOW_RUN_MAX_MS; t += 500) g.onFlowPulse(t);
    t -= 500;
    g.onFlowPulse(t - 1);                          // one ms backwards
    assert(!g.busy(t + 1, in) && g.flowIgnored(t + 1));
    uint32_t after = t + 8000;                     // an 8 s stall; the ring kept only old edges
    g.onFlowOverflow(after);
    g.onFlowPulse(after + 10);
    assert(!g.busy(after + 11, in) && g.flowIgnored(after + 11));
    BrewGuard h;                                   // and a real draw that began in a stall:
    h.onFlowPulse(1000);                           // the newest edge kept is 6 s old,
    h.onFlowOverflow(7000);                        // the overflow says it is counting now
    assert(h.busy(7001, in));
    printf("29. a backward timestamp or a ring overflow does not restart a run; an overflow counts as flow OK\n");
  }

  printf("\nall brew guard tests passed\n");
  return 0;
}
