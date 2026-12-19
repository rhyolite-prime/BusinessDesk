BEGIN;

DELETE FROM core_tenant_reset_registry WHERE table_name = 'gl_reconciliation_history';
DROP TABLE IF EXISTS gl_reconciliation_history;

COMMIT;
