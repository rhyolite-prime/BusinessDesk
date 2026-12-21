-- Budgets are cost-center scoped only: the denormalized header name now
-- describes the cost center (like account_name) and the legacy
-- organizational-unit reference is removed. Dropping organization_unit_id also
-- removes it from uq_gl_budgets_live_schedule, which keeps its remaining
-- columns; duplicate schedules that differed only by that dimension now fail
-- the index and must be resolved explicitly.
BEGIN;
ALTER TABLE gl_budgets RENAME COLUMN organization_unit_name TO cost_center_name;
ALTER TABLE gl_budgets DROP COLUMN organization_unit_id;
COMMIT;
