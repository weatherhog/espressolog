-- A target from a brew ratio (spool format v8, firmware 0.22.0;
-- docs/reference/drive.md, "A target from a brew ratio").
--
-- bean.ratio is the bag's brew ratio, yield over dose (2.0 = 1:2), set in
-- the web app. The server sends the loaded bag's ratio to the board over
-- the live socket; with a dose weighed on the dose scale the board stops a
-- 2Cup shot at dose x ratio, otherwise at its fixed `target`. NULL = no
-- ratio: the fixed target. The board accepts 1 to 4.
--
-- On shot, from the record:
--   target_source  NULL: the record predates v8, or `target` was off.
--                  'fixed': no ratio was saved, the fixed target.
--                  'ratio': ratio x the weighed dose (target_g is that).
--                  'fallback_no_dose': a ratio was saved and no dose of 12
--                  to 24 g was weighed on the dose scale in the 10 min
--                  before first drip: the fixed target.
--                  'fallback_range': ratio x dose fell outside 25 to 50 g:
--                  the fixed target.
--                  'unknown': a code newer than this server.
--   target_ratio   the ratio saved on the board at pour start; NULL: none.
--   target_dose_g  the dose-scale weighing the target was computed from,
--                  or would have been ('fallback_range'); NULL when no
--                  recent dose was weighed. The shot's own dose_*_g is
--                  still attributed by the server, independently.

ALTER TABLE bean ADD COLUMN ratio REAL
  CHECK (ratio IS NULL OR (ratio >= 1 AND ratio <= 4));

ALTER TABLE shot ADD COLUMN target_source TEXT;
ALTER TABLE shot ADD COLUMN target_ratio  REAL;
ALTER TABLE shot ADD COLUMN target_dose_g REAL;
