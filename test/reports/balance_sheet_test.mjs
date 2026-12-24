// Balance sheets, checked against the figures printed in report-templates/.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import { mkdir, writeFile } from 'node:fs/promises'
import { createRequire } from 'node:module'
import { pathToFileURL } from 'node:url'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'

const dir = 'frontend/app/features/reports/'
const load = (name, imports = {}) => {
  let js = ts.transpileModule(fs.readFileSync(`${dir}${name}.ts`, 'utf8'), {
    compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022 },
  }).outputText
  for (const [spec, url] of Object.entries(imports)) js = js.split(`'${spec}'`).join(JSON.stringify(url))
  return js
}
const url = (js) => `data:text/javascript;base64,${Buffer.from(js).toString('base64')}`
const timestamp = url(load('report-timestamp'))
const financial = url(load('financial-reports', { './report-timestamp': timestamp }))
const chartModule = url(load('chart-of-accounts'))
const { buildStandardBalanceSheet, buildPriorPeriodBalanceSheet, buildComparativeBalanceSheet, monthEnd } = await import(
  url(load('balance-sheet', { './chart-of-accounts': chartModule, './financial-reports': financial, './report-timestamp': timestamp }))
)
const hierarchy = url(load('report-hierarchy'))
const { reportHierarchyRows } = await import(hierarchy)
const require = createRequire(new URL('../../frontend/package.json', import.meta.url))
const { createReportPdf, createReportExcel, createReportWord } = await import(
  url(load('report-exports', { './report-hierarchy': hierarchy }).replace(/import\('([^']+)'\)/g, (_, name) => `import('${pathToFileURL(require.resolve(name))}')`))
)

let checks = 0
const check = (condition, label) => { assert.ok(condition, label); checks++ }
const equal = (actual, expected, label) => { assert.deepEqual(actual, expected, label); checks++ }

// --- The chart behind the samples ------------------------------------------
const heads = [
  ['asset', 'ASSET'], ['liability', 'LIABILITY'], ['equity', 'STOCKHOLDER EQUITY'],
  ['current-assets', 'CURRENT ASSETS', 'asset'], ['cash', 'CASH', 'current-assets'], ['fixed', 'FIXED ASSETS', 'asset'],
  ['current-liabilities', 'CURRENT LIABILITIES', 'liability'],
].map(([id, name, parentId = null]) => ({ id, name, parentId }))
const controls = [
  ['cash-local', 'Cash -Local', 'cash'], ['cash-banks', 'Cash In Banks', 'cash'], ['inventory', 'INVENTORY', 'current-assets'],
  ['fixed-assets', 'FIXED ASSETS', 'fixed'], ['other-assets', 'OTHER ASSETS', 'asset'],
  ['payables', 'CURRENT LIABILITIES', 'current-liabilities'], ['accrued', 'ACCURED LIABILITIES', 'liability'],
  ['stockholder', 'STOCKHOLDER EQUITY', 'equity'],
].map(([id, accountHeaderName, accountGroupId]) => ({ id, accountHeaderName, accountGroupId, parentAccountHeaderId: null }))
// number, name, type, control, posted in Dec-2025, posted in 2026 (signed Dr + / Cr −)
const ledger = [
  ['1200', 'Petty Cash', 0, 'cash-local', 0, -1750], ['1201', 'Cash - Staff', 0, 'cash-local', -10, -57175],
  ['1205', 'Cash In Safe', 0, 'cash-local', 0, -29400], ['1206', 'Cash in office', 0, 'cash-local', 1234, 23600],
  ['1210', 'Cash in Bank', 0, 'cash-banks', 0, 13700], ['1211', 'Cash in Bank-Payroll', 0, 'cash-banks', 0, 55000],
  ['1212', 'Cash in Bank-Sterling Account', 0, 'cash-banks', 0, 6332], ['1215', 'Cash in Bank-Dollar Account', 0, 'cash-banks', 0, -1000],
  ['1225', 'GCB Bank', 0, 'cash-banks', 0, -9801.25], ['1228', 'ABSA', 0, 'cash-banks', 0, -5000],
  ['1229', 'UMB Pounds', 0, 'cash-banks', 0, -1320], ['1270', 'Inventory', 0, 'inventory', 0, 36000],
  ['1515', 'Land & Buildings', 0, 'fixed-assets', 0, 6400], ['1570', 'Leasehold Improvments', 0, 'fixed-assets', 0, -55000],
  ['1810', 'Prepaid Rent', 0, 'other-assets', 0, -5400], ['1900', 'Never used', 0, 'other-assets', 0, 0],
  ['2210', 'Accounts Payable', 1, 'payables', -1234, 0], ['2213', 'Advances from Customers', 1, 'payables', 0, -6332],
  ['2221', 'Medicare Payable', 1, 'accrued', 0, -4500], ['2232', 'Sales Tax Accrued', 1, 'payables', 0, -750],
  ['2940', 'Retained Earnings', 2, 'stockholder', 0, 0], ['2950', 'Current Earning <Loss>', 2, 'stockholder', 0, 0],
  ['4000', 'Sales', 3, 'sales', 0, -3403.75], ['5000', 'Expenses', 4, 'costs', 10, 40000],
]
const accounts = ledger.map(([number, name, type, accountHeaderId]) => ({ id: number, number, name, type, accountHeaderId, accountGroupId: null }))
// Posted totals as the report service returns them, filtered and added up by the
// database (covered by service_pg_test.cc).
const posted = (accountId, date, amount, type = ledger.find(([number]) => number === accountId)?.[2] ?? 0) =>
  ({ accountId, type, date, debit: String(Math.max(amount, 0)), credit: String(Math.max(-amount, 0)) })
const balances = ledger.flatMap(([number, , , , prior, current]) => [
  ...(prior ? [posted(number, '2025-12-15', prior)] : []),
  ...(current ? [posted(number, '2026-06-15', current)] : []),
])
const snapshot = {
  companyName: 'SISCO-DEMO', unitName: 'Head office', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '23-Dec-2026, 20:42', through: '2026-12-31', accounts, balances,
  postedAccounts: [], costCenters: [{ id: 'ops', name: 'Operations' }], revaluation: null,
}
const chart = { controls, heads, currentEarningsAccountId: '2950', retainedEarningsAccountId: '2940' }
const rowsOf = ({ report }) => reportHierarchyRows(report)
const printed = (result) => rowsOf(result).map((row) => (row.kind === 'heading' ? row.label : row.cells.filter(Boolean).join(' | ')))
const amountOf = (result, label) => rowsOf(result).find((row) => row.kind === 'record' && row.cells.includes(label))?.cells.slice(result.report.columns.findIndex((c) => c.alignment === 'right'))

// --- Standard I: balance-sheet-detail.pdf -----------------------------------
const standard = (subtype, extra = {}, data = snapshot, map = chart) => buildStandardBalanceSheet(data, map, { subtype, endDate: '2026-12-31', ...extra })
const detail = standard('I')
equal(printed(detail), [
  'Asset', 'ASSET', 'CURRENT ASSETS', 'CASH', 'Cash -Local',
  '1200 | Petty Cash | (1,750.00)', '1201 | Cash - Staff | (57,185.00)', '1205 | Cash In Safe | (29,400.00)', '1206 | Cash in office | 24,834.00',
  'Sub-Total For Cash -Local | (63,501.00)', 'Cash In Banks',
  '1210 | Cash in Bank | 13,700.00', '1211 | Cash in Bank-Payroll | 55,000.00', '1212 | Cash in Bank-Sterling Account | 6,332.00',
  '1215 | Cash in Bank-Dollar Account | (1,000.00)', '1225 | GCB Bank | (9,801.25)', '1228 | ABSA | (5,000.00)', '1229 | UMB Pounds | (1,320.00)',
  'Sub-Total For Cash In Banks | 57,910.75', 'Sub-Total For CASH | (5,590.25)', 'INVENTORY', '1270 | Inventory | 36,000.00',
  'Sub-Total For INVENTORY | 36,000.00', 'Sub-Total For CURRENT ASSETS | 30,409.75', 'FIXED ASSETS',
  '1515 | Land & Buildings | 6,400.00', '1570 | Leasehold Improvments | (55,000.00)', 'Sub-Total For FIXED ASSETS | (48,600.00)',
  'OTHER ASSETS', '1810 | Prepaid Rent | (5,400.00)', 'Sub-Total For OTHER ASSETS | (5,400.00)',
  'Sub-Total For ASSET | (23,590.25)', 'Total For Asset | (23,590.25)',
  'Liability', 'LIABILITY', 'CURRENT LIABILITIES',
  // The sample splits this heading in two around 2221; here it is one group.
  '2210 | Accounts Payable | 1,234.00', '2213 | Advances from Customers | 6,332.00', '2232 | Sales Tax Accrued | 750.00',
  'Sub-Total For CURRENT LIABILITIES | 8,316.00', 'ACCURED LIABILITIES', '2221 | Medicare Payable | 4,500.00',
  'Sub-Total For ACCURED LIABILITIES | 4,500.00', 'Sub-Total For LIABILITY | 12,816.00', 'Total For Liability | 12,816.00',
  'Equity', 'STOCKHOLDER EQUITY', '2940 | Retained Earnings | (10.00)', '2950 | Current Earning <Loss> | (36,596.25)',
  'Sub-Total For STOCKHOLDER EQUITY | (36,606.25)', 'Total For Equity | (36,606.25)', 'Total Liability & Equity | (23,790.25)',
], 'detail matches the sample')
equal(detail.report.title, 'STANDARD BALANCE SHEET AS OF 31-DEC-2026', 'standard title carries the date')
equal(detail.report.columns.map((c) => c.title), ['Account No.', 'Account Name', 'Balance'], 'sample columns')
// The demo ledger behind the sample is itself out by 200.00.
equal(detail.warnings, ['Balance sheet does not balance as of 31-Dec-2026: Total Asset less Total Liability & Equity is 200.00.'], 'imbalance reported, not plugged')
check(!printed(detail).some((row) => row.includes('Never used')), 'zero balances left out')
check(rowsOf(detail).filter((row) => row.kind === 'record').every((row) => !!row.total === /^(Sub-)?Total /.test(row.cells[0]) && !!row.emphasized === !!row.total), 'only total rows are emphasized')

// --- Standard II and III: the two summaries ---------------------------------
equal(printed(standard('II')), [
  'Asset', 'ASSET | (23,590.25)', 'Total Asset | (23,590.25)', 'Liability', 'LIABILITY | 12,816.00', 'Total Liability | 12,816.00',
  'Equity', 'STOCKHOLDER EQUITY | (36,606.25)', 'Total Equity | (36,606.25)', 'Total Liability & Equity | (23,790.25)',
], 'summary type I matches the sample')
const summary = standard('III')
equal(printed(summary), [
  'Asset', 'ASSET | (23,590.25)', 'CURRENT ASSETS | 30,409.75', 'CASH | (5,590.25)', 'Cash -Local | (63,501.00)', 'Cash In Banks | 57,910.75',
  'INVENTORY | 36,000.00', 'FIXED ASSETS | (48,600.00)', 'OTHER ASSETS | (5,400.00)', 'Total Asset | (23,590.25)',
  'Liability', 'LIABILITY | 12,816.00', 'CURRENT LIABILITIES | 8,316.00', 'ACCURED LIABILITIES | 4,500.00', 'Total Liability | 12,816.00',
  'Equity', 'STOCKHOLDER EQUITY | (36,606.25)', 'Total Equity | (36,606.25)', 'Total Liability & Equity | (23,790.25)',
], 'summary type II matches the sample')
equal(rowsOf(summary).filter((row) => row.kind === 'record').slice(0, 4).map((row) => row.depth), [1, 2, 3, 4], 'summary headings indent by level')

// --- Prior period I and II --------------------------------------------------
const prior = (subtype, data = snapshot) => buildPriorPeriodBalanceSheet({ ...data, through: '2025-12-31' }, chart, { subtype, endDate: '2025-12-31' })
equal(printed(prior('I')), [
  'Asset', 'ASSET', 'CURRENT ASSETS', '1201 | Cash - Staff | (10.00)', '1206 | Cash in office | 1,234.00', 'Sub-Total ASSET | 1,224.00', 'Total for Asset | 1,224.00',
  'Liability', 'LIABILITY', 'CURRENT LIABILITIES', '2210 | Accounts Payable | 1,234.00', 'Sub-Total LIABILITY | 1,234.00', 'Total for Liability | 1,234.00',
  'Equity', 'STOCKHOLDER EQUITY', '2940 | Retained Earnings | 0.00', '2950 | Current Earning <Loss> | (10.00)',
  'Sub-Total STOCKHOLDER EQUITY | (10.00)', 'Total for Equity | (10.00)', 'Total Liability & Equity | 1,224.00',
], 'prior period detail matches the sample')
// The summary sample prints equity as +10.00 (total 1,244.00), contradicting
// the detail sample for the same period; the loss stays negative here.
equal(printed(prior('II')), [
  'Asset', 'ASSET | 1,224.00', 'Total Asset | 1,224.00', 'Liability', 'LIABILITY | 1,234.00', 'Total Liability | 1,234.00',
  'Equity', 'STOCKHOLDER EQUITY | (10.00)', 'Total Equity | (10.00)', 'Total Liability & Equity | 1,224.00',
], 'prior period summary')
equal(prior('I').warnings, [], 'balanced ledger has no warnings')
check(prior('I').report.subtitle.includes('Balance Sheet for the Period Ending: 31-Dec-2025'), 'prior period subtitle')

// --- Comparative ------------------------------------------------------------
const compare = (extra = {}, data = snapshot) => buildComparativeBalanceSheet(data, chart, { firstMonth: '2025-12', secondMonth: '2026-12', ...extra })
const comparative = compare()
equal(comparative.report.columns.map((c) => c.title), ['Account No.', 'Account Name', 'Balance As Of Dec-2025', 'Balance As Of Dec-2026'], 'comparative columns')
equal(amountOf(comparative, '1201'), ['(10.00)', '(57,185.00)'], 'cash - staff')
equal(amountOf(comparative, '1206'), ['1,234.00', '24,834.00'], 'cash in office')
equal(amountOf(comparative, '2210'), ['1,234.00', '1,234.00'], 'accounts payable')
equal(amountOf(comparative, '2950'), ['(10.00)', '(36,596.25)'], 'current earnings follow each column’s fiscal year')
equal(amountOf(comparative, '2940'), ['0.00', '(10.00)'], 'last year’s loss moves to retained earnings')
equal(amountOf(comparative, 'Total For CURRENT ASSETS'), ['1,224.00', '30,409.75'], 'comparative second-level totals')
equal(amountOf(comparative, 'Total Liability & Equity'), ['1,224.00', '(23,790.25)'], 'comparative grand total')
check(!printed(comparative).includes('CASH'), 'comparative keeps two heading levels')
equal(amountOf(compare({ firstMonth: '2026-12', secondMonth: '2025-12' }), '1201'), ['(57,185.00)', '(10.00)'], 'months print in the order chosen')
equal(amountOf(comparative, '1900'), ['0.00', '0.00'], 'All lists every balance sheet account')
const active = compare({ scope: 'with-transactions' })
check(!amountOf(active, '1900') && amountOf(active, '2210'), 'with transactions drops unused accounts only')
equal(amountOf(active, 'Total Liability & Equity'), amountOf(comparative, 'Total Liability & Equity'), 'with transactions keeps totals complete')
const inactive = compare({ scope: 'without-transactions' })
equal(rowsOf(inactive).filter((row) => /^\d/.test(row.cells?.[0] ?? '')).map((row) => row.cells[0]), ['1900'], 'without transactions lists unused accounts')
equal([monthEnd('2024-02'), monthEnd('2025-02'), monthEnd('2026-12')], ['2024-02-29', '2025-02-28', '2026-12-31'], 'month ends')

// --- Scope, earnings and chart edge cases -----------------------------------
equal(amountOf(standard('I', { endDate: '2026-01-31' }), '2950'), ['0.00'], 'as-of date excludes later postings')
const july = standard('I', {}, { ...snapshot, fiscalMonth: 7 })
equal([amountOf(july, '2940'), amountOf(july, '2950')], [['(36,606.25)'], ['0.00']], 'fiscal year start moves the earnings split')
const closed = standard('I', {}, { ...snapshot, balances: [...balances, posted('5000', '2025-12-31', -10), posted('2940', '2025-12-31', 10)] })
equal(amountOf(closed, '2940'), ['(10.00)'], 'a posted year-end close is not counted twice')

const unmapped = standard('I', {}, snapshot, { ...chart, currentEarningsAccountId: '', retainedEarningsAccountId: '1200' })
equal(amountOf(unmapped, 'Sub-Total For Earnings'), ['(36,606.25)'], 'unmapped earnings get their own heading')
equal(amountOf(unmapped, 'Total For Equity'), amountOf(detail, 'Total For Equity'), 'mapping never changes the totals')
equal(amountOf(unmapped, '1200'), ['(1,750.00)'], 'a non-equity mapping is ignored')
check(unmapped.warnings.some((w) => w.startsWith('No equity account is mapped')), 'missing mapping explained')
const unread = standard('I', {}, snapshot, { ...chart, currentEarningsAccountId: '', retainedEarningsAccountId: '', earningsMappingsUnavailable: true })
check(unread.warnings.some((w) => w.startsWith('Default GL Numbers could not be read')), 'a failed lookup is not reported as a missing mapping')

const ops = standard('I', { costCenterId: 'ops' })
check(ops.report.subtitle.endsWith('Cost center: Operations'), 'cost center named in the subtitle')
check(ops.warnings.some((w) => w.startsWith('Cost-center-filtered')), 'cost center balances may not balance')
check(standard('I', { costCenterId: 'unassigned' }).report.subtitle.endsWith('Cost center: Unassigned cost center'), 'unassigned scope named in the subtitle')

const odd = standard('I', {}, {
  ...snapshot,
  accounts: [...accounts, { id: 'x', number: '9999', name: 'Suspense', type: -1, accountHeaderId: null, accountGroupId: null }],
  balances: [...balances, posted('x', '2026-06-01', 5, -1), posted('gone', '2026-06-01', 7)],
  postedAccounts: [{ id: 'gone', name: 'Closed account', type: 0 }],
})
equal(amountOf(odd, '9999'), ['5.00'], 'unknown account disclosed')
equal(amountOf(odd, 'Total For Asset'), ['(23,583.25)'], 'unknown excluded and historical account included')
equal(amountOf(odd, 'Closed account'), ['7.00'], 'historical account keeps its posted name')
check(odd.warnings.some((w) => w.startsWith('Unknown AccountType')) && odd.warnings.some((w) => w.startsWith('Historical deleted')), 'unusual accounts explained')
check(standard('I', { ledgerFilters: { ar: true, ap: true } }).warnings.some((w) => w.startsWith('A/R and AP ledger-type filters not applied yet')), 'A/R and AP boxes do not pretend to filter')
check(!detail.warnings.some((w) => w.includes('ledger-type')), 'no filter warning by default')
const empty = standard('I', {}, { ...snapshot, balances: [] })
equal(amountOf(empty, 'Total Liability & Equity'), ['0.00'], 'empty ledger still prints totals')
assert.throws(() => standard('I', { endDate: '2027-01-31' }), /within the loaded snapshot/); checks++
assert.throws(() => standard('I', { endDate: '2026-02-30' }), /valid report dates/); checks++

// --- Warnings stay on the page and are never printed ------------------------
const unbalanced = { ...snapshot, balances: [...balances, posted('1201', '2025-12-20', 5)] }
for (const result of [...['I', 'II', 'III'].map((s) => standard(s, {}, unbalanced)), prior('I', unbalanced), prior('II', unbalanced), compare({}, unbalanced)]) {
  check(result.warnings.some((w) => w.startsWith('Balance sheet does not balance')), `${result.report.id} still warns on the page`)
  check(!printed(result).some((row) => row.includes('Report notes') || result.warnings.some((w) => row.includes(w))), `${result.report.id} prints no report notes`)
  check(printed(result).at(-1).startsWith('Total Liability & Equity'), `${result.report.id} ends with the grand total`)
}

// --- Exports ----------------------------------------------------------------
const out = '/tmp/businessdesk-balance-sheets'
await mkdir(out, { recursive: true })
const ExcelJS = require('exceljs'), JSZip = require('jszip')
for (const { report } of [detail, standard('II'), summary, prior('I'), prior('II'), comparative, odd]) {
  equal(report.columns.reduce((sum, c) => sum + c.width, 0), 100, `${report.id} column widths`)
  check(report.sections.every((s) => s.rows.every((r) => r.length === report.columns.length)), `${report.id} export column parity`)
  const pdf = await createReportPdf(report), xlsx = await (await createReportExcel(report)).arrayBuffer(), docx = await (await createReportWord(report)).arrayBuffer()
  const name = report === odd.report ? `${report.id}-unknown` : report.id
  await writeFile(`${out}/${name}.pdf`, pdf)
  await writeFile(`${out}/${name}.xlsx`, Buffer.from(xlsx))
  await writeFile(`${out}/${name}.docx`, Buffer.from(docx))
  const book = new ExcelJS.Workbook(); await book.xlsx.load(xlsx)
  const sheet = book.getWorksheet('Report')
  let total; sheet.eachRow((row) => { if (row.getCell(1).value === 'Total Liability & Equity') total = row })
  const amount = total.getCell(report.columns.length)
  check(amount.font.bold && amount.font.underline && !total.getCell(1).font.underline, `${name} Excel underlines total amounts only`)
  const xml = await (await JSZip.loadAsync(docx)).file('word/document.xml').async('string')
  check(xml.includes('Total Liability &amp; Equity') && xml.includes(amount.value), `${name} Word totals`)
}

console.log(`${checks} balance sheet checks passed (samples rendered to ${out})`)
