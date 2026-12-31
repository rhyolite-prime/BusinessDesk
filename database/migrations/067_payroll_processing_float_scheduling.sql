-- Payroll processing, scheduling and the payroll float account.
--
-- Apply after 066. This migration adds the run-time half of the payroll module
-- that the legacy TopazERP `ProcessPayManager` owned in memory:
--
--   ProcessPayManager.ProcessPayroll  -> pay_process_runs + pay_monthly_results
--   ProcessPayManager.InitPayroll     -> soft deletion of the previous run's
--                                        monthly results for the same period
--   InitializePayMonth pay calendar   -> pre-payroll checklist evaluation
--   (new) scheduled runs              -> pay_process_schedules
--   (new) salary float funding        -> pay_float_accounts / pay_float_transactions
--
-- The legacy monthly tables (MonthlyAllowance, MonthlyDeduction, Paymaster, ...)
-- are collapsed into one period-result table with an itemised jsonb breakdown,
-- so re-processing a month always replaces exactly one live row per employee
-- without materialising fifteen near-identical tables.
--
-- Two rules from the legacy module are preserved verbatim:
--   1. Payroll may be processed many times for the same month. Every run first
--      soft deletes the live results of the previous run for that period, so a
--      month has exactly one live result set at a time (historical runs stay
--      readable for audit).
--   2. A run is refused while a blocking prerequisite is missing
--      (pay month, pay calendar days, active employees, tax table).
--
-- The float account funding fee is host platform data, not tenant business
-- data: it lives in core_payroll_float_fee_settings and is never reset with a
-- tenant's business data.

BEGIN;

-- ---------------------------------------------------------------------------
-- 1. Host-controlled float funding fee (default 3.5%)
-- ---------------------------------------------------------------------------
-- One live row holds the platform fee. Percentage is stored with four decimals
-- so the host can set values such as 3.25% without rounding drift, and the
-- tenant funding flow always re-reads it server-side instead of trusting a
-- client-computed total.

CREATE TABLE core_payroll_float_fee_settings (
    -- Singleton guard: the platform has exactly one live fee row.
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    singleton boolean NOT NULL DEFAULT true CHECK (singleton),
    fee_percentage numeric(7,4) NOT NULL DEFAULT 3.5000
        CHECK (fee_percentage >= 0 AND fee_percentage <= 100),
    -- 0 means "no minimum" / "no cap"; a cap is only applied when > 0.
    minimum_fee numeric(18,4) NOT NULL DEFAULT 0 CHECK (minimum_fee >= 0),
    maximum_fee numeric(18,4) NOT NULL DEFAULT 0 CHECK (maximum_fee >= 0),
    notes varchar(500) NOT NULL DEFAULT '',
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid REFERENCES users(id),
    last_modified_at timestamptz,
    last_modified_by_user_id uuid REFERENCES users(id),
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid REFERENCES users(id),
    version integer NOT NULL DEFAULT 1 CHECK (version > 0),
    CHECK (maximum_fee = 0 OR maximum_fee >= minimum_fee)
);
CREATE UNIQUE INDEX uq_payroll_float_fee_live
    ON core_payroll_float_fee_settings (singleton) WHERE is_deleted = false;
INSERT INTO core_payroll_float_fee_settings (fee_percentage, notes)
VALUES (3.5000, 'Default platform fee for funding a payroll float account.');

-- ---------------------------------------------------------------------------
-- 2. Process runs
-- ---------------------------------------------------------------------------
-- status:
--   processing -> the run is being calculated inside one transaction
--   processed  -> results are live for the period
--   failed     -> calculation aborted; earlier live results are untouched
-- attempt counts how many times the period has been processed in this business
-- so re-runs are numbered (Run 1, Run 2, ...) and auditable.

CREATE TABLE pay_process_runs (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
    attempt integer NOT NULL DEFAULT 1 CHECK (attempt > 0),
    status varchar(20) NOT NULL DEFAULT 'processing'
        CHECK (status IN ('processing', 'processed', 'posted', 'failed')),
    trigger_source varchar(20) NOT NULL DEFAULT 'manual'
        CHECK (trigger_source IN ('manual', 'scheduled')),
    schedule_id uuid,
    previous_run_id uuid,
    employee_count integer NOT NULL DEFAULT 0 CHECK (employee_count >= 0),
    skipped_count integer NOT NULL DEFAULT 0 CHECK (skipped_count >= 0),
    gross_total numeric(18,2) NOT NULL DEFAULT 0,
    allowances_total numeric(18,2) NOT NULL DEFAULT 0,
    taxable_total numeric(18,2) NOT NULL DEFAULT 0,
    tax_total numeric(18,2) NOT NULL DEFAULT 0,
    ssnit_employee_total numeric(18,2) NOT NULL DEFAULT 0,
    ssnit_employer_total numeric(18,2) NOT NULL DEFAULT 0,
    provident_fund_total numeric(18,2) NOT NULL DEFAULT 0,
    deductions_total numeric(18,2) NOT NULL DEFAULT 0,
    net_total numeric(18,2) NOT NULL DEFAULT 0,
    employer_cost_total numeric(18,2) NOT NULL DEFAULT 0,
    -- Snapshot of the checklist that allowed this run, kept for audit even
    -- after setups or employees change.
    checklist jsonb NOT NULL DEFAULT '[]'::jsonb
        CHECK (jsonb_typeof(checklist) = 'array'),
    notes varchar(1000) NOT NULL DEFAULT '',
    failure_reason varchar(1000) NOT NULL DEFAULT '',
    -- Ledger posting. The proposal the user confirmed is kept as a snapshot so
    -- the posted journal can always be reproduced from the run itself.
    journal_batch_id uuid REFERENCES gl_journal_batches(id),
    posting_snapshot jsonb NOT NULL DEFAULT '[]'::jsonb
        CHECK (jsonb_typeof(posting_snapshot) = 'array'),
    posting_debit_total numeric(20,2) NOT NULL DEFAULT 0,
    posting_credit_total numeric(20,2) NOT NULL DEFAULT 0,
    posting_date date,
    posted_at timestamptz,
    posted_by_user_id uuid REFERENCES users(id),
    started_at timestamptz NOT NULL DEFAULT now(),
    completed_at timestamptz,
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
    FOREIGN KEY (tenant_id, previous_run_id)
        REFERENCES pay_process_runs (tenant_id, id),
    UNIQUE (tenant_id, id),
    UNIQUE (tenant_id, accounting_unit_id, year, month, attempt)
);
CREATE INDEX ix_pay_process_runs_period
    ON pay_process_runs (tenant_id, accounting_unit_id, year DESC, month DESC, attempt DESC)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_process_runs_status
    ON pay_process_runs (tenant_id, accounting_unit_id, status)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- 3. Monthly results (the legacy Paymaster + monthly deduction tables)
-- ---------------------------------------------------------------------------
-- Exactly one live result row per employee per period. Re-processing soft
-- deletes the previous run's rows (see InitPayroll parity) and writes a new
-- generation linked to the new run.

CREATE TABLE pay_monthly_results (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    process_run_id uuid NOT NULL,
    employee_id uuid NOT NULL,
    -- Payslip snapshots are historical documents: the employee name and
    -- classification are stored as they were at processing time.
    employee_identifier varchar(20) NOT NULL DEFAULT '',
    employee_name varchar(320) NOT NULL DEFAULT '',
    category_name varchar(150) NOT NULL DEFAULT '',
    department_name varchar(150) NOT NULL DEFAULT '',
    month integer NOT NULL CHECK (month BETWEEN 1 AND 12),
    year integer NOT NULL CHECK (year BETWEEN 1900 AND 2999),
    days_worked numeric(12,4) NOT NULL DEFAULT 0 CHECK (days_worked >= 0),
    days_in_period integer NOT NULL DEFAULT 0 CHECK (days_in_period >= 0),
    basic_salary numeric(18,2) NOT NULL DEFAULT 0 CHECK (basic_salary >= 0),
    taxable_allowances numeric(18,2) NOT NULL DEFAULT 0 CHECK (taxable_allowances >= 0),
    non_taxable_allowances numeric(18,2) NOT NULL DEFAULT 0 CHECK (non_taxable_allowances >= 0),
    overtime_amount numeric(18,2) NOT NULL DEFAULT 0 CHECK (overtime_amount >= 0),
    benefits_in_kind numeric(18,2) NOT NULL DEFAULT 0 CHECK (benefits_in_kind >= 0),
    gross_pay numeric(18,2) NOT NULL DEFAULT 0 CHECK (gross_pay >= 0),
    taxable_income numeric(18,2) NOT NULL DEFAULT 0 CHECK (taxable_income >= 0),
    reliefs_applied numeric(18,2) NOT NULL DEFAULT 0 CHECK (reliefs_applied >= 0),
    ssnit_employee numeric(18,2) NOT NULL DEFAULT 0 CHECK (ssnit_employee >= 0),
    ssnit_employer numeric(18,2) NOT NULL DEFAULT 0 CHECK (ssnit_employer >= 0),
    provident_fund_employee numeric(18,2) NOT NULL DEFAULT 0 CHECK (provident_fund_employee >= 0),
    provident_fund_employer numeric(18,2) NOT NULL DEFAULT 0 CHECK (provident_fund_employer >= 0),
    second_provident_fund_employee numeric(18,2) NOT NULL DEFAULT 0
        CHECK (second_provident_fund_employee >= 0),
    super_annuation_employee numeric(18,2) NOT NULL DEFAULT 0 CHECK (super_annuation_employee >= 0),
    super_annuation_employer numeric(18,2) NOT NULL DEFAULT 0 CHECK (super_annuation_employer >= 0),
    income_tax numeric(18,2) NOT NULL DEFAULT 0 CHECK (income_tax >= 0),
    loan_deduction numeric(18,2) NOT NULL DEFAULT 0 CHECK (loan_deduction >= 0),
    salary_advance_deduction numeric(18,2) NOT NULL DEFAULT 0 CHECK (salary_advance_deduction >= 0),
    other_deductions numeric(18,2) NOT NULL DEFAULT 0 CHECK (other_deductions >= 0),
    total_statutory numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_statutory >= 0),
    total_deductions numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_deductions >= 0),
    net_pay numeric(18,2) NOT NULL DEFAULT 0 CHECK (net_pay >= 0),
    employer_cost numeric(18,2) NOT NULL DEFAULT 0 CHECK (employer_cost >= 0),
    currency_id uuid REFERENCES core_currencies(id) ON DELETE SET NULL,
    bank_id uuid REFERENCES core_banks(id) ON DELETE SET NULL,
    bank_branch_id uuid REFERENCES core_bank_branches(id) ON DELETE SET NULL,
    bank_name varchar(200) NOT NULL DEFAULT '',
    bank_branch_name varchar(200) NOT NULL DEFAULT '',
    account_number varchar(150) NOT NULL DEFAULT '',
    -- pending -> payable from the float account; paid -> settled by a float
    -- payout; held -> excluded from payout by an operator.
    payment_status varchar(20) NOT NULL DEFAULT 'pending'
        CHECK (payment_status IN ('pending', 'paid', 'held', 'failed')),
    paid_at timestamptz,
    float_transaction_id uuid,
    -- Itemised breakdown (allowances, deductions, overtime, reliefs, loans)
    -- used by payslips, pay-register reports and the wizard review screen.
    lines jsonb NOT NULL DEFAULT '{}'::jsonb
        CHECK (jsonb_typeof(lines) = 'object'),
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
CREATE UNIQUE INDEX uq_pay_monthly_results_live_employee_period
    ON pay_monthly_results (tenant_id, accounting_unit_id, employee_id, year, month)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_results_period
    ON pay_monthly_results (tenant_id, accounting_unit_id, year DESC, month DESC)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_results_run
    ON pay_monthly_results (tenant_id, process_run_id)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_monthly_results_payout
    ON pay_monthly_results (tenant_id, accounting_unit_id, payment_status)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- 4. Payroll posting accounts
-- ---------------------------------------------------------------------------
-- Posting a payroll run creates one balanced journal:
--
--   Dr Salary expense                  basic salary total
--   Dr Allowances & overtime expense   allowances + overtime total
--   Dr Employer contribution expense    employer SSNIT + PF + superannuation
--   Cr PAYE payable                     income tax withheld
--   Cr SSNIT payable                    employee + employer SSNIT
--   Cr Pension payable                  PF, second PF and superannuation
--   Cr Other deductions payable         deduction types + one-time deductions
--   Cr Staff loans receivable           loan recoveries
--   Cr Salary advances receivable       advance recoveries
--   Cr Net pay payable                  net pay owed to employees
--
-- A business maps those accounts once. Only the accounts a particular run needs
-- must be mapped: a run with no loan recoveries, for example, does not need a
-- staff loans receivable account.

CREATE TABLE pay_posting_accounts (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    salary_expense_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    allowance_expense_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    employer_contribution_expense_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    paye_payable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    ssnit_payable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    pension_payable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    deductions_payable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    loans_receivable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    advances_receivable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    net_pay_payable_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
    -- Float clearing asset: salaries paid from the float and float settlements
    -- post against this account.
    float_clearing_account_id uuid REFERENCES gl_accounts(id) ON DELETE SET NULL,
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
CREATE UNIQUE INDEX uq_pay_posting_accounts_live_unit
    ON pay_posting_accounts (tenant_id, accounting_unit_id)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- 5. Scheduling
-- ---------------------------------------------------------------------------
-- mode:
--   onetime   -> run_dates holds one or more calendar dates
--   recurring -> frequency/interval/day fields drive next_run_at
-- A due schedule is picked up by the scheduler callback (Quartz job) or by an
-- operator pressing "Run now".

CREATE TABLE pay_process_schedules (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    mode varchar(20) NOT NULL DEFAULT 'onetime'
        CHECK (mode IN ('onetime', 'recurring')),
    run_dates jsonb NOT NULL DEFAULT '[]'::jsonb
        CHECK (jsonb_typeof(run_dates) = 'array'),
    frequency varchar(20) NOT NULL DEFAULT 'monthly'
        CHECK (frequency IN ('weekly', 'monthly', 'quarterly', 'annually')),
    interval_count integer NOT NULL DEFAULT 1
        CHECK (interval_count BETWEEN 1 AND 24),
    day_of_month integer CHECK (day_of_month BETWEEN 1 AND 28),
    weekday integer CHECK (weekday BETWEEN 0 AND 6),
    run_time time NOT NULL DEFAULT '08:00',
    starts_on date NOT NULL DEFAULT CURRENT_DATE,
    ends_on date,
    -- Processing window: which pay month a run calculates. 'next' processes
    -- the month after the run date minus one (useful for paying in arrears).
    period_offset integer NOT NULL DEFAULT 0 CHECK (period_offset BETWEEN -2 AND 1),
    require_checklist boolean NOT NULL DEFAULT true,
    auto_payout boolean NOT NULL DEFAULT false,
    notify_email varchar(254) NOT NULL DEFAULT '',
    status varchar(20) NOT NULL DEFAULT 'active'
        CHECK (status IN ('active', 'paused', 'completed', 'cancelled')),
    next_run_at timestamptz,
    last_run_at timestamptz,
    last_run_status varchar(20) NOT NULL DEFAULT '',
    last_run_id uuid,
    last_run_message varchar(1000) NOT NULL DEFAULT '',
    quartz_schedule varchar(120) NOT NULL DEFAULT '',
    external_job_id varchar(200) NOT NULL DEFAULT '',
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
    FOREIGN KEY (tenant_id, last_run_id)
        REFERENCES pay_process_runs (tenant_id, id),
    UNIQUE (tenant_id, id),
    CHECK (ends_on IS NULL OR ends_on >= starts_on),
    CHECK (mode <> 'recurring' OR frequency <> 'weekly' OR weekday IS NOT NULL),
    CHECK (mode <> 'recurring' OR frequency = 'weekly' OR day_of_month IS NOT NULL)
);
CREATE UNIQUE INDEX uq_pay_process_schedules_live_name
    ON pay_process_schedules (tenant_id, accounting_unit_id, lower(btrim(name)))
    WHERE is_deleted = false;
CREATE INDEX ix_pay_process_schedules_due
    ON pay_process_schedules (next_run_at)
    WHERE is_deleted = false AND status = 'active';
CREATE INDEX ix_pay_process_schedules_list
    ON pay_process_schedules (tenant_id, accounting_unit_id, created_at DESC)
    WHERE is_deleted = false;

ALTER TABLE pay_process_runs
    ADD CONSTRAINT fk_pay_process_runs_schedule
    FOREIGN KEY (tenant_id, schedule_id)
    REFERENCES pay_process_schedules (tenant_id, id);
CREATE INDEX ix_pay_process_runs_schedule
    ON pay_process_runs (tenant_id, schedule_id)
    WHERE schedule_id IS NOT NULL;

-- ---------------------------------------------------------------------------
-- 6. Payroll float account
-- ---------------------------------------------------------------------------
-- The tenant funds one float per business; salaries are paid out of the float
-- so employee bank transfers are not blocked by treasury timing. Funding
-- charges the platform fee configured by the host (default 3.5%): the tenant
-- pays amount + fee, the float is credited with the amount only.

CREATE TABLE pay_float_accounts (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    currency_id uuid REFERENCES core_currencies(id) ON DELETE SET NULL,
    balance numeric(18,2) NOT NULL DEFAULT 0 CHECK (balance >= 0),
    total_funded numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_funded >= 0),
    total_fees numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_fees >= 0),
    total_paid numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_paid >= 0),
    low_balance_threshold numeric(18,2) NOT NULL DEFAULT 0 CHECK (low_balance_threshold >= 0),
    status varchar(20) NOT NULL DEFAULT 'active'
        CHECK (status IN ('active', 'frozen')),
    last_funded_at timestamptz,
    last_payout_at timestamptz,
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
CREATE UNIQUE INDEX uq_pay_float_accounts_live_unit
    ON pay_float_accounts (tenant_id, accounting_unit_id)
    WHERE is_deleted = false;

CREATE TABLE pay_float_transactions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    float_account_id uuid NOT NULL,
    kind varchar(20) NOT NULL
        CHECK (kind IN ('funding', 'payroll_payout', 'adjustment')),
    status varchar(20) NOT NULL DEFAULT 'completed'
        CHECK (status IN ('pending', 'completed', 'failed')),
    channel varchar(30) NOT NULL DEFAULT 'bank_transfer'
        CHECK (channel IN ('bank_transfer', 'mobile_money', 'card', 'cheque', 'internal')),
    amount numeric(18,2) NOT NULL CHECK (amount > 0),
    fee_percentage numeric(7,4) NOT NULL DEFAULT 0 CHECK (fee_percentage >= 0),
    fee_amount numeric(18,2) NOT NULL DEFAULT 0 CHECK (fee_amount >= 0),
    total_charged numeric(18,2) NOT NULL DEFAULT 0 CHECK (total_charged >= 0),
    balance_after numeric(18,2) NOT NULL DEFAULT 0 CHECK (balance_after >= 0),
    reference varchar(64) NOT NULL CHECK (btrim(reference) <> ''),
    external_reference varchar(200) NOT NULL DEFAULT '',
    process_run_id uuid,
    payout_employee_count integer NOT NULL DEFAULT 0 CHECK (payout_employee_count >= 0),
    payer_name varchar(160) NOT NULL DEFAULT '',
    payer_account varchar(150) NOT NULL DEFAULT '',
    narration varchar(500) NOT NULL DEFAULT '',
    failure_reason varchar(500) NOT NULL DEFAULT '',
    -- Funding and payout movements post to the ledger when the posting
    -- accounts are mapped; the journal batch link keeps the audit trail.
    journal_batch_id uuid REFERENCES gl_journal_batches(id),
    completed_at timestamptz,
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
    FOREIGN KEY (tenant_id, float_account_id)
        REFERENCES pay_float_accounts (tenant_id, id),
    FOREIGN KEY (tenant_id, process_run_id)
        REFERENCES pay_process_runs (tenant_id, id),
    UNIQUE (tenant_id, id),
    CHECK (total_charged = amount + fee_amount)
);
CREATE UNIQUE INDEX uq_pay_float_transactions_reference
    ON pay_float_transactions (tenant_id, reference)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_float_transactions_list
    ON pay_float_transactions (tenant_id, accounting_unit_id, created_at DESC)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_float_transactions_run
    ON pay_float_transactions (tenant_id, process_run_id)
    WHERE is_deleted = false;

ALTER TABLE pay_monthly_results
    ADD CONSTRAINT fk_pay_monthly_results_float_transaction
    FOREIGN KEY (tenant_id, float_transaction_id)
    REFERENCES pay_float_transactions (tenant_id, id);
CREATE INDEX ix_pay_monthly_results_float_transaction
    ON pay_monthly_results (tenant_id, float_transaction_id)
    WHERE float_transaction_id IS NOT NULL;

-- ---------------------------------------------------------------------------
-- 7. Tenant reset registry
-- ---------------------------------------------------------------------------
-- Runs, live results and schedules are business data and can be cleared. Float
-- balances hold real money, so they live in their own reset group and are
-- reviewed separately instead of being zeroed by a routine payroll reset.

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group) VALUES
 ('pay_process_runs', 'Payroll', 'payroll-processing'),
 ('pay_monthly_results', 'Payroll', 'payroll-processing'),
 ('pay_process_schedules', 'Payroll', 'payroll-processing'),
 ('pay_posting_accounts', 'Payroll', 'payroll-processing'),
 ('pay_float_accounts', 'Payroll', 'payroll-float'),
 ('pay_float_transactions', 'Payroll', 'payroll-float');

COMMIT;
