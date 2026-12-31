-- Payroll salary increments (Increase Across Board, Increase By Category,
-- Increase By Grade & Notch), derived from the legacy TopazERP
-- SalaryIncrease/*.cshtml views, salary-increase/*.js scripts and
-- SalaryIncrementHistory.cs model in templates/.
--
-- Apply after 059, 060 and 065. Posting an increment writes one batch row and
-- one history row per affected employee, and updates the live monthly_salary /
-- previous_salary pair on pay_employee_salary_info, all in one transaction.
-- The history table keeps employee_identifier/employee_name snapshots (as the
-- legacy SalaryIncrementHistory entity did) so past increments remain readable
-- even when employee biodata is renamed or removed later.
--
-- All rows are tenant AND accounting-unit scoped, soft deletable and versioned.

BEGIN;

CREATE TABLE pay_salary_increment_batches (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    mode varchar(40) NOT NULL CHECK (mode IN ('across-board', 'by-category', 'by-grade-notch')),
    salary_type varchar(50) NOT NULL CHECK (btrim(salary_type) <> ''),
    is_fixed_amount boolean NOT NULL DEFAULT true,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage >= 0),
    employee_category_id uuid REFERENCES pay_employee_categories(id) ON DELETE SET NULL,
    salary_grade_id uuid REFERENCES pay_salary_grades(id) ON DELETE SET NULL,
    salary_notch_id uuid REFERENCES pay_salary_notches(id) ON DELETE SET NULL,
    employee_count integer NOT NULL CHECK (employee_count > 0),
    total_increment numeric(18,4) NOT NULL DEFAULT 0 CHECK (total_increment >= 0),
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
CREATE INDEX ix_pay_salary_increment_batches_live
    ON pay_salary_increment_batches (tenant_id, accounting_unit_id, created_at DESC)
    WHERE is_deleted = false;

CREATE TABLE pay_salary_increment_history (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    batch_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    salary_info_id uuid NOT NULL,
    employee_identifier varchar(20) NOT NULL CHECK (btrim(employee_identifier) <> ''),
    employee_name varchar(320) NOT NULL CHECK (btrim(employee_name) <> ''),
    mode varchar(40) NOT NULL CHECK (mode IN ('across-board', 'by-category', 'by-grade-notch')),
    salary_type varchar(50) NOT NULL CHECK (btrim(salary_type) <> ''),
    is_fixed_amount boolean NOT NULL DEFAULT true,
    amount numeric(18,4) NOT NULL DEFAULT 0 CHECK (amount >= 0),
    percentage numeric(18,6) NOT NULL DEFAULT 0 CHECK (percentage >= 0),
    previous_salary numeric(18,4) NOT NULL CHECK (previous_salary >= 0),
    current_salary numeric(18,4) NOT NULL CHECK (current_salary >= 0),
    increment_amount numeric(18,4) NOT NULL CHECK (increment_amount > 0),
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid REFERENCES users(id),
    last_modified_at timestamptz,
    last_modified_by_user_id uuid REFERENCES users(id),
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid REFERENCES users(id),
    version integer NOT NULL DEFAULT 1 CHECK (version > 0),
    CHECK (current_salary = previous_salary + increment_amount),
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (tenant_id, batch_id)
        REFERENCES pay_salary_increment_batches (tenant_id, id),
    FOREIGN KEY (tenant_id, employee_id)
        REFERENCES hr_employee_biodata (tenant_id, id),
    FOREIGN KEY (tenant_id, salary_info_id)
        REFERENCES pay_employee_salary_info (tenant_id, id),
    UNIQUE (tenant_id, batch_id, employee_id),
    UNIQUE (tenant_id, id)
);
CREATE INDEX ix_pay_salary_increment_history_live
    ON pay_salary_increment_history (tenant_id, accounting_unit_id, created_at DESC, id)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_increment_history_employee
    ON pay_salary_increment_history (tenant_id, accounting_unit_id, employee_id, created_at DESC)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_increment_history_batch
    ON pay_salary_increment_history (tenant_id, accounting_unit_id, batch_id)
    WHERE is_deleted = false;

-- Same reset group as the other payroll tables: history rows reference
-- salary info, setup rows and employee biodata.
INSERT INTO core_tenant_reset_registry(table_name,module,reset_group) VALUES
 ('pay_salary_increment_batches','Payroll','payroll'),
 ('pay_salary_increment_history','Payroll','payroll');

COMMIT;
