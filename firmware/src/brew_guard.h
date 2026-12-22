#pragma once
#include <stdint.h>
#include "machine_io.h"

// Is the machine's pump running? Pure logic, no Arduino and no clock of its
// own: main.cpp owns the pin reads, millis() and the tap settings and passes
// them in, so this is host-tested (test/host/brew_guard_test.cpp).
//
// Why it exists: invariant 2 forbids writing flash during a shot, and the
// shot detector cannot say whether one is under way in the window that
// matters. It is driven by the scale, so it reads IDLE or ARMED from pump-on
// until first drip plus POUR_HOLD_MS: all of pre-infusion, with the pump
// running and the flow and display interrupts busy. So the machine is asked
// instead, by three signals that are not interchangeable (busy()).
class BrewGuard {
public:
  // How long a press keeps the guard up once the lever has sprung back.
  // Sized from the 2Cup factory default of 60 s plus margin: a guess, not a
  // measurement. The stored brew durations are user-set (on the machine
  // this project was built on about 10.5 s for 1Cup; 2Cup is at the
  // machine's maximum, 60 s of free flow, docs/reference/switches-j2.md,
  // and with a puck may outlast this guard). A cycle against a
  // choked puck or a blind basket can outlast it (81 s seen, timed by
  // eye), and a hot-water draw does: it is
  // reported to run for "a couple of minutes"
  // (docs/reference/switches-j2.md, "The brew guard").
  //
  // fact:brew-guard-ms@1 75 s
  // 75000 ms = 75 s. Documents quote the seconds; this header is the source
  // of truth for both.
  //
  // The constant has a marker of its own because the one above pins only
  // the seconds. An @1 window reaches one line each way, so the line above
  // the marker below must not restate the number.
  // fact:brew-guard-ms-const@1 75000
  static constexpr uint32_t BREW_GUARD_MS = 75000;

  // The flowmeter counted a pulse within this long: the pump runs. Brews,
  // flushes and hot-water draws all move the meter
  // (docs/reference/flowmeter-j4.md, "What moves the meter"). While the
  // pump moves water the counts come 40 to 70 ms apart, the blind basket
  // included (measured, same document). What sizes this is the machine's
  // own pause in pre-infusion, about 3 s with the pump off and hardly a
  // count (docs/reference/switches-j2.md, "What ends a cycle"): the guard
  // must not drop in it. A pump that draws no water counts too slowly for
  // this (11 counts in 16.7 s seen) and is not covered.
  static constexpr uint32_t FLOW_RECENT_MS = 5000;
  // The longest unbroken run of pulses that is believed. An input with
  // nothing plugged into J4 counts for ever, and without a bound it would
  // hold busy for ever. 10 minutes is a guess, not a measurement: a
  // hot-water draw is said to stop by itself after a couple of minutes.
  // A run that passes it is ignored until the meter has paused for
  // FLOW_RECENT_MS; a real draw that long loses this signal.
  static constexpr uint32_t FLOW_RUN_MAX_MS = 600000;

  // Everything main.cpp knows, passed in. Nothing is read from a global.
  struct Inputs {
    bool flow_on       = false;  // the J4 tap is enabled
    bool switches_on   = false;  // the J2 tap is enabled
    bool display_usable = false; // the J5 tap is enabled AND a frame is fresh
    bool display_timer  = false; // ...and that frame is Mode::TIMER
    bool     pressed[SwitchBank::N_LINES]   = {};
    bool     synthetic[SwitchBank::N_LINES] = {};
    uint32_t held_ms[SwitchBank::N_LINES]   = {};
  };

  // A lever was released. Backdate to the press: the pump started then, and
  // SwitchBank only emits on release. main.cpp filters synthetic events and
  // STEAM before calling this; busy() does not depend on that filtering.
  void onRelease(uint8_t line, uint32_t pressed_at_ms);

  // The flowmeter counted a pulse (after the glitch filter), at this time
  // on the millis() base. A pulse more than FLOW_RECENT_MS after the last
  // one starts a new run. A time before the last pulse's is dropped: the
  // caller builds it from two clocks, and going backwards would read as a
  // gap of 49 days and restart the run.
  void onFlowPulse(uint32_t at_ms);
  // The interrupt's ring overflowed: pulses were lost, so the newest one in
  // it is older than the newest one there was. The meter is counting now,
  // in the same run -- or a floating input would get a fresh
  // FLOW_RUN_MAX_MS out of every stall of loop().
  void onFlowOverflow(uint32_t now_ms);
  // The tap was switched: pulses from before describe another tap state.
  void forgetFlow() { have_flow = false; }
  // The meter is counting and is not believed (FLOW_RUN_MAX_MS), for
  // `status`.
  bool flowIgnored(uint32_t now_ms) const;
  // The meter is why busy() says yes, or one of the reasons, for `status`
  // and the refusals.
  bool flowBusy(uint32_t now_ms) const { return flowRecent(now_ms) && !flowIgnored(now_ms); }

  // Const on purpose: asking must not change the answer. A guard cleared
  // as a side effect of one call on a momentary input (a stale display
  // reads fresh for 2 s in every 71.58 min, main.cpp DISPLAY_FRESH_US)
  // would be gone for the rest of the brew.
  bool busy(uint32_t now_ms, const Inputs& in) const;

private:
  uint32_t last_press_ms[SwitchBank::N_LINES] = {};
  // An explicit flag, not 0 for "no press": millis() is 0 for one
  // millisecond after boot.
  bool     have_press[SwitchBank::N_LINES] = {};

  uint32_t flow_last_ms = 0, flow_run_start_ms = 0;
  bool     have_flow = false;

  bool pressGuard(uint8_t line, uint32_t now_ms) const;
  bool flowRecent(uint32_t now_ms) const;
};
