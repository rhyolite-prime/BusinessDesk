-- Employee biodata: shared departments, payroll-setup UUID classifications and
-- nullable payroll status. Apply after 019, 048, 052, 058, 059 and 062.
-- Existing integer statuses are archived before conversion; no legacy integer
-- is guessed to mean a payroll status. Employee ID numbering uses the canonical
-- HumanResource module (9), and its format remains administrator-configurable.
BEGIN;

CREATE TABLE hr_employee_status_archive (
    employee_id uuid PRIMARY KEY,
    tenant_id uuid NOT NULL,
    accounting_unit_id uuid NOT NULL,
    legacy_status integer NOT NULL CHECK (legacy_status BETWEEN 0 AND 32767),
    archived_at timestamptz NOT NULL DEFAULT now(),
    FOREIGN KEY (tenant_id, employee_id)
        REFERENCES hr_employee_biodata (tenant_id, id)
);

INSERT INTO hr_employee_status_archive
    (employee_id, tenant_id, accounting_unit_id, legacy_status)
SELECT id, tenant_id, accounting_unit_id, status
FROM hr_employee_biodata
ON CONFLICT (employee_id) DO NOTHING;

-- The old integer default/range check cannot be applied to a UUID column.
ALTER TABLE hr_employee_biodata
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_status_check;
ALTER TABLE hr_employee_biodata
    ALTER COLUMN status DROP DEFAULT,
    ALTER COLUMN status DROP NOT NULL;
ALTER TABLE hr_employee_biodata
    ALTER COLUMN status TYPE uuid USING NULL::uuid;

-- These identity/licence fields are no longer part of employee biodata or its
-- public/editable contract. The internal user_id link is deliberately retained.
ALTER TABLE hr_employee_biodata
    DROP COLUMN IF EXISTS tax_identification_no,
    DROP COLUMN IF EXISTS national_identification_no,
    DROP COLUMN IF EXISTS national_health_insurance_no,
    DROP COLUMN IF EXISTS driver_license_no,
    DROP COLUMN IF EXISTS driver_license_issue_date,
    DROP COLUMN IF EXISTS driver_license_expiry_date,
    DROP COLUMN IF EXISTS identity_type,
    DROP COLUMN IF EXISTS identity_no;

-- Legacy rows remain readable until an administrator maps their old text
-- classifications. NOT VALID constraints enforce the new contract on every
-- new/changed row without rewriting or inventing mappings for historical rows.
ALTER TABLE hr_employee_biodata
    ADD CONSTRAINT hr_employee_biodata_required_department
        CHECK (department_id IS NOT NULL) NOT VALID,
    ADD CONSTRAINT hr_employee_biodata_required_category
        CHECK (category_id IS NOT NULL) NOT VALID,
    ADD CONSTRAINT hr_employee_biodata_required_salary_grade
        CHECK (salary_grade_id IS NOT NULL) NOT VALID,
    ADD CONSTRAINT hr_employee_biodata_required_salary_notch
        CHECK (salary_notch_id IS NOT NULL) NOT VALID,
    ADD CONSTRAINT hr_employee_biodata_required_rank
        CHECK (rank_id IS NOT NULL) NOT VALID;

-- Tenant-scoped foreign keys complement the service's accounting-unit checks.
-- They are NOT VALID for the same reason as the required-classification checks.
ALTER TABLE hr_employee_biodata
    ADD CONSTRAINT fk_hr_employee_department
        FOREIGN KEY (tenant_id, department_id)
        REFERENCES core_departments (tenant_id, id) NOT VALID,
    ADD CONSTRAINT fk_hr_employee_category
        FOREIGN KEY (tenant_id, category_id)
        REFERENCES pay_employee_categories (tenant_id, id) NOT VALID,
    ADD CONSTRAINT fk_hr_employee_salary_grade
        FOREIGN KEY (tenant_id, salary_grade_id)
        REFERENCES pay_salary_grades (tenant_id, id) NOT VALID,
    ADD CONSTRAINT fk_hr_employee_salary_notch
        FOREIGN KEY (tenant_id, salary_notch_id)
        REFERENCES pay_salary_notches (tenant_id, id) NOT VALID,
    ADD CONSTRAINT fk_hr_employee_rank
        FOREIGN KEY (tenant_id, rank_id)
        REFERENCES pay_employee_ranks (tenant_id, id) NOT VALID,
    ADD CONSTRAINT fk_hr_employee_status
        FOREIGN KEY (tenant_id, status)
        REFERENCES pay_employee_statuses (tenant_id, id) NOT VALID;

-- Track numbering definitions inserted by this migration and the prior state
-- of archived copies it revives. This lets the down migration remove only its
-- own rows without deleting an administrator's pre-existing configuration.
CREATE TABLE hr_employee_numbering_migration (
    system_number_id uuid PRIMARY KEY,
    tenant_id uuid,
    revived boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid,
    last_modified_at timestamptz,
    last_modified_by_user_id uuid
);

-- Add a neutral host definition only when no Employee ID definition exists.
-- Blank affixes and zero padding deliberately do not invent an EMP-/year format;
-- administrators can choose the prefix, suffix and padding in System numbers.
WITH inserted AS (
    INSERT INTO core_system_numbers (
        tenant_id, source_template_id, module_id, item_name, key,
        prefix, suffix, format_pattern, padding, last_no, created_by_user_id
    )
    SELECT NULL, NULL, 9, 'Employee ID', 'employee-id',
           '', '', '{PREFIX}{NO}{SUFFIX}', 0, 0, u.id
    FROM users u
    WHERE NOT EXISTS (
        SELECT 1 FROM core_system_numbers n
        WHERE n.tenant_id IS NULL AND n.module_id=9
          AND lower(n.key)='employee-id' AND n.is_deleted=false
    )
    ORDER BY u.is_host_admin_user DESC, u.created_at, u.id
    LIMIT 1
    ON CONFLICT DO NOTHING
    RETURNING id
)
INSERT INTO hr_employee_numbering_migration (system_number_id, tenant_id)
SELECT id, NULL FROM inserted;

-- Propagate the host definition to tenants which do not already have a live
-- Employee ID definition. Revive an archived copy of the same host template
-- instead of letting the copy uniqueness index silently suppress propagation.
-- Existing tenant-specific formats are not overwritten. The tracking row keeps
-- the prior archived state so the down migration can restore it without
-- deleting an administrator's pre-existing definition.
WITH archived AS (
    SELECT n.id, n.tenant_id, n.deleted_at, n.deleted_by_user_id,
           n.last_modified_at, n.last_modified_by_user_id
    FROM core_system_numbers n
    JOIN core_system_numbers tmpl ON tmpl.id=n.source_template_id
    JOIN tenants t ON t.id=n.tenant_id AND t.is_deleted=false
    WHERE tmpl.tenant_id IS NULL AND tmpl.module_id=9
      AND lower(tmpl.key)='employee-id' AND tmpl.is_deleted=false
      AND n.tenant_id IS NOT NULL AND n.is_deleted=true
      AND NOT EXISTS (
          SELECT 1 FROM core_system_numbers live
          WHERE live.tenant_id=n.tenant_id AND live.module_id=9
            AND lower(live.key)='employee-id' AND live.is_deleted=false
      )
), revived AS (
    UPDATE core_system_numbers n
    SET is_deleted=false, deleted_at=NULL, deleted_by_user_id=NULL,
        last_modified_at=now(),
        last_modified_by_user_id=COALESCE(
            (SELECT u.id FROM users u
             WHERE u.tenant_id=n.tenant_id AND u.is_tenant_admin_user=true
               AND u.is_deleted=false AND u.is_active=true
             ORDER BY u.created_at,u.id LIMIT 1),
            (SELECT tmpl.created_by_user_id FROM core_system_numbers tmpl
             WHERE tmpl.id=n.source_template_id))
    FROM archived a
    WHERE n.id=a.id
    RETURNING n.id, n.tenant_id
), inserted AS (
    INSERT INTO core_system_numbers (
        tenant_id, source_template_id, module_id, item_name, key,
        prefix, suffix, format_pattern, padding, last_no, created_by_user_id
    )
    SELECT t.id, tmpl.id, tmpl.module_id, tmpl.item_name, tmpl.key,
           tmpl.prefix, tmpl.suffix, tmpl.format_pattern, tmpl.padding,
           tmpl.last_no,
           COALESCE(
               (SELECT u.id FROM users u
                WHERE u.tenant_id=t.id AND u.is_tenant_admin_user=true
                  AND u.is_deleted=false AND u.is_active=true
                ORDER BY u.created_at,u.id LIMIT 1),
               tmpl.created_by_user_id)
    FROM tenants t
    CROSS JOIN core_system_numbers tmpl
    WHERE tmpl.tenant_id IS NULL AND tmpl.module_id=9
      AND lower(tmpl.key)='employee-id' AND tmpl.is_deleted=false
      AND t.is_deleted=false
      AND NOT EXISTS (
          SELECT 1 FROM core_system_numbers existing
          WHERE existing.tenant_id=t.id AND existing.module_id=9
            AND lower(existing.key)='employee-id' AND existing.is_deleted=false
      )
      AND NOT EXISTS (SELECT 1 FROM revived r WHERE r.tenant_id=t.id)
      AND NOT EXISTS (
          SELECT 1 FROM core_system_numbers existing
          WHERE existing.tenant_id=t.id AND existing.source_template_id=tmpl.id
      )
    ON CONFLICT DO NOTHING
    RETURNING id, tenant_id
)
INSERT INTO hr_employee_numbering_migration (
    system_number_id, tenant_id, revived, deleted_at, deleted_by_user_id,
    last_modified_at, last_modified_by_user_id
)
SELECT id, tenant_id, false, NULL::timestamptz, NULL::uuid,
       NULL::timestamptz, NULL::uuid
FROM inserted
UNION ALL
SELECT r.id, r.tenant_id, true, a.deleted_at, a.deleted_by_user_id,
       a.last_modified_at, a.last_modified_by_user_id
FROM revived r
JOIN archived a ON a.id=r.id;

-- Counters are intentionally not created here. The first preview uses the
-- definition high-water mark; the first successful create initializes the
-- per-business counter inside the same transaction and then allocates atomically.
COMMIT;
