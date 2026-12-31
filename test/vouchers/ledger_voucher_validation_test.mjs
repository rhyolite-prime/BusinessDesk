import assert from 'node:assert/strict'
import { demoVouchers } from '../../frontend/server/utils/ledger-voucher-demo.ts'
import { normalizeVoucherInput } from '../../frontend/server/utils/ledger-voucher-validation.ts'

const supplier = demoVouchers.find(
  voucher => voucher.type === 'supplier-payment' && voucher.status === 'Draft',
)
const employee = demoVouchers.find(
  voucher => voucher.type === 'employee-payment',
)
const receipt = demoVouchers.find(
  voucher => voucher.type === 'customer-receipt' && voucher.status === 'Draft',
)
assert.ok(supplier && employee && receipt)

const normalized = normalizeVoucherInput({
  ...supplier,
  withholdingTaxType: '  Works (5%)  ',
  taxType: 'Professional services',
})
assert.equal(normalized.withholdingTaxType, 'Works (5%)')
assert.equal(normalized.taxType, 'Professional services')

const employeeNormalized = normalizeVoucherInput({
  ...employee,
  withholdingTaxType: 'Professional services',
  taxType: 'withholding',
})
assert.equal(employeeNormalized.withholdingTaxType, 'Professional services')
assert.equal(employeeNormalized.taxType, 'withholding')

assert.throws(
  () => normalizeVoucherInput({ ...receipt, withholdingTaxType: 'Goods (3%)' }),
  /not valid for receipts/,
)
assert.throws(
  () => normalizeVoucherInput({ ...supplier, withholdingTaxType: 'x'.repeat(41) }),
  /at most 40 characters/,
)
assert.throws(
  () => normalizeVoucherInput({ ...supplier, withholdingTaxType: 'Other (Specify)' }),
  /requires|Specify/,
)

console.log('Ledger voucher withholding classification validation passed')
