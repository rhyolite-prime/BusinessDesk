-- Migration 049 drops gl_budgets.organization_unit_id, and PostgreSQL drops any
-- index that contains a dropped column: uq_gl_budgets_live_schedule disappeared
-- with it. Recreate the live schedule index on the remaining dimensions so the
-- duplicate-schedule guard and budget readiness are restored. IF NOT EXISTS
-- keeps this a no-op where the index survived (or was already repaired).
-- Schedules that differed only by the dropped dimension now collide and fail
-- this migration transactionally: resolve duplicates explicitly, never by
-- silently deleting history.
BEGIN;
CREATE UNIQUE INDEX IF NOT EXISTS uq_gl_budgets_live_schedule ON gl_budgets(tenant_id,accounting_unit_id,account_id,cost_center_id,begin_date,end_date) NULLS NOT DISTINCT WHERE is_deleted=false;
COMMIT;
