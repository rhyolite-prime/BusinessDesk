BEGIN;
DELETE FROM core_tenant_reset_registry WHERE table_name = 'user_accounting_units';
DROP TABLE IF EXISTS user_accounting_units;
COMMIT;
