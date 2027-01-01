-- Rollback migration 070 (tax table history restoration audit)

BEGIN;

ALTER TABLE pay_tax_table_history
    DROP COLUMN IF EXISTS last_restored_by_user_id;
ALTER TABLE pay_tax_table_history
    DROP COLUMN IF EXISTS last_restored_at;

COMMIT;
