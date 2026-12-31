-- Multi-business (accounting unit) user permissions — Phase 4.
-- Mirrors the cost-center permission strategy (044_cost_center_permissions):
-- a business may carry an allow-list of users. A unit with NO rows in
-- user_accounting_units is unrestricted (any tenant user may use it, which is
-- today's behaviour); a unit with one or more rows is restricted to exactly
-- those users. Grants are per (tenant, business, user) and are managed from
-- the Accounting Units screen.
-- The table is registered in core_tenant_reset_registry (it carries
-- accounting_unit_id, so the per-business reset picks it up automatically)
-- and is therefore also covered by the tenant reset FK closure.
-- BEGIN/COMMIT keeps the whole file atomic.
BEGIN;

CREATE TABLE IF NOT EXISTS user_accounting_units (
    tenant_id uuid NOT NULL,
    accounting_unit_id uuid NOT NULL,
    user_id uuid NOT NULL,
    created_by_user_id uuid,
    created_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (tenant_id, accounting_unit_id, user_id),
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (user_id) REFERENCES users (id)
);

-- The primary key already covers lookups by (tenant, business); this index
-- serves "which businesses is this user granted" lookups.
CREATE INDEX IF NOT EXISTS ix_user_accounting_units_user
    ON user_accounting_units (tenant_id, user_id);

INSERT INTO core_tenant_reset_registry (table_name, module, reset_group)
VALUES ('user_accounting_units', 'Configuration', '')
ON CONFLICT (table_name) DO NOTHING;

COMMIT;
