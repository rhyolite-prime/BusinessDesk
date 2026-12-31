-- Reverse 053: drop the preferred dataset-name columns. The labels remain
-- inside each stored result payload, so reopening an activity still works.
BEGIN;

ALTER TABLE gl_reconciliation_history
    DROP COLUMN IF EXISTS left_dataset_name,
    DROP COLUMN IF EXISTS right_dataset_name;

COMMIT;
