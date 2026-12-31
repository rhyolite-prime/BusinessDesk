-- Payroll employee records (Employee Records / data-entry screens), derived
-- from the legacy TopazERP payroll models in templates/. Every table is tenant
-- and accounting-unit scoped, soft deletable and versioned, matching 059.
--
-- Legacy model -> table mapping:
--   EmployeeSalaryInfo           -> pay_employee_salary_info
--   EmployeeDaysWorked           -> pay_employee_days_worked
--   EmployeeAllowance            -> pay_employee_allowances
--   EmployeeDeduction            -> pay_employee_deductions
--   EmployeeBenefitInKind        -> pay_employee_benefits_in_kind
--   EmployeeSnit                 -> pay_employee_ssnit
--   OvertimeTimeSheet            -> pay_overtime_timesheets
--   EmployeeRelief               -> pay_employee_reliefs
--   EmployeeLoan                 -> pay_employee_loans
--   EmployeeSalaryAdvance        -> pay_employee_salary_advances
--   EmployeeLoanRepaymentSchedule-> pay_loan_repayment_schedules
--   LoanAmortizationHistory      -> pay_loan_amortization_history
--   BonusAndOnetimeAllowance     -> pay_bonus_onetime_allowances
--   EmployeeOnetimeDeduction     -> pay_employee_onetime_deductions
--
-- Denormalised legacy name/identifier columns are intentionally dropped:
-- employee and setup-type names are derived by joins at read time, so a
-- renamed employee or setup cannot leave stale copies behind. The salary
-- advance workflow keeps the legacy Status + IsPaid pair: an advance is
-- created Pending, moves to Approved/Rejected through the status field on
-- the same record, and IsPaid marks recovery once approved.

BEGIN;

-- ---------------------------------------------------------------------------
-- Employee salary info (one live record per employee per business)
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_salary_info (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    employee_category_id uuid REFERENCES pay_employee_categories(id) ON DELETE SET NULL,
    employee_salary_grade_id uuid REFERENCES pay_salary_grades(id) ON DELETE SET NULL,
    employee_salary_notch_id uuid REFERENCES pay_salary_notches(id) ON DELETE SET NULL,
    bank_id uuid REFERENCES core_banks(id) ON DELETE SET NULL,
    bank_branch_id uuid REFERENCES core_bank_branches(id) ON DELETE SET NULL,
    currency_id uuid REFERENCES core_currencies(id) ON DELETE SET NULL,
    salary_type varchar(50) NOT NULL DEFAULT 'Salaried' CHECK (btrim(salary_type) <> ''),
    pay_type varchar(50) NOT NULL DEFAULT 'Cheque' CHECK (btrim(pay_type) <> ''),
    daily_hours numeric(12,4) NOT NULL DEFAULT 0 CHECK (daily_hours >= 0),
    previous_salary numeric(18,4) NOT NULL DEFAULT 0 CHECK (previous_salary >= 0),
    monthly_salary numeric(18,4) NOT NULL DEFAULT 0 CHECK (monthly_salary >= 0),
    current_hourly_rate numeric(18,6) NOT NULL DEFAULT 0 CHECK (current_hourly_rate >= 0),
    account_number varchar(150) NOT NULL DEFAULT '' CHECK (btrim(account_number) <> ''),
    pays_graduated_tax boolean NOT NULL DEFAULT true,
    pays_withholding_tax boolean NOT NULL DEFAULT false,
    withholding_tax_rate numeric(18,6) NOT NULL DEFAULT 0 CHECK (withholding_tax_rate >= 0),
    vacation_days_paid numeric(12,4) NOT NULL DEFAULT 0 CHECK (vacation_days_paid >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_salary_info_live_employee
    ON pay_employee_salary_info (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_salary_info_live
    ON pay_employee_salary_info (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Employee days worked (one live record per employee per month/year)
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_days_worked (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    days integer NOT NULL DEFAULT 0 CHECK (days >= 0),
    hours numeric(12,4) NOT NULL DEFAULT 0 CHECK (hours >= 0),
    minutes numeric(12,4) NOT NULL DEFAULT 0 CHECK (minutes >= 0 AND minutes <= 60),
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_days_worked_live_period
    ON pay_employee_days_worked (tenant_id, accounting_unit_id, employee_id, month, year)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_days_worked_period
    ON pay_employee_days_worked (tenant_id, accounting_unit_id, month, year) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Employee allowances / deductions / benefits in kind / reliefs
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_allowances (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    allowance_type_id uuid NOT NULL REFERENCES pay_allowance_types(id),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    taxable boolean NOT NULL DEFAULT false,
    is_monthly boolean NOT NULL DEFAULT false,
    ssf boolean NOT NULL DEFAULT false,
    provident_fund boolean NOT NULL DEFAULT false,
    allowance_days integer NOT NULL DEFAULT 0 CHECK (allowance_days >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_allowances_employee
    ON pay_employee_allowances (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

CREATE TABLE pay_employee_deductions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    deduction_type_id uuid NOT NULL REFERENCES pay_deduction_types(id),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    employer_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (employer_amount >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_deductions_employee
    ON pay_employee_deductions (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

CREATE TABLE pay_employee_benefits_in_kind (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    benefit_in_kind_type_id uuid NOT NULL REFERENCES pay_bik_types(id),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_benefits_in_kind_employee
    ON pay_employee_benefits_in_kind (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

CREATE TABLE pay_employee_reliefs (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    relief_type_id uuid NOT NULL REFERENCES pay_tax_reliefs(id),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_reliefs_employee
    ON pay_employee_reliefs (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Employee SSNIT (one live record per employee per business)
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_ssnit (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    social_security_no varchar(100) NOT NULL DEFAULT '',
    social_security_fund_employer_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (social_security_fund_employer_contribution >= 0),
    social_security_fund_employee_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (social_security_fund_employee_contribution >= 0),
    super_annuation_employer_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (super_annuation_employer_contribution >= 0),
    super_annuation_employee_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (super_annuation_employee_contribution >= 0),
    provident_fund_employee_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (provident_fund_employee_contribution >= 0),
    provident_fund_employer_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (provident_fund_employer_contribution >= 0),
    second_provident_fund_employee_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (second_provident_fund_employee_contribution >= 0),
    second_provident_fund_employer_contribution numeric(18,6) NOT NULL DEFAULT 0
        CHECK (second_provident_fund_employer_contribution >= 0),
    pay_social_security_fund boolean NOT NULL DEFAULT false,
    pay_provident_fund boolean NOT NULL DEFAULT false,
    pay_second_provident_fund boolean NOT NULL DEFAULT false,
    pay_super_annuation boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_ssnit_live_employee
    ON pay_employee_ssnit (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Employee overtime timesheets
-- ---------------------------------------------------------------------------

CREATE TABLE pay_overtime_timesheets (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
    job_description varchar(350) NOT NULL DEFAULT '',
    overtime_type_id uuid NOT NULL REFERENCES pay_overtime_types(id),
    overtime_hours numeric(12,4) NOT NULL DEFAULT 0 CHECK (overtime_hours >= 0),
    overtime_minutes numeric(12,4) NOT NULL DEFAULT 0 CHECK (overtime_minutes >= 0 AND overtime_minutes <= 60),
    taxable boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_overtime_timesheets_period
    ON pay_overtime_timesheets (tenant_id, accounting_unit_id, month, year) WHERE is_deleted = false;
CREATE INDEX ix_pay_overtime_timesheets_employee
    ON pay_overtime_timesheets (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Employee loans, salary advances, repayment schedules and amortization
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_loans (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    loan_date date NOT NULL,
    deduction_starts date NOT NULL,
    loan_type_id uuid NOT NULL REFERENCES pay_loan_types(id),
    next_deduction integer NOT NULL DEFAULT 1 CHECK (next_deduction >= 0),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    duration integer NOT NULL CHECK (duration > 0),
    monthly_deduction numeric(18,4) NOT NULL DEFAULT 0 CHECK (monthly_deduction >= 0),
    charge_interest boolean NOT NULL DEFAULT false,
    current_balance numeric(18,4) NOT NULL DEFAULT 0 CHECK (current_balance >= 0),
    annual_interest_rate numeric(18,6) NOT NULL DEFAULT 0 CHECK (annual_interest_rate >= 0),
    interest_type varchar(50) NOT NULL DEFAULT 'No Interest'
        CHECK (interest_type IN ('No Interest', 'Simple Interest', 'Compound Interest')),
    interest_charges numeric(18,4) NOT NULL DEFAULT 0 CHECK (interest_charges >= 0),
    is_approved boolean NOT NULL DEFAULT false,
    status varchar(20) NOT NULL DEFAULT 'Pending'
        CHECK (status IN ('Pending', 'Approved', 'Rejected', 'Completed')),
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
    UNIQUE (tenant_id, id),
    CHECK (deduction_starts >= loan_date)
);
CREATE INDEX ix_pay_employee_loans_employee
    ON pay_employee_loans (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_loans_status
    ON pay_employee_loans (tenant_id, accounting_unit_id, status) WHERE is_deleted = false;

CREATE TABLE pay_employee_salary_advances (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    loan_date date NOT NULL,
    loan_type_id uuid NOT NULL REFERENCES pay_loan_types(id),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    is_approved boolean NOT NULL DEFAULT false,
    status varchar(20) NOT NULL DEFAULT 'Pending'
        CHECK (status IN ('Pending', 'Approved', 'Rejected')),
    is_paid boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_salary_advances_employee
    ON pay_employee_salary_advances (tenant_id, accounting_unit_id, employee_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_salary_advances_status
    ON pay_employee_salary_advances (tenant_id, accounting_unit_id, status) WHERE is_deleted = false;

CREATE TABLE pay_loan_repayment_schedules (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    employee_loan_id uuid NOT NULL REFERENCES pay_employee_loans(id) ON DELETE CASCADE,
    schedule_date date NOT NULL,
    period integer NOT NULL DEFAULT 0 CHECK (period >= 0),
    monthly_payment numeric(18,4) NOT NULL DEFAULT 0 CHECK (monthly_payment >= 0),
    principal_payment numeric(18,4) NOT NULL DEFAULT 0 CHECK (principal_payment >= 0),
    interest_payment numeric(18,4) NOT NULL DEFAULT 0 CHECK (interest_payment >= 0),
    principal_balance numeric(18,4) NOT NULL DEFAULT 0 CHECK (principal_balance >= 0),
    interest_plus_principal_balance numeric(18,4) NOT NULL DEFAULT 0
        CHECK (interest_plus_principal_balance >= 0),
    is_paid boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_loan_repayment_schedules_loan
    ON pay_loan_repayment_schedules (tenant_id, accounting_unit_id, employee_loan_id, period)
    WHERE is_deleted = false;

CREATE TABLE pay_loan_amortization_history (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    amount_paid numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount_paid >= 0),
    employee_loan_id uuid REFERENCES pay_employee_loans(id) ON DELETE SET NULL,
    bank_gl_account_id uuid,
    employee_id uuid NOT NULL,
    loan_date date NOT NULL,
    deduction_starts date NOT NULL,
    loan_type_id uuid NOT NULL REFERENCES pay_loan_types(id),
    loan_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (loan_amount >= 0),
    duration integer NOT NULL DEFAULT 0 CHECK (duration >= 0),
    monthly_deduction numeric(18,4) NOT NULL DEFAULT 0 CHECK (monthly_deduction >= 0),
    charge_interest boolean NOT NULL DEFAULT false,
    current_balance numeric(18,4) NOT NULL DEFAULT 0 CHECK (current_balance >= 0),
    annual_interest_rate numeric(18,6) NOT NULL DEFAULT 0 CHECK (annual_interest_rate >= 0),
    interest_type varchar(50) NOT NULL DEFAULT 'No Interest',
    interest_charges numeric(18,4) NOT NULL DEFAULT 0 CHECK (interest_charges >= 0),
    is_approved boolean NOT NULL DEFAULT false,
    status varchar(20) NOT NULL DEFAULT '',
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_loan_amortization_history_loan
    ON pay_loan_amortization_history (tenant_id, accounting_unit_id, employee_loan_id)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Bonus & one-time allowance, one-time deduction (period entries)
-- ---------------------------------------------------------------------------

CREATE TABLE pay_bonus_onetime_allowances (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    allowance_type_id uuid NOT NULL REFERENCES pay_allowance_types(id),
    is_fixed_amount boolean NOT NULL DEFAULT true,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage >= 0),
    is_taxable boolean NOT NULL DEFAULT false,
    is_ssf boolean NOT NULL DEFAULT false,
    is_pf boolean NOT NULL DEFAULT false,
    allowance_days integer NOT NULL DEFAULT 0 CHECK (allowance_days >= 0),
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_bonus_onetime_allowances_period
    ON pay_bonus_onetime_allowances (tenant_id, accounting_unit_id, month, year) WHERE is_deleted = false;

CREATE TABLE pay_employee_onetime_deductions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    deduction_type_id uuid NOT NULL REFERENCES pay_deduction_types(id),
    is_fixed_amount boolean NOT NULL DEFAULT true,
    percentage numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage >= 0),
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_employee_onetime_deductions_period
    ON pay_employee_onetime_deductions (tenant_id, accounting_unit_id, month, year) WHERE is_deleted = false;

-- Register with the tenant reset registry (same group as the payroll setups
-- in 060, because these rows reference setup rows and employee biodata).
INSERT INTO core_tenant_reset_registry(table_name,module,reset_group) VALUES
 ('pay_employee_salary_info','Payroll','payroll'),
 ('pay_employee_days_worked','Payroll','payroll'),
 ('pay_employee_allowances','Payroll','payroll'),
 ('pay_employee_deductions','Payroll','payroll'),
 ('pay_employee_benefits_in_kind','Payroll','payroll'),
 ('pay_employee_ssnit','Payroll','payroll'),
 ('pay_overtime_timesheets','Payroll','payroll'),
 ('pay_employee_reliefs','Payroll','payroll'),
 ('pay_employee_loans','Payroll','payroll'),
 ('pay_employee_salary_advances','Payroll','payroll'),
 ('pay_loan_repayment_schedules','Payroll','payroll'),
 ('pay_loan_amortization_history','Payroll','payroll'),
 ('pay_bonus_onetime_allowances','Payroll','payroll'),
 ('pay_employee_onetime_deductions','Payroll','payroll');

COMMIT;
