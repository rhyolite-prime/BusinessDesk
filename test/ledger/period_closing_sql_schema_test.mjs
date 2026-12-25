// Guard PeriodClosingService SQL against the deployed schema (generated
// models): every table it soft-delete-filters must really have is_deleted,
// and the closing preview must reverse (not repeat) nominal balances.
// Regression test for POST /close-runs failing with
// `column "is_deleted" does not exist`: gl_bank_reconciliations (migration
// 001) has no soft-delete columns — rows are retired via status='voided' —
// so filtering it on is_deleted aborts the whole start transaction (503).
import assert from 'node:assert/strict'
import {readFileSync, readdirSync} from 'node:fs'

const read = (rel) => readFileSync(new URL(rel, import.meta.url), 'utf8')
let checks = 0
const check = (ok, label) => {
  assert.ok(ok, label)
  checks++
}

// Table -> columns from the generated Drogon models (the deployed schema).
const tableCols = new Map()
for (const file of readdirSync(new URL('../../models/', import.meta.url))) {
  if (!file.endsWith('.cc')) continue
  const cc = read(`../../models/${file}`)
  const table = cc.match(/tableName\s*=\s*"\\?"([a-z_][a-z0-9_]*)\\?"/)?.[1]
  if (!table) continue
  const cols = [...cc.matchAll(/Cols::_\w+\s*=\s*"\\?"([a-z_][a-z0-9_]*)\\?"/g)].map(
    (m) => m[1],
  )
  tableCols.set(table, cols)
}
check(tableCols.has('gl_bank_reconciliations'), 'bank reconciliation model found')
check(
  !tableCols.get('gl_bank_reconciliations').includes('is_deleted'),
  'gl_bank_reconciliations has no is_deleted column in the deployed schema',
)

const service = read('../../domain_services/gl/PeriodClosingService.cc')

// The bank-reconciliations completeness check must not filter on is_deleted;
// incomplete statuses are the filter (draft/pending/approved rows count,
// reconciled/voided do not).
const bankAt = service.indexOf('FROM gl_bank_reconciliations')
check(bankAt >= 0, 'bank reconciliations check exists')
const bankStmt = service.slice(bankAt, service.indexOf(';', bankAt))
check(
  !/is_deleted/.test(bankStmt),
  'bank reconciliations query does not reference is_deleted',
)
check(
  /status IN \('draft','pending_approval','approved'\)/.test(bankStmt),
  'bank reconciliations query still counts only incomplete statuses',
)

// Every qualified `<alias>.is_deleted` predicate must target a table whose
// model really has that column. Resolve aliases from FROM/JOIN clauses.
const keywords = new Set([
  'where', 'on', 'join', 'left', 'right', 'inner', 'outer', 'group',
  'order', 'limit', 'offset', 'having', 'union', 'values', 'set',
])
const aliasToTable = new Map()
for (const m of service.matchAll(
  /(?:FROM|JOIN)\s+([a-z_][a-z0-9_]*)(?:\s+(?:AS\s+)?([a-z][a-z0-9_]*))?/gi,
)) {
  const [, table, alias] = m
  const name = alias && !keywords.has(alias.toLowerCase()) ? alias : table
  aliasToTable.set(name, table)
}
const qualified = [...service.matchAll(/([a-z][a-z0-9_]*)\.is_deleted/g)].map(
  (m) => m[1],
)
check(qualified.length > 0, 'qualified is_deleted predicates found')
for (const alias of new Set(qualified)) {
  const table = aliasToTable.get(alias)
  check(Boolean(table), `alias ${alias} resolves to a table`)
  const cols = tableCols.get(table)
  check(Boolean(cols), `model exists for ${table}`)
  check(
    cols.includes('is_deleted'),
    `${table} (alias ${alias}) really has an is_deleted column`,
  )
}

// Closing preview lines are posted verbatim as the closing journal
// (PeriodCloseWizard shows them as the journal to be posted), so they must
// reverse each nominal balance: debit the credit balance, credit the debit
// balance. The old expense branch repeated the debit balance as a debit,
// which doubled expenses and made execute's carry-forward verification
// roll every transfer back.
check(
  service.includes(
    'greatest(cred-deb,0) AS debit,greatest(deb-cred,0) AS credit',
  ),
  'closing preview reverses debit/credit balances for all nominal accounts',
)
check(
  !/ELSE greatest\(deb-cred,0\) END AS debit/.test(service),
  'closing preview no longer repeats expense debit balances as debits',
)

// Displayed check details must not leak internal column names, and the
// closing-preview totals must be formatted with commas and 2 decimals
// (e.g. 'debits 207,200.00, credits 63,890.00'), not raw numeric text.
check(
  !service.includes('ra["accountName"].asString() + " ("'),
  'retained earnings detail does not append the source column name',
)
check(
  service.includes('std::string formatAmount('),
  'amount formatting helper exists for check details',
)
check(
  service.includes('formatAmount(preview[0]["total_debit"]') &&
    service.includes('formatAmount(preview[0]["total_credit"]'),
  'closing preview totals are formatted in the check detail',
)

// Drogon binds Json::Int as binary int4; a bare $15 into the smallint
// standard_account_type column is inferred as int2 by the server and
// rejected ('incorrect binary data format in bind parameter 15') on
// execute. The cast both widens the inferred type and narrows the value.
check(
  service.includes('($15::int)::smallint'),
  'closing journal line type is bound as ($15::int)::smallint',
)
check(
  !service.includes('$11::date,$15,'),
  'closing journal line type is not bound bare into the smallint column',
)

console.log(`${checks} period closing SQL schema checks passed`)
