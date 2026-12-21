-- Multi-business (accounting unit) customer numbering.
-- Customer account numbers are unique per business instead of per tenant, so
-- two businesses under one tenant can each issue C-0001. The index keeps the
-- original name: existing grants, reports and tooling that reference
-- uq_customer_number continue to resolve.
-- Applicability: applies to a fresh database and to databases upgraded at any
-- point between 041 and 047. BEGIN/COMMIT keeps the whole file atomic.
BEGIN;

DROP INDEX IF EXISTS uq_customer_number;
CREATE UNIQUE INDEX uq_customer_number
    ON core_customers (tenant_id, accounting_unit_id, lower(btrim(account_number)));

COMMIT;
