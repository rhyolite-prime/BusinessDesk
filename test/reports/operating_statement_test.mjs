// Operating Statement builders (features/reports/operating-statement.ts):
// Basic, Budget, Prior period, Expenditure Returns, Comparative, Revenue and
// Cross Tab, built to the samples in report-templates/. Amounts are the
// natural-direction movement of posted totals inside each window; budgets are
// the revised approved monthly amounts.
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
  for (const [spec, url] of Object.entries(map)) {
    out = out.split(`'${spec}'`).join(JSON.stringify(url)).split(`"${spec}"`).join(JSON.stringify(url))
  }
  return out
}

const helperUrl = dataUrl(transpile('frontend/app/features/reports/report-timestamp.ts'))
const financialUrl = dataUrl(rewrite(transpile('frontend/app/features/reports/financial-reports.ts'), { './report-timestamp': helperUrl }))
const chartUrl = dataUrl(transpile('frontend/app/features/reports/chart-of-accounts.ts'))
const builderUrl = dataUrl(
  rewrite(transpile('frontend/app/features/reports/operating-statement.ts'), {
    './report-timestamp': helperUrl,
    './financial-reports': financialUrl,
    './chart-of-accounts': chartUrl,
  }),
)
const {
  buildOperatingReport,
  isOperatingReportResponse,
  buildBasicOperatingStatement,
  buildBudgetOperatingStatement,
  buildPriorPeriodOperatingStatement,
  buildExpenditureReturns,
  buildComparativeOperatingStatement,
  buildRevenueStatement,
  buildCrossTabOperatingStatement,
  crossTabMonths,
  crossTabQuarters,
} = await import(builderUrl)

let checks = 0
const check = (condition, label) => {
  assert.ok(condition, label)
  checks++
}
const throws = (fn, label) => {
  assert.throws(fn, Error, label)
  checks++
}

// --- fixtures ---------------------------------------------------------------

const accounts = [
  { id: 'cash', number: '1001', name: 'Cash', type: 0, accountHeaderId: 'control-cash', accountGroupId: 'head-assets' },
  { id: 'sales', number: '4001', name: 'Sales', type: 3, accountHeaderId: 'control-revenue', accountGroupId: 'head-revenue' },
  { id: 'cogs', number: '5001', name: 'Cost of sales', type: 4, accountHeaderId: 'control-expenses', accountGroupId: 'head-expenses' },
  { id: 'opex', number: '5002', name: 'Rent', type: 4, accountHeaderId: 'control-expenses', accountGroupId: 'head-expenses' },
  { id: 'idle', number: '5003', name: 'Idle expense', type: 4, accountHeaderId: 'control-expenses', accountGroupId: 'head-expenses' },
  { id: 'ghost', number: '9001', name: 'Retyped account', type: -1, accountHeaderId: null, accountGroupId: null },
]
const chart = {
  controls: [
    { id: 'control-cash', accountHeaderName: 'Cash and cash equivalents', accountGroupId: 'head-assets', parentAccountHeaderId: null },
    { id: 'control-revenue', accountHeaderName: 'Operating revenue', accountGroupId: 'head-revenue', parentAccountHeaderId: null },
    { id: 'control-expenses', accountHeaderName: 'Operating expenses', accountGroupId: 'head-expenses', parentAccountHeaderId: null },
  ],
  heads: [
    { id: 'head-assets', name: 'Assets', parentId: null },
    { id: 'head-revenue', name: 'Revenue', parentId: null },
    { id: 'head-expenses', name: 'Expenses', parentId: null },
  ],
}

// Posted totals as the balance query returns them: one row per account and
// split segment, all falling on the same side of the period/fiscal boundaries.
const postings = []
let sequence = 0
function pair(date, debit, credit, amount) {
  for (const [accountId, dr, cr] of [
    [debit, amount, '0'],
    [credit, '0', amount],
  ]) {
    const account = accounts.find((row) => row.id === accountId)
    postings.push({
      accountId,
      type: account.type,
      date,
      debit: dr,
      credit: cr,
      id: `p${++sequence}`,
    })
  }
}
// Fiscal year 2026 (fiscalMonth 1); report date 31-Mar-2026.
pair('2026-01-05', 'cash', 'sales', '1000')
pair('2026-03-10', 'cash', 'sales', '500')
pair('2026-02-01', 'cogs', 'cash', '300')
pair('2026-03-05', 'cogs', 'cash', '100')
pair('2026-01-15', 'opex', 'cash', '200')
// A posted account whose chart classification is unknown (AccountType -1).
postings.push({ accountId: 'ghost', type: -1, date: '2026-02-10', debit: '50', credit: '0' })

const snapshot = {
  companyName: 'Example Ltd',
  unitName: 'HQ',
  currencyCode: 'GHS',
  decimals: 2,
  fiscalMonth: 1,
  generatedAt: '2026-03-31T12:00:00.000Z',
  through: '2026-03-31',
  accounts,
  balances: postings,
  postedAccounts: [],
  costCenters: [],
  revaluation: null,
}
const budgets = [
  { accountId: 'cogs', costCenterId: null, year: 2026, month: 1, original: '300', revised: '350' },
  { accountId: 'cogs', costCenterId: null, year: 2026, month: 2, original: '280', revised: '290' },
  { accountId: 'cogs', costCenterId: null, year: 2026, month: 3, original: '100', revised: '120' },
  { accountId: 'cogs', costCenterId: null, year: 2026, month: 6, original: '40', revised: '50' },
  { accountId: 'sales', costCenterId: null, year: 2026, month: 1, original: '800', revised: '800' },
  { accountId: 'sales', costCenterId: null, year: 2026, month: 2, original: '700', revised: '700' },
  { accountId: 'sales', costCenterId: null, year: 2026, month: 3, original: '500', revised: '500' },
  { accountId: 'opex', costCenterId: 'center-a', year: 2026, month: 3, original: '60', revised: '60' },
  { accountId: 'opex', costCenterId: 'center-b', year: 2026, month: 3, original: '777', revised: '777' },
]
const rowsOf = (result) => result.report.sections.flatMap((section) => section.rows)
const rowFor = (result, label) => rowsOf(result).find((row) => row[0] === label)
const parity = (result) => {
  for (const section of result.report.sections)
    for (const row of section.rows)
      check(row.length === result.report.columns.length, `${result.report.id} column parity (${section.title})`)
}
const sectionTitles = (result) => result.report.sections.map((section) => section.title)
const original = JSON.stringify(snapshot)

// --- Basic Operating Statement ---------------------------------------------

const basic = buildBasicOperatingStatement(snapshot, { chart, endDate: '2026-03-31' })
parity(basic)
check(basic.report.id === 'operating-basic', 'basic report id')
check(basic.report.title === 'INCOME / EXPENDITURE AS AT 31-MAR-2026', 'basic title follows the sample')
check(basic.report.columns.map((column) => column.title).join('|') === 'Account|Current|YTD', 'basic columns')
check(basic.report.statement === true && basic.report.landscape === false, 'basic statement styling')
const salesRow = rowFor(basic, '4001 - Sales')
check(salesRow?.[1] === '500.00' && salesRow?.[2] === '1,500.00', 'basic current month and fiscal YTD per account')
check(rowFor(basic, '5001 - Cost of sales')?.[2] === '400.00', 'basic expense YTD')
check(!rowsOf(basic).some((row) => row[0]?.includes('1001 - Cash')), 'basic shows income accounts only')
check(sectionTitles(basic).includes('Sub total for: Operating revenue'), 'basic heading subtotal')
check(sectionTitles(basic).includes('Sub total for: Revenue'), 'basic type subtotal')
const basicNet = rowsOf(basic).find((row) => row[0] === 'Net income / (loss)')
check(basicNet?.[1] === '400.00' && basicNet?.[2] === '900.00', 'basic net income = revenue less expenses')
check(sectionTitles(basic).some((title) => title.startsWith('Unknown accounts')), 'basic discloses unknown accounts')
check(rowFor(basic, '9001 - Retyped account')?.[2] === '50.00', 'basic unknown amount outside income totals')
check(!rowsOf(basic).some((row) => row[0]?.includes('5003 - Idle expense')), 'basic hides accounts without transactions')
check(basic.warnings.some((warning) => warning.includes('Gross Profit')), 'basic explains the missing multi-step rows')
check(basic.warnings.some((warning) => warning.includes('Unknown AccountType')), 'basic warns about unknown accounts')

const basicAll = buildBasicOperatingStatement(snapshot, { chart, endDate: '2026-03-31', withoutTransactions: true })
check(rowFor(basicAll, '5003 - Idle expense')?.[1] === '0.00' && rowFor(basicAll, '5003 - Idle expense')?.[2] === '0.00', 'without-transactions lists zero rows')
const basicFiltered = buildBasicOperatingStatement(snapshot, {
  chart,
  endDate: '2026-03-31',
  ledgerFilters: { ar: true, ap: true },
})
check(basicFiltered.warnings.some((warning) => warning.includes('A/R and AP ledger-type filters not applied yet')), 'A/R and AP warn as pending')
throws(() => buildBasicOperatingStatement(snapshot, { chart, endDate: '2026-04-01' }), 'basic rejects an end date past the snapshot')
throws(() => buildBasicOperatingStatement(snapshot, { chart, endDate: '2026-02-30' }), 'basic rejects an invalid date')

// --- Budget -----------------------------------------------------------------

const budget = buildBudgetOperatingStatement(snapshot, budgets, { chart, endDate: '2026-03-31' })
parity(budget)
check(budget.report.id === 'operating-budget', 'budget report id')
check(budget.report.title === 'OPERATING STATEMENT FOR THE YEAR ENDING 31-MAR-2026', 'budget title follows the sample')
check(budget.report.columns.length === 9 && budget.report.landscape, 'budget has the eight sample amount columns')
const cogsBudget = rowsOf(budget).find((row) => row[0] === '5001 - Cost of sales')
check(cogsBudget?.[1] === '400.00', 'budget cumulative actual')
check(cogsBudget?.[2] === '760.00', 'budget cumulative budget = revised months of the fiscal year to date')
check(cogsBudget?.[3] === '(360.00)', 'budget cumulative variance is parenthesised')
check(cogsBudget?.[4] === '120.00' && cogsBudget?.[5] === '100.00' && cogsBudget?.[6] === '(20.00)', 'budget month budget/actual/variance')
check(cogsBudget?.[7] === '-16.66%' && cogsBudget?.[8] === '-47.36%', 'budget variance percentages')
check(!cogsBudget?.some((cell) => cell === '999.00'), 'budget ignores other cost centres')
const cashBudget = rowsOf(budget).find((row) => row[0] === '1001 - Cash')
check(cashBudget?.[1] === '900.00' && cashBudget?.[5] === '400.00', 'budget lists every classification with natural movement')
check(!rowsOf(budget).some((row) => row[0]?.includes('5003 - Idle expense')), 'budget hides accounts without transactions')
check(budget.warnings.some((warning) => warning.includes('revised approved monthly budget')), 'budget states its budget basis')
const budgetAll = buildBudgetOperatingStatement(snapshot, budgets, { chart, endDate: '2026-03-31', withoutTransactions: true })
check(rowFor(budgetAll, '5003 - Idle expense')?.[1] === '0.00', 'budget without-transactions lists zero rows')
// The OU (cost-center) filter applies to budgets exactly like the other
// reports: a selected center matches only budgets recorded for it.
const budgetCenter = buildBudgetOperatingStatement(snapshot, budgets, {
  chart,
  endDate: '2026-03-31',
  costCenterId: 'center-a',
})
check(rowFor(budgetCenter, '5002 - Rent')?.[2] === '60.00', 'budget keeps the selected centre budget')
check(rowFor(budgetCenter, '5001 - Cost of sales')?.[2] === '0.00', 'budget drops unit-wide and other-centre budgets')
check(budgetCenter.warnings.some((warning) => warning.includes('Cost-center-filtered')), 'budget center scope warning present')

// --- Prior period -----------------------------------------------------------

const prior = buildPriorPeriodOperatingStatement(snapshot, {
  chart,
  period: { beginDate: '2026-02-01', endDate: '2026-02-28' },
})
parity(prior)
check(prior.report.id === 'operating-prior-period', 'prior report id')
check(prior.report.title === 'OPERATING STATEMENT', 'prior title follows the sample')
check(prior.report.subtitle.includes('Period: 01-Feb-2026 to 28-Feb-2026'), 'prior subtitle carries the period')
const priorCogs = rowFor(prior, '5001 - Cost of sales')
check(priorCogs?.[1] === '300.00' && priorCogs?.[2] === '300.00', 'prior current = selected period, YTD = fiscal year to period end')
const priorNet = rowsOf(prior).find((row) => row[0] === 'Net income / (loss)')
check(priorNet?.[1] === '(300.00)' && priorNet?.[2] === '500.00', 'prior net income per column')
throws(
  () => buildPriorPeriodOperatingStatement(snapshot, { chart, period: { beginDate: '2026-03-01', endDate: '2026-02-01' } }),
  'prior rejects an inverted period',
)

// --- Expenditure Returns ----------------------------------------------------

const expenditure = buildExpenditureReturns(snapshot, budgets, { chart, endDate: '2026-03-31' })
parity(expenditure)
check(expenditure.report.id === 'operating-expenditure', 'expenditure report id')
check(
  expenditure.report.title === 'EXPENDITURE RETURNS FOR THE MONTH OF MARCH, YEAR 2026',
  'expenditure title follows the template',
)
check(expenditure.report.columns.length === 7 && expenditure.report.landscape, 'expenditure budget-execution columns')
const expenditureCogs = rowsOf(expenditure).find((row) => row[0] === '5001 - Cost of sales')
check(expenditureCogs?.[1] === 'Operating expenses', 'expenditure classification column')
check(expenditureCogs?.[2] === '810.00', 'expenditure A = approved estimate for the whole fiscal year')
check(expenditureCogs?.[3] === '100.00', 'expenditure B = reporting month')
check(expenditureCogs?.[4] === '300.00', 'expenditure C = previous months of the fiscal year')
check(expenditureCogs?.[5] === '400.00', 'expenditure D = B + C')
check(expenditureCogs?.[6] === '410.00', 'expenditure balance = A − D')
check(sectionTitles(expenditure).includes('Sub total for: Expense'), 'expenditure classification subtotal')
check(expenditure.warnings.some((warning) => warning.includes('not a statutory/tax filing')), 'expenditure is a management return')

// --- Comparative Operating Statement ---------------------------------------

const comparative = buildComparativeOperatingStatement(
  snapshot,
  [
    { start: '2026-02-01', end: '2026-02-28', balances: postings },
    { start: '2026-03-01', end: '2026-03-31', balances: postings },
  ],
  { chart, firstMonth: '2026-02', secondMonth: '2026-03' },
)
parity(comparative)
check(comparative.report.id === 'operating-comparative', 'comparative report id')
check(
  comparative.report.title ===
    'INCOME / EXPENDITURE AS AT FEBRUARY, YEAR 2026 IN COMPARISON TO MARCH, YEAR 2026',
  'comparative title follows the sample',
)
check(comparative.report.columns.map((column) => column.title).join('|') === 'Account|Feb-2026|Mar-2026', 'comparative month columns')
const comparativeCogs = rowFor(comparative, '5001 - Cost of sales')
check(comparativeCogs?.[1] === '300.00' && comparativeCogs?.[2] === '100.00', 'comparative amounts per month')
const comparativeNet = rowsOf(comparative).find((row) => row[0] === 'Net income / (loss)')
check(comparativeNet?.[1] === '(300.00)' && comparativeNet?.[2] === '400.00', 'comparative net income per month')
throws(
  () => buildComparativeOperatingStatement(snapshot, [{ start: '2026-02-01', end: '2026-02-28', balances: [] }], { chart }),
  'comparative needs two columns',
)
throws(
  () =>
    buildComparativeOperatingStatement(
      snapshot,
      [
        { start: '2026-02-01', end: '2026-02-28', balances: [] },
        { start: '2026-03-01', end: '2026-03-31', balances: [] },
      ],
      { chart, firstMonth: '2026-02', secondMonth: '2026-02' },
    ),
  'comparative rejects the same month twice',
)

// --- Revenue ----------------------------------------------------------------

const revenue = buildRevenueStatement(snapshot, budgets, { chart, endDate: '2026-03-31' })
parity(revenue)
check(revenue.report.id === 'operating-revenue', 'revenue report id')
check(revenue.report.title === 'REVENUE', 'revenue title follows the sample')
check(revenue.report.columns.map((column) => column.title).join('|') === 'Account|Actual|Expected', 'revenue actual/expected columns')
const revenueRow = rowFor(revenue, '4001 - Sales')
check(revenueRow?.[1] === '1,500.00', 'revenue actual = fiscal year to date')
check(revenueRow?.[2] === '2,000.00', 'revenue expected = approved budget for the same months')
check(rowsOf(revenue).some((row) => row[0] === 'Total'), 'revenue grand total row')
check(!rowsOf(revenue).some((row) => row[0]?.includes('1001 - Cash')), 'revenue lists revenue sources only')

// --- Cross Tab --------------------------------------------------------------

const months = crossTabMonths('2026-03-31', 1)
check(months.length === 3 && months[0].start === '2026-01-01' && months[2].end === '2026-03-31', 'cross-tab months up to the end date')
const quarters = crossTabQuarters('2026-03-31', 1, 4)
check(
  quarters.length === 4 && quarters[0].start === '2026-01-01' && quarters[1].start === '2026-04-01',
  'cross-tab fiscal quarters',
)

const crossTab = buildCrossTabOperatingStatement(
  snapshot,
  months.map((window) => ({ ...window, balances: postings })),
  { chart, endDate: '2026-03-31', subtype: 'cumulative' },
)
parity(crossTab)
check(crossTab.report.id === 'operating-cross-tab-cumulative', 'cross-tab cumulative id')
check(crossTab.report.title === 'INCOME / EXPENDITURE AS AT 31-MAR-2026', 'cross-tab cumulative title')
check(crossTab.report.columns.map((column) => column.title).join('|') === 'Account|Jan|Feb|Mar|Total', 'cross-tab month columns')
const crossSales = rowFor(crossTab, '4001 - Sales')
check(
  crossSales?.[1] === '1,000.00' && crossSales?.[2] === '0.00' && crossSales?.[3] === '500.00' && crossSales?.[4] === '1,500.00',
  'cross-tab per-month amounts and total',
)
const crossExpense = sectionTitles(crossTab).includes('Sub total for: Expense')
check(crossExpense, 'cross-tab type subtotals')
check(!crossTab.report.landscape || crossTab.report.columns.length > 3, 'cross-tab column count')

const quarterly = buildCrossTabOperatingStatement(
  snapshot,
  [
    { start: '2026-01-01', end: '2026-03-31', balances: postings },
    { start: '2026-04-01', end: '2026-06-30', balances: [] },
  ],
  { chart, endDate: '2026-03-31', subtype: 'q2' },
)
parity(quarterly)
check(quarterly.report.id === 'operating-cross-tab-q2', 'cross-tab quarter id')
check(quarterly.report.title.startsWith('QUARTERLY INCOME/EXPENDITURE STATEMENT'), 'cross-tab quarterly title')
check(quarterly.report.columns.map((column) => column.title).join('|') === 'Account|1st Quarter|2nd Quarter', 'cross-tab quarter columns')
check(rowFor(quarterly, '4001 - Sales')?.[1] === '1,500.00' && rowFor(quarterly, '4001 - Sales')?.[2] === '0.00', 'cross-tab quarter amounts')
throws(
  () => buildCrossTabOperatingStatement(snapshot, months.map((window) => ({ ...window, balances: [] })), { chart, endDate: '2026-03-31', subtype: 'q9' }),
  'cross-tab rejects an unknown sub-type',
)

// --- dispatcher and immutability -------------------------------------------

const response = {
  implemented: true,
  kind: 'operating-basic',
  snapshot,
  chart,
  unitTimeZone: 'UTC',
}
check(isOperatingReportResponse(response), 'dispatcher recognises operating responses')
check(!isOperatingReportResponse({ implemented: false, reportTypeId: 'x', reportOptionId: 'y', reportSubtype: '' }), 'dispatcher ignores unimplemented responses')
const dispatched = buildOperatingReport(response, { endDate: '2026-03-31' })
check(dispatched.report.id === 'operating-basic', 'dispatcher builds the basic report')

const columnResponse = {
  implemented: true,
  kind: 'operating-cross-tab',
  snapshot: { ...snapshot, balances: [] },
  chart,
  columns: months.map((window) => ({ ...window, balances: postings })),
  subtype: 'cumulative',
  unitTimeZone: 'UTC',
}
check(buildOperatingReport(columnResponse, { endDate: '2026-03-31' }).report.id === 'operating-cross-tab-cumulative', 'dispatcher builds the cross tab')

check(JSON.stringify(snapshot) === original, 'snapshot immutable')

console.log(`${checks} operating statement checks passed`)
