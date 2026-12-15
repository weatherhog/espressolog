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
// instead, by two signals that are not interchangeable (busy()).
class BrewGuard {
public:
  // How long a press keeps the guard up once the lever has sprung back.
  // Sized from the 2Cup factory default of 60 s plus margin: a guess, not a
  // measurement. The stored brew durations are user-set (on the machine
  // this project was built on about 10.5 s for 1Cup; 2Cup was about 45 s
  // until it was set to the machine's maximum on 2026-12-15 for `target`, a
  // value not known, which may outlast this guard). A cycle against a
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

  // Everything main.cpp knows, passed in. Nothing is read from a global.
  struct Inputs {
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

  bool pressGuard(uint8_t line, uint32_t now_ms) const;
};
