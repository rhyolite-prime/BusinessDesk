-- Payroll setups schema, derived from the legacy TopazERP payroll setup models
-- (templates/*.cs). Every table is tenant scoped, soft deletable and versioned,
-- matching the audit conventions used by the rest of BusinessDesk.
--
-- Legacy model -> table mapping:
--   EmployeeCategory            -> pay_employee_categories
--   EmployeeRank               -> pay_employee_ranks
--   EmployeeStatus             -> pay_employee_statuses
--   LoanType                   -> pay_loan_types
--   Gratuity                   -> pay_gratuities
--   IrsSignature               -> pay_irs_signatures
--   TaxRelief                  -> pay_tax_reliefs
--   TaxTable                   -> pay_tax_tables
--   (tax table history)        -> pay_tax_table_history
--   AllowanceType/AllowanceRate-> pay_allowance_types / pay_allowance_rates
--   DeductionType/DeductionRate-> pay_deduction_types / pay_deduction_rates
--   OvertimeType/OvertimeRate  -> pay_overtime_types / pay_overtime_rates
--   BikType/BikRate            -> pay_bik_types / pay_bik_rates
--   SalaryGrade/SalaryNotch    -> pay_salary_grades / pay_salary_notches
--   PayCalendar/PayCalendarDetail -> pay_calendars / pay_calendar_details
--   (pay month singleton)      -> pay_months
--
-- Payroll setups are scoped to a tenant AND an accounting unit (business), in
-- the same way as departments and cost centres. Every setup row carries
-- accounting_unit_id, live-name uniqueness and singleton rules are per
-- business, and the global business dropdown chooses which business's setups
-- are read and written. Reference keys stay single-column (as elsewhere in the
-- schema); the service verifies that referenced rows belong to the same
-- tenant and business.

BEGIN;

-- ---------------------------------------------------------------------------
-- Simple lookup setups
-- ---------------------------------------------------------------------------

CREATE TABLE pay_employee_categories (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_categories_live_name
    ON pay_employee_categories (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_categories_live
    ON pay_employee_categories (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_employee_ranks (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_ranks_live_name
    ON pay_employee_ranks (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_employee_ranks_live
    ON pay_employee_ranks (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_employee_statuses (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    is_default boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_employee_statuses_live_name
    ON pay_employee_statuses (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
-- Legacy rule: only one status may be the default at a time.
CREATE UNIQUE INDEX uq_pay_employee_statuses_live_default
    ON pay_employee_statuses (tenant_id, accounting_unit_id) WHERE is_deleted = false AND is_default = true;
CREATE INDEX ix_pay_employee_statuses_live
    ON pay_employee_statuses (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_loan_types (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    charge_interest boolean NOT NULL DEFAULT false,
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_loan_types_live_name
    ON pay_loan_types (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_loan_types_live
    ON pay_loan_types (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_gratuities (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    min_years numeric(12,4) NOT NULL DEFAULT 0 CHECK (min_years >= 0),
    max_years numeric(12,4) NOT NULL DEFAULT 0 CHECK (max_years >= 0),
    factor numeric(18,6) NOT NULL DEFAULT 0 CHECK (factor >= 0),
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
    UNIQUE (tenant_id, id),
    CHECK (max_years >= min_years)
);
CREATE INDEX ix_pay_gratuities_live
    ON pay_gratuities (tenant_id, accounting_unit_id, min_years, max_years) WHERE is_deleted = false;

-- IRS signature is a tenant singleton in the legacy UI (one name and title).
CREATE TABLE pay_irs_signatures (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(200) NOT NULL DEFAULT '',
    title varchar(200) NOT NULL DEFAULT '',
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id)
);

CREATE TABLE pay_tax_reliefs (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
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
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_tax_reliefs_live_name
    ON pay_tax_reliefs (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_tax_reliefs_live
    ON pay_tax_reliefs (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_tax_tables (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    rate numeric(9,4) NOT NULL DEFAULT 0 CHECK (rate >= 0 AND rate <= 100),
    upper_limit_of_amount numeric(20,4) NOT NULL DEFAULT 0 CHECK (upper_limit_of_amount >= 0),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_tax_tables_live
    ON pay_tax_tables (tenant_id, accounting_unit_id, upper_limit_of_amount) WHERE is_deleted = false;

-- Snapshot of the live tax table under a user supplied title.
CREATE TABLE pay_tax_table_history (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    title varchar(200) NOT NULL CHECK (btrim(title) <> ''),
    tax_tables jsonb NOT NULL DEFAULT '[]'::jsonb
        CHECK (jsonb_typeof(tax_tables) = 'array'),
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
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_tax_table_history_live
    ON pay_tax_table_history (tenant_id, accounting_unit_id, created_at DESC) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Allowance types and rates
-- ---------------------------------------------------------------------------

CREATE TABLE pay_allowance_types (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    allowance_days integer NOT NULL DEFAULT 0 CHECK (allowance_days >= 0),
    expense_account_id uuid,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_allowance_types_live_name
    ON pay_allowance_types (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_allowance_types_live
    ON pay_allowance_types (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_allowance_rates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    allowance_type_id uuid NOT NULL,
    employee_category_id uuid,
    fixed_amount boolean NOT NULL DEFAULT false,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage_basic numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage_basic >= 0),
    maximum_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (maximum_amount >= 0),
    prorate boolean NOT NULL DEFAULT false,
    apply_backpay boolean NOT NULL DEFAULT false,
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
    FOREIGN KEY (tenant_id, accounting_unit_id, allowance_type_id)
        REFERENCES pay_allowance_types (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    FOREIGN KEY (tenant_id, accounting_unit_id, employee_category_id)
        REFERENCES pay_employee_categories (tenant_id, accounting_unit_id, id) ON DELETE SET NULL (employee_category_id),
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_allowance_rates_type
    ON pay_allowance_rates (tenant_id, accounting_unit_id, allowance_type_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_allowance_rates_live
    ON pay_allowance_rates (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Deduction types and rates
-- ---------------------------------------------------------------------------

CREATE TABLE pay_deduction_types (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    account_id uuid,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_deduction_types_live_name
    ON pay_deduction_types (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_deduction_types_live
    ON pay_deduction_types (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_deduction_rates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    deduction_type_id uuid NOT NULL,
    employee_category_id uuid,
    fixed_amount boolean NOT NULL DEFAULT false,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage_basic numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage_basic >= 0),
    maximum_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (maximum_amount >= 0),
    prorate boolean NOT NULL DEFAULT false,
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
    FOREIGN KEY (tenant_id, accounting_unit_id, deduction_type_id)
        REFERENCES pay_deduction_types (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    FOREIGN KEY (tenant_id, accounting_unit_id, employee_category_id)
        REFERENCES pay_employee_categories (tenant_id, accounting_unit_id, id) ON DELETE SET NULL (employee_category_id),
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_deduction_rates_type
    ON pay_deduction_rates (tenant_id, accounting_unit_id, deduction_type_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_deduction_rates_live
    ON pay_deduction_rates (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Overtime types and rates
-- ---------------------------------------------------------------------------

CREATE TABLE pay_overtime_types (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_overtime_types_live_name
    ON pay_overtime_types (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_overtime_types_live
    ON pay_overtime_types (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_overtime_rates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    overtime_type_id uuid NOT NULL,
    employee_category_id uuid,
    fixed_amount boolean NOT NULL DEFAULT false,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage_basic numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage_basic >= 0),
    is_factor boolean NOT NULL DEFAULT false,
    factor numeric(18,6) NOT NULL DEFAULT 0 CHECK (factor >= 0),
    maximum_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (maximum_amount >= 0),
    annual_hours numeric(12,4) NOT NULL DEFAULT 0 CHECK (annual_hours >= 0),
    percentage_limit_of_basic numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage_limit_of_basic >= 0),
    prorate boolean NOT NULL DEFAULT false,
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
    FOREIGN KEY (tenant_id, accounting_unit_id, overtime_type_id)
        REFERENCES pay_overtime_types (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    FOREIGN KEY (tenant_id, accounting_unit_id, employee_category_id)
        REFERENCES pay_employee_categories (tenant_id, accounting_unit_id, id) ON DELETE SET NULL (employee_category_id),
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_overtime_rates_type
    ON pay_overtime_rates (tenant_id, accounting_unit_id, overtime_type_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_overtime_rates_live
    ON pay_overtime_rates (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Benefits in kind types and rates
-- ---------------------------------------------------------------------------

CREATE TABLE pay_bik_types (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    expense_account_id uuid,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_bik_types_live_name
    ON pay_bik_types (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_bik_types_live
    ON pay_bik_types (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

CREATE TABLE pay_bik_rates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    bik_type_id uuid NOT NULL,
    employee_category_id uuid,
    allowance_type_id uuid,
    fixed_amount boolean NOT NULL DEFAULT false,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage_basic numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage_basic >= 0),
    maximum_amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (maximum_amount >= 0),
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
    FOREIGN KEY (tenant_id, accounting_unit_id, bik_type_id)
        REFERENCES pay_bik_types (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    FOREIGN KEY (tenant_id, accounting_unit_id, employee_category_id)
        REFERENCES pay_employee_categories (tenant_id, accounting_unit_id, id) ON DELETE SET NULL (employee_category_id),
    FOREIGN KEY (tenant_id, accounting_unit_id, allowance_type_id)
        REFERENCES pay_allowance_types (tenant_id, accounting_unit_id, id) ON DELETE SET NULL (allowance_type_id),
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_bik_rates_type
    ON pay_bik_rates (tenant_id, accounting_unit_id, bik_type_id) WHERE is_deleted = false;
CREATE INDEX ix_pay_bik_rates_live
    ON pay_bik_rates (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Salary grades and notches
-- ---------------------------------------------------------------------------

CREATE TABLE pay_salary_grades (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    numerical_order integer NOT NULL DEFAULT 0,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_salary_grades_live_name
    ON pay_salary_grades (tenant_id, accounting_unit_id, lower(btrim(name))) WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_grades_live
    ON pay_salary_grades (tenant_id, accounting_unit_id, numerical_order, id) WHERE is_deleted = false;

CREATE TABLE pay_salary_notches (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    salary_grade_id uuid NOT NULL,
    notch varchar(80) NOT NULL DEFAULT '' CHECK (btrim(notch) <> ''),
    salary numeric(18,4) NOT NULL DEFAULT 0 CHECK (salary >= 0),
    numerical_order integer NOT NULL DEFAULT 0,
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
    FOREIGN KEY (tenant_id, accounting_unit_id, salary_grade_id)
        REFERENCES pay_salary_grades (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_salary_notches_grade
    ON pay_salary_notches (tenant_id, accounting_unit_id, salary_grade_id, numerical_order) WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_notches_live
    ON pay_salary_notches (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Pay calendar and details
-- ---------------------------------------------------------------------------

CREATE TABLE pay_calendars (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, id)
);
CREATE UNIQUE INDEX uq_pay_calendars_live_year
    ON pay_calendars (tenant_id, accounting_unit_id, year) WHERE is_deleted = false;
CREATE INDEX ix_pay_calendars_live
    ON pay_calendars (tenant_id, accounting_unit_id, year) WHERE is_deleted = false;

CREATE TABLE pay_calendar_details (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    pay_calendar_id uuid NOT NULL,
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    days integer NOT NULL DEFAULT 0 CHECK (days >= 0),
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
    FOREIGN KEY (tenant_id, accounting_unit_id, pay_calendar_id)
        REFERENCES pay_calendars (tenant_id, accounting_unit_id, id) ON DELETE CASCADE,
    UNIQUE (tenant_id, id)
);
CREATE UNIQUE INDEX uq_pay_calendar_details_live_month
    ON pay_calendar_details (tenant_id, accounting_unit_id, pay_calendar_id, month)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_calendar_details_calendar
    ON pay_calendar_details (tenant_id, accounting_unit_id, pay_calendar_id, month) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Pay month singleton (Initialize Pay Month)
-- ---------------------------------------------------------------------------

CREATE TABLE pay_months (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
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
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id)
);

COMMIT;
