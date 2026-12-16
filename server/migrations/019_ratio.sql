-- A target from a brew ratio (spool format v8, firmware 0.22.0): the
-- rules are in docs/reference/drive.md, "A target from a brew ratio", the
-- record fields and how they are stored in docs/reference/record-format.md.
--
-- bean.ratio is the bag's brew ratio, yield over dose (2.0 = 1:2), set in
-- the web app and sent to the board for the loaded bag. NULL = none: the
-- board stops at its fixed target. The board and the server accept 1 to 4.
-- fact:ratio-bounds 1 to 4
--
-- On shot: target_source ('fixed', 'ratio', 'fallback_no_dose',
-- 'fallback_range', 'unknown'), target_ratio and target_dose_g. All NULL
-- before v8 or with the target off; target_ratio NULL with no ratio saved,
-- target_dose_g NULL with no recent dose weighed.

ALTER TABLE bean ADD COLUMN ratio REAL
  CHECK (ratio IS NULL OR (ratio >= 1 AND ratio <= 4));

ALTER TABLE shot ADD COLUMN target_source TEXT;
ALTER TABLE shot ADD COLUMN target_ratio  REAL;
ALTER TABLE shot ADD COLUMN target_dose_g REAL;
