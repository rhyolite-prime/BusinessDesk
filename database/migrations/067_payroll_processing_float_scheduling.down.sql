-- Roll back 067. Only run against a disposable development database: the
-- float account rows hold funding history and payroll runs are audit records.
BEGIN;

DROP INDEX IF EXISTS ix_pay_monthly_results_float_transaction;
ALTER TABLE pay_monthly_results
    DROP CONSTRAINT IF EXISTS fk_pay_monthly_results_float_transaction;

DROP INDEX IF EXISTS ix_pay_process_runs_schedule;
ALTER TABLE pay_process_runs
    DROP CONSTRAINT IF EXISTS fk_pay_process_runs_schedule;

DROP TABLE IF EXISTS pay_monthly_results;
DROP TABLE IF EXISTS pay_float_transactions;
DROP TABLE IF EXISTS pay_float_accounts;
DROP TABLE IF EXISTS pay_process_schedules;
DROP TABLE IF EXISTS pay_posting_accounts;
DROP TABLE IF EXISTS pay_process_runs;
DROP TABLE IF EXISTS core_payroll_float_fee_settings;

DELETE FROM core_tenant_reset_registry
WHERE table_name IN (
    'pay_process_runs',
    'pay_monthly_results',
    'pay_process_schedules',
    'pay_posting_accounts',
    'pay_float_accounts',
    'pay_float_transactions');

COMMIT;
