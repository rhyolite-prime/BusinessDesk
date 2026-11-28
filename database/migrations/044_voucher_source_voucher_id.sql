BEGIN;

ALTER TABLE gl_payment_vouchers
  ADD COLUMN IF NOT EXISTS source_voucher_id uuid REFERENCES gl_payment_vouchers(id),
  ADD COLUMN IF NOT EXISTS is_withholding_paid boolean NOT NULL DEFAULT false,
  ADD COLUMN IF NOT EXISTS is_vat_withholding_paid boolean NOT NULL DEFAULT false;

ALTER TABLE gl_payment_vouchers
  DROP CONSTRAINT IF EXISTS chk_gl_payment_vouchers_source_self;
ALTER TABLE gl_payment_vouchers
  ADD CONSTRAINT chk_gl_payment_vouchers_source_self
  CHECK (source_voucher_id IS NULL OR source_voucher_id <> id);

CREATE INDEX IF NOT EXISTS ix_gl_payment_vouchers_source_voucher
  ON gl_payment_vouchers (tenant_id, source_voucher_id)
  WHERE source_voucher_id IS NOT NULL AND is_deleted = false;

COMMIT;
