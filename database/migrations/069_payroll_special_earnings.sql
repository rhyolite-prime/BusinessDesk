-- Migration 069: Payroll special earnings
--
-- Named special earnings with Excel-like formulas (for example
-- {name: "13th Month", formula: "basic salary*2"}), processed like Process Pay:
-- the engine evaluates the formula per employee and writes the results into
-- pay_bonus_onetime_allowances for the period, so the monthly run calculates
-- and posts them exactly like the legacy MonthlyBonus rows flagged
-- IsSpecialEarning (templates/ProcessPayManager.cs, Process13thMonth).
--
-- Exemptions: by default every eligible employee is included; scope rows
-- exclude employees by employee category, salary grade/notch or manual
-- individual selection.

BEGIN;

-- ---------------------------------------------------------------------------
-- Special earning definitions
-- ---------------------------------------------------------------------------

CREATE TABLE pay_special_earnings (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    description varchar(500) NOT NULL DEFAULT '',
    formula varchar(2000) NOT NULL CHECK (btrim(formula) <> ''),
    earning_type_id uuid NOT NULL REFERENCES pay_allowance_types(id),
    is_taxable boolean NOT NULL DEFAULT true,
    is_ssf boolean NOT NULL DEFAULT false,
    is_pf boolean NOT NULL DEFAULT false,
    is_active boolean NOT NULL DEFAULT true,
    last_processed_month integer CHECK (last_processed_month BETWEEN 1 AND 12),
    last_processed_year integer CHECK (last_processed_year BETWEEN 1900 AND 2999),
    last_processed_at timestamptz,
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
CREATE UNIQUE INDEX uq_pay_special_earnings_live_name
    ON pay_special_earnings (tenant_id, accounting_unit_id, lower(btrim(name)))
    WHERE is_deleted = false;
CREATE INDEX ix_pay_special_earnings_live
    ON pay_special_earnings (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Exemptions: category / grade / notch / manual employee
-- ---------------------------------------------------------------------------

CREATE TABLE pay_special_earning_exemptions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    special_earning_id uuid NOT NULL REFERENCES pay_special_earnings(id) ON DELETE CASCADE,
    scope varchar(20) NOT NULL
        CHECK (scope IN ('category', 'grade', 'notch', 'employee')),
    reference_id uuid NOT NULL,
    reference_name varchar(200) NOT NULL DEFAULT '',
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
-- One exemption per scope/reference while live; the earning scoping lives in
-- the UNIQUE(tenant_id, id) plus the special_earning_id FK.
CREATE UNIQUE INDEX uq_pay_special_earning_exemptions_live_ref
    ON pay_special_earning_exemptions (tenant_id, accounting_unit_id,
                                       special_earning_id, scope, reference_id)
    WHERE is_deleted = false;
CREATE INDEX ix_pay_special_earning_exemptions_live
    ON pay_special_earning_exemptions (tenant_id, accounting_unit_id, special_earning_id)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- Generated rows: provenance columns on the bonus/one-time allowance table
-- ---------------------------------------------------------------------------

ALTER TABLE pay_bonus_onetime_allowances
    ADD COLUMN is_special_earning boolean NOT NULL DEFAULT false;
ALTER TABLE pay_bonus_onetime_allowances
    ADD COLUMN special_earning_id uuid REFERENCES pay_special_earnings(id) ON DELETE SET NULL;
CREATE INDEX ix_pay_bonus_onetime_allowances_special_earning
    ON pay_bonus_onetime_allowances (tenant_id, accounting_unit_id, special_earning_id, month, year)
    WHERE is_deleted = false AND is_special_earning = true;

-- ---------------------------------------------------------------------------
-- Tenant reset registry (same payroll group as the other pay_ tables)
-- ---------------------------------------------------------------------------

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group) VALUES
 ('pay_special_earnings','Payroll','payroll'),
 ('pay_special_earning_exemptions','Payroll','payroll');

COMMIT;
