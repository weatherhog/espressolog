-- The stop at a target weight (spool format v7, firmware 0.21.0): what
-- `target` was set to for a shot and what its watch did, from the record
-- (docs/reference/record-format.md, docs/reference/drive.md).
--
--   target_outcome     NULL: the record predates v7 and cannot say.
--                      'off': `target` was off for this shot.
--                      'none': a target was set and the pour ended before
--                      the watch decided anything: most often the pump
--                      stopped before the yield reached the threshold (a
--                      1Cup shot, a short program); also a lift, the
--                      detector ending it, a lost scale.
--                      'pressed': the logger's stop press went through
--                      (the 2Cup line read high) and the shot's stopped_by
--                      is 'auto_weight'. That the press stopped the pump is
--                      inferred: one landing just after the machine
--                      stopped by itself reads the same.
--                      A FAULT record (the cup scale lost) keeps
--                      stopped_by 'fault' whatever the outcome.
--                      'not_seen', 'fault', 'refused': a stop was decided
--                      and the press did not go through as planned.
--                      'hand', 'not_pinned', 'late', 'pump_stopped',
--                      'passed': the watch gave the shot up without a press.
--                      'unknown': a code newer than this server.
--   target_g           the target, NULL when off or not recorded.
--   target_lag_ms      `target lag` in force, NULL with target_g.
--   target_drip_g      `target drip` in force, NULL with target_g.
--   target_decision_g  the cup's yield on the sample the watch decided on;
--                      NULL without a decision.
--   target_press_ms    when the stop press drove the relay, ms after first
--                      drip (stop_ms's time base); NULL when it did not, a
--                      refused press included.
--
-- Raw settings and times, nothing derived (invariant 3). The settings are
-- those at pour start; `target` refuses a change during a pour.

ALTER TABLE shot ADD COLUMN target_outcome    TEXT;
ALTER TABLE shot ADD COLUMN target_g          REAL;
ALTER TABLE shot ADD COLUMN target_lag_ms     INTEGER;
ALTER TABLE shot ADD COLUMN target_drip_g     REAL;
ALTER TABLE shot ADD COLUMN target_decision_g REAL;
ALTER TABLE shot ADD COLUMN target_press_ms   INTEGER;
