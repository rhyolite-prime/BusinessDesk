-- Scope user groups by tenant (NULL = host/global group, UUID = tenant-owned group).
BEGIN;

ALTER TABLE user_groups
    ADD COLUMN IF NOT EXISTS tenant_id uuid;

CREATE INDEX IF NOT EXISTS ix_user_groups_tenant_live
    ON user_groups (tenant_id)
    WHERE is_deleted = false;

CREATE UNIQUE INDEX IF NOT EXISTS ux_user_groups_live_tenant_title_ci
    ON user_groups (
        COALESCE(tenant_id, '00000000-0000-0000-0000-000000000000'::uuid),
        lower(title)
    )
    WHERE is_deleted = false;

COMMIT;
