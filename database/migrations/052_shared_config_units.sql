-- Multi-business (accounting unit) shared configuration.
-- Cost centres, supplier groups, customer groups, suppliers, employees, banks
-- and branches become business-scoped: every row belongs to exactly one
-- accounting unit of its tenant, lists and writes are filtered by unit, and
-- the per-tenant unique names/numbers relax to per-unit uniqueness so two
-- businesses can each own C-0001, SUP-0001 or branch code ACC.
-- core_customers (020/049) and gl_default_accounts (001) already carry the
-- unit column; core_system_numbers stays a tenant-level template whose
-- counters live in core_unit_system_counters (048).
-- Applicability: fresh databases and databases upgraded at any point; the
-- backfill assigns pre-existing rows to each tenant's oldest active unit so
-- no tenant loses configuration. BEGIN/COMMIT keeps the file atomic.
BEGIN;

ALTER TABLE core_cost_centers
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE core_supplier_groups
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE core_customer_groups
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE core_suppliers
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE hr_employee_biodata
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE core_banks
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;
ALTER TABLE core_bank_branches
    ADD COLUMN IF NOT EXISTS accounting_unit_id uuid;

-- Legacy rows join the tenant's original business (oldest active unit wins;
-- every tenant has had at least one unit since gl_default_accounts required
-- the column in migration 001).
UPDATE core_cost_centers t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE core_supplier_groups t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE core_customer_groups t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE core_suppliers t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE hr_employee_biodata t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE core_banks t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;
UPDATE core_bank_branches t SET accounting_unit_id = (
    SELECT u.id FROM core_accounting_units u
    WHERE u.tenant_id = t.tenant_id AND u.is_deleted = false
    ORDER BY u.is_active DESC, u.created_at, u.id LIMIT 1)
WHERE t.accounting_unit_id IS NULL;

ALTER TABLE core_cost_centers ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE core_supplier_groups ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE core_customer_groups ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE core_suppliers ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE hr_employee_biodata ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE core_banks ALTER COLUMN accounting_unit_id SET NOT NULL;
ALTER TABLE core_bank_branches ALTER COLUMN accounting_unit_id SET NOT NULL;

-- Composite tenant+unit ownership, matching core_customers (020).
ALTER TABLE core_cost_centers
    ADD CONSTRAINT fk_core_cost_centers_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE core_supplier_groups
    ADD CONSTRAINT fk_core_supplier_groups_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE core_customer_groups
    ADD CONSTRAINT fk_core_customer_groups_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE core_suppliers
    ADD CONSTRAINT fk_core_suppliers_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE hr_employee_biodata
    ADD CONSTRAINT fk_hr_employee_biodata_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE core_banks
    ADD CONSTRAINT fk_core_banks_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);
ALTER TABLE core_bank_branches
    ADD CONSTRAINT fk_core_bank_branches_accounting_unit
    FOREIGN KEY (tenant_id, accounting_unit_id)
    REFERENCES core_accounting_units (tenant_id, id);

-- Scope indexes for the shared-config lists (live rows only).
CREATE INDEX IF NOT EXISTS ix_core_cost_centers_unit_scope
    ON core_cost_centers (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_core_supplier_groups_unit_scope
    ON core_supplier_groups (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_core_customer_groups_unit_scope
    ON core_customer_groups (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_core_suppliers_unit_scope
    ON core_suppliers (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_hr_employee_biodata_unit_scope
    ON hr_employee_biodata (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_core_banks_unit_scope
    ON core_banks (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_core_bank_branches_unit_scope
    ON core_bank_branches (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- Per-unit uniqueness: each business owns its own live names and numbers.
DROP INDEX IF EXISTS uq_cost_centers_live_sibling_name;
CREATE UNIQUE INDEX uq_cost_centers_live_sibling_name
    ON core_cost_centers (tenant_id, accounting_unit_id, parent_id, lower(name))
    NULLS NOT DISTINCT WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_supplier_groups_live_name;
CREATE UNIQUE INDEX uq_supplier_groups_live_name
    ON core_supplier_groups (tenant_id, accounting_unit_id, lower(btrim(name)))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_customer_group_live_name;
CREATE UNIQUE INDEX uq_customer_group_live_name
    ON core_customer_groups (tenant_id, accounting_unit_id, lower(btrim(name)))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_suppliers_account_number;
CREATE UNIQUE INDEX uq_suppliers_account_number
    ON core_suppliers (tenant_id, accounting_unit_id, lower(btrim(account_number)));

DROP INDEX IF EXISTS uq_core_banks_live_code;
CREATE UNIQUE INDEX uq_core_banks_live_code
    ON core_banks (tenant_id, accounting_unit_id, upper(bank_code))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_employee_identifier;
CREATE UNIQUE INDEX uq_employee_identifier
    ON hr_employee_biodata (tenant_id, accounting_unit_id, lower(btrim(employee_identifier)));

COMMIT;
