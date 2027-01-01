-- Rollback migration 069 (payroll special earnings)

BEGIN;

DELETE FROM core_tenant_reset_registry
WHERE table_name IN ('pay_special_earnings', 'pay_special_earning_exemptions');

DROP INDEX IF EXISTS ix_pay_bonus_onetime_allowances_special_earning;
ALTER TABLE pay_bonus_onetime_allowances DROP COLUMN IF EXISTS special_earning_id;
ALTER TABLE pay_bonus_onetime_allowances DROP COLUMN IF EXISTS is_special_earning;

DROP TABLE IF EXISTS pay_special_earning_exemptions;
DROP TABLE IF EXISTS pay_special_earnings;

COMMIT;
