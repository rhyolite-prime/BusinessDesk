-- Allow employee biodata classification references to be left unassigned.
-- The UUID columns remain nullable and the tenant-scoped foreign keys are
-- retained; only the legacy required-classification checks are removed.
BEGIN;

ALTER TABLE hr_employee_biodata
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_department,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_category,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_salary_grade,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_salary_notch,
    DROP CONSTRAINT IF EXISTS hr_employee_biodata_required_rank;

COMMIT;
