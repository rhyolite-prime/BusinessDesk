-- Multi-business (accounting unit) reconciliation history.
-- Saved reconciliation activities are stamped with the business they were run
-- for so each business's history can be listed on its own. The column is
-- nullable: legacy rows (and payloads saved without a scope) stay visible to
-- their owner in every business view rather than disappearing.
-- No foreign key: reconciliation history is an immutable audit record and
-- must outlive the unit it was produced under.
-- Applicability: applies to a fresh database and to databases upgraded at any
-- point between 041 and 047. BEGIN/COMMIT keeps the whole file atomic.
BEGIN;

ALTER TABLE gl_reconciliation_history
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;

-- Backfill from stored result payloads that carry journal metadata.
UPDATE gl_reconciliation_history
SET accounting_unit_id = (result -> 'metadata' ->> 'accountingUnitId')::uuid
WHERE accounting_unit_id IS NULL
  AND result -> 'metadata' ->> 'accountingUnitId' ~*
      '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$';

CREATE INDEX IF NOT EXISTS ix_gl_reconciliation_history_business
    ON gl_reconciliation_history
        (tenant_id, created_by_user_id, accounting_unit_id, created_at DESC, id DESC);

COMMIT;
