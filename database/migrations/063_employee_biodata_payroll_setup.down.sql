-- Reverse 063_employee_biodata_payroll_setup.sql. Legacy integer status values
-- are restored from the archive; UUID statuses assigned after the forward
-- migration cannot be mapped back to an integer and become the legacy default 0.
BEGIN;

-- Drop the new reference constraints before changing the status column type.
ALTER TABLE hr_employee_biodata
    DROP CONSTRAINT IF EXISTS fk_hr_employee_department,
    DROP CONSTRAINT IF EXISTS fk_hr_employee_category,
    DROP CONSTRAINT IF EXISTS fk_hr_employee_salary_grade,
    DROP CONSTRAINT IF EXISTS fk_hr_employee_salary_notch,
    DROP CONSTRAINT IF EXISTS fk_hr_employee_rank,
    DROP CONSTRAINT IF EXISTS fk_hr_employee_status,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_department,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_category,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_salary_grade,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_salary_notch,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_rank;

ALTER TABLE hr_employee_biodata
    ALTER COLUMN status DROP DEFAULT,
    ALTER COLUMN status TYPE integer USING 0;
UPDATE hr_employee_biodata e
SET status = a.legacy_status
FROM hr_employee_status_archive a
WHERE a.employee_id = e.id;
ALTER TABLE hr_employee_biodata
    ALTER COLUMN status SET DEFAULT 0,
    ALTER COLUMN status SET NOT NULL,
    ADD CONSTRAINT hr_employee_biodata_status_check
        CHECK (status BETWEEN 0 AND 32767);

ALTER TABLE hr_employee_biodata
    ADD COLUMN tax_identification_no varchar(20) NOT NULL DEFAULT '',
    ADD COLUMN national_identification_no varchar(20) NOT NULL DEFAULT '',
    ADD COLUMN national_health_insurance_no varchar(20) NOT NULL DEFAULT '',
    ADD COLUMN driver_license_no varchar(20) NOT NULL DEFAULT '',
    ADD COLUMN driver_license_issue_date date,
    ADD COLUMN driver_license_expiry_date date,
    ADD COLUMN identity_type varchar(50) NOT NULL DEFAULT '',
    ADD COLUMN identity_no varchar(20) NOT NULL DEFAULT '';

ALTER TABLE hr_employee_biodata
    ADD CONSTRAINT hr_employee_biodata_driver_license_issue_date_check
        CHECK (driver_license_issue_date IS NULL OR
               driver_license_issue_date BETWEEN DATE '1900-01-01' AND DATE '2999-12-31'),
    ADD CONSTRAINT hr_employee_biodata_driver_license_expiry_date_check
        CHECK (driver_license_expiry_date IS NULL OR
               driver_license_expiry_date BETWEEN DATE '1900-01-01' AND DATE '2999-12-31'),
    ADD CONSTRAINT hr_employee_biodata_driver_license_chronology_check
        CHECK (driver_license_issue_date IS NULL OR
               driver_license_expiry_date IS NULL OR
               driver_license_expiry_date >= driver_license_issue_date);

DROP TABLE hr_employee_status_archive;

-- Restore archived snapshots revived by the forward migration. These rows were
-- not inserted by 063, so their prior state (and counters) is preserved.
UPDATE core_system_numbers n
SET is_deleted=true, deleted_at=m.deleted_at,
    deleted_by_user_id=m.deleted_by_user_id,
    last_modified_at=m.last_modified_at,
    last_modified_by_user_id=m.last_modified_by_user_id
FROM hr_employee_numbering_migration m
WHERE n.id=m.system_number_id AND m.revived;

-- Remove counters and numbering definitions owned by this migration only.
-- Pre-existing employee-id definitions and their counters are left untouched.
DELETE FROM core_unit_system_counters
WHERE system_number_id IN (
    SELECT system_number_id FROM hr_employee_numbering_migration
    WHERE NOT revived
);
DELETE FROM core_system_numbers
WHERE id IN (
    SELECT system_number_id FROM hr_employee_numbering_migration
    WHERE tenant_id IS NOT NULL AND NOT revived
);
DELETE FROM core_system_numbers
WHERE id IN (
    SELECT system_number_id FROM hr_employee_numbering_migration
    WHERE tenant_id IS NULL AND NOT revived
);
DROP TABLE hr_employee_numbering_migration;

COMMIT;
