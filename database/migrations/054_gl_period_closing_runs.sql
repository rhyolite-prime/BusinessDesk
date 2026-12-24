-- Apply after 053. Guided GL period closing runs (GL Period Closing
-- Procedures, report-templates/GL_Period_Closing_Procedures.pdf).
--
-- A close run is the auditable orchestration record for one attempt to close
-- one accounting period: the validation-engine outcomes, the trial-balance
-- snapshot reviewed by the preparer, the nominal-account closing policy and
-- preview, and — once executed — the closing journal batch and the
-- carry-forward verification. The period itself keeps using the status set
-- from 001/013 ('open'/'closed'/'locked'); a run never changes period status
-- except through the final atomic close step recorded in
-- gl_accounting_period_events. Run statuses adapt PDF section 9:
-- 'preparing' (closing in progress), 'ready' (prepared, awaiting approval),
-- 'closed' (approved, locked and evidenced), plus 'failed' and 'cancelled'.
BEGIN;

CREATE TABLE gl_period_close_runs (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    period_id uuid NOT NULL REFERENCES gl_accounting_periods(id),
    status varchar(20) NOT NULL DEFAULT 'preparing'
        CHECK (status IN ('preparing', 'ready', 'closed', 'failed', 'cancelled')),
    -- Nominal-account policy chosen at review (PDF 8.2): 'retain' keeps
    -- year-to-date revenue/expense balances (routine monthly close);
    -- 'transfer' posts closing entries to retained earnings (year-end).
    policy varchar(20) CHECK (policy IN ('retain', 'transfer')),
    -- Validation-engine outcomes, each {key,label,status,detail,...} with
    -- status 'pass', 'blocker' or 'warning' (PDF 3, 4, 5, 7 and 14).
    checks jsonb NOT NULL DEFAULT '[]'::jsonb,
    -- Adjusted trial-balance snapshot through the period end date plus
    -- in-period activity totals, as reviewed before approval (PDF 7).
    trial_balance jsonb NOT NULL DEFAULT '{}'::jsonb,
    -- Policy-based closing-journal preview lines (PDF 8.1); empty for
    -- 'retain' and before review.
    closing_preview jsonb NOT NULL DEFAULT '[]'::jsonb,
    closing_journal_batch_id uuid REFERENCES gl_journal_batches(id),
    -- Next-period readiness established at execution (PDF 10): the first
    -- period starting after this one, if configured. Carry-forward itself
    -- is inherent — balances are cumulative posted totals, and a transfer
    -- zeroes nominal accounts — so this records verification, not a copy.
    next_period_id uuid REFERENCES gl_accounting_periods(id),
    carry_forward_verified boolean NOT NULL DEFAULT false,
    cutoff_confirmed boolean NOT NULL DEFAULT false,
    warnings_acknowledged boolean NOT NULL DEFAULT false,
    acknowledged_warning_keys jsonb NOT NULL DEFAULT '[]'::jsonb,
    reason varchar(500) NOT NULL DEFAULT '',
    started_at timestamptz NOT NULL DEFAULT now(),
    started_by_user_id uuid NOT NULL REFERENCES users(id),
    completed_at timestamptz,
    completed_by_user_id uuid REFERENCES users(id),
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid NOT NULL REFERENCES users(id),
    last_modified_at timestamptz,
    last_modified_by_user_id uuid REFERENCES users(id),
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid REFERENCES users(id),
    version integer NOT NULL DEFAULT 1 CHECK (version > 0),
    UNIQUE (tenant_id, id),
    FOREIGN KEY (tenant_id, accounting_unit_id)
        REFERENCES core_accounting_units (tenant_id, id),
    CHECK (status <> 'closed' OR completed_at IS NOT NULL),
    CHECK (status <> 'closed' OR policy IS NOT NULL),
    -- A 'transfer' close with zero nominal balances legitimately posts no
    -- journal, so closing_journal_batch_id stays nullable when closed.
    CHECK (jsonb_typeof(checks) = 'array'),
    CHECK (jsonb_typeof(trial_balance) = 'object'),
    CHECK (jsonb_typeof(closing_preview) = 'array'),
    CHECK (jsonb_typeof(acknowledged_warning_keys) = 'array')
);

-- One live (in-flight) run per period: starting a run resumes the existing
-- preparing/ready run instead of creating duplicates.
CREATE UNIQUE INDEX uq_gl_period_close_runs_live
    ON gl_period_close_runs (tenant_id, accounting_unit_id, period_id)
    WHERE is_deleted = false AND status IN ('preparing', 'ready');

CREATE INDEX ix_gl_period_close_runs_scope
    ON gl_period_close_runs (tenant_id, accounting_unit_id, period_id, started_at DESC)
    WHERE is_deleted = false;

-- The run is keyed to a period of the same accounting unit.
CREATE FUNCTION check_gl_period_close_run_scope() RETURNS trigger
LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
BEGIN
    IF NOT EXISTS (SELECT 1 FROM gl_accounting_periods p
        WHERE p.tenant_id = NEW.tenant_id AND p.id = NEW.period_id
          AND p.accounting_unit_id = NEW.accounting_unit_id
          AND p.is_deleted = false) THEN
        RAISE EXCEPTION 'Select an accounting period of this accounting unit'
            USING ERRCODE = '23503';
    END IF;
    IF NEW.status = 'closed' AND EXISTS (
        SELECT 1 FROM jsonb_array_elements(NEW.checks) c
        WHERE c ->> 'status' = 'blocker') THEN
        RAISE EXCEPTION 'Resolve the listed blockers before closing the period'
            USING ERRCODE = '23514';
    END IF;
    RETURN NEW;
END $$;
CREATE TRIGGER check_gl_period_close_run_scope
    BEFORE INSERT OR UPDATE ON gl_period_close_runs
    FOR EACH ROW EXECUTE FUNCTION check_gl_period_close_run_scope();

-- A completed run is final audit evidence: only the soft-delete flag may
-- still change (tenant reset), mirroring inv_period_closes in 035.
CREATE FUNCTION protect_gl_period_close_run() RETURNS trigger
LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
BEGIN
    IF TG_OP = 'DELETE' THEN
        IF OLD.status = 'closed' THEN
            RAISE EXCEPTION 'Closed period-close runs cannot be deleted'
                USING ERRCODE = '23505';
        END IF;
        RETURN OLD;
    END IF;
    IF OLD.status = 'closed' AND (
        NEW.status <> 'closed' OR NEW.period_id IS DISTINCT FROM OLD.period_id OR
        NEW.accounting_unit_id IS DISTINCT FROM OLD.accounting_unit_id OR
        NEW.policy IS DISTINCT FROM OLD.policy OR
        NEW.checks IS DISTINCT FROM OLD.checks OR
        NEW.trial_balance IS DISTINCT FROM OLD.trial_balance OR
        NEW.closing_preview IS DISTINCT FROM OLD.closing_preview OR
        NEW.closing_journal_batch_id IS DISTINCT FROM OLD.closing_journal_batch_id OR
        NEW.next_period_id IS DISTINCT FROM OLD.next_period_id OR
        NEW.carry_forward_verified IS DISTINCT FROM OLD.carry_forward_verified OR
        NEW.reason IS DISTINCT FROM OLD.reason OR
        NEW.completed_at IS DISTINCT FROM OLD.completed_at OR
        NEW.completed_by_user_id IS DISTINCT FROM OLD.completed_by_user_id) THEN
        RAISE EXCEPTION 'Closed period-close runs are immutable'
            USING ERRCODE = '23505';
    END IF;
    RETURN NEW;
END $$;
CREATE TRIGGER protect_gl_period_close_run
    BEFORE UPDATE OR DELETE ON gl_period_close_runs
    FOR EACH ROW EXECUTE FUNCTION protect_gl_period_close_run();

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group)
VALUES ('gl_period_close_runs', 'Ledger period closing', 'financial')
ON CONFLICT (table_name) DO NOTHING;

COMMIT;
