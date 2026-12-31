BEGIN;
-- Apply after 059. Registers the payroll setup tables with the tenant reset
-- registry so the Preferences "Initialize tenant business data" flow can
-- preview and clear payroll setup data. Without these rows the whole-tenant
-- reset is blocked by "Unreviewed tenant tables". They share one reset group
-- because setup rows reference each other (categories, tax tables, calendars).
INSERT INTO core_tenant_reset_registry(table_name,module,reset_group) VALUES
 ('pay_employee_categories','Payroll','payroll'),
 ('pay_employee_ranks','Payroll','payroll'),
 ('pay_employee_statuses','Payroll','payroll'),
 ('pay_loan_types','Payroll','payroll'),
 ('pay_gratuities','Payroll','payroll'),
 ('pay_irs_signatures','Payroll','payroll'),
 ('pay_tax_reliefs','Payroll','payroll'),
 ('pay_tax_tables','Payroll','payroll'),
 ('pay_tax_table_history','Payroll','payroll'),
 ('pay_allowance_types','Payroll','payroll'),
 ('pay_allowance_rates','Payroll','payroll'),
 ('pay_deduction_types','Payroll','payroll'),
 ('pay_deduction_rates','Payroll','payroll'),
 ('pay_overtime_types','Payroll','payroll'),
 ('pay_overtime_rates','Payroll','payroll'),
 ('pay_bik_types','Payroll','payroll'),
 ('pay_bik_rates','Payroll','payroll'),
 ('pay_salary_grades','Payroll','payroll'),
 ('pay_salary_notches','Payroll','payroll'),
 ('pay_calendars','Payroll','payroll'),
 ('pay_calendar_details','Payroll','payroll'),
 ('pay_months','Payroll','payroll');
COMMIT;
