-- Apply after 059/060. Databases migrated from the earlier composite-key
-- version of 059 get their payroll rate parent keys converted back to
-- single-column foreign keys. Drogon generates one helper per column of a
-- composite key, so these rows produced duplicate getTenant/getAccountingUnit
-- methods with different return types. Fresh databases already match this
-- shape; the script then changes nothing. Cross-business references are
-- rejected by PayrollService on write.
BEGIN;

-- 1. Drop composite (tenant_id, accounting_unit_id, x) parent keys on the rate tables.
DO $$
DECLARE r record;
BEGIN
  FOR r IN
    SELECT c.conname, c.conrelid::regclass::text AS tbl
    FROM pg_constraint c
    WHERE c.contype = 'f'
      AND c.conrelid::regclass::text IN ('pay_allowance_rates', 'pay_deduction_rates',
                                         'pay_overtime_rates', 'pay_bik_rates')
      AND cardinality(c.conkey) = 3
      AND c.confrelid::regclass::text IN ('pay_employee_categories', 'pay_allowance_types',
                                          'pay_deduction_types', 'pay_overtime_types',
                                          'pay_bik_types')
  LOOP
    EXECUTE format('ALTER TABLE %I DROP CONSTRAINT %I', r.tbl, r.conname);
  END LOOP;
END $$;

-- 2. Add the single-column parent keys when they are missing.
DO $$
DECLARE r record;
BEGIN
  FOR r IN
    SELECT * FROM (VALUES
      ('pay_allowance_rates', 'allowance_type_id', 'pay_allowance_types', 'ON DELETE CASCADE'),
      ('pay_allowance_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL'),
      ('pay_deduction_rates', 'deduction_type_id', 'pay_deduction_types', 'ON DELETE CASCADE'),
      ('pay_deduction_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL'),
      ('pay_overtime_rates', 'overtime_type_id', 'pay_overtime_types', 'ON DELETE CASCADE'),
      ('pay_overtime_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL'),
      ('pay_bik_rates', 'bik_type_id', 'pay_bik_types', 'ON DELETE CASCADE'),
      ('pay_bik_rates', 'employee_category_id', 'pay_employee_categories', 'ON DELETE SET NULL'),
      ('pay_bik_rates', 'allowance_type_id', 'pay_allowance_types', 'ON DELETE SET NULL')
    ) AS v(tbl, col, parent, action)
  LOOP
    IF NOT EXISTS (
      SELECT 1 FROM pg_constraint c
      JOIN pg_attribute a ON a.attrelid = c.conrelid AND a.attnum = c.conkey[1]
      WHERE c.conrelid = r.tbl::regclass AND c.contype = 'f'
        AND cardinality(c.conkey) = 1 AND a.attname = r.col
    ) THEN
      EXECUTE format('ALTER TABLE %I ADD FOREIGN KEY (%I) REFERENCES %I (id) %s',
                     r.tbl, r.col, r.parent, r.action);
    END IF;
  END LOOP;
END $$;

-- 3. Drop the (tenant_id, accounting_unit_id, id) keys added only for the composite parents.
DO $$
DECLARE r record;
BEGIN
  FOR r IN
    SELECT c.conname, c.conrelid::regclass::text AS tbl
    FROM pg_constraint c
    WHERE c.contype = 'u'
      AND c.conrelid::regclass::text IN ('pay_employee_categories', 'pay_allowance_types',
                                         'pay_deduction_types', 'pay_overtime_types',
                                         'pay_bik_types')
      AND cardinality(c.conkey) = 3
      AND (SELECT array_agg(a.attname::text ORDER BY a.attname)
           FROM pg_attribute a
           WHERE a.attrelid = c.conrelid AND a.attnum = ANY (c.conkey))
          = ARRAY['accounting_unit_id', 'id', 'tenant_id']
  LOOP
    EXECUTE format('ALTER TABLE %I DROP CONSTRAINT %I', r.tbl, r.conname);
  END LOOP;
END $$;

COMMIT;
