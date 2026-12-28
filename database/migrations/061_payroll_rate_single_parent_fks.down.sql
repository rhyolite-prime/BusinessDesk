-- Restores the composite parent keys from the earlier 059 shape. Note that
-- Drogon regeneration then produces duplicate helper methods again.
BEGIN;

ALTER TABLE pay_employee_categories ADD CONSTRAINT pay_employee_categories_tenant_unit_id_key UNIQUE (tenant_id, accounting_unit_id, id);
ALTER TABLE pay_allowance_types ADD CONSTRAINT pay_allowance_types_tenant_unit_id_key UNIQUE (tenant_id, accounting_unit_id, id);
ALTER TABLE pay_deduction_types ADD CONSTRAINT pay_deduction_types_tenant_unit_id_key UNIQUE (tenant_id, accounting_unit_id, id);
ALTER TABLE pay_overtime_types ADD CONSTRAINT pay_overtime_types_tenant_unit_id_key UNIQUE (tenant_id, accounting_unit_id, id);
ALTER TABLE pay_bik_types ADD CONSTRAINT pay_bik_types_tenant_unit_id_key UNIQUE (tenant_id, accounting_unit_id, id);

DO $$
DECLARE r record; existing record;
BEGIN
  FOR r IN
    SELECT * FROM (VALUES
      ('pay_allowance_rates', 'allowance_type_id', 'pay_allowance_types', 'ON DELETE CASCADE'),
      ('pay_allowance_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL (employee_category_id)'),
      ('pay_deduction_rates', 'deduction_type_id', 'pay_deduction_types', 'ON DELETE CASCADE'),
      ('pay_deduction_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL (employee_category_id)'),
      ('pay_overtime_rates', 'overtime_type_id', 'pay_overtime_types', 'ON DELETE CASCADE'),
      ('pay_overtime_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL (employee_category_id)'),
      ('pay_bik_rates', 'bik_type_id', 'pay_bik_types', 'ON DELETE CASCADE'),
      ('pay_bik_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL (employee_category_id)'),
      ('pay_bik_rates', 'allowance_type_id', 'pay_allowance_types', 'ON DELETE SET NULL (allowance_type_id)')
    ) AS v(tbl, col, parent, action)
  LOOP
    -- drop the single-column key on this column, if present
    FOR existing IN
      SELECT c.conname
      FROM pg_constraint c
      JOIN pg_attribute a ON a.attrelid = c.conrelid AND a.attnum = c.conkey[1]
      WHERE c.conrelid = r.tbl::regclass AND c.contype = 'f'
        AND cardinality(c.conkey) = 1 AND a.attname = r.col
    LOOP
      EXECUTE format('ALTER TABLE %I DROP CONSTRAINT %I', r.tbl, existing.conname);
    END LOOP;
    EXECUTE format(
      'ALTER TABLE %I ADD FOREIGN KEY (tenant_id, accounting_unit_id, %I) REFERENCES %I (tenant_id, accounting_unit_id, id) %s',
      r.tbl, r.col, r.parent, r.action);
  END LOOP;
END $$;

COMMIT;
