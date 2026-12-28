-- Rollback for 062: restores numerical_order on salary grades and notches.
-- Every existing row gets 0, so the original ordering is not recovered.
BEGIN;

DROP INDEX IF EXISTS ix_pay_salary_grades_live;
DROP INDEX IF EXISTS ix_pay_salary_notches_grade;

ALTER TABLE pay_salary_grades ADD COLUMN IF NOT EXISTS numerical_order integer NOT NULL DEFAULT 0;
ALTER TABLE pay_salary_notches ADD COLUMN IF NOT EXISTS numerical_order integer NOT NULL DEFAULT 0;

CREATE INDEX ix_pay_salary_grades_live
    ON pay_salary_grades (tenant_id, accounting_unit_id, numerical_order, id) WHERE is_deleted = false;
CREATE INDEX ix_pay_salary_notches_grade
    ON pay_salary_notches (tenant_id, accounting_unit_id, salary_grade_id, numerical_order) WHERE is_deleted = false;

COMMIT;
