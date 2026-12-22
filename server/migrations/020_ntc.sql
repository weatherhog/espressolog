-- The boiler-sensor tap (spool format v9): the voltage on
-- the machine's J3 NTC, read through the logger's follower
-- (hardware/pcb/README.md, "The J3 NTC tap"; the record fields are in
-- docs/reference/record-format.md).
--
-- Both columns are millivolts as the board's ADC driver reports them, not a
-- temperature: the voltage falls as the boiler heats, and what a value
-- means in degrees is worked out afterwards (record-format.md says from
-- what), not stored. NULL = no reading: before v9, the tap off, in shot a shot with
-- no boiler_temp_start_c to pair with, and in shot_sample the samples from
-- before the pour was confirmed. A reading above 3100 is
-- beyond the ADC's range (a cold boiler) and not a measurement.
--
-- shot.ntc_start_mv is the reading taken with the display frame
-- boiler_temp_start_c comes from, so the two are a pair;
-- shot_sample.ntc_mv is the curve.
-- shot_sample.temp_dc stays NULL in every sample: no record carries a
-- temperature per sample.

ALTER TABLE shot ADD COLUMN ntc_start_mv INTEGER;
ALTER TABLE shot_sample ADD COLUMN ntc_mv INTEGER;
