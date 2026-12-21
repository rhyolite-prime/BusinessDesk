-- Preferred Dataset A/B names on saved reconciliation activities.
-- On the Run & monitor step the user may label each side (e.g. "Bank
-- statement" vs "Cash book" instead of the workbook file names); the labels
-- travel with the job result and are projected onto these columns when the
-- activity is saved, so history lists/statements can show them without
-- loading the full result snapshot. Nullable: activities saved before this
-- migration (and results saved without labels) keep NULL and fall back to
-- the generic "Dataset A"/"Dataset B" labels in the UI.
-- Applicability: fresh databases and databases upgraded at any point after
-- 047. BEGIN/COMMIT keeps the whole file atomic.
BEGIN;

ALTER TABLE gl_reconciliation_history
    ADD COLUMN IF NOT EXISTS left_dataset_name varchar(120),
    ADD COLUMN IF NOT EXISTS right_dataset_name varchar(120);

-- Backfill from stored result payloads that already carry the labels.
UPDATE gl_reconciliation_history
SET left_dataset_name = NULLIF(btrim(result ->> 'leftDatasetName'), '')
WHERE left_dataset_name IS NULL
  AND length(btrim(COALESCE(result ->> 'leftDatasetName', ''))) BETWEEN 1 AND 120;

UPDATE gl_reconciliation_history
SET right_dataset_name = NULLIF(btrim(result ->> 'rightDatasetName'), '')
WHERE right_dataset_name IS NULL
  AND length(btrim(COALESCE(result ->> 'rightDatasetName', ''))) BETWEEN 1 AND 120;

COMMIT;
