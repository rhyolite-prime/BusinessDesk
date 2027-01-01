-- Migration 070: Tax table history restoration audit
--
-- Tracks when a tax table snapshot was last restored and by whom, so the
-- history list shows what each snapshot was used for and the snapshot version
-- moves on restore (the restore action now replaces the live bands and stamps
-- this audit trail in one transaction).

BEGIN;

ALTER TABLE pay_tax_table_history
    ADD COLUMN IF NOT EXISTS last_restored_at timestamptz;
ALTER TABLE pay_tax_table_history
    ADD COLUMN IF NOT EXISTS last_restored_by_user_id uuid REFERENCES users(id);

COMMIT;
