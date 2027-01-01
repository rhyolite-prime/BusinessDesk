-- Roll back 068. Development databases only: the ledger rows are the
-- itemised payroll history reconstructed from pay_monthly_results, and the
-- Hist rows are the posted-month archive copied from the live rows.

BEGIN;

DROP VIEW IF EXISTS paymaster_hist;
DROP VIEW IF EXISTS pay_paymaster_hist;
DROP VIEW IF EXISTS paymaster;
DROP VIEW IF EXISTS pay_paymaster;
DROP VIEW IF EXISTS pay_monthly_allowances_hist;
DROP VIEW IF EXISTS pay_monthly_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_benefits_in_kind_hist;
DROP VIEW IF EXISTS pay_monthly_bonuses_hist;
DROP VIEW IF EXISTS pay_monthly_reliefs_hist;
DROP VIEW IF EXISTS pay_monthly_overtime_hist;
DROP VIEW IF EXISTS pay_monthly_loan_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_salary_advances_hist;
DROP VIEW IF EXISTS pay_monthly_onetime_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_ssnit_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_pf_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_sec_pf_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_irs_taxes_hist;
DROP VIEW IF EXISTS pay_monthly_cumulative_deductions_hist;
DROP VIEW IF EXISTS pay_monthly_super_annuation_hist;
DROP VIEW IF EXISTS pay_monthly_allowances;
DROP VIEW IF EXISTS pay_monthly_deductions;
DROP VIEW IF EXISTS pay_monthly_benefits_in_kind;
DROP VIEW IF EXISTS pay_monthly_bonuses;
DROP VIEW IF EXISTS pay_monthly_reliefs;
DROP VIEW IF EXISTS pay_monthly_overtime;
DROP VIEW IF EXISTS pay_monthly_loan_deductions;
DROP VIEW IF EXISTS pay_monthly_salary_advances;
DROP VIEW IF EXISTS pay_monthly_onetime_deductions;
DROP VIEW IF EXISTS pay_monthly_ssnit_deductions;
DROP VIEW IF EXISTS pay_monthly_pf_deductions;
DROP VIEW IF EXISTS pay_monthly_sec_pf_deductions;
DROP VIEW IF EXISTS pay_monthly_irs_taxes;
DROP VIEW IF EXISTS pay_monthly_cumulative_deductions;
DROP VIEW IF EXISTS pay_monthly_super_annuation;

DROP TABLE IF EXISTS pay_monthly_results_hist;
DROP TABLE IF EXISTS pay_monthly_ledger_hist;
DROP TABLE IF EXISTS pay_monthly_ledger;

DELETE FROM core_tenant_reset_registry
WHERE table_name IN ('pay_monthly_ledger', 'pay_monthly_results_hist',
                     'pay_monthly_ledger_hist');

COMMIT;
