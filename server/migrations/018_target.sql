-- The stop at a target weight (spool format v7, firmware 0.21.0): what
-- `target` was set to for a shot and what its watch did, from the record
-- (docs/reference/record-format.md, docs/reference/drive.md).
--
--   target_outcome     NULL: the record predates v7 and cannot say.
--                      'off': `target` was off for this shot.
--                      'none': a target was set and the pour ended before
--                      the watch decided anything (a lift, the detector
--                      ending it, a lost scale).
--                      'pressed': the logger's stop press went through and
--                      the shot's stopped_by is 'auto_weight'.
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
--   target_press_ms    when the stop press was tried, ms after first drip
--                      (stop_ms's time base); NULL when it was not.
--
-- Raw settings and times, nothing derived (invariant 3). The settings are
-- those at the decision, or at pour start when there was none.

ALTER TABLE shot ADD COLUMN target_outcome    TEXT;
ALTER TABLE shot ADD COLUMN target_g          REAL;
ALTER TABLE shot ADD COLUMN target_lag_ms     INTEGER;
ALTER TABLE shot ADD COLUMN target_drip_g     REAL;
ALTER TABLE shot ADD COLUMN target_decision_g REAL;
ALTER TABLE shot ADD COLUMN target_press_ms   INTEGER;
