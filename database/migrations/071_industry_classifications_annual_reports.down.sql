-- Rollback for migration 071. Only run against a disposable development
-- database: dropping these tables discards host annual-report templates and any
-- tenant custom templates, and unlinks every business from its classification.

BEGIN;

DROP TRIGGER IF EXISTS trg_core_accounting_units_default_industry_classification ON core_accounting_units;
DROP FUNCTION IF EXISTS core_accounting_units_default_industry_classification();
DROP INDEX IF EXISTS ix_core_accounting_units_industry_classification;
ALTER TABLE core_accounting_units DROP COLUMN IF EXISTS industry_classification_id;

DELETE FROM core_tenant_reset_registry WHERE table_name = 'tenant_annual_report_templates';

DROP TABLE IF EXISTS tenant_annual_report_templates;
DROP TABLE IF EXISTS host_annual_report_templates;
DROP TABLE IF EXISTS core_industry_classifications;

COMMIT;
