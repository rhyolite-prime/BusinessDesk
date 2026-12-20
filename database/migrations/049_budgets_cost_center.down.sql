-- organization_unit_id values are not recoverable: the column returns empty.
-- Rebuilding the live schedule index with a NULLS NOT DISTINCT dimension fails
-- transactionally if live rows would collide; resolve duplicates instead of
-- forcing the rollback.
BEGIN;
ALTER TABLE gl_budgets ADD COLUMN organization_unit_id uuid;
ALTER TABLE gl_budgets RENAME COLUMN cost_center_name TO organization_unit_name;
DROP INDEX uq_gl_budgets_live_schedule;
CREATE UNIQUE INDEX uq_gl_budgets_live_schedule ON gl_budgets(tenant_id,accounting_unit_id,account_id,organization_unit_id,cost_center_id,begin_date,end_date) NULLS NOT DISTINCT WHERE is_deleted=false;
COMMIT;
