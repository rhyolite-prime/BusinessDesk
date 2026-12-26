-- Reverse 056_petty_cash_posting.sql.
--
-- Removing the posted-state integrity rules is safe, but the columns this
-- migration added carry petty cash data (row versions, journal links and
-- posting audits). Dropping them is destructive to that history: take a backup
-- first. If a batch was posted by the API, its journal batch remains in
-- gl_journal_batches; this script does not delete or unpost it.
BEGIN;

DROP TRIGGER IF EXISTS guard_petty_cash_recipient_delete ON gl_petty_cash_recipients;
DROP FUNCTION IF EXISTS guard_petty_cash_recipient_delete();
DROP TRIGGER IF EXISTS check_petty_cash_line_references ON gl_petty_cash_transaction_lines;
DROP FUNCTION IF EXISTS check_petty_cash_line_references();
DROP TRIGGER IF EXISTS guard_petty_cash_transaction_immutable ON gl_petty_cash_transactions;
DROP FUNCTION IF EXISTS guard_petty_cash_transaction_immutable();
DROP TRIGGER IF EXISTS guard_petty_cash_line_immutable ON gl_petty_cash_transaction_lines;
DROP FUNCTION IF EXISTS guard_petty_cash_line_immutable();

ALTER TABLE gl_petty_cash_transactions
    DROP CONSTRAINT IF EXISTS ck_petty_cash_posted_flag,
    DROP CONSTRAINT IF EXISTS ck_petty_cash_posted_journal,
    DROP CONSTRAINT IF EXISTS ck_petty_cash_batch_number;

DROP INDEX IF EXISTS ix_petty_cash_transaction_live_list;
DROP INDEX IF EXISTS ix_petty_cash_transaction_live_status;
DROP INDEX IF EXISTS ix_petty_cash_transaction_journal;

ALTER TABLE gl_petty_cash_transactions
    DROP COLUMN IF EXISTS posted_by_user_id,
    DROP COLUMN IF EXISTS posted_at,
    DROP COLUMN IF EXISTS journal_mode,
    DROP COLUMN IF EXISTS version;

DROP INDEX IF EXISTS ix_petty_recipient_live_list;
DROP INDEX IF EXISTS uq_petty_recipient_live_phone;
DROP INDEX IF EXISTS uq_petty_recipient_live_email;

ALTER TABLE gl_petty_cash_recipients DROP COLUMN IF EXISTS version;

COMMIT;
