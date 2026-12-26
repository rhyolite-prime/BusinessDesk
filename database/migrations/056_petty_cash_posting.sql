BEGIN;

-- Petty cash recipient directory, entry form and posting support.
--
-- The three gl_petty_cash* tables ship with 001_create_ledger_schema.sql but
-- carry no row versioning, no live contact uniqueness and no posted-state
-- integrity rules. This migration prepares them for the ledger APIs without
-- rewriting any stored financial value.

-- ---------------------------------------------------------------------------
-- 1. Recipients: optimistic concurrency, live contact uniqueness, list order.
-- ---------------------------------------------------------------------------
ALTER TABLE gl_petty_cash_recipients
    ADD COLUMN IF NOT EXISTS version integer NOT NULL DEFAULT 1
        CHECK (version > 0);

-- Names are not unique (people share them), but a directory must not hold two
-- live rows with the same normalised email or the same phone digits.
CREATE UNIQUE INDEX IF NOT EXISTS uq_petty_recipient_live_email
    ON gl_petty_cash_recipients (tenant_id, accounting_unit_id, lower(btrim(email)))
    WHERE is_deleted = false AND email IS NOT NULL AND btrim(email) <> '';
CREATE UNIQUE INDEX IF NOT EXISTS uq_petty_recipient_live_phone
    ON gl_petty_cash_recipients (tenant_id, accounting_unit_id, regexp_replace(btrim(phone_number), '[^0-9]', '', 'g'))
    WHERE is_deleted = false AND phone_number IS NOT NULL
        AND regexp_replace(btrim(phone_number), '[^0-9]', '', 'g') <> '';
CREATE INDEX IF NOT EXISTS ix_petty_recipient_live_list
    ON gl_petty_cash_recipients (tenant_id, accounting_unit_id, lower(btrim(recipient)), id)
    WHERE is_deleted = false;

-- ---------------------------------------------------------------------------
-- 2. Batches: version, presentation mode, posting audit, posted integrity.
-- ---------------------------------------------------------------------------
ALTER TABLE gl_petty_cash_transactions
    ADD COLUMN IF NOT EXISTS version integer NOT NULL DEFAULT 1
        CHECK (version > 0),
    ADD COLUMN IF NOT EXISTS journal_mode varchar(20) NOT NULL DEFAULT 'non-consolidated'
        CHECK (journal_mode IN ('consolidated', 'non-consolidated')),
    ADD COLUMN IF NOT EXISTS posted_at timestamptz,
    ADD COLUMN IF NOT EXISTS posted_by_user_id uuid;

-- The legacy status column also allows approval states that this module never
-- writes. is_posted must agree with the status, and a posted batch must always
-- point at the journal batch it created.
ALTER TABLE gl_petty_cash_transactions
    ADD CONSTRAINT ck_petty_cash_posted_flag
        CHECK ((status = 'posted') = is_posted),
    ADD CONSTRAINT ck_petty_cash_posted_journal
        CHECK (status <> 'posted' OR journal_batch_id IS NOT NULL),
    ADD CONSTRAINT ck_petty_cash_batch_number
        CHECK (btrim(batch_number) <> '');

CREATE INDEX IF NOT EXISTS ix_petty_cash_transaction_live_list
    ON gl_petty_cash_transactions (tenant_id, accounting_unit_id, batch_date DESC, created_at DESC, id)
    WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_petty_cash_transaction_live_status
    ON gl_petty_cash_transactions (tenant_id, accounting_unit_id, status, batch_date DESC)
    WHERE is_deleted = false;
CREATE INDEX IF NOT EXISTS ix_petty_cash_transaction_journal
    ON gl_petty_cash_transactions (journal_batch_id)
    WHERE journal_batch_id IS NOT NULL;

-- ---------------------------------------------------------------------------
-- 3. Expense lines: recipient/cost-center scope and posted immutability.
-- ---------------------------------------------------------------------------
-- Draft lines may be replaced freely. Once a batch is posted its journal is the
-- books of record, so the itemised receipts must not drift from it.
CREATE OR REPLACE FUNCTION guard_petty_cash_line_immutable()
RETURNS trigger LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
DECLARE
    line_status varchar(24);
BEGIN
    SELECT status INTO line_status
    FROM gl_petty_cash_transactions
    WHERE id = COALESCE(NEW.petty_cash_transaction_id, OLD.petty_cash_transaction_id);
    IF line_status IS NOT NULL AND line_status <> 'draft' THEN
        RAISE EXCEPTION 'Petty cash expense lines are immutable once the batch leaves draft'
            USING ERRCODE = '23514';
    END IF;
    RETURN COALESCE(NEW, OLD);
END $$;

DROP TRIGGER IF EXISTS guard_petty_cash_line_immutable ON gl_petty_cash_transaction_lines;
CREATE TRIGGER guard_petty_cash_line_immutable
    BEFORE UPDATE OR DELETE ON gl_petty_cash_transaction_lines
    FOR EACH ROW EXECUTE FUNCTION guard_petty_cash_line_immutable();

-- A header update must not smuggle financial changes into a posted batch either;
-- only the posting write and audit columns may change once status is posted.
CREATE OR REPLACE FUNCTION guard_petty_cash_transaction_immutable()
RETURNS trigger LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
BEGIN
    IF OLD.status = 'posted' AND (
        NEW.batch_date IS DISTINCT FROM OLD.batch_date
        OR NEW.batch_number IS DISTINCT FROM OLD.batch_number
        OR NEW.source_document_number IS DISTINCT FROM OLD.source_document_number
        OR NEW.petty_cash_account_id IS DISTINCT FROM OLD.petty_cash_account_id
        OR NEW.petty_cash_account_name IS DISTINCT FROM OLD.petty_cash_account_name
        OR NEW.batch_originator IS DISTINCT FROM OLD.batch_originator
        OR NEW.currency_id IS DISTINCT FROM OLD.currency_id
        OR NEW.currency_code IS DISTINCT FROM OLD.currency_code
        OR NEW.currency_rate IS DISTINCT FROM OLD.currency_rate
        OR NEW.total_amount IS DISTINCT FROM OLD.total_amount
        OR NEW.journal_mode IS DISTINCT FROM OLD.journal_mode
        OR NEW.status IS DISTINCT FROM OLD.status
        OR NEW.is_posted IS DISTINCT FROM OLD.is_posted
        OR NEW.journal_batch_id IS DISTINCT FROM OLD.journal_batch_id
    ) THEN
        RAISE EXCEPTION 'Posted petty cash batches are immutable'
            USING ERRCODE = '23514';
    END IF;
    IF NEW.status = 'posted' AND (
        NEW.is_posted IS DISTINCT FROM true
        OR NEW.journal_batch_id IS NULL
        OR NEW.posted_at IS NULL
    ) THEN
        RAISE EXCEPTION 'A posted petty cash batch requires its journal link and posting audit'
            USING ERRCODE = '23514';
    END IF;
    RETURN NEW;
END $$;

DROP TRIGGER IF EXISTS guard_petty_cash_transaction_immutable ON gl_petty_cash_transactions;
CREATE TRIGGER guard_petty_cash_transaction_immutable
    BEFORE UPDATE OF batch_date, batch_number, source_document_number, petty_cash_account_id,
        petty_cash_account_name, batch_originator, currency_id, currency_code, currency_rate,
        total_amount, journal_mode, status, is_posted, journal_batch_id
    ON gl_petty_cash_transactions
    FOR EACH ROW EXECUTE FUNCTION guard_petty_cash_transaction_immutable();

-- Cross-module references stay live and tenant-scoped, matching the imprest
-- category rule added by 024. Archived parents never accept new references.
CREATE OR REPLACE FUNCTION check_petty_cash_line_references()
RETURNS trigger LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
BEGIN
    IF NEW.recipient_id IS NOT NULL THEN
        PERFORM id FROM gl_petty_cash_recipients
        WHERE id = NEW.recipient_id AND tenant_id = NEW.tenant_id
            AND accounting_unit_id = NEW.accounting_unit_id AND is_deleted = false
        FOR SHARE;
        IF NOT FOUND THEN
            RAISE EXCEPTION 'Choose a live petty cash recipient in this tenant and business'
                USING ERRCODE = '23503';
        END IF;
    END IF;
    IF NEW.organization_unit_id IS NOT NULL THEN
        PERFORM id FROM core_cost_centers
        WHERE id = NEW.organization_unit_id AND tenant_id = NEW.tenant_id AND is_deleted = false
        FOR SHARE;
        IF NOT FOUND THEN
            RAISE EXCEPTION 'Choose a live cost center in this tenant'
                USING ERRCODE = '23503';
        END IF;
    END IF;
    RETURN NEW;
END $$;

DROP TRIGGER IF EXISTS check_petty_cash_line_references ON gl_petty_cash_transaction_lines;
CREATE TRIGGER check_petty_cash_line_references
    BEFORE INSERT OR UPDATE OF recipient_id, organization_unit_id, tenant_id, accounting_unit_id
    ON gl_petty_cash_transaction_lines
    FOR EACH ROW EXECUTE FUNCTION check_petty_cash_line_references();

-- Retiring a recipient must not silently orphan a draft that still points at it.
CREATE OR REPLACE FUNCTION guard_petty_cash_recipient_delete()
RETURNS trigger LANGUAGE plpgsql SET search_path FROM CURRENT AS $$
DECLARE
    used integer;
BEGIN
    IF OLD.is_deleted = false AND NEW.is_deleted = true THEN
        SELECT count(*) INTO used
        FROM gl_petty_cash_transaction_lines l
        JOIN gl_petty_cash_transactions t
            ON t.id = l.petty_cash_transaction_id AND t.is_deleted = false
        WHERE l.recipient_id = OLD.id AND l.tenant_id = OLD.tenant_id
            AND t.status = 'draft';
        IF used > 0 THEN
            RAISE EXCEPTION 'This recipient is used by % draft petty cash batch(es)', used
                USING ERRCODE = '23514';
        END IF;
    END IF;
    RETURN NEW;
END $$;

DROP TRIGGER IF EXISTS guard_petty_cash_recipient_delete ON gl_petty_cash_recipients;
CREATE TRIGGER guard_petty_cash_recipient_delete
    BEFORE UPDATE OF is_deleted ON gl_petty_cash_recipients
    FOR EACH ROW EXECUTE FUNCTION guard_petty_cash_recipient_delete();

COMMIT;
