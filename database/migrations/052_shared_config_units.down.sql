-- Reverse052_shared_config_units.sql: restore tenant-wide uniqueness, drop
-- the composite foreign keys and unit columns. Rows keep whichever unit the
-- backfill gave them until the columns are dropped.
BEGIN;

DROP INDEX IF EXISTS uq_cost_centers_live_sibling_name;
CREATE UNIQUE INDEX uq_cost_centers_live_sibling_name
    ON core_cost_centers (tenant_id, parent_id, lower(name))
    NULLS NOT DISTINCT WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_supplier_groups_live_name;
CREATE UNIQUE INDEX uq_supplier_groups_live_name
    ON core_supplier_groups (tenant_id, lower(btrim(name)))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_customer_group_live_name;
CREATE UNIQUE INDEX uq_customer_group_live_name
    ON core_customer_groups (tenant_id, lower(btrim(name)))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_suppliers_account_number;
CREATE UNIQUE INDEX uq_suppliers_account_number
    ON core_suppliers (tenant_id, lower(btrim(account_number)));

DROP INDEX IF EXISTS uq_core_banks_live_code;
CREATE UNIQUE INDEX uq_core_banks_live_code
    ON core_banks (tenant_id, upper(bank_code))
    WHERE is_deleted = false;

DROP INDEX IF EXISTS uq_employee_identifier;
CREATE UNIQUE INDEX uq_employee_identifier
    ON hr_employee_biodata (tenant_id, lower(btrim(employee_identifier)));

DROP INDEX IF EXISTS ix_core_cost_centers_unit_scope;
DROP INDEX IF EXISTS ix_core_supplier_groups_unit_scope;
DROP INDEX IF EXISTS ix_core_customer_groups_unit_scope;
DROP INDEX IF EXISTS ix_core_suppliers_unit_scope;
DROP INDEX IF EXISTS ix_hr_employee_biodata_unit_scope;
DROP INDEX IF EXISTS ix_core_banks_unit_scope;
DROP INDEX IF EXISTS ix_core_bank_branches_unit_scope;

ALTER TABLE core_cost_centers DROP CONSTRAINT IF EXISTS fk_core_cost_centers_accounting_unit;
ALTER TABLE core_supplier_groups DROP CONSTRAINT IF EXISTS fk_core_supplier_groups_accounting_unit;
ALTER TABLE core_customer_groups DROP CONSTRAINT IF EXISTS fk_core_customer_groups_accounting_unit;
ALTER TABLE core_suppliers DROP CONSTRAINT IF EXISTS fk_core_suppliers_accounting_unit;
ALTER TABLE hr_employee_biodata DROP CONSTRAINT IF EXISTS fk_hr_employee_biodata_accounting_unit;
ALTER TABLE core_banks DROP CONSTRAINT IF EXISTS fk_core_banks_accounting_unit;
ALTER TABLE core_bank_branches DROP CONSTRAINT IF EXISTS fk_core_bank_branches_accounting_unit;

ALTER TABLE core_cost_centers DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE core_supplier_groups DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE core_customer_groups DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE core_suppliers DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE hr_employee_biodata DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE core_banks DROP COLUMN IF EXISTS accounting_unit_id;
ALTER TABLE core_bank_branches DROP COLUMN IF EXISTS accounting_unit_id;

COMMIT;
