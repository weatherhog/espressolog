#include "brew_guard.h"

void BrewGuard::onRelease(uint8_t line, uint32_t pressed_at_ms) {
  if (line >= SwitchBank::N_LINES) return;
  last_press_ms[line] = pressed_at_ms;
  have_press[line]    = true;
}

bool BrewGuard::pressGuard(uint8_t line, uint32_t now_ms) const {
  if (line >= SwitchBank::N_LINES || !have_press[line]) return false;
  // Unsigned subtraction, correct across one millis() wrap. A timestamp
  // that is never cleared re-enters the window once every 49.7 days and
  // gives one spurious BREW_GUARD_MS of busy: uploads and flash writes are
  // deferred for that long. Accepted, because the alternative is a clock
  // wider than 32 bits.
  return (now_ms - last_press_ms[line]) < BREW_GUARD_MS;
}

bool BrewGuard::busy(uint32_t now_ms, const Inputs& in) const {
  // 1. A lever held right now. SwitchBank emits an Event only on release,
  //    so during the press itself the pump runs and the event path knows
  //    nothing yet.
  //
  //    The held_ms cap matters. `pressed` includes a level adopted at the
  //    first poll and never seen going high (an unwired line, a reboot with
  //    a lever held, a stuck divider leg). Without the cap that would hold
  //    busy for ever: nothing would reach flash or upload, silently.
  if (in.switches_on) {
    const uint8_t pump_lines[] = {SwitchBank::ONE_CUP, SwitchBank::TWO_CUP,
                                  SwitchBank::HOT_WATER};  // STEAM drives the
                                                           // heater, not the pump
    for (uint8_t i : pump_lines)
      if (in.pressed[i] && !in.synthetic[i] && in.held_ms[i] < BREW_GUARD_MS)
        return true;
  }

  // 2. Brew (1Cup, 2Cup). A usable display decides in both directions:
  //    Mode::TIMER means the pump is running, and a fresh frame that is not
  //    TIMER means it has stopped. Only without a usable display does the
  //    press guard apply; applied always, it would block uploads for the
  //    full BREW_GUARD_MS after every short 1Cup cycle.
  //
  //    Branch 1 is capped by held_ms and this one is not, on purpose. TIMER
  //    is the machine saying the pump runs, and a reprogrammed 2Cup may run
  //    longer than BREW_GUARD_MS; a cap would call the machine idle
  //    mid-cycle.
  if (in.display_usable) {
    if (in.display_timer) return true;
  } else if (pressGuard(SwitchBank::ONE_CUP, now_ms) ||
             pressGuard(SwitchBank::TWO_CUP, now_ms)) {
    return true;
  }

  // 3. Hot water. The display does not run its timer during a hot-water
  //    draw, so a fresh display says nothing here and this guard applies
  //    whether or not the display is usable. The draw runs the pump and
  //    pulses the flowmeter, so a flash stall during it loses pulses.
  //    Known gaps: a draw outlasts BREW_GUARD_MS, and a press too short for
  //    SwitchBank to confirm never arms this at all
  //    (docs/reference/switches-j2.md, "The brew guard").
  return pressGuard(SwitchBank::HOT_WATER, now_ms);
}
