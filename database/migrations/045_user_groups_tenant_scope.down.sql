BEGIN;

DROP INDEX IF EXISTS ux_user_groups_live_tenant_title_ci;
DROP INDEX IF EXISTS ix_user_groups_tenant_live;
ALTER TABLE user_groups DROP COLUMN IF EXISTS tenant_id;

COMMIT;
