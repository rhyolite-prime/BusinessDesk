-- Payroll monthly ledger: the itemised monthly tables the legacy
-- ProcessPayManager (templates/ProcessPayManager.cs) writes one row at a time.
--
-- Migration 067 collapsed the legacy monthly tables into the per-period
-- summary `pay_monthly_results` plus a `lines` jsonb bag. That is the right
-- shape for the run itself (one live row per employee per period), but it is
-- the wrong shape for the itemised data the legacy engine produced:
--
--   * `pay_monthly_results.lines` only itemises allowances. Deductions,
--     reliefs, loans, advances, one-time deductions, statutory contributions,
--     overtime, bonuses and benefits in kind are stored as aggregates, so the
--     monthly reports (pay register, payslip, SSNIT/PF returns, loan payout)
--     cannot rebuild the lines the legacy `Monthly*` tables carried.
--   * The legacy `Paymaster` name is the per-employee period result; it is
--     already `pay_monthly_results`, so it is exposed as the `paymaster` /
--     `pay_paymaster` views rather than duplicated into a second physical
--     table with the same rows.
--
-- This migration keeps one source of truth and restores the legacy query
-- surface:
--
--   pay_monthly_ledger              one row per itemised earning/deduction line
--   pay_monthly_results_hist        PaymasterHist: posted-month archive
--   pay_monthly_ledger_hist         Monthly*Hist: posted-month archive
--   paymaster / pay_paymaster       view over pay_monthly_results (legacy names)
--   paymaster_hist / pay_paymaster_hist   view over the posted archive
--   pay_monthly_allowances          view over pay_monthly_ledger
--   pay_monthly_deductions          view over pay_monthly_ledger
--   pay_monthly_benefits_in_kind    view over pay_monthly_ledger
--   pay_monthly_bonuses             view over pay_monthly_ledger
--   pay_monthly_reliefs             view over pay_monthly_ledger
--   pay_monthly_overtime            view over pay_monthly_ledger
--   pay_monthly_loan_deductions     view over pay_monthly_ledger
--   pay_monthly_salary_advances     view over pay_monthly_ledger
--   pay_monthly_onetime_deductions  view over pay_monthly_ledger
--   pay_monthly_ssnit_deductions    view over pay_monthly_ledger
--   pay_monthly_pf_deductions       view over pay_monthly_ledger
--   pay_monthly_sec_pf_deductions   view over pay_monthly_ledger
--   pay_monthly_irs_taxes           view over pay_monthly_ledger
--   pay_monthly_cumulative_deductions view over pay_monthly_ledger
--
-- One typed ledger table replaces fifteen near-identical monthly tables: the
-- discriminator `entry_type` plus the shared columns carry every legacy row,
-- and the views keep the legacy report queries working. Re-processing a month
-- soft deletes the previous run's ledger rows exactly like the summary rows
-- (InitPayroll parity); historical runs stay readable through `process_run_id`.
--
-- Apply after 067.

BEGIN;

-- ---------------------------------------------------------------------------
-- 1. Itemised monthly ledger
-- ---------------------------------------------------------------------------
-- `entry_type` is the legacy table the line came from. `amount` is always the
-- employee's own (deducted/contributed) amount; `employer_amount` carries the
-- employer side where the legacy table had one. `sort_order` preserves the
-- legacy insertion order inside an employee/period so payslips and registers
-- render deterministically.

CREATE TABLE pay_monthly_ledger (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    process_run_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    -- Snapshot columns: payslips are historical documents, so the employee
    -- name/classification is frozen at processing time (same rule as
    -- pay_monthly_results).
    employee_identifier varchar(20) NOT NULL DEFAULT '',
    employee_name varchar(320) NOT NULL DEFAULT '',
    category_name varchar(150) NOT NULL DEFAULT '',
    department_name varchar(150) NOT NULL DEFAULT '',
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
    entry_type varchar(40) NOT NULL CHECK (entry_type IN (
        'allowance', 'deduction', 'benefit_in_kind', 'bonus', 'relief',
        'overtime', 'loan_deduction', 'salary_advance', 'onetime_deduction',
        'ssnit', 'provident_fund', 'second_provident_fund', 'super_annuation',
        'irs_tax', 'cumulative_deduction')),
    entry_type_id uuid,
    entry_type_name varchar(200) NOT NULL DEFAULT '',
    description varchar(300) NOT NULL DEFAULT '',
    amount numeric(18,2) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    employer_amount numeric(18,2) NOT NULL DEFAULT 0 CHECK (employer_amount >= 0),
    taxable boolean NOT NULL DEFAULT false,
    ssf boolean NOT NULL DEFAULT false,
    provident_fund boolean NOT NULL DEFAULT false,
    allowance_days integer NOT NULL DEFAULT 0 CHECK (allowance_days >= 0),
    is_monthly boolean NOT NULL DEFAULT false,
    is_special_earning boolean NOT NULL DEFAULT false,
    overtime_hours numeric(12,4) NOT NULL DEFAULT 0 CHECK (overtime_hours >= 0),
    loan_period integer NOT NULL DEFAULT 0 CHECK (loan_period >= 0),
    opening_balance numeric(18,2) NOT NULL DEFAULT 0 CHECK (opening_balance >= 0),
    closing_balance numeric(18,2) NOT NULL DEFAULT 0 CHECK (closing_balance >= 0),
    monthly_payment numeric(18,2) NOT NULL DEFAULT 0 CHECK (monthly_payment >= 0),
    principal_payment numeric(18,2) NOT NULL DEFAULT 0 CHECK (principal_payment >= 0),
    interest_payment numeric(18,2) NOT NULL DEFAULT 0 CHECK (interest_payment >= 0),
    principal_balance numeric(18,2) NOT NULL DEFAULT 0 CHECK (principal_balance >= 0),
    interest_plus_principal_balance numeric(18,2) NOT NULL DEFAULT 0
        CHECK (interest_plus_principal_balance >= 0),
    schedule_date date,
    employee_loan_id uuid,
    employee_loan_repayment_schedule_id uuid,
    loan_type_id uuid,
    loan_date date,
    currency_id uuid REFERENCES core_currencies(id) ON DELETE SET NULL,
    sort_order integer NOT NULL DEFAULT 0,
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid REFERENCES users(id),
    last_modified_at timestamptz,
    last_modified_by_user_id uuid REFERENCES users(id),
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid REFERENCES users(id),
    version integer NOT NULL DEFAULT 1 CHECK (version > 0),
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (tenant_id, employee_id)
        REFERENCES hr_employee_biodata (tenant_id, id),
    FOREIGN KEY (tenant_id, process_run_id)
        REFERENCES pay_process_runs (tenant_id, id) ON DELETE CASCADE,
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_monthly_ledger_period
    ON pay_monthly_ledger (tenant_id, accounting_unit_id, year DESC, month DESC)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_ledger_run
    ON pay_monthly_ledger (tenant_id, process_run_id)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_ledger_employee_period
    ON pay_monthly_ledger (tenant_id, accounting_unit_id, employee_id, year, month)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_ledger_type_period
    ON pay_monthly_ledger (tenant_id, accounting_unit_id, entry_type, year, month)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- 2. Backfill ledger rows from the runs that already exist
-- ---------------------------------------------------------------------------
-- Allowances are already itemised in pay_monthly_results.lines; every other
-- legacy monthly table is reconstructed as one line per non-zero summary
-- column. The backfill only touches live summary rows, so re-processing a
-- month later does not create duplicates.

INSERT INTO pay_monthly_ledger
    (tenant_id, accounting_unit_id, process_run_id, employee_id,
     employee_identifier, employee_name, category_name, department_name,
     month, year, entry_type, entry_type_name, description, amount,
     employer_amount, taxable, ssf, provident_fund, allowance_days, is_monthly,
     overtime_hours, currency_id, sort_order, created_at, created_by_user_id)
SELECT r.tenant_id, r.accounting_unit_id, r.process_run_id, r.employee_id,
       r.employee_identifier, r.employee_name, r.category_name, r.department_name,
       r.month, r.year, e.entry_type, e.entry_type_name, e.description, e.amount,
       e.employer_amount, e.taxable, e.ssf, e.provident_fund, 0, false, 0,
       r.currency_id, e.sort_order, r.created_at, r.created_by_user_id
FROM pay_monthly_results r
CROSS JOIN LATERAL (VALUES
    ('benefit_in_kind', 'Benefits in kind', 'Benefits in kind',
     r.benefits_in_kind, 0::numeric, false, false, false, 10),
    ('overtime', 'Overtime', 'Overtime',
     r.overtime_amount, 0::numeric, true, false, false, 20),
    ('relief', 'Tax relief', 'Tax relief',
     r.reliefs_applied, 0::numeric, false, false, false, 30),
    ('loan_deduction', 'Loan deduction', 'Loan deduction',
     r.loan_deduction, 0::numeric, false, false, false, 40),
    ('salary_advance', 'Salary advance', 'Salary advance',
     r.salary_advance_deduction, 0::numeric, false, false, false, 50),
    ('onetime_deduction', 'One-time deduction', 'One-time deduction',
     r.other_deductions, 0::numeric, false, false, false, 60),
    ('ssnit', 'Social security', 'Social security (employee)',
     r.ssnit_employee, r.ssnit_employer, false, true, false, 70),
    ('provident_fund', 'Provident fund', 'Provident fund (employee)',
     r.provident_fund_employee, r.provident_fund_employer, false, false, true, 80),
    ('second_provident_fund', 'Second provident fund',
     'Second provident fund (employee)', r.second_provident_fund_employee,
     0::numeric, false, false, true, 90),
    ('super_annuation', 'Superannuation', 'Superannuation (employee)',
     r.super_annuation_employee, r.super_annuation_employer, false, false, true,
     100),
    ('irs_tax', 'Income tax', 'Income tax', r.income_tax, 0::numeric, false,
     false, false, 110),
    ('cumulative_deduction', 'Cumulative deduction', 'Total deductions',
     r.total_deductions, 0::numeric, false, false, false, 120)
) AS e(entry_type, entry_type_name, description, amount, employer_amount,
       taxable, ssf, provident_fund, sort_order)
WHERE r.is_deleted = false AND e.amount <> 0;

INSERT INTO pay_monthly_ledger
    (tenant_id, accounting_unit_id, process_run_id, employee_id,
     employee_identifier, employee_name, category_name, department_name,
     month, year, entry_type, entry_type_name, description, amount, taxable,
     is_monthly, currency_id, sort_order, created_at, created_by_user_id)
SELECT r.tenant_id, r.accounting_unit_id, r.process_run_id, r.employee_id,
       r.employee_identifier, r.employee_name, r.category_name, r.department_name,
       r.month, r.year, 'allowance', 'Allowance', 'Allowance',
       (a.value->>'amount')::numeric, COALESCE((a.value->>'taxable')::boolean, false),
       true, r.currency_id, a.ordinality::int, r.created_at, r.created_by_user_id
FROM pay_monthly_results r
CROSS JOIN LATERAL jsonb_array_elements(
    COALESCE(r.lines->'allowances', '[]'::jsonb)) WITH ORDINALITY
    AS a(value, ordinality)
WHERE r.is_deleted = false
  AND COALESCE((a.value->>'amount')::numeric, 0) <> 0;

-- ---------------------------------------------------------------------------
-- 3. Hist tables: the posted-month archive
-- ---------------------------------------------------------------------------
-- PostPayroll parity: when the payroll for a month is posted, the posted
-- run's rows are copied into the Hist tables. The live tables always hold
-- the current state of the period; the Hist tables keep the exact rows the
-- journal posted, so later re-processing (or a payout edit) can never
-- rewrite the archived month. One summary table and one itemised table
-- replace the legacy PaymasterHist + fifteen Monthly*Hist tables.
--
-- LIKE ... INCLUDING ALL keeps every column, default, check and index of the
-- live tables; only the foreign keys are re-declared below. Historical rows
-- keep the id of the live row they were copied from, so a live row and its
-- archived copy are always traceable.

CREATE TABLE pay_monthly_results_hist (LIKE pay_monthly_results INCLUDING ALL,
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (tenant_id, employee_id)
        REFERENCES hr_employee_biodata (tenant_id, id),
    FOREIGN KEY (tenant_id, process_run_id)
        REFERENCES pay_process_runs (tenant_id, id) ON DELETE CASCADE
);

CREATE TABLE pay_monthly_ledger_hist (LIKE pay_monthly_ledger INCLUDING ALL,
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (tenant_id, employee_id)
        REFERENCES hr_employee_biodata (tenant_id, id),
    FOREIGN KEY (tenant_id, process_run_id)
        REFERENCES pay_process_runs (tenant_id, id) ON DELETE CASCADE
);

-- Runs already posted before this migration get their archive now.
INSERT INTO pay_monthly_results_hist
SELECT r.* FROM pay_monthly_results r
JOIN pay_process_runs run ON run.tenant_id = r.tenant_id
     AND run.id = r.process_run_id
WHERE r.is_deleted = false AND run.status = 'posted'
ON CONFLICT (tenant_id, id) DO NOTHING;

INSERT INTO pay_monthly_ledger_hist
SELECT l.* FROM pay_monthly_ledger l
JOIN pay_process_runs run ON run.tenant_id = l.tenant_id
     AND run.id = l.process_run_id
WHERE l.is_deleted = false AND run.status = 'posted'
ON CONFLICT (tenant_id, id) DO NOTHING;

-- ---------------------------------------------------------------------------
-- 4. Legacy monthly table names, as views over the ledger
-- ---------------------------------------------------------------------------
-- Every view keeps the legacy column names so existing report SQL keeps
-- working. They are read-only by construction (single-table select).

CREATE VIEW pay_monthly_allowances AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS allowance_type_id,
       entry_type_name AS allowance_type_name, description, amount, taxable, ssf,
       provident_fund, allowance_days, is_monthly, month, year, currency_id,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'allowance';

CREATE VIEW pay_monthly_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS deduction_type_id,
       entry_type_name AS deduction_type_name, description, amount,
       employer_amount, month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'deduction';

CREATE VIEW pay_monthly_benefits_in_kind AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS benefit_in_kind_type_id,
       entry_type_name AS benefit_in_kind_type_name, description, amount, month,
       year, sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'benefit_in_kind';

CREATE VIEW pay_monthly_bonuses AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS earning_type_id,
       entry_type_name AS earning_type_name, description, amount,
       is_special_earning, month, year, sort_order, is_deleted, version,
       created_at, created_by_user_id, last_modified_at, last_modified_by_user_id,
       deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'bonus';

CREATE VIEW pay_monthly_reliefs AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS relief_type_id,
       entry_type_name AS relief_type_name, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'relief';

CREATE VIEW pay_monthly_overtime AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS overtime_type_id,
       entry_type_name AS overtime_type_name, description, amount, overtime_hours,
       taxable, month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'overtime';

CREATE VIEW pay_monthly_loan_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, employee_loan_id, entry_type_name AS
       employee_loan_name, description, loan_type_id, entry_type_name AS
       loan_type_name, loan_period, monthly_payment AS loan_amount, monthly_payment,
       opening_balance, closing_balance, month, year, schedule_date,
       principal_payment, interest_payment, principal_balance,
       interest_plus_principal_balance, employee_loan_repayment_schedule_id,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'loan_deduction';

CREATE VIEW pay_monthly_salary_advances AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, loan_type_id, entry_type_name AS
       loan_type_name, description, amount, loan_date, month, year, sort_order,
       is_deleted, version, created_at, created_by_user_id, last_modified_at,
       last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'salary_advance';

CREATE VIEW pay_monthly_onetime_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS deduction_type_id,
       entry_type_name AS deduction_type_name, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'onetime_deduction';

CREATE VIEW pay_monthly_ssnit_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'ssnit';

CREATE VIEW pay_monthly_pf_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'provident_fund';

CREATE VIEW pay_monthly_sec_pf_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'second_provident_fund';

CREATE VIEW pay_monthly_irs_taxes AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'irs_tax';

CREATE VIEW pay_monthly_cumulative_deductions AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'cumulative_deduction';

CREATE VIEW pay_monthly_super_annuation AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger WHERE entry_type = 'super_annuation';

-- ---------------------------------------------------------------------------
-- 5. Hist views: the legacy *Hist table names, over the archive
-- ---------------------------------------------------------------------------
-- Same columns as the live views, read from the posted-month archive.

CREATE VIEW pay_monthly_allowances_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS allowance_type_id,
       entry_type_name AS allowance_type_name, description, amount, taxable, ssf,
       provident_fund, allowance_days, is_monthly, month, year, currency_id,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'allowance';

CREATE VIEW pay_monthly_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS deduction_type_id,
       entry_type_name AS deduction_type_name, description, amount,
       employer_amount, month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'deduction';

CREATE VIEW pay_monthly_benefits_in_kind_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS benefit_in_kind_type_id,
       entry_type_name AS benefit_in_kind_type_name, description, amount, month,
       year, sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'benefit_in_kind';

CREATE VIEW pay_monthly_bonuses_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS earning_type_id,
       entry_type_name AS earning_type_name, description, amount,
       is_special_earning, month, year, sort_order, is_deleted, version,
       created_at, created_by_user_id, last_modified_at, last_modified_by_user_id,
       deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'bonus';

CREATE VIEW pay_monthly_reliefs_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS relief_type_id,
       entry_type_name AS relief_type_name, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'relief';

CREATE VIEW pay_monthly_overtime_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS overtime_type_id,
       entry_type_name AS overtime_type_name, description, amount, overtime_hours,
       taxable, month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'overtime';

CREATE VIEW pay_monthly_loan_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, employee_loan_id, entry_type_name AS
       employee_loan_name, description, loan_type_id, entry_type_name AS
       loan_type_name, loan_period, monthly_payment AS loan_amount, monthly_payment,
       opening_balance, closing_balance, month, year, schedule_date,
       principal_payment, interest_payment, principal_balance,
       interest_plus_principal_balance, employee_loan_repayment_schedule_id,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'loan_deduction';

CREATE VIEW pay_monthly_salary_advances_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, loan_type_id, entry_type_name AS
       loan_type_name, description, amount, loan_date, month, year, sort_order,
       is_deleted, version, created_at, created_by_user_id, last_modified_at,
       last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'salary_advance';

CREATE VIEW pay_monthly_onetime_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, entry_type_id AS deduction_type_id,
       entry_type_name AS deduction_type_name, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'onetime_deduction';

CREATE VIEW pay_monthly_ssnit_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'ssnit';

CREATE VIEW pay_monthly_pf_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'provident_fund';

CREATE VIEW pay_monthly_sec_pf_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'second_provident_fund';

CREATE VIEW pay_monthly_irs_taxes_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'irs_tax';

CREATE VIEW pay_monthly_cumulative_deductions_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, month, year,
       sort_order, is_deleted, version, created_at, created_by_user_id,
       last_modified_at, last_modified_by_user_id, deleted_at, deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'cumulative_deduction';

CREATE VIEW pay_monthly_super_annuation_hist AS
SELECT id, tenant_id, accounting_unit_id, process_run_id, employee_id,
       employee_identifier, employee_name, department_name AS employee_department,
       category_name AS employee_category, description, amount, employer_amount,
       month, year, sort_order, is_deleted, version, created_at,
       created_by_user_id, last_modified_at, last_modified_by_user_id, deleted_at,
       deleted_by_user_id
FROM pay_monthly_ledger_hist WHERE entry_type = 'super_annuation';

-- ---------------------------------------------------------------------------
-- 6. Paymaster (legacy per-employee period result)
-- ---------------------------------------------------------------------------
-- pay_monthly_results already holds exactly one live row per employee per
-- period with the same financial content as the legacy Paymaster, so the
-- legacy name is a view rather than a second physical copy. Columns the
-- summary does not carry (hourly rate, withholding flags, buy/sell rates) are
-- exposed as defaults and are added to the summary in a later increment if a
-- report needs them.

CREATE VIEW pay_paymaster AS
SELECT r.id, r.tenant_id, r.accounting_unit_id, r.process_run_id, r.employee_id,
       r.employee_identifier, r.employee_name,
       r.department_name AS employee_department,
       r.category_name AS employee_category,
       r.month, r.year, r.days_worked, r.days_in_period,
       r.basic_salary,
       r.taxable_allowances, r.non_taxable_allowances,
       r.overtime_amount AS taxable_over_time,
       0::numeric AS non_taxable_over_time,
       0::numeric AS over_time_tax,
       0::numeric AS overtime_excess_tax,
       r.benefits_in_kind,
       r.reliefs_applied AS tax_relief,
       r.ssnit_employee AS employee_ssf_deduction,
       r.ssnit_employer AS employer_ssf_deduction,
       r.provident_fund_employee AS employee_provident_fund_contribution,
       r.provident_fund_employer AS employer_provident_fund_contribution,
       r.second_provident_fund_employee AS employee_sec_provident_fund_contribution,
       0::numeric AS employer_sec_provident_fund_contribution,
       r.super_annuation_employee, r.super_annuation_employer,
       r.taxable_income,
       r.income_tax AS irs_tax,
       r.loan_deduction,
       r.salary_advance_deduction AS total_salary_advance,
       r.other_deductions AS one_time_deduction,
       0::numeric AS voluntary_deduction,
       0::numeric AS special_earning,
       0::numeric AS taxable_special_earning,
       0::numeric AS non_taxable_special_earning,
       0::numeric AS bonux_tax,
       r.total_deductions,
       r.net_pay AS net_salary,
       r.gross_pay,
       r.total_statutory,
       r.employer_cost,
       r.currency_id,
       c.code AS currency_name,
       0::numeric AS buy_rate,
       0::numeric AS sell_rate,
       0::numeric AS hours_worked,
       0::numeric AS hourly_rate,
       false AS with_held,
       0::numeric AS with_held_rate,
       ''::varchar(50) AS contribution_type,
       0::numeric AS employee_contribution,
       0::numeric AS employer_contribution,
       (r.payment_status = 'paid') AS is_paid,
       r.payment_status,
       r.paid_at,
       r.lines,
       r.is_deleted, r.version, r.created_at, r.created_by_user_id,
       r.last_modified_at, r.last_modified_by_user_id, r.deleted_at,
       r.deleted_by_user_id
FROM pay_monthly_results r
LEFT JOIN core_currencies c ON c.id = r.currency_id;

-- Legacy un-prefixed alias used by the old reports.
CREATE VIEW paymaster AS SELECT * FROM pay_paymaster;

-- Posted-month archive under the legacy PaymasterHist name.
CREATE VIEW pay_paymaster_hist AS
SELECT r.id, r.tenant_id, r.accounting_unit_id, r.process_run_id, r.employee_id,
       r.employee_identifier, r.employee_name,
       r.department_name AS employee_department,
       r.category_name AS employee_category,
       r.month, r.year, r.days_worked, r.days_in_period,
       r.basic_salary,
       r.taxable_allowances, r.non_taxable_allowances,
       r.overtime_amount AS taxable_over_time,
       0::numeric AS non_taxable_over_time,
       0::numeric AS over_time_tax,
       0::numeric AS overtime_excess_tax,
       r.benefits_in_kind,
       r.reliefs_applied AS tax_relief,
       r.ssnit_employee AS employee_ssf_deduction,
       r.ssnit_employer AS employer_ssf_deduction,
       r.provident_fund_employee AS employee_provident_fund_contribution,
       r.provident_fund_employer AS employer_provident_fund_contribution,
       r.second_provident_fund_employee AS employee_sec_provident_fund_contribution,
       0::numeric AS employer_sec_provident_fund_contribution,
       r.super_annuation_employee, r.super_annuation_employer,
       r.taxable_income,
       r.income_tax AS irs_tax,
       r.loan_deduction,
       r.salary_advance_deduction AS total_salary_advance,
       r.other_deductions AS one_time_deduction,
       0::numeric AS voluntary_deduction,
       0::numeric AS special_earning,
       0::numeric AS taxable_special_earning,
       0::numeric AS non_taxable_special_earning,
       0::numeric AS bonux_tax,
       r.total_deductions,
       r.net_pay AS net_salary,
       r.gross_pay,
       r.total_statutory,
       r.employer_cost,
       r.currency_id,
       c.code AS currency_name,
       0::numeric AS buy_rate,
       0::numeric AS sell_rate,
       0::numeric AS hours_worked,
       0::numeric AS hourly_rate,
       false AS with_held,
       0::numeric AS with_held_rate,
       ''::varchar(50) AS contribution_type,
       0::numeric AS employee_contribution,
       0::numeric AS employer_contribution,
       (r.payment_status = 'paid') AS is_paid,
       r.payment_status,
       r.paid_at,
       r.lines,
       r.is_deleted, r.version, r.created_at, r.created_by_user_id,
       r.last_modified_at, r.last_modified_by_user_id, r.deleted_at,
       r.deleted_by_user_id
FROM pay_monthly_results_hist r
LEFT JOIN core_currencies c ON c.id = r.currency_id;
CREATE VIEW paymaster_hist AS SELECT * FROM pay_paymaster_hist;

-- ---------------------------------------------------------------------------
-- 7. Tenant reset registry
-- ---------------------------------------------------------------------------
-- Ledger rows are business data and are cleared with the payroll processing
-- reset group, exactly like pay_monthly_results.

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group) VALUES
 ('pay_monthly_ledger', 'Payroll', 'payroll-processing'),
 ('pay_monthly_results_hist', 'Payroll', 'payroll-processing'),
 ('pay_monthly_ledger_hist', 'Payroll', 'payroll-processing');

COMMIT;
