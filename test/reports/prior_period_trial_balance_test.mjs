// Prior Period Trial Balance builder
// (features/reports/prior-period-trial-balance.ts), built to
// report-templates/prior-period.pdf.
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
const standardUrl = dataUrl(
  rewrite(transpile('frontend/app/features/reports/standard-trial-balance.ts'), {
    './report-timestamp': helperUrl,
    './financial-reports': financialUrl,
  }),
)
const builderJs = rewrite(transpile('frontend/app/features/reports/prior-period-trial-balance.ts'), {
  './report-timestamp': helperUrl,
  './financial-reports': financialUrl,
  './standard-trial-balance': standardUrl,
})
const { buildPriorPeriodTrialBalance } = await import(dataUrl(builderJs))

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
function pair(date, debit, credit, amount, opening = false, tagged = false, source = 'general_journal') {
  const batchId = String(++index)
  for (const [accountId, dr, cr] of [[debit, amount, '0'], [credit, '0', amount]])
    lines.push({
      id: String(++index), batchId, batchNumber: 'JV-' + batchId, date, batchDate: date,
      accountId, accountName: accountId, type: accounts.find((a) => a.id === accountId).type,
      description: 'Test posting', reference: 'ref', source,
      costCenterId: tagged ? 'center-a' : null, costCenter: tagged ? 'Operations' : null, currency: 'GHS', rate: '1',
      debit: dr, credit: cr, transactionDebit: dr, transactionCredit: cr, opening,
    })
}
pair('2021-11-15', 'cash', 'equity', '100', true) // carried into the selected period
pair('2021-12-10', 'cash', 'sales', '50', false, true)
pair('2021-12-15', 'expense', 'cash', '20')
pair('2021-12-20', 'payable', 'bank', '30')
pair('2021-12-12', 'cash', 'sales', '1000', false, false, 'supplier_payment') // non-G/L source: excluded by default
pair('2022-01-05', 'cash', 'sales', '999') // after the selected period: ignored
const snapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2022-02-01T10:00:00Z', through: '2022-01-31', accounts, lines, budgets: [],
}
const period = { beginDate: '2021-12-01', endDate: '2021-12-31' }
const build = (extra = {}, data = snapshot) => buildPriorPeriodTrialBalance(data, { ...period, ...extra })
const rowsOf = (result) => result.report.sections.flatMap((s) => s.rows)
const byNumber = (result, number) => rowsOf(result).find((r) => r[0] === number)

let checks = 0
const check = (condition, label) => { assert.ok(condition, label); checks++ }

// Sample shape: an empty report still has the ending-date title, the
// Debit/Credit columns and a single (blank-amount) Grand Total row.
const empty = buildPriorPeriodTrialBalance(
  { ...snapshot, companyName: 'SISCO-DEMO-Unlicensed', through: '2021-12-31', lines: [] },
  period,
)
check(empty.report.id === 'prior-period-trial-balance', 'prior period id')
check(empty.report.title === 'PRIOR PERIOD TRIAL BALANCE', 'prior period title')
check(empty.report.subtitle.includes('Trial Balance for the Period Ending: 31-Dec-2021 (Closed Period)'), 'sample subtitle')
check(empty.report.columns.map((c) => c.title).join('|') === 'General Ledger #||Debit|Credit', 'sample columns')
check(empty.report.landscape === false, 'prior period is portrait')
check(empty.report.sections.length === 1, 'empty sample has one section')
check(empty.report.sections[0].rows[0].join('|') === '|GRAND TOTAL||', 'empty sample grand total amounts are blank')

// Closing balances as of the selected period end (post-period line ignored).
const result = build()
check(byNumber(result, '1001').join('|') === '1001|Cash|130.00|0.00', 'cash closing debit at period end')
check(byNumber(result, '1002').join('|') === '1002|Bank|0.00|30.00', 'bank closing credit at period end')
check(byNumber(result, '3001').join('|') === '3001|Equity|0.00|100.00', 'carried-forward equity closing credit')
check(byNumber(result, '1003') === undefined, 'zero-balance account excluded')
const grand = result.report.sections.at(-1)
check(grand.title === 'Grand total' && grand.rows[0].join('|') === '|GRAND TOTAL|180.00|180.00', 'grand total balances')
check(!result.warnings.some((w) => w.includes('does not balance')), 'balanced: no warning')
check(!result.report.subtitle.includes('01-Dec-2021 to'), 'subtitle uses ending date only, not a range')
check(byNumber(build({ gl: false }), '1001').join('|') === '1001|Cash|1,130.00|0.00', 'G/L cleared includes all posted sources')

// "Accounts without transactions": non-zero closing balances carried through
// the selected period with no posted activity dated inside that period.
const inactive = build({ withoutTransactions: true })
check(byNumber(inactive, '3001')?.join('|') === '3001|Equity|0.00|100.00', 'without-transactions keeps inactive equity')
check(byNumber(inactive, '1001') === undefined, 'without-transactions excludes active cash')
check(rowsOf(inactive).filter((r) => r[0]).length === 2, 'without-transactions rows + grand total only')
check(inactive.report.sections.at(-1).rows[0].join('|') === '|GRAND TOTAL|0.00|100.00', 'without-transactions grand total')
check(inactive.report.subtitle.includes('Accounts without transactions'), 'without-transactions subtitle')

// Closed-period heading, account filter and cost-center filter.
check(build().report.subtitle.includes('(Closed Period)'), 'prior period always marked closed')
check(!build().report.subtitle.includes('(Unclosed Period)'), 'prior period never marked unclosed')
const single = build({ accountId: 'cash', accountLabel: '1001 · Cash' })
check(rowsOf(single).filter((r) => r[0] === '1001').length === 1, 'account filter single row')
check(single.report.subtitle.includes('Account: 1001 · Cash'), 'account filter subtitle')
check(single.warnings.some((w) => w.includes('does not balance')), 'account filter warns unbalanced scope')
const centered = build({ costCenterId: 'center-a', costCenterName: 'Operations' })
check(byNumber(centered, '1001').join('|') === '1001|Cash|50.00|0.00', 'center filter cash ending')
check(byNumber(centered, '4001').join('|') === '4001|Sales|0.00|50.00', 'center filter sales ending')
check(byNumber(centered, '5001') === undefined, 'center filter excludes untagged expense')
check(centered.report.subtitle.includes('Cost center: Operations'), 'center filter subtitle')

for (const built of [result, inactive, single, centered, empty])
  for (const section of built.report.sections)
    for (const row of section.rows)
      check(row.length === built.report.columns.length, 'export column parity')

assert.throws(() => build({ beginDate: '2022-01-01' }), /Start date must be on or before/)
checks++

console.log(`${checks} prior period trial balance checks passed`)
