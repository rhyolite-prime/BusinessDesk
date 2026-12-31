import assert from 'node:assert/strict'
import fs from 'node:fs'

// Phase 2 — multi-business schema promotion. Pure text checks (no database
// required): migrations must exist, be atomic, and the services must actually
// consume the new per-business structures the way the plan requires.

const numbering = fs.readFileSync('database/migrations/048_multi_business_system_numbers.sql', 'utf8')
const customers = fs.readFileSync('database/migrations/049_multi_business_customer_numbers.sql', 'utf8')
const history = fs.readFileSync('database/migrations/050_multi_business_reconciliation_history.sql', 'utf8')

for (const [name, sql] of [['048', numbering], ['049', customers], ['050', history]]) {
  // BEGIN must be the first statement (leading -- comments are fine).
  const firstStatement = sql
    .split('\n')
    .filter(line => line.trim() !== '' && !line.trim().startsWith('--'))[0]
  assert.equal(firstStatement, 'BEGIN;', `${name} migration must open a transaction first`)
  assert.match(sql, /\nCOMMIT;\s*$/, `${name} migration must close its transaction`)
}
console.log('3 multi-business migrations are transactional (BEGIN/COMMIT)')

// 048 — per-business document numbering.
assert.match(numbering, /CREATE TABLE IF NOT EXISTS core_unit_system_counters/)
assert.match(
  numbering,
  /UNIQUE \(tenant_id, accounting_unit_id, system_number_id\)/,
  'counters must be unique per (tenant, business, definition)',
)
assert.match(
  numbering,
  /FOREIGN KEY \(tenant_id, accounting_unit_id\)\s*\n?\s*REFERENCES core_accounting_units \(tenant_id, id\)/,
  'counter rows must belong to an existing unit of the same tenant',
)
assert.match(numbering, /FOREIGN KEY \(system_number_id\) REFERENCES core_system_numbers \(id\)/)
assert.match(numbering, /last_no integer NOT NULL DEFAULT 0 CHECK \(last_no >= 0 AND last_no <= 2147483647\)/)
// Backfill seeds exactly the keys that allocate from counters.
for (const key of ['journal-batch-id', 'gl-voucher-batch-id', 'gl-receipt-voucher-id']) {
  assert.ok(numbering.includes(`'${key}'`), `backfill must seed ${key}`)
}
assert.match(
  numbering,
  /JOIN core_accounting_units u ON u\.tenant_id = n\.tenant_id/,
  'backfill must attach every counter to an existing business',
)
assert.match(numbering, /ON CONFLICT \(tenant_id, accounting_unit_id, system_number_id\) DO NOTHING/)
// Counters survive tenant maintenance: per-business reset decides their fate.
assert.ok(
  !numbering.includes('INSERT INTO core_tenant_reset_registry'),
  'unit counters must not be registered for blind tenant-level reset',
)
console.log('048 unit counter table, backfill and reset-registry policy checks passed')

// 049 — customer numbers relax to one sequence per business.
assert.match(customers, /DROP INDEX IF EXISTS uq_customer_number/)
assert.match(
  customers,
  /CREATE UNIQUE INDEX uq_customer_number\s*\n?\s*ON core_customers \(tenant_id, accounting_unit_id, lower\(btrim\(account_number\)\)\)/,
  'customer numbers must be unique per business, not per tenant',
)
console.log('049 per-business customer number uniqueness checks passed')

// 050 — reconciliation history is stamped with the business it ran under.
assert.match(history, /ADD COLUMN IF NOT EXISTS accounting_unit_id uuid/)
assert.ok(!/accounting_unit_id uuid REFERENCES/.test(history), 'history is immutable audit data: no FK')
assert.ok(
  !/FOREIGN KEY\s*\(\s*accounting_unit_id\s*\)/i.test(history),
  'history is immutable audit data: no FK on the stamp',
)
assert.match(
  history,
  /result -> 'metadata' ->> 'accountingUnitId'/,
  'legacy rows must be backfilled from stored payloads when present',
)
assert.match(
  history,
  /ix_gl_reconciliation_history_business/,
  'list-by-business needs its own index',
)
console.log('050 history business stamp, backfill and index checks passed')

// Service consumers.
const journal = fs.readFileSync('domain_services/gl/JournalService.cc', 'utf8')
const voucher = fs.readFileSync('domain_services/gl/SupplierVoucherService.cc', 'utf8')
const numbers = fs.readFileSync('domain_services/shared/SystemNumberService.cc', 'utf8')
const numbersH = fs.readFileSync('domain_services/shared/SystemNumberService.h', 'utf8')
const historyService = fs.readFileSync('domain_services/reconciliation/ReconciliationHistoryService.cc', 'utf8')
const controller = fs.readFileSync('controllers/ReconciliationController.cc', 'utf8')

// SystemNumberService owns the counter lifecycle.
assert.match(numbersH, /seedUnitCounter/)
assert.match(numbersH, /reserveUnitNumber/)
assert.match(numbersH, /peekUnitNumber/)
assert.match(numbers, /INSERT INTO core_unit_system_counters/)
assert.match(numbers, /UPDATE core_unit_system_counters SET last_no=last_no\+1/)
assert.match(numbers, /AND last_no<2147483647/, 'reservation must fail cleanly when exhausted')
assert.match(numbers, /GREATEST\(last_no,\$2::int\)/, 'admin high-water mark stays meaningful')
console.log('SystemNumberService counter helpers checks passed')

// Journal batches: preview peeks, create seeds + locks the unit counter and
// scopes the collision check to the same business.
assert.match(journal, /peekUnitNumber\(db\.get\(\)/, 'next-number previews the business counter')
assert.match(journal, /seedUnitCounter\(db\.get\(\)/, 'create seeds the business counter')
assert.match(
  journal,
  /SELECT last_no FROM core_unit_system_counters WHERE tenant_id=\$1 AND accounting_unit_id=\$2 AND system_number_id=\$3 FOR UPDATE/,
  'create must hold the business counter row while allocating',
)
assert.match(
  journal,
  /FROM gl_journal_batches WHERE tenant_id=\$1 AND accounting_unit_id=\$2 AND batch_number=\$3/,
  'collision check must be scoped to one business',
)
assert.match(
  journal,
  /UPDATE core_unit_system_counters SET last_no=GREATEST\(last_no,\$4::int\)/,
  'create commits the business counter',
)
console.log('JournalService per-business numbering checks passed')

// Supplier payment and customer receipt vouchers reserve through the helper.
assert.equal(
  (voucher.match(/SystemNumberService::reserveUnitNumber/g) || []).length,
  2,
  'both voucher types must reserve from the business counter',
)
assert.ok(
  !/core_system_numbers[\s\S]{0,200}last_no=last_no\+1/.test(voucher),
  'voucher creation must no longer increment the tenant-wide counter',
)
console.log('SupplierVoucherService per-business numbering checks passed')

// Reconciliation history: stamped on save (guarded), filtered on list.
assert.match(historyService, /unit_guard::activeUnitOwned\(db, identity\.tenantId,\s*unitId, identity\.userId\)/)
assert.match(historyService, /NULLIF\(\$7::text,''\)::uuid/, 'save stamps the business column')
assert.match(historyService, /accounting_unit_id = NULLIF\(\$3::text,''\)::uuid/, 'list filters by business')
assert.match(historyService, /OR accounting_unit_id IS NULL/, 'legacy rows stay visible in every view')
assert.match(controller, /ReconciliationHistoryService::save\(identity, \(\*body\)\["name"\]\.asString\(\), \(\*body\)\["result"\], unitId\)/)
assert.match(controller, /ReconciliationHistoryService::list\(identity, pageNo, pageSize, req->getParameter\("accountingUnitId"\)\)/)
console.log('Reconciliation history stamping and filtering checks passed')

console.log('multi-business unit numbering sql checks passed')
