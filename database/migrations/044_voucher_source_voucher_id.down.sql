BEGIN;

DROP INDEX IF EXISTS ix_gl_payment_vouchers_source_voucher;
ALTER TABLE gl_payment_vouchers DROP CONSTRAINT IF EXISTS chk_gl_payment_vouchers_source_self;
ALTER TABLE gl_payment_vouchers
  DROP COLUMN IF EXISTS is_vat_withholding_paid,
  DROP COLUMN IF EXISTS is_withholding_paid,
  DROP COLUMN IF EXISTS source_voucher_id;

COMMIT;
