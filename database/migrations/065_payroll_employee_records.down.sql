-- Down migration for 065_payroll_employee_records.sql: drops the payroll
-- employee-records tables and their tenant reset registry rows.
BEGIN;

DELETE FROM core_tenant_reset_registry WHERE table_name IN (
 'pay_employee_salary_info','pay_employee_days_worked','pay_employee_allowances',
 'pay_employee_deductions','pay_employee_benefits_in_kind','pay_employee_ssnit',
 'pay_overtime_timesheets','pay_employee_reliefs','pay_employee_loans',
 'pay_employee_salary_advances','pay_loan_repayment_schedules',
 'pay_loan_amortization_history','pay_bonus_onetime_allowances',
 'pay_employee_onetime_deductions');

DROP TABLE pay_loan_amortization_history;
DROP TABLE pay_loan_repayment_schedules;
DROP TABLE pay_employee_salary_advances;
DROP TABLE pay_employee_loans;
DROP TABLE pay_overtime_timesheets;
DROP TABLE pay_employee_ssnit;
DROP TABLE pay_employee_reliefs;
DROP TABLE pay_employee_benefits_in_kind;
DROP TABLE pay_employee_deductions;
DROP TABLE pay_employee_allowances;
DROP TABLE pay_employee_days_worked;
DROP TABLE pay_employee_salary_info;
DROP TABLE pay_bonus_onetime_allowances;
DROP TABLE pay_employee_onetime_deductions;

COMMIT;
