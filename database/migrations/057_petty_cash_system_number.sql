BEGIN;

-- Host template for Petty Cash Batch numbering under General Ledger (module_id = 1).
-- Matches the key already honoured by PettyCashService: 'petty-cash-batch-id'.
INSERT INTO core_system_numbers (
    tenant_id,
    source_template_id,
    module_id,
    item_name,
    key,
    prefix,
    suffix,
    format_pattern,
    padding,
    last_no,
    created_by_user_id
)
SELECT
    NULL,
    NULL,
    1,
    'Petty Cash Batch',
    'petty-cash-batch-id',
    'PC-',
    '',
    '{PREFIX}{NO}{SUFFIX}',
    4,
    0,
    u.id
FROM users u
WHERE u.is_host_admin_user = true
ORDER BY u.created_at ASC
LIMIT 1
ON CONFLICT DO NOTHING;

-- Propagate template to live tenants who do not yet have petty-cash-batch-id configured.
INSERT INTO core_system_numbers (
    tenant_id,
    source_template_id,
    module_id,
    item_name,
    key,
    prefix,
    suffix,
    format_pattern,
    padding,
    last_no,
    created_by_user_id
)
SELECT
    t.id,
    tmpl.id,
    tmpl.module_id,
    tmpl.item_name,
    tmpl.key,
    tmpl.prefix,
    tmpl.suffix,
    tmpl.format_pattern,
    tmpl.padding,
    tmpl.last_no,
    COALESCE(
        (SELECT u.id FROM users u WHERE u.tenant_id = t.id AND u.is_tenant_admin_user = true ORDER BY u.created_at ASC LIMIT 1),
        tmpl.created_by_user_id
    )
FROM tenants t
CROSS JOIN core_system_numbers tmpl
WHERE tmpl.tenant_id IS NULL
  AND tmpl.module_id = 1
  AND lower(tmpl.key) = 'petty-cash-batch-id'
  AND tmpl.is_deleted = false
  AND t.is_deleted = false
  AND NOT EXISTS (
      SELECT 1 FROM core_system_numbers existing
      WHERE existing.tenant_id = t.id
        AND existing.module_id = 1
        AND lower(existing.key) = 'petty-cash-batch-id'
        AND existing.is_deleted = false
  )
ON CONFLICT DO NOTHING;

-- Seed per-business counters for existing accounting units (matching migration 048).
INSERT INTO core_unit_system_counters
    (tenant_id, accounting_unit_id, system_number_id, last_no)
SELECT n.tenant_id, u.id, n.id, n.last_no
FROM core_system_numbers n
JOIN core_accounting_units u ON u.tenant_id = n.tenant_id
WHERE n.tenant_id IS NOT NULL
  AND n.module_id = 1
  AND n.is_deleted = false
  AND lower(n.key) = 'petty-cash-batch-id'
ON CONFLICT (tenant_id, accounting_unit_id, system_number_id) DO NOTHING;

COMMIT;
