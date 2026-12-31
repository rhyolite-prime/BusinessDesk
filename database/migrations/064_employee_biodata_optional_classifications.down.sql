-- Restore the required-classification contract from migration 063. Existing
-- rows with unassigned references are retained; NOT VALID enforces the rule on
-- new or changed rows when rolling back to the previous contract.
BEGIN;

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

COMMIT;
