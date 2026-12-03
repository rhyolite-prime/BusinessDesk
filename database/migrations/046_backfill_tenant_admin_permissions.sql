-- Backfill full tenant admin permissions onto existing "Tenant administrator"
-- roles that were provisioned before AdminPermissions was populated in config.json.
BEGIN;

WITH admin_perms AS (
    SELECT jsonb_agg(perm ORDER BY perm) AS perms
    FROM (
        VALUES
            ('user_management.manage'),
            ('user_management.roles.view'),
            ('user_management.roles.create'),
            ('user_management.roles.update'),
            ('user_management.roles.delete'),
            ('user_management.user_groups.view'),
            ('user_management.user_groups.create'),
            ('user_management.user_groups.update'),
            ('user_management.user_groups.delete'),
            ('user_management.users.view'),
            ('user_management.users.create'),
            ('user_management.users.update'),
            ('user_management.users.delete'),
            ('gl.manage'),
            ('gl.accounts.view'),
            ('gl.accounts.create'),
            ('gl.accounts.update'),
            ('gl.accounts.delete'),
            ('gl.accounting_units.manage'),
            ('gl.accounting_periods.manage'),
            ('journals.manage'),
            ('journals.view'),
            ('journals.create'),
            ('journals.post'),
            ('journals.delete'),
            ('vouchers.manage'),
            ('vouchers.view'),
            ('vouchers.create'),
            ('vouchers.post'),
            ('vouchers.withholding.manage'),
            ('treasury.manage'),
            ('bank_accounts.manage'),
            ('budgets.manage'),
            ('imprest.manage'),
            ('petty_cash.manage'),
            ('shared_config.manage'),
            ('shared_config.company_profile.manage'),
            ('shared_config.cost_centers.manage'),
            ('shared_config.parties.manage'),
            ('shared_config.system_numbers.manage'),
            ('reports.manage'),
            ('reports.financial.view'),
            ('reports.export'),
            ('settings.preferences.manage'),
            ('settings.account.view')
    ) AS v(perm)
)
UPDATE roles r
SET permissions = (
        SELECT COALESCE(jsonb_agg(DISTINCT elem), '[]'::jsonb)
        FROM (
            SELECT jsonb_array_elements_text(COALESCE(r.permissions, '[]'::jsonb)) AS elem
            UNION
            SELECT jsonb_array_elements_text(ap.perms) AS elem
        ) merged
    ),
    updated_at = CURRENT_TIMESTAMP
FROM admin_perms ap
WHERE r.tenant_id IS NOT NULL
  AND r.tenant_id <> '00000000-0000-4000-8000-000000000001'::uuid
  AND r.name = 'Tenant administrator'
  AND NOT (COALESCE(r.permissions, '[]'::jsonb) @> '["user_management.manage"]'::jsonb);

COMMIT;
