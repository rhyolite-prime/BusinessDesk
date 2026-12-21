-- Multi-business (accounting unit) document numbering.
-- System-number DEFINITIONS (format, prefix, suffix, padding) stay tenant-wide
-- so administration and template sync remain one place, but each accounting
-- unit now reserves numbers from its own counter row: every business keeps a
-- continuous, collision-free sequence instead of sharing one tenant counter.
-- Applicability: applies to a fresh database and to databases upgraded at any
-- point between 041 and 047. BEGIN/COMMIT keeps the whole file atomic.
-- The counters are deliberately NOT registered in core_tenant_reset_registry:
-- per-business reset/archive (Phase 3) decides how each business's sequence
-- is handled, and issued numbers must survive tenant-level maintenance.
BEGIN;

CREATE TABLE IF NOT EXISTS core_unit_system_counters (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL,
    accounting_unit_id uuid NOT NULL,
    system_number_id uuid NOT NULL,
    last_no integer NOT NULL DEFAULT 0 CHECK (last_no >= 0 AND last_no <= 2147483647),
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by uuid,
    updated_at timestamptz NOT NULL DEFAULT now(),
    updated_by uuid,
    UNIQUE (tenant_id, accounting_unit_id, system_number_id),
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (system_number_id) REFERENCES core_system_numbers (id)
);

CREATE INDEX IF NOT EXISTS ix_core_unit_system_counters_unit
    ON core_unit_system_counters (tenant_id, accounting_unit_id);

-- Backfill existing businesses: seed each unit's counter from the tenant
-- definition's high-water mark so numbers issued before this migration are
-- never reissued by any business. Rows are seeded only for the keys that
-- allocate from counters (journal batches, supplier payment batches and
-- customer receipt vouchers); other keys keep their legacy tenant counter.
INSERT INTO core_unit_system_counters
    (tenant_id, accounting_unit_id, system_number_id, last_no)
SELECT n.tenant_id, u.id, n.id, n.last_no
FROM core_system_numbers n
JOIN core_accounting_units u ON u.tenant_id = n.tenant_id
WHERE n.tenant_id IS NOT NULL
  AND n.is_deleted = false
  AND lower(n.key) IN ('journal-batch-id', 'gl-voucher-batch-id', 'gl-receipt-voucher-id')
ON CONFLICT (tenant_id, accounting_unit_id, system_number_id) DO NOTHING;

COMMIT;
