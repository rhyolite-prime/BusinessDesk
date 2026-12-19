-- Saved reconciliation activity snapshots.
-- The complete result is retained so Differences and Matched can be reviewed
-- later; summary and mode are indexed/list projections derived from that result.
BEGIN;

CREATE TABLE IF NOT EXISTS gl_reconciliation_history (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL,
    created_by_user_id uuid NOT NULL,
    activity_name varchar(120) NOT NULL,
    mode varchar(20) NOT NULL CHECK (mode IN ('excel-excel', 'excel-journal')),
    summary jsonb NOT NULL CHECK (jsonb_typeof(summary) = 'object'),
    result jsonb NOT NULL CHECK (jsonb_typeof(result) = 'object'),
    created_at timestamptz NOT NULL DEFAULT now(),
    CONSTRAINT ck_gl_reconciliation_history_name
        CHECK (length(btrim(activity_name)) BETWEEN 3 AND 120)
);

CREATE INDEX IF NOT EXISTS ix_gl_reconciliation_history_owner_created
    ON gl_reconciliation_history (tenant_id, created_by_user_id, created_at DESC, id DESC);

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group)
VALUES ('gl_reconciliation_history', 'Ledger transactions and cash', 'financial')
ON CONFLICT (table_name) DO NOTHING;

COMMIT;
