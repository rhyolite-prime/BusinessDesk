BEGIN;

ALTER TABLE gl_payment_vouchers
  DROP COLUMN IF EXISTS withholding_tax_type;

COMMIT;
