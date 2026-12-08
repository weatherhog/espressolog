#include "machine_io.h"

// ---------------------------------------------------------------- flowmeter
bool PulseCounter::feedEdge(uint32_t t_us) {
  if (have_last && (uint32_t)(t_us - last_us) < min_period_us) {
    // last_us is not advanced: the window is measured from the last counted
    // pulse, so noise cannot push it along and reject the next real one. A
    // sustained train just under the threshold would otherwise walk the
    // window for ever and swallow real flow.
    //
    // The cost is that sustained noise is counted once per MIN_PERIOD_US
    // (see the header): this branch limits a rate, it does not reject. That
    // is the safer side: swallowed flow is silent, and phantom counts show
    // up beside a large `glitches()`.
    rejected++;
    return false;
  }
  last_us = t_us;
  have_last = true;
  counted++;
  return true;
}

// ----------------------------------------------------------------- switches
const char* SwitchBank::lineName(uint8_t line) {
  switch (line) {
    case ONE_CUP:   return "1cup";
    case TWO_CUP:   return "2cup";
    case STEAM:     return "steam";
    case HOT_WATER: return "water";
  }
  return "?";
}

void SwitchBank::reset() {
  for (uint8_t i = 0; i < N_LINES; i++) st[i] = LineState{};
  q_head = q_count = 0;
  // `lost` survives: it is a lifetime fault counter, and zeroing it on every
  // enable would hide a queue that overflows at every start.
}

void SwitchBank::push(const Event& e) {
  if (q_count >= EV_N) { lost++; return; }   // counted, never silently dropped
  q[(q_head + q_count) % EV_N] = e;
  q_count++;
}

bool SwitchBank::popEvent(Event& out) {
  if (q_count == 0) return false;
  out = q[q_head];
  q_head = (q_head + 1) % EV_N;
  q_count--;
  return true;
}

void SwitchBank::feed(uint32_t t_ms, const bool level[N_LINES]) {
  for (uint8_t i = 0; i < N_LINES; i++) {
    LineState& s = st[i];
    bool raw = level[i];

    if (!s.init) {
      // Adopt whatever the line reads on the first poll and emit nothing. A
      // line already high at the first poll is a held lever or a fault, not
      // a press this firmware saw. It still shows in pressed() and heldMs(),
      // and its release still emits an event, marked synthetic, with
      // pressed_at set to the first poll.
      s.init = true;
      s.stable = s.cand = raw;
      s.cand_since = s.since_ms = t_ms;
      s.adopted = raw;   // high at first sight = a press we did not witness
      continue;
    }

    if (raw != s.cand) {      // level moved: restart the confirmation clock
      s.cand = raw;
      s.cand_since = t_ms;
      continue;
    }
    if (raw == s.stable) continue;                                 // nothing pending
    if ((uint32_t)(t_ms - s.cand_since) < DEBOUNCE_MS) continue;   // not yet confirmed

    // Confirmed. Backdate to the edge that started it: the debounce confirms
    // the level, it is not the measurement.
    uint32_t prev_since = s.since_ms;
    bool     was_adopted = s.adopted;
    s.stable   = raw;
    s.since_ms = s.cand_since;
    // `adopted` is set only at init, together with `stable = true`, and
    // cleared on release. So a rising edge always finds it false and it
    // needs no clearing here.

    if (!raw) {   // release completes a press
      s.adopted = false;
      Event e = {};
      e.line          = i;
      e.pressed_at_ms = prev_since;
      e.duration_ms   = s.cand_since - prev_since;
      e.synthetic     = was_adopted;
      // ">=" where the machine's threshold is "over about 2 s": a press
      // within milliseconds of it is ambiguous, and flagging the ambiguous
      // case is the safe side, since an unflagged reprogram is a silent
      // change to the machine's stored durations. Never on a press whose
      // start was not seen (Event::synthetic).
      e.reprogram     = !was_adopted && e.duration_ms >= REPROGRAM_MS;
      push(e);
    }
  }
}
