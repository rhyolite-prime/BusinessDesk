// Operating Statement request contract: the report structure entry, params
// state, request payloads, validation rules and the page/server wiring that
// carry the seven options to the builders in operating-statement.ts.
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

const structureUrl = dataUrl(transpile('frontend/app/features/reports/report-structure.ts'))
const generationUrl = dataUrl(
  rewrite(transpile('frontend/app/features/reports/report-generation.ts'), { './report-structure': structureUrl }),
)
const paramsUrl = dataUrl(transpile('frontend/app/features/reports/report-params.ts'))

const { REPORT_STRUCTURE } = await import(structureUrl)
const { buildReportGenerationRequest, validateReportGenerationRequest } = await import(generationUrl)
const { createReportParams } = await import(paramsUrl)

let checks = 0
const check = (condition, label) => {
  assert.ok(condition, label)
  checks++
}
const throws = (fn, label) => {
  assert.throws(fn, Error, label)
  checks++
}

const unit = '11111111-2222-3333-4444-555555555555'
const period = '99999999-8888-7777-6666-555555555555'
const baseParams = { ...createReportParams('2026-03-31'), endDate: '2026-03-31', costCenterId: '', selectedPeriodId: period }
const payload = (optionId, subtype = '', overrides = {}) =>
  buildReportGenerationRequest({
    accountingUnitId: unit,
    selection: { typeId: 'operating-statement', optionId, subtype },
    params: { ...baseParams, ...overrides },
  })

// --- report structure -------------------------------------------------------

const operating = REPORT_STRUCTURE.find((entry) => entry.id === 'operating-statement')
check(operating?.label === 'Operating Statement', 'operating statement structure entry')
check(
  operating?.options.map((option) => option.id).join('|') ===
    'basic|budget|prior-period|expenditure-returns|comparative|revenue|cross-tab',
  'seven operating report options in spec order',
)
check(
  operating?.options.map((option) => option.label).join('|') ===
    'Basic Operating Statement|Budget|Prior period|Expenditure Returns|Comparative Operating Statement|Revenue|Cross Tab',
  'operating option labels match the spec',
)
const crossTab = operating.options.find((option) => option.id === 'cross-tab')
check(
  crossTab?.subtypes.map((subtype) => subtype.value).join('|') === 'cumulative|q1|q2|q3|q4',
  'cross tab sub-types',
)
check(
  crossTab?.subtypes.map((subtype) => subtype.label).join('|') === 'Cumulative|Quarter 1|Quarter 2|Quarter 3|Quarter 4',
  'cross tab sub-type labels match the spec',
)
check(
  operating.options.map((option) => option.params).join('|') ===
    'operating-basic|operating-budget|operating-prior-period|operating-expenditure|operating-comparative|operating-revenue|operating-crosstab',
  'one params key per operating option',
)

// --- params state -----------------------------------------------------------

const params = createReportParams('2026-03-31')
check(params.osGl === true && params.osAr === false && params.osAp === false, 'operating ledger filter defaults')
check(params.osWithoutTransactions === false, 'without-transactions default is off')
check(/^\d{4}-\d{2}$/.test(params.osFirstMonth) && /^\d{4}-\d{2}$/.test(params.osSecondMonth), 'comparative months are YYYY-MM')

// --- request payloads -------------------------------------------------------

const basicRequest = payload('basic')
check(
  basicRequest.reportTypeId === 'operating-statement' && basicRequest.reportOptionId === 'basic' && basicRequest.reportSubtype === '',
  'basic selection in body',
)
check(
  JSON.stringify(basicRequest.params) ===
    JSON.stringify({ endDate: '2026-03-31', costCenterId: '', gl: true, ar: false, ap: false, withoutTransactions: false }),
  'basic payload carries only its params',
)
const budgetRequest = payload('budget')
check(
  budgetRequest.params.withoutTransactions === false && !('gl' in budgetRequest.params),
  'budget payload keeps only its params',
)
const priorRequest = payload('prior-period')
check(priorRequest.params.selectedPeriodId === period && !('endDate' in priorRequest.params), 'prior period payload')
const expenditureRequest = payload('expenditure-returns')
check(
  JSON.stringify(Object.keys(expenditureRequest.params).sort()) === JSON.stringify(['costCenterId', 'endDate']),
  'expenditure payload',
)
const comparativeRequest = payload('comparative')
check(
  comparativeRequest.params.firstMonth === baseParams.osFirstMonth && comparativeRequest.params.secondMonth === baseParams.osSecondMonth,
  'comparative payload carries both months',
)
const revenueRequest = payload('revenue')
check(JSON.stringify(Object.keys(revenueRequest.params).sort()) === JSON.stringify(['costCenterId', 'endDate']), 'revenue payload')
const crossTabRequest = payload('cross-tab', 'q3')
check(crossTabRequest.reportSubtype === 'q3' && crossTabRequest.params.gl === true, 'cross tab payload carries the sub-type')

// --- validation -------------------------------------------------------------

for (const [name, request] of [
  ['basic', basicRequest],
  ['budget', budgetRequest],
  ['prior period', priorRequest],
  ['expenditure', expenditureRequest],
  ['comparative', comparativeRequest],
  ['revenue', revenueRequest],
  ['cross tab', crossTabRequest],
]) {
  const validated = validateReportGenerationRequest(request)
  check(validated.reportType.id === 'operating-statement', `${name} request validates`)
}

// The G/L filter defaults to on for the ledger-filtered options.
const defaulted = validateReportGenerationRequest({
  ...crossTabRequest,
  params: { ...crossTabRequest.params, gl: undefined },
})
check(defaulted.params.gl === true, 'gl defaults to true when omitted')

throws(() => validateReportGenerationRequest({ ...basicRequest, params: { ...basicRequest.params, endDate: '' } }), 'basic requires an end date')
throws(() => validateReportGenerationRequest({ ...basicRequest, params: { ...basicRequest.params, endDate: '2026-02-30' } }), 'basic rejects an invalid end date')
throws(() => validateReportGenerationRequest({ ...basicRequest, params: { ...basicRequest.params, endDate: '2026-04-31' } }), 'basic rejects an impossible date')
throws(() => validateReportGenerationRequest({ ...basicRequest, params: { ...basicRequest.params, balanceSheet: true } }), 'unknown operating params are rejected')
throws(() => validateReportGenerationRequest({ ...budgetRequest, params: { ...budgetRequest.params, endDate: undefined } }), 'budget requires an end date')
throws(() => validateReportGenerationRequest({ ...budgetRequest, params: { ...budgetRequest.params, gl: true } }), 'budget rejects the G/L filter')
throws(() => validateReportGenerationRequest({ ...priorRequest, params: { ...priorRequest.params, selectedPeriodId: undefined } }), 'prior period requires an accounting period')
throws(() => validateReportGenerationRequest({ ...priorRequest, params: { ...priorRequest.params, endDate: '2026-03-31' } }), 'prior period rejects an end date')
throws(() => validateReportGenerationRequest({ ...expenditureRequest, params: { ...expenditureRequest.params, withoutTransactions: true } }), 'expenditure rejects without-transactions')
throws(() => validateReportGenerationRequest({ ...comparativeRequest, params: { ...comparativeRequest.params, firstMonth: undefined } }), 'comparative requires the first month')
throws(() => validateReportGenerationRequest({ ...comparativeRequest, params: { ...comparativeRequest.params, secondMonth: '2026-13' } }), 'comparative rejects an invalid second month')
throws(
  () =>
    validateReportGenerationRequest({
      ...comparativeRequest,
      params: { ...comparativeRequest.params, firstMonth: '2026-03', secondMonth: '2026-03' },
    }),
  'comparative rejects the same month twice',
)
throws(() => validateReportGenerationRequest({ ...revenueRequest, params: { ...revenueRequest.params, gl: false } }), 'revenue rejects the G/L filter')
throws(() => validateReportGenerationRequest({ ...crossTabRequest, reportSubtype: '' }), 'cross tab requires a sub-type')
throws(() => validateReportGenerationRequest({ ...crossTabRequest, reportSubtype: 'q9' }), 'cross tab rejects an unknown sub-type')
throws(() => validateReportGenerationRequest({ ...basicRequest, reportSubtype: 'q1' }), 'sub-types are rejected on non-cross-tab options')

// --- page and server wiring -------------------------------------------------

const pageSource = fs.readFileSync('frontend/app/pages/ledger/reports/index.vue', 'utf8')
check(pageSource.includes('isOperatingReportResponse'), 'reports page maps operating responses')
check(pageSource.includes('buildOperatingReport'), 'reports page builds operating reports')

const formSource = fs.readFileSync('frontend/app/components/ReportParamsForm.vue', 'utf8')
for (const key of [
  'operating-basic',
  'operating-budget',
  'operating-prior-period',
  'operating-expenditure',
  'operating-comparative',
  'operating-revenue',
  'operating-crosstab',
])
  check(formSource.includes(key), `params form renders ${key}`)

const serverSource = fs.readFileSync('frontend/server/utils/report-generation-api.ts', 'utf8')
check(serverSource.includes("'operating-cross-tab'"), 'server handles the cross tab')
check(serverSource.includes('approvedBudgets'), 'server loads approved budgets for the budget options')
check(serverSource.includes('crossTabMonths') && serverSource.includes('crossTabQuarters'), 'server derives cross-tab windows')

console.log(`${checks} operating statement POST checks passed`)
