-- v_shot_end (016) names detector 0a.9 (firmware 0.17.0, 2026-12-03).
--
-- 0a.9 changes no constant 016 rests on -- STOP_WINDOW_MS, SETTLE_MS and
-- MAX_SHOT_MS are 0a.8's -- and only adds a hold: while the machine's shot
-- timer counts, a pour that began with it counting ends by no flat stop,
-- no sub-5 g abort and no lift while the weight is above half its peak
-- (detector.h, PumpRun). Its endings are still 016's: a flat stop
-- once the hold lets go, backdated STOP_WINDOW_MS and so still confirmed
-- before 60 s (at MAX_SHOT_MS the hold lets go and the same sample takes
-- the flat stop, ~58 s, or the forced stop); a lift -- counted from where
-- the drop began, or from where the hold let go if it held the drop --
-- finalizes trimmed there, so its curve ends AT stop_ms (tail 0), as any
-- pour lift does.
-- 016's test and its known misses therefore read 0a.9 unchanged.
--
-- 016 is left as it ran; this recreates the view with 0a.9 named.

DROP VIEW v_shot_end;

CREATE VIEW v_shot_end AS
SELECT
  s.id                       AS shot_id,
  e.last_t_ms - s.stop_ms    AS settle_tail_ms,
  CASE
    WHEN e.last_t_ms IS NULL OR s.stop_ms IS NULL OR s.stop_ms = 0 THEN NULL
    WHEN s.detector_version IS NULL
      OR NOT (s.detector_version GLOB '0a.[5-9]'
              OR s.detector_version GLOB '0a.[5-9][^0-9]*') THEN NULL
    ELSE e.last_t_ms - s.stop_ms <
         MIN(CASE WHEN s.stop_ms >= 60000 THEN 5000 ELSE 7000 END,
             64535 - s.stop_ms)
  END                        AS ended_by_lift
FROM shot s
LEFT JOIN (SELECT shot_id, MAX(t_ms) AS last_t_ms
             FROM shot_sample GROUP BY shot_id) e ON e.shot_id = s.id;
