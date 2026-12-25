import assert from 'node:assert/strict'
import {
  demoAccountingUnitIds,
  demoVouchers,
  filterDemoVouchers,
  getDemoVoucher,
  removeDemoVoucher,
  saveDemoVoucher,
  transitionDemoVoucher,
} from '../../frontend/server/utils/ledger-voucher-demo.ts'

const accra = demoAccountingUnitIds.accra
const kumasi = demoAccountingUnitIds.kumasi

assert.equal(demoVouchers.length, 6)
assert.ok(demoVouchers.every((voucher) => voucher.accountingUnitId))
assert.equal(filterDemoVouchers({}).total, 6)
assert.equal(filterDemoVouchers({ accountingUnitId: accra }).total, 4)
assert.equal(filterDemoVouchers({ accountingUnitId: kumasi }).total, 2)
assert.ok(
  filterDemoVouchers({ accountingUnitId: accra }).items.every(
    (voucher) => voucher.accountingUnitId === accra,
  ),
)

const draft = demoVouchers.find((voucher) => voucher.status === 'Draft')
assert.ok(draft)
try {
  const withoutUnit = { ...draft }
  delete withoutUnit.accountingUnitId
  assert.equal(saveDemoVoucher(withoutUnit, accra).accountingUnitId, accra, 'legacy updates inherit their scoped unit')
  assert.throws(
    () => saveDemoVoucher({ ...draft, accountingUnitId: kumasi }, accra),
    /cannot be changed/,
    'explicit cross-unit updates remain rejected',
  )
  saveDemoVoucher({ ...draft, withholdingTaxType: 'Goods (3%)' }, accra)
  assert.equal(
    getDemoVoucher(draft.id, accra)?.withholdingTaxType,
    'Goods (3%)',
    'demo save/load preserves the separate withholding classification',
  )
} finally {
  saveDemoVoucher(draft, accra)
}
assert.equal(getDemoVoucher(draft.id, kumasi), undefined)
assert.equal(getDemoVoucher(draft.id, accra.toUpperCase())?.id, draft.id)
assert.equal(removeDemoVoucher(draft.id, kumasi), false)

const pending = demoVouchers.find((voucher) => voucher.status === 'Pending approval')
assert.ok(pending)
assert.equal(transitionDemoVoucher(pending.id, 'approve', new Date().toISOString(), kumasi), undefined)
assert.equal(
  transitionDemoVoucher(pending.id, 'approve', new Date().toISOString(), accra)?.status,
  'Approved',
)

console.log('Demo voucher accounting-unit scope checks passed')
