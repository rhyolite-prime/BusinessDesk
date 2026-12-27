BEGIN;

CREATE TABLE core_departments (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    accounting_unit_id uuid NOT NULL,
    parent_id uuid,
    name varchar(160) NOT NULL CHECK (btrim(name) <> ''),
    allowed_user_ids jsonb NOT NULL DEFAULT '[]'::jsonb,
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid NOT NULL REFERENCES users(id),
    last_modified_at timestamptz,
    last_modified_by_user_id uuid REFERENCES users(id),
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid REFERENCES users(id),
    UNIQUE (tenant_id, id),
    CHECK (parent_id IS NULL OR parent_id <> id),
    CONSTRAINT chk_core_departments_allowed_user_ids CHECK (jsonb_typeof(allowed_user_ids) = 'array'),
    CONSTRAINT fk_core_departments_accounting_unit FOREIGN KEY (tenant_id, accounting_unit_id) REFERENCES core_accounting_units (tenant_id, id),
    FOREIGN KEY (tenant_id, parent_id) REFERENCES core_departments(tenant_id, id)
);

CREATE UNIQUE INDEX uq_departments_live_sibling_name
    ON core_departments (tenant_id, accounting_unit_id, parent_id, lower(name))
    NULLS NOT DISTINCT
    WHERE is_deleted = false;

CREATE INDEX ix_departments_live_parent
    ON core_departments (tenant_id, parent_id)
    WHERE is_deleted = false;

CREATE INDEX ix_core_departments_unit_scope
    ON core_departments (tenant_id, accounting_unit_id, id)
    WHERE is_deleted = false;

COMMIT;
