-- Destructive rollback for 054: drops the period-close run evidence. Period
-- records, statuses, closing journals and period events are left intact.
-- Back up first; stop application writes and deploy a compatible
-- application version if rolling back.
BEGIN;

DROP TRIGGER IF EXISTS protect_gl_period_close_run ON gl_period_close_runs;
DROP TRIGGER IF EXISTS check_gl_period_close_run_scope ON gl_period_close_runs;
DROP FUNCTION IF EXISTS protect_gl_period_close_run();
DROP FUNCTION IF EXISTS check_gl_period_close_run_scope();
DROP TABLE IF EXISTS gl_period_close_runs;

DELETE FROM core_tenant_reset_registry WHERE table_name = 'gl_period_close_runs';

COMMIT;
