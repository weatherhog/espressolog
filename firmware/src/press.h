#pragma once
#include <stdint.h>
#include "drive_bench.h"

// The `press` command's decisions (docs/reference/drive.md, "Pressing a
// lever"). Pure logic, host-tested (test/host/press_test.cpp); drive_cmd.cpp
// owns the pins and feeds this with sampled levels.
//
// One press = the gate armed, both relay channels of ONE lever line fired,
// held for their own RC, then disarmed. It reaches the machine only with
// that line's output jumper (JP1 for 1Cup, JP2 for 2Cup) and the LED jumper
// (JP3) fitted. With them open it runs the same and reports NOT SEEN.

namespace press {

// Each drive pulse must start within this of its trigger.
static constexpr int64_t RISE_MAX_US = 2000;
// The window a drive pulse must end in. Measured cold on the PCB: 219 to
// 227 ms (330 K / 1 µF). The low bound sits under the measured spread and
// above the ~140 ms under which the machine is inferred to latch a press
// (switches-j2.md); the shortest press it accepts is not measured. The high bound sits under the gate's shortest pulse
// (320.9 ms measured), so a drive pulse that the gate would have to end
// is a fault, not a press.
static constexpr int64_t WIDTH_MIN_US = 180000;
static constexpr int64_t WIDTH_MAX_US = 300000;
// Firmware gives up waiting and disarms here: a drive Q still high is HELD.
static constexpr int64_t SAMPLE_CAP_US = 400000;
// After both drive pulses end, keep sampling this long for a retrigger and
// for the machine's lever line to fall.
static constexpr int64_t TAIL_US = 20000;
// The lever line must fall within this of the EARLIER drive pulse's end:
// the two relays are in series, so the first to open ends the press. A line
// that falls only with the later pulse, or never, means a relay that did
// not open: shorted. Per line, because each line takes its own time to
// fall after the relay opens (measured; why is inferred: the machine's
// input discharging, the photoMOS turns off in ~0.05 ms). On the machine,
// 2026-12-15: 1Cup falls 4.2 to 4.4 ms after the first relay opens
// (3 presses), 2Cup 3.2 ms (2 presses). A shorted first relay falls that
// delay after the SECOND relay opens, so it is caught only when the gap
// between the two pulses' ends plus the delay exceeds the limit. 1Cup's
// gap is 7.3 to 7.9 ms on the machine, 6.2 ms at worst on the bench: always
// caught. 2Cup's gap is 2.5 to 2.7 ms on the machine but can be ~1.0 ms by
// the bench spread, and under ~1.3 to 1.5 ms a short is not caught: the
// press then prints "check inconclusive" (pressLever, judged on the shortest
// sound delay below, so the flag stays up at gaps up to 1.5 ms). The gaps come from timing-part
// tolerance on this board, not from design.
static constexpr int64_t LINE_FALL_MAX_1CUP_US = 8000;
static constexpr int64_t LINE_FALL_MAX_2CUP_US = 4500;
inline int64_t lineFallMaxUs(bool one_cup) {
  return one_cup ? LINE_FALL_MAX_1CUP_US : LINE_FALL_MAX_2CUP_US;
}
// The shortest delay a sound line has shown, rounded down (measured 4.2 and
// 3.2 ms). The "inconclusive" flag is judged on this, not on the press's own
// delay: a shorted first relay lengthens the measured delay by the gap, so
// judging on it would clear the flag on exactly the press a short slips by.
static constexpr int64_t LINE_FALL_MIN_1CUP_US = 4000;
static constexpr int64_t LINE_FALL_MIN_2CUP_US = 3000;
inline int64_t lineFallMinUs(bool one_cup) {
  return one_cup ? LINE_FALL_MIN_1CUP_US : LINE_FALL_MIN_2CUP_US;
}

// What a press says about the shorted-first-relay check: the gap between
// the two pulses' ends, and how long after the first the line fell.
// inconclusive: a short would not have crossed the limit on this gap.
// dip: the line fell before the first relay opened, a dip while high (the
// fall judged is then not the real one). odd: the delay lies outside what a
// sound line shows (min .. limit), worth a look even when PRESSED.
struct LineCheck { bool known; int64_t gap_us; int64_t delay_us; bool inconclusive; bool dip; bool odd; };
inline LineCheck lineCheck(const QTrace drive[2], const QTrace& sense, int64_t limit_us,
                           int64_t fall_min_us) {
  LineCheck r{false, 0, 0, false, false, false};
  if (!drive[0].fell() || !drive[1].fell() || !sense.rose() || !sense.fell()) return r;
  int64_t a = drive[0].fall_us, b = drive[1].fall_us;
  int64_t first = a < b ? a : b, second = a < b ? b : a;
  r.known = true;
  r.gap_us = second - first;
  r.delay_us = sense.fall_us - first;
  r.inconclusive = r.gap_us + fall_min_us <= limit_us;
  r.dip = r.delay_us < 0;
  r.odd = !r.dip && (r.delay_us < fall_min_us || r.delay_us > limit_us);
  return r;
}
// After a press ends the brew guard counts the machine as busy this long,
// until display frames decoded after the press arrive (main.cpp): the press
// blocks loop() and the display edge ring overflows meanwhile.
static constexpr uint32_t BUSY_AFTER_MS = 2000;
// The hardware-timer backstop: drops the gate enable from an IRAM interrupt
// even if loop() hangs. Above the gate's 500 ms worst-corner cap, so in a
// healthy press it never fires; far under the ~2 s reprogram hold.
static constexpr uint64_t BACKSTOP_US = 600000;
// Firmware minimum gap between presses. Each arm window is bounded by the
// gate; this keeps runaway firmware from chaining windows into one press
// longer than 2 s. Not a hardware bound: the PCB has none (drive.md).
static constexpr uint32_t MIN_GAP_MS = 3000;

enum class Verdict : uint8_t {
  PRESSED,           // pulses in the window, the lever line read high
  NOT_SEEN,          // pulses in the window, the lever line never read high:
                     // JP1/JP2 or JP3 open, or the press did not reach the line
  // Everything below is a fault: latched until reboot.
  NOT_IDLE,          // before arming: an A̅ low, a Q high, or the arm net high
  GATE_NO_FIRE,      // the gate's Q did not rise after its trigger
  BACKSTOP,          // the hardware timer dropped the gate enable
  HELD,              // a drive Q still high at the sample cap
  NO_RISE,           // a drive Q never rose, or rose late
  OTHER_MOVED,       // a channel of the other line changed level
  RETRIGGERED,       // a drive Q pulsed more than once
  ENDED_WITH_GATE,   // the gate ended before (or with) a drive pulse
  TOO_SHORT,         // a drive pulse ended under WIDTH_MIN_US
  TOO_LONG,          // a drive pulse ended over WIDTH_MAX_US
  LINE_EARLY,        // the lever line rose before both relays were driven:
                     // one relay alone closed it, so its partner is shorted
  LINE_HELD,         // the lever line did not fall with the first relay to
                     // open: a relay is shorted, the machine may reprogram
  OTHER_LEVER,       // another lever line read high during the press
  DRIVETEST,         // not a press: `drivetest` found a relay conducting, or
                     // one of its lone fires went wrong (drivetest.h)
};

inline bool isFault(Verdict v) { return v != Verdict::PRESSED && v != Verdict::NOT_SEEN; }

// After a press: is a lever line held, so the machine must go off at its
// power switch, not the lever? A shorted-relay verdict, or after any fault a
// line still high now (`press_line_high`: the pressed line after the tail;
// `any_line_high`: any of the four read now). Judged by the line, not the
// verdict alone: a backstop or another lever's verdict can hide a held line.
// A line that went high and came down (OTHER_LEVER with nothing high now)
// is not held.
inline bool lineHeld(Verdict v, bool press_line_high, bool any_line_high) {
  if (v == Verdict::LINE_EARLY || v == Verdict::LINE_HELD) return true;
  return isFault(v) && (press_line_high || any_line_high);
}

inline const char* verdictName(Verdict v) {
  switch (v) {
    case Verdict::PRESSED:         return "PRESSED (the lever line read high)";
    case Verdict::NOT_SEEN:        return "NOT SEEN (pulses ok, the lever line never read high: jumpers open?)";
    case Verdict::NOT_IDLE:        return "FAULT: the drive side was not idle before arming (see `drive status`)";
    case Verdict::GATE_NO_FIRE:    return "FAULT: the gate did not fire (U3 or R36 out?)";
    case Verdict::BACKSTOP:        return "FAULT: the hardware backstop dropped the gate enable";
    case Verdict::HELD:            return "FAULT: a drive pulse was still high at the cap (open/high R_ext?)";
    case Verdict::NO_RISE:         return "FAULT: a drive channel did not fire (chip, C_ext or readback?)";
    case Verdict::OTHER_MOVED:     return "FAULT: a channel of the other line moved (bridge or cross-fire)";
    case Verdict::RETRIGGERED:     return "FAULT: a drive channel pulsed more than once";
    case Verdict::ENDED_WITH_GATE: return "FAULT: the gate ended before a drive pulse did";
    case Verdict::TOO_SHORT:       return "FAULT: a drive pulse was shorter than the window";
    case Verdict::TOO_LONG:        return "FAULT: a drive pulse was longer than the window";
    case Verdict::LINE_EARLY:      return "FAULT: the lever line rose before both relays fired: a relay may be shorted";
    case Verdict::LINE_HELD:       return "FAULT: the lever line did not fall when the relays opened: a relay may be shorted";
    case Verdict::OTHER_LEVER:     return "FAULT: another lever line read high during the press";
    case Verdict::DRIVETEST:       return "FAULT: `drivetest` found a relay conducting or a lone fire went wrong (see its output)";
  }
  return "?";
}

// `drive[2]`: the two channels of the pressed line, timed from their
// triggers. `gate`: the gate's Q from the first trigger, fed HIGH at 0
// (it was checked high before the triggers). `other[2]`: the other line's
// channels. `sense`: the machine's lever line, raw. `held`: the sample cap
// was reached with a drive Q high. `backstop`: the timer interrupt ran.
// `other_lever`: another lever line read high. The lever-line checks come
// first after the hard bounds: a shorted relay is the case that reprograms
// the machine, and it must not hide behind a lesser verdict.
inline Verdict judge(const QTrace drive[2], const QTrace& gate,
                     const QTrace other[2], const QTrace& sense,
                     bool held, bool backstop, bool other_lever,
                     int64_t line_fall_max_us) {
  if (backstop) return Verdict::BACKSTOP;
  if (sense.rose()) {
    int64_t both_on = drive[0].rise_us > drive[1].rise_us ? drive[0].rise_us : drive[1].rise_us;
    if (!drive[0].rose() || !drive[1].rose() || sense.rise_us < both_on) return Verdict::LINE_EARLY;
    if (sense.level || !sense.fell()) return Verdict::LINE_HELD;
    int64_t first_off = -1;
    for (int i = 0; i < 2; i++)
      if (drive[i].fell() && (first_off < 0 || drive[i].fall_us < first_off)) first_off = drive[i].fall_us;
    if (first_off >= 0 && sense.fall_us > first_off + line_fall_max_us) return Verdict::LINE_HELD;
  }
  if (other_lever) return Verdict::OTHER_LEVER;
  if (held) return Verdict::HELD;
  for (int i = 0; i < 2; i++)
    if (!drive[i].rose() || drive[i].rise_us > RISE_MAX_US) return Verdict::NO_RISE;
  for (int i = 0; i < 2; i++)
    if (other[i].edges) return Verdict::OTHER_MOVED;
  for (int i = 0; i < 2; i++)
    if (drive[i].edges > 2) return Verdict::RETRIGGERED;
  for (int i = 0; i < 2; i++)
    if (!drive[i].fell()) return Verdict::HELD;
  if (gate.fell())
    for (int i = 0; i < 2; i++)
      if (gate.fall_us <= drive[i].fall_us + GATE_END_TOLERANCE_US) return Verdict::ENDED_WITH_GATE;
  for (int i = 0; i < 2; i++) {
    int64_t w = drive[i].width_us();
    if (w < WIDTH_MIN_US) return Verdict::TOO_SHORT;
    if (w > WIDTH_MAX_US) return Verdict::TOO_LONG;
  }
  return sense.rose() ? Verdict::PRESSED : Verdict::NOT_SEEN;
}

// What may stop a press before anything is driven. Kept in RAM only: a
// fault is never written to flash, and a reboot clears it.
struct Guard {
  bool fault = false;
  Verdict fault_verdict = Verdict::PRESSED;
  bool fired_ever = false;
  uint32_t last_fire_ms = 0;

  // nullptr when a press may go ahead; otherwise why not.
  const char* refusal(uint32_t now_ms) const {
    if (fault) return "a drive fault is latched until reboot";
    if (fired_ever && now_ms - last_fire_ms < MIN_GAP_MS)
      return "under 3 s since the last press started";
    return nullptr;
  }
  void noteFired(uint32_t now_ms) { fired_ever = true; last_fire_ms = now_ms; }
  void noteResult(Verdict v) {
    if (isFault(v) && !fault) { fault = true; fault_verdict = v; }
  }
};

}  // namespace press
