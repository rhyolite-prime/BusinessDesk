// Report generation POST contract: selection/params travel in the request
// body (never the page URL), and the server validates the whole payload
// against the report catalogue before loading any data.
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
const structureUrl = dataUrl(transpile('frontend/app/features/reports/report-structure.ts'))
const { buildReportGenerationRequest, validateReportGenerationRequest } = await import(
  dataUrl(rewrite(transpile('frontend/app/features/reports/report-generation.ts'), { './report-structure': structureUrl }))
)
const { createReportParams } = await import(dataUrl(transpile('frontend/app/features/reports/report-params.ts')))
const { findReportOption, findReportType, reportSubtypeLabel } = await import(structureUrl)

let checks = 0
const check = (condition, label) => { assert.ok(condition, label); checks++ }
const throws = (fn, label) => { assert.throws(fn, Error, label); checks++ }

const unit = '92000000-0000-4000-8000-000000000100'
const center = '92000000-0000-4000-8000-000000000700'
const account = '92000000-0000-4000-8000-000000000300'
const period = '92000000-0000-4000-8000-000000000900'
const params = {
  ...createReportParams('2026-10-15'),
  accountId: account,
  costCenterId: center,
  tbRevalue: true,
  trialBalanceAccountScope: 'with-transactions',
}

// Chart of Accounts: parameter-free body regardless of stale form state.
const chartPayload = buildReportGenerationRequest({
  accountingUnitId: unit,
  selection: { typeId: 'chart-of-accounts', optionId: 'chart-of-accounts', subtype: '' },
  params,
})
check(chartPayload.reportTypeId === 'chart-of-accounts' && chartPayload.reportSubtype === '', 'chart payload selection')
check(Object.keys(chartPayload.params).length === 0, 'chart payload has no params')

// Standard Trial Balance: every param rides in the POST body.
const tbPayload = buildReportGenerationRequest({
  accountingUnitId: unit,
  selection: { typeId: 'trial-balance', optionId: 'trial-balance', subtype: 'II' },
  params,
})
check(tbPayload.reportSubtype === 'II', 'trial balance subtype in body')
check(params.tbGl === true, 'G/L checkbox defaults to true')
check(tbPayload.params.gl === true, 'trial balance G/L param defaults to true')
check(!findReportType('trial-balance').options.some((o) => o.id === 'fx-revaluations'), 'fx-revaluations option removed from trial-balance')
const standardOption = findReportOption(findReportType('trial-balance'), 'trial-balance')
check(standardOption.subtypes.map((s) => s.value).join('|') === 'I|II|III', 'standard subtype stable values retained')
check(
  standardOption.subtypes.map((s) => s.label).join('|') ===
    'Closing Balances Only|Activity Detail — Accounts with Transactions|Full Account Listing — All Accounts',
  'standard subtype descriptive labels',
)
check(reportSubtypeLabel(standardOption, 'II') === 'Activity Detail — Accounts with Transactions', 'standard subtype label lookup')
check(tbPayload.params.startDate === '2026-10-01' && tbPayload.params.endDate === '2026-10-15', 'trial balance dates in body')
check(tbPayload.params.accountScope === 'with-transactions' && tbPayload.params.revalue === true, 'trial balance scope/flags in body')
check(tbPayload.params.costCenterId === center && tbPayload.params.accountId === account, 'trial balance OU/account in body')

// Revalue sends the rates entered in the modal, and only with Revalue.
const revalued = (tbRevalue) => buildReportGenerationRequest({
  accountingUnitId: unit, selection: { typeId: 'trial-balance', optionId: 'trial-balance', subtype: 'I' },
  params: { ...params, tbRevalue }, revalueRates: { USD: '11.2500' },
})
check(!('rates' in revalued(false).params), 'no rates without Revalue')
check(validateReportGenerationRequest(revalued(true)).params.rates.USD === '11.2500', 'entered rates validate')
check(Object.keys(validateReportGenerationRequest(tbPayload).params.rates).length === 0, 'Revalue without rates asks for the current ones')
for (const rates of [{ USD: '0' }, { USD: '-1' }, { USD: '1e3' }, { USD: 11 }, { USD: '1.00000000001' }, { DOLLAR: '11' }, { '': '11' }, ['11'], 'USD'])
  assert.throws(() => validateReportGenerationRequest({ ...tbPayload, params: { ...tbPayload.params, rates } }), /xchange rate/), checks++

// Validation accepts the built payloads and normalizes defaults.
const chart = validateReportGenerationRequest(chartPayload)
check(chart.reportOption.id === 'chart-of-accounts' && Object.keys(chart.params).length === 0, 'chart request validates')
const tb = validateReportGenerationRequest({
  ...tbPayload,
  params: { startDate: '2026-10-01', endDate: '2026-10-31', costCenterId: 'unassigned' },
})
check(tb.params.accountScope === 'all' && tb.params.gl === true && tb.params.costCenterId === 'unassigned', 'trial balance defaults + unassigned center')
check(tb.reportSubtype === 'II', 'validated subtype retained')
const prior = validateReportGenerationRequest(buildReportGenerationRequest({
  accountingUnitId: unit,
  selection: { typeId: 'balance-sheet', optionId: 'prior-period', subtype: 'I' },
  params: { ...params, selectedPeriodId: period },
}))
check(JSON.stringify(prior.params) === JSON.stringify({ costCenterId: center, selectedPeriodId: period }), 'balance-sheet prior period takes a period and OU only')

// Balance sheets: params per option, exactly as specified.
const sheetType = findReportType('balance-sheet')
check(sheetType.options.map((o) => o.label).join('|') === 'Standard Balance Sheet|Prior Period|Comparative Balance Sheet', 'balance sheet option names')
check(sheetType.options.map((o) => o.subtypes.map((s) => s.value).join(',')).join('|') === 'I,II,III|I,II|', 'balance sheet sub-type stable values retained')
const sheetLabels = ['Account Detail — With Subtotals', 'Summary — Main Headings Only', 'Expanded Summary — All Headings']
check(sheetType.options.map((o) => o.subtypes.map((s) => s.label).join(',')).join('|') === `${sheetLabels.join(',')}|${sheetLabels.slice(0, 2).join(',')}|`, 'balance sheet sub-type descriptive labels')
const sheetPayload = (optionId, subtype, extra = {}) => buildReportGenerationRequest({
  accountingUnitId: unit,
  selection: { typeId: 'balance-sheet', optionId, subtype },
  params: { ...params, selectedPeriodId: period, ...extra },
})
for (const subtype of ['I', 'II', 'III']) {
  const payload = sheetPayload('balance-sheet', subtype)
  check(JSON.stringify(payload.params) === JSON.stringify({ endDate: '2026-10-15', costCenterId: center, gl: true, ar: false, ap: false }), `standard balance sheet ${subtype} params`)
  check(validateReportGenerationRequest(payload).reportSubtype === subtype, `standard balance sheet ${subtype} validates`)
}
check(validateReportGenerationRequest(sheetPayload('balance-sheet', 'I', { bsGl: false, bsAr: true })).params.gl === false, 'standard balance sheet G/L box can be cleared')
const months = sheetPayload('comparative-balance-sheet', '')
check(JSON.stringify(months.params) === JSON.stringify({ firstMonth: '2025-10', secondMonth: '2026-10', costCenterId: center, accountScope: 'all' }), 'comparative params default to the same month last year')
check(validateReportGenerationRequest(sheetPayload('comparative-balance-sheet', '', { bsAccountScope: 'with-transactions' })).params.accountScope === 'with-transactions', 'comparative validates')
throws(() => validateReportGenerationRequest({ ...months, params: { ...months.params, secondMonth: '2026-13' } }), 'invalid month rejected')
throws(() => validateReportGenerationRequest({ ...months, params: { ...months.params, secondMonth: '2025-10' } }), 'same month twice rejected')
throws(() => validateReportGenerationRequest({ ...months, params: { ...months.params, accountScope: 'some' } }), 'invalid comparative scope rejected')
throws(() => validateReportGenerationRequest({ ...sheetPayload('balance-sheet', 'I'), params: { endDate: '2026-10-15', accountId: account } }), 'balance sheet has no account param')
throws(() => validateReportGenerationRequest({ ...sheetPayload('prior-period', 'I'), reportSubtype: 'III' }), 'prior period has no sub-type III')
const tbPriorPayload = buildReportGenerationRequest({
  accountingUnitId: unit,
  selection: { typeId: 'trial-balance', optionId: 'prior-period', subtype: '' },
  params: { ...params, selectedPeriodId: period, priorWithoutTransactions: true },
})
check(tbPriorPayload.reportSubtype === '', 'trial-balance prior period has no subtype')
check(tbPriorPayload.params.selectedPeriodId === period && tbPriorPayload.params.withoutTransactions === true, 'trial-balance prior period params in body')
check(tbPriorPayload.params.accountId === account && tbPriorPayload.params.costCenterId === center, 'trial-balance prior period account/center in body')
const tbPrior = validateReportGenerationRequest(tbPriorPayload)
check(tbPrior.reportSubtype === '' && tbPrior.params.selectedPeriodId === period && tbPrior.params.withoutTransactions === true, 'trial-balance prior period validates')

// Validation rejects anything outside the catalogue contract.
throws(() => validateReportGenerationRequest(null), 'non-object rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, url: 'x' }), 'unknown top-level field rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, accountingUnitId: 'not-a-uuid' }), 'invalid unit rejected')
throws(() => validateReportGenerationRequest({ ...chartPayload, reportSubtype: 'I' }), 'subtype on parameter-free option rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, reportSubtype: 'IV' }), 'unknown subtype rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, params: { ...tbPayload.params, evil: true } }), 'unknown param rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, params: { ...tbPayload.params, endDate: '2026-09-30' } }), 'end before start rejected')
throws(() => validateReportGenerationRequest({ ...tbPayload, params: { ...tbPayload.params, accountId: 'cash' } }), 'invalid account id rejected')
throws(() => validateReportGenerationRequest({
  accountingUnitId: unit,
  reportTypeId: 'trial-balance',
  reportOptionId: 'prior-period',
  reportSubtype: '',
  params: { accountId: '', costCenterId: '' },
}), 'prior period without selected period rejected')
throws(() => validateReportGenerationRequest({
  accountingUnitId: unit,
  reportTypeId: 'trial-balance',
  reportOptionId: 'fx-revaluations',
  reportSubtype: 'I',
  params: { startDate: '2026-10-01', endDate: '2026-10-15' },
}), 'removed fx-revaluations report option rejected')

// Page contract: POST generation, memory-only selection, FAB + modal.
const page = fs.readFileSync('frontend/app/pages/ledger/reports/index.vue', 'utf8')
check(page.includes("method: 'POST'") && page.includes("'/api/ledger/reports/generate'"), 'page generates via POST')
check(!page.includes('?type=') && !page.includes('query: { ...route.query'), 'page never writes selection to the URL')
check(page.includes('aria-label="Configure report"'), 'configure FAB present')
check(page.includes('v-if="showConfigFab && !configModalOpen"'), 'FAB gated on selection-card visibility state')
check(page.includes('ref="reportSelectionRef"') && page.includes('rect.top <= -rect.height * 0.8'), 'FAB activates only once selection card is 80% out of view')
check(!page.includes('resultsInView'), 'FAB no longer triggered by the results section')
check(page.includes('ref="reportResultsRef"') && page.includes('scrollReportResultsIntoView()'), 'results card referenced for scroll-into-view on generate')
check(page.includes("behavior: reduceMotion ? 'auto' : 'smooth'") && page.includes("block: 'start'"), 'generate smooth-scrolls results card to the top (reduced-motion aware)')
check(page.includes('<ModalShell') && page.includes('openConfigModal') && page.includes('submitConfigModal'), 'configure modal wired')
check(page.includes('{{ subtype.label }}') && page.includes('reportSubtypeLabel(activeOption.value, selection.subtype)'), 'subtype dropdowns and summaries use descriptive labels')
check(page.includes('Object.assign(draftSelection, selection)') && page.includes('Object.assign(draftParams, params)'), 'modal preselected from current selection/params')
check(fs.existsSync('frontend/server/api/ledger/reports/generate.post.ts'), 'POST BFF endpoint exists')
check(fs.readFileSync('frontend/server/api/ledger/reports/generate.post.ts', 'utf8').includes('reportGenerationRequest'), 'POST endpoint delegates to generation service')
check(page.includes("data.kind === 'prior-period-trial-balance'") && page.includes('buildPriorPeriodTrialBalance'), 'page builds prior period trial balance')
const server = fs.readFileSync('frontend/server/utils/report-generation-api.ts', 'utf8')
check(server.includes("reportOption.id === 'prior-period'") && server.includes('kind: \'prior-period-trial-balance\''), 'server implements prior period trial balance')
check(server.includes('accountingPeriodForReport') && server.includes('through: period.endDate'), 'server resolves selected period and loads balances through its end date')
check(server.includes('/api/v1/ledger/financial-reports/balances') && !server.includes('/financial-reports`'), 'server loads posted totals, never the ledger lines')
check(!page.includes('snapshot.lines'), 'page never reads ledger lines')
const reportService = fs.readFileSync('domain_services/reports/FinancialReportService.cc', 'utf8')
check(reportService.includes("lower(btrim(b.transaction_source)) IN ('gl','general_journal','general')"), 'database snapshot query applies G/L source filter')
check(reportService.includes('round(l.base_debit_amount,6)::text') && reportService.includes('round(l.base_credit_amount,6)::text') && reportService.includes('round(l.debit_amount,6)::text') && reportService.includes('round(l.credit_amount,6)::text'), 'database snapshot rounds ledger amounts to six places')
const standardBuilder = fs.readFileSync('frontend/app/features/reports/standard-trial-balance.ts', 'utf8')
check(!standardBuilder.includes('isGeneralLedgerTransactionSource') && !standardBuilder.includes('line.source'), 'trial balance builder does not filter by transaction source')

console.log(`${checks} report generation POST checks passed`)
