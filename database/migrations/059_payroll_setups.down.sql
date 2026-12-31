-- Rollback the payroll setups schema. Child tables are dropped before parents.
BEGIN;

DROP TABLE IF EXISTS pay_months;
DROP TABLE IF EXISTS pay_calendar_details;
DROP TABLE IF EXISTS pay_calendars;
DROP TABLE IF EXISTS pay_salary_notches;
DROP TABLE IF EXISTS pay_salary_grades;
DROP TABLE IF EXISTS pay_bik_rates;
DROP TABLE IF EXISTS pay_bik_types;
DROP TABLE IF EXISTS pay_overtime_rates;
DROP TABLE IF EXISTS pay_overtime_types;
DROP TABLE IF EXISTS pay_deduction_rates;
DROP TABLE IF EXISTS pay_deduction_types;
DROP TABLE IF EXISTS pay_allowance_rates;
DROP TABLE IF EXISTS pay_allowance_types;
DROP TABLE IF EXISTS pay_tax_table_history;
DROP TABLE IF EXISTS pay_tax_tables;
DROP TABLE IF EXISTS pay_tax_reliefs;
DROP TABLE IF EXISTS pay_irs_signatures;
DROP TABLE IF EXISTS pay_gratuities;
DROP TABLE IF EXISTS pay_loan_types;
DROP TABLE IF EXISTS pay_employee_statuses;
DROP TABLE IF EXISTS pay_employee_ranks;
DROP TABLE IF EXISTS pay_employee_categories;

COMMIT;
