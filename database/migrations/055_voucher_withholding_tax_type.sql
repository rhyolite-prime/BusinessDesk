BEGIN;

-- Classification for ordinary supplier/employee payment vouchers. This is
-- intentionally separate from tax_type, which identifies a withholding
-- component being settled by a withholding-payment voucher.
ALTER TABLE gl_payment_vouchers
  ADD COLUMN IF NOT EXISTS withholding_tax_type varchar(40);

COMMIT;
