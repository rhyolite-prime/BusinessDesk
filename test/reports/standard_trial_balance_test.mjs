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
// Posted totals as the report service returns them. The database applies the
// G/L, account and cost-center filters (covered by service_pg_test.cc), so a
// filtered report gets only the matching postings.
const postings = []
function pair(date, debit, credit, amount, tagged = false) {
  for (const [accountId, dr, cr] of [[debit, amount, '0'], [credit, '0', amount]])
    postings.push({ accountId, type: accounts.find((a) => a.id === accountId).type, date, debit: dr, credit: cr, tagged })
}
const totals = ({ accountId, costCenterId } = {}) =>
  postings
    .filter((p) => (!accountId || p.accountId === accountId) && (!costCenterId || (costCenterId === 'unassigned') === !p.tagged))
    .map(({ tagged, ...posting }) => posting)
pair('2025-12-31', 'cash', 'equity', '100') // opening balances before the period
pair('2026-01-10', 'cash', 'sales', '50', true)
pair('2026-01-15', 'expense', 'cash', '20')
pair('2026-01-20', 'payable', 'bank', '30') // AP payment: payable Dr, bank Cr
const snapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2026-02-01T10:00:00Z', through: '2026-01-31', accounts, balances: totals(),
  postedAccounts: [], costCenters: [{ id: 'center-a', name: 'Operations' }], revaluation: null,
}
const base = { startDate: '2026-01-01', endDate: '2026-01-31' }
const build = (subtype, extra = {}) => buildStandardTrialBalance({ ...snapshot, balances: totals(extra) }, { ...base, subtype, ...extra })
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

// Accounts posted to but gone from the chart, or posted under another type:
// disclosed even when the cost-center filter leaves out their postings.
const changedChart = {
  ...snapshot, balances: [...totals({ costCenterId: 'center-a' }), { accountId: 'gone', type: 1, date: '2026-01-10', debit: '0', credit: '7' }],
  postedAccounts: [{ id: 'gone', name: 'Closed loan', type: 1 }, { id: 'older', name: null, type: 0 }, { id: 'cash', name: 'Cash', type: 1 }],
}
const changed = buildStandardTrialBalance(changedChart, { ...base, subtype: 'III', costCenterId: 'center-a' })
check(changed.report.sections.find((s) => s.title === 'Liability').rows.some((r) => r.join('|') === '[historical]|Closed loan|0.00|0.00|7.00|(7.00)'), 'historical account keeps its posted name and type')
check(rowsOf(changed).some((r) => r.join('|') === '[historical]|Unavailable account|0.00|0.00|0.00|0.00'), 'unnamed historical account listed')
check(changed.warnings.some((w) => w.startsWith('Historical account types differ')) && changed.warnings.some((w) => w.startsWith('Historical deleted')), 'chart changes explained')
check(changed.report.subtitle.includes('Cost center: Operations'), 'cost center name falls back to the posted one')

assert.throws(() => build('I', { startDate: '2026-02-01' }), /Start date must be on or before/)
checks++
assert.throws(() => build('I', { endDate: '2026-02-28' }), /within the loaded snapshot/)
checks++

// --- FX revaluation presentation: Other Income row, restated foreign lines.
// One pair: receivable Dr 10,500 GHS vs USD bank Cr (recorded 10,500 at
// 10.50 for USD 1,000). Restating the foreign leg to 10,000 leaves a 500
// unrealized gain, credited under Other Income so the report still balances.
const fxFixtureAccounts = [
  { id: 'fxrecv', number: '11001', name: 'Trade Receivables', type: 0 },
  { id: 'fxusd', number: '10007', name: 'Cash in Bank - USD Account', type: 0 },
  { id: 'fxgain', number: '9101', name: 'Unrealized Foreign Exchange Gains', type: 3 },
]
const fxFixtureBalances = [
  { accountId: 'fxrecv', type: 0, date: '2026-01-05', debit: '10500.000000', credit: '0.000000' },
  { accountId: 'fxusd', type: 0, date: '2026-01-05', debit: '0.000000', credit: '10500.000000' },
]
/** Restated less recorded credit on the USD bank account. */
const usdChange = (credit) => [{ accountId: 'fxusd', currencyCode: 'USD', debit: '0.000000', credit }]
const fxSnapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2026-02-01T10:00:00Z', through: '2026-01-31', accounts: fxFixtureAccounts,
  balances: fxFixtureBalances, postedAccounts: [], costCenters: [], revaluation: null,
}
const fxBuilt = (options) =>
  buildStandardTrialBalance(fxSnapshot, { startDate: '2026-01-01', endDate: '2026-01-31', subtype: 'I', ...options })

// Gain run: foreign leg restated to 10,000 (new rate 10.00) -> +500 gain.
const gain = fxBuilt({
  revalue: {
    changes: usdChange('-500.000000'),
    total: '500.000000',
    fxAccount: { id: 'fxgain', number: '9101', name: 'Unrealized Foreign Exchange Gains' },
    sectionTitle: 'Other Income',
  },
  ledgerFilters: { revalue: true, ar: false, ap: false },
})
const gainSection = gain.report.sections.find((section) => section.title === 'Other Income')
check(!!gainSection, 'FX row rendered under Other Income')
check(gainSection.rows[0].join('|') === '9101|Unrealized Foreign Exchange Gains|0.00|500.00', 'gain credited in Other Income')
check(byNumber(gain, '10007').join('|') === '10007|Cash in Bank - USD Account|0.00|10,000.00', 'foreign line restated')
const gainTotal = gain.report.sections.find((section) => section.title === 'Grand total')
check(gainTotal.rows[0][2] === gainTotal.rows[0][3] && gainTotal.rows[0][2] === '10,500.00',
  'revalued grand totals balance')
check(gain.report.sections.flatMap((section) => section.rows).filter((row) => row[0] === '9101').length === 1,
  'FX account appears exactly once')
check(gain.report.subtitle.includes('· Revalued'), 'revalued subtitle marker')
check(!JSON.stringify([gain.warnings, gain.report.sections]).includes('Revalued at the entered'), 'no revalued report note')
for (const section of gain.report.sections)
  for (const row of section.rows)
    check(row.length === gain.report.columns.length, 'revalue export column parity')

// Loss run: foreign leg restated up to 11,000 -> 500 loss, debited.
const loss = fxBuilt({
  revalue: {
    changes: usdChange('500.000000'),
    total: '-500.000000',
    fxAccount: { id: 'fxgain', number: '9101', name: 'Unrealized Foreign Exchange Loss' },
    sectionTitle: 'Other Income',
  },
  ledgerFilters: { revalue: true, ar: false, ap: false },
})
check(byNumber(loss, '9101').join('|') === '9101|Unrealized Foreign Exchange Loss|500.00|0.00', 'loss debited in Other Income')
const lossTotal = loss.report.sections.find((section) => section.title === 'Grand total')
check(lossTotal.rows[0][2] === lossTotal.rows[0][3] && lossTotal.rows[0][2] === '11,000.00',
  'loss revaluation keeps grand totals balanced')

// Subtype II carries the FX row through beginning/debit/credit/ending.
const gainII = fxBuilt({
  subtype: 'II',
  revalue: {
    changes: usdChange('-500.000000'),
    total: '500.000000',
    fxAccount: { id: 'fxgain', number: '9101', name: 'Unrealized Foreign Exchange Gains' },
    sectionTitle: 'Other Income',
  },
  ledgerFilters: { revalue: true, ar: false, ap: false },
})
check(byNumber(gainII, '9101').join('|') === '9101|Unrealized Foreign Exchange Gains|0.00|0.00|500.00|(500.00)',
  'subtype II FX row with credit balance')

// Checked Revalue without a provisioned account: nothing applied, legacy warning.
const unapplied = fxBuilt({
  revalue: { changes: usdChange('-500.000000'), total: '0.000000', fxAccount: null, sectionTitle: 'Other Income' },
  ledgerFilters: { revalue: true, ar: false, ap: false },
})
check(unapplied.warnings.some((w) => w.includes('Revalue') && w.includes('not applied yet')), 'unapplied revalue warning')
check(!unapplied.report.sections.some((section) => section.title === 'Other Income'), 'no FX section when unapplied')
check(byNumber(unapplied, '10007').join('|') === '10007|Cash in Bank - USD Account|0.00|10,500.00',
  'unapplied run keeps recorded amounts')

// An applied revaluation reports no "not applied yet" warning at all.
check(!gain.warnings.some((w) => w.includes('not applied yet')),
'applied revalue reports no not-applied warning')

console.log(`${checks} standard trial balance checks passed`)
