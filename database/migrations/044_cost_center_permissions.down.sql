BEGIN;

ALTER TABLE core_cost_centers
    DROP CONSTRAINT IF EXISTS chk_core_cost_centers_allowed_user_ids;

ALTER TABLE core_cost_centers
    DROP COLUMN IF EXISTS allowed_user_ids;

COMMIT;
