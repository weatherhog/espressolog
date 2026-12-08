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
  // measurement. The stored brew durations are user-set (on the measured
  // machine 1Cup is about 10.5 s and 2Cup 45 s) and stay inside it. A
  // hot-water draw does not: it runs for minutes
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

  // Const on purpose: asking must not change the answer. It is called more
  // than once per loop() pass, and a guard cleared as a side effect of one
  // call would be gone for the rest of the brew.
  bool busy(uint32_t now_ms, const Inputs& in) const;

private:
  uint32_t last_press_ms[SwitchBank::N_LINES] = {};
  // An explicit flag, not 0 for "no press": millis() is 0 for one
  // millisecond after boot.
  bool     have_press[SwitchBank::N_LINES] = {};

  bool pressGuard(uint8_t line, uint32_t now_ms) const;
};
