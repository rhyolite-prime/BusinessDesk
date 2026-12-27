BEGIN;

DELETE FROM core_unit_system_counters
WHERE system_number_id IN (
    SELECT id FROM core_system_numbers
    WHERE module_id = 1 AND lower(key) = 'petty-cash-batch-id'
);

DELETE FROM core_system_numbers
WHERE tenant_id IS NOT NULL
  AND module_id = 1
  AND lower(key) = 'petty-cash-batch-id';

DELETE FROM core_system_numbers
WHERE tenant_id IS NULL
  AND module_id = 1
  AND lower(key) = 'petty-cash-batch-id';

COMMIT;
