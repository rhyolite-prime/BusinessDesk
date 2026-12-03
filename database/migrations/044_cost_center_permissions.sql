BEGIN;

ALTER TABLE core_cost_centers
    ADD COLUMN IF NOT EXISTS allowed_user_ids jsonb NOT NULL DEFAULT '[]'::jsonb;

ALTER TABLE core_cost_centers
    DROP CONSTRAINT IF EXISTS chk_core_cost_centers_allowed_user_ids,
    ADD CONSTRAINT chk_core_cost_centers_allowed_user_ids CHECK (jsonb_typeof(allowed_user_ids) = 'array');

COMMIT;
