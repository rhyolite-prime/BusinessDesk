-- Rollback for 060: removes the payroll reset registry rows only. Payroll
-- tables and their data are left intact, but once removed the whole-tenant
-- reset is blocked again until 059 tables are re-registered.
BEGIN;
DELETE FROM core_tenant_reset_registry WHERE reset_group='payroll' AND module='Payroll'
 AND table_name LIKE 'pay\_%';
COMMIT;
