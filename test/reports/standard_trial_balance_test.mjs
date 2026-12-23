// Standard Trial Balance builder (features/reports/standard-trial-balance.ts):
// sub-type I from report-templates/type-2.pdf, II from type-1.pdf, III from type-3.pdf.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'

const transpile = (file) =>
  ts.transpileModule(fs.readFileSync(file, 'utf8'), {
    compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022 },
  }).outputText
const dataUrl = (js) => `data:text/javascript;base64,${Buffer.from(js).toString('base64')}`
const rewrite = (js, map) => {
  let out = js
  for (const [spec, url] of Object.entries(map))
    out = out.split(`'${spec}'`).join(JSON.stringify(url)).split(`"${spec}"`).join(JSON.stringify(url))
  return out
}
const helperUrl = dataUrl(transpile('frontend/app/features/reports/report-timestamp.ts'))
const financialUrl = dataUrl(
  rewrite(transpile('frontend/app/features/reports/financial-reports.ts'), { './report-timestamp': helperUrl }),
)
const builderJs = rewrite(transpile('frontend/app/features/reports/standard-trial-balance.ts'), {
  './report-timestamp': helperUrl,
  './financial-reports': financialUrl,
})
const { buildStandardTrialBalance } = await import(dataUrl(builderJs))

const accounts = [
  { id: 'cash', number: '1001', name: 'Cash', type: 0 },
  { id: 'bank', number: '1002', name: 'Bank', type: 0 },
  { id: 'petty', number: '1003', name: 'Petty Cash', type: 0 },
  { id: 'payable', number: '2001', name: 'Accounts Payable', type: 1 },
  { id: 'equity', number: '3001', name: 'Equity', type: 2 },
  { id: 'sales', number: '4001', name: 'Sales', type: 3 },
  { id: 'expense', number: '5001', name: 'Expenses', type: 4 },
]
let index = 0
const lines = []
function pair(date, debit, credit, amount, opening = false, tagged = false) {
  const batchId = String(++index)
  for (const [accountId, dr, cr] of [[debit, amount, '0'], [credit, '0', amount]])
    lines.push({
      id: String(++index), batchId, batchNumber: 'JV-' + batchId, date, batchDate: date,
      accountId, accountName: accountId, type: accounts.find((a) => a.id === accountId).type,
      description: 'Test posting', reference: 'ref', source: 'general_journal',
      costCenterId: tagged ? 'center-a' : null, costCenter: tagged ? 'Operations' : null, currency: 'GHS', rate: '1',
      debit: dr, credit: cr, transactionDebit: dr, transactionCredit: cr, opening,
    })
}
pair('2025-12-31', 'cash', 'equity', '100', true) // opening balances before the period
pair('2026-01-10', 'cash', 'sales', '50', false, true)
pair('2026-01-15', 'expense', 'cash', '20')
pair('2026-01-20', 'payable', 'bank', '30') // AP payment: payable Dr, bank Cr
// Fixture lines are the already G/L-filtered snapshot the database returns;
// transaction-source filtering itself is covered by the PostgreSQL service test.
const snapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2026-02-01T10:00:00Z', through: '2026-01-31', accounts, lines, budgets: [],
}
const base = { startDate: '2026-01-01', endDate: '2026-01-31' }
const build = (subtype, extra = {}) => buildStandardTrialBalance(snapshot, { ...base, subtype, ...extra })
const rowsOf = (result) => result.report.sections.flatMap((s) => s.rows)
const byNumber = (result, number) => rowsOf(result).find((r) => r[0] === number)

let checks = 0
const check = (condition, label) => { assert.ok(condition, label); checks++ }

// Sub-type I (type-2.pdf): closing Debit/Credit, non-zero ending balances only.
const one = build('I')
check(one.report.id === 'standard-trial-balance-i', 'I id')
check(one.report.title === 'STANDARD TRIAL BALANCE — CLOSING BALANCES ONLY', 'I descriptive title')
check(one.report.columns.map((c) => c.title).join('|') === 'General Ledger #||Debit|Credit', 'I columns')
check(byNumber(one, '1001').join('|') === '1001|Cash|130.00|0.00', 'I cash closing debit')
check(byNumber(one, '1002').join('|') === '1002|Bank|0.00|30.00', 'I bank closing credit')
check(byNumber(one, '2001').join('|') === '2001|Accounts Payable|30.00|0.00', 'I payable closing debit')
check(byNumber(one, '1003') === undefined, 'I excludes zero-balance accounts')
const grand1 = one.report.sections.at(-1)
check(grand1.title === 'Grand total' && grand1.rows[0].join('|') === '|GRAND TOTAL|180.00|180.00', 'I grand total balances')
check(one.report.subtitle.includes('Trial Balance for the Period 01-Jan-2026 to 31-Jan-2026 (Unclosed Period)'), 'I subtitle period + state')
check(!one.warnings.some((w) => w.includes('does not balance')), 'I balanced: no warning')

// Sub-type II (type-1.pdf): Beginning | Transactions Dr/Cr | Ending, transacting accounts only.
const two = build('II')
check(two.report.title === 'STANDARD TRIAL BALANCE — ACTIVITY DETAIL — ACCOUNTS WITH TRANSACTIONS', 'II descriptive title')
check(two.report.landscape === true, 'II landscape')
check(byNumber(two, '1001').join('|') === '1001|Cash|100.00|50.00|20.00|130.00', 'II cash movement')
check(byNumber(two, '1002').join('|') === '1002|Bank|0.00|0.00|30.00|(30.00)', 'II bank credit ending in parentheses')
check(byNumber(two, '3001') === undefined, 'II excludes accounts without period transactions')
check(byNumber(two, '1003') === undefined, 'II excludes zero accounts')
const grand2 = two.report.sections.at(-1).rows[0]
check(grand2.join('|') === '|GRAND TOTAL|100.00|||100.00', 'II grand total under Beginning/Ending only')

// Sub-type III (type-3.pdf): same columns, full chart including zero rows.
const three = build('III')
check(three.report.title === 'STANDARD TRIAL BALANCE — FULL ACCOUNT LISTING — ALL ACCOUNTS', 'III descriptive title')
check(byNumber(three, '1003').join('|') === '1003|Petty Cash|0.00|0.00|0.00|0.00', 'III includes zero accounts')
check(byNumber(three, '3001').join('|') === '3001|Equity|(100.00)|0.00|0.00|(100.00)', 'III equity beginning credit')
check(three.report.sections.at(-1).rows[0].join('|') === '|GRAND TOTAL|0.00|||0.00', 'III grand total nets to zero')
check(!three.warnings.some((w) => w.includes('does not balance')), 'III balanced: no warning')

// No ledger-type warning when only the (database-applied) G/L scope is in play.
check(!build('I', { ledgerFilters: { revalue: false, ar: false, ap: false } }).warnings.some((w) => w.includes('not applied yet')), 'no not-applied warning for G/L scope')

// Scope dropdown filters on top of the sub-type base rows.
check(rowsOf(build('III', { scope: 'with-transactions' })).filter((r) => r[0]).length === 5, 'III + with-transactions = II set')
check(rowsOf(build('III', { scope: 'without-transactions' })).filter((r) => r[0] && r[0] !== 'GRAND TOTAL').length === 2, 'III + without-transactions')
check(byNumber(build('III', { scope: 'without-transactions' }), '3001') !== undefined, 'without-transactions keeps opening-only equity')

// Account no. filter, closed-period qualifier, ledger-filter warning, column parity.
const single = build('I', { accountId: 'cash' })
check(rowsOf(single).filter((r) => r[0] === '1001').length === 1, 'account filter single row')
check(single.warnings.some((w) => w.includes('does not balance')), 'account filter warns unbalanced scope')
check(build('I', { periodState: 'Closed Period' }).report.subtitle.includes('(Closed Period)'), 'closed period qualifier')
check(build('I', { ledgerFilters: { revalue: true, ar: false, ap: false } }).warnings.some((w) => w.includes('not applied yet')), 'revalue warning')
for (const subtype of ['I', 'II', 'III'])
  for (const section of build(subtype).report.sections)
    for (const row of section.rows)
      check(row.length === build(subtype).report.columns.length, `${subtype} export column parity`)
// Cost-center (OU) filter: only the tagged cash/sales pair counts.
const centered = build('I', { costCenterId: 'center-a', costCenterName: 'Operations' })
check(byNumber(centered, '1001').join('|') === '1001|Cash|50.00|0.00', 'center filter cash ending')
check(byNumber(centered, '4001').join('|') === '4001|Sales|0.00|50.00', 'center filter sales ending')
check(byNumber(centered, '5001') === undefined, 'center filter excludes untagged expense')
check(centered.report.subtitle.includes('Cost center: Operations'), 'center filter subtitle')
check(centered.warnings.some((w) => w.includes('Cost-center-filtered trial balance')), 'center filter warning')
const unassigned = build('III', { costCenterId: 'unassigned' })
check(byNumber(unassigned, '3001').join('|') === '3001|Equity|(100.00)|0.00|0.00|(100.00)', 'unassigned keeps opening-only equity')
check(byNumber(unassigned, '4001').join('|') === '4001|Sales|0.00|0.00|0.00|0.00', 'unassigned excludes tagged sales activity')

check(build('III', { accountId: 'petty' }).warnings.some((w) => w.includes('No posted ledger lines')), 'posted-only basis warning when nothing posted in scope')

assert.throws(() => build('I', { startDate: '2026-02-01' }), /Start date must be on or before/)
checks++
assert.throws(() => build('I', { endDate: '2026-02-28' }), /within the loaded snapshot/)
checks++

// Regression: after a currency rate is updated to fewer decimal places, a
// revalued amount can arrive with more than 6 fractional digits (or in
// exponent form). Report generation must round it half-up to micros instead
// of failing with "Invalid ledger decimal in report snapshot".
const revaluedLine = (amount) => ({
  id: 'revalued', batchId: 'revalued-batch', batchNumber: 'JV-R', date: '2026-01-12', batchDate: '2026-01-12',
  accountId: 'cash', accountName: 'Cash', type: 0, description: 'Rate update', reference: 'REF-R',
  source: 'general_journal', costCenterId: null, costCenter: null, currency: 'USD', rate: '12.5',
  debit: amount, credit: '0', transactionDebit: amount, transactionCredit: '0', opening: false,
})
const revalueSnapshot = { ...snapshot, lines: [revaluedLine('125.1234567')] }
const revalued = buildStandardTrialBalance(revalueSnapshot, { ...base, subtype: 'I', ledgerFilters: { revalue: true, ar: false, ap: false } })
check(byNumber(revalued, '1001').join('|') === '1001|Cash|125.12|0.00', 'revalue long-decimal rounds half-up to micros')
const exponentSnapshot = { ...snapshot, lines: [revaluedLine('1.251234567E+2')] }
check(byNumber(buildStandardTrialBalance(exponentSnapshot, { ...base, subtype: 'I', ledgerFilters: { revalue: true, ar: false, ap: false } }), '1001').join('|') === '1001|Cash|125.12|0.00', 'revalue exponent-form amount rounds half-up')
assert.throws(
  () => buildStandardTrialBalance({ ...snapshot, lines: [revaluedLine('not-a-decimal')] }, { ...base, subtype: 'I' }),
  /Invalid ledger decimal in report snapshot/,
)
checks++

console.log(`${checks} standard trial balance checks passed`)
