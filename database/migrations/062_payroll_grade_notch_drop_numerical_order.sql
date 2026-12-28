-- Removes the numerical order field from salary grades and salary notches.
-- Grades now list by name; notches list in the order they were created. Both
-- indexes that used numerical_order are rebuilt on the remaining columns.
-- Applies after 059/060/061. The removed values are not kept; the down script
-- restores the column with 0 for every row.
BEGIN;

DROP INDEX IF EXISTS ix_pay_salary_grades_live;
DROP INDEX IF EXISTS ix_pay_salary_notches_grade;

ALTER TABLE pay_salary_grades DROP COLUMN IF EXISTS numerical_order;
ALTER TABLE pay_salary_notches DROP COLUMN IF EXISTS numerical_order;

CREATE INDEX ix_pay_salary_grades_live
    ON pay_salary_grades (tenant_id, accounting_unit_id, id) WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_notches_grade
    ON pay_salary_notches (tenant_id, accounting_unit_id, salary_grade_id, created_at, id) WHERE is_deleted = false;

COMMIT;
