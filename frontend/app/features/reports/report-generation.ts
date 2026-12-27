import type { AccountDetail } from '../ledger/account-detail-types'
import type { LedgerAccountControl } from '../ledger/setup-data'
import type { BalanceSheetChart } from './balance-sheet'
import type { GlTransactionResult } from './gl-transactions'
import type { BalanceSnapshot, PostedBalance, ReportBudget } from './financial-reports'
import type { ReportParamsState, TrialBalanceAccountScope } from './report-params'
import {
  findReportOption,
  findReportType,
  type ReportOptionDef,
  type ReportTypeDef,
} from './report-structure'

/**
 * The single POST contract between the reports page and
 * `/api/ledger/reports/generate`. Report type, option, sub-type and every
 * report parameter travel in the request body — never in the page URL.
 */
export interface ReportGenerationRequest {
  accountingUnitId: string
  reportTypeId: string
  reportOptionId: string
  reportSubtype: string
  params: Record<string, string | boolean | Record<string, string>>
}

export interface ReportGenerationParams {
  startDate?: string
  endDate?: string
  accountId?: string
  costCenterId?: string
  selectedPeriodId?: string
  accountScope?: TrialBalanceAccountScope
  revalue?: boolean
  /** New rate by currency code, with Revalue; other currencies keep their current rate. */
  rates?: Record<string, string>
  gl?: boolean
  ar?: boolean
  ap?: boolean
  withoutTransactions?: boolean
  firstMonth?: string
  secondMonth?: string
  batchNo?: string
  glLocal?: boolean
  glForeign?: boolean
}

export interface ValidatedReportGenerationRequest {
  accountingUnitId: string
  reportType: ReportTypeDef
  reportOption: ReportOptionDef
  reportSubtype: string
  params: ReportGenerationParams
}

export interface ReportAccountHead {
  id: string
  name: string
  parentId?: string | null
}

export interface ReportGenerationPeriod {
  id: string
  period: number
  beginDate: string
  endDate: string
  status: string
}

/**
 * Chart headings for the operating statements: the same account controls and
 * account heads the balance sheets group by, without the Default GL Numbers
 * earnings mappings.
 */
export interface OperatingStatementChart {
  controls: { id: string; accountHeaderName: string; accountGroupId: string; parentAccountHeaderId: string | null }[]
  heads: { id: string; name: string; parentId?: string | null }[]
}

/**
 * One amount column of a multi-column operating statement (a month of the
 * comparative, or a month/quarter of the cross tab): posted totals for the
 * column window, added up per account by the report builder.
 */
export interface OperatingStatementColumn {
  start: string
  end: string
  balances: PostedBalance[]
}

export type ReportGenerationResponse =
  | {
      implemented: true
      kind: 'chart-of-accounts'
      accounts: AccountDetail[]
      controls: LedgerAccountControl[]
      heads: ReportAccountHead[]
      currencies: { id: string; name: string; code: string }[]
      unit: { name: string; baseCurrencyId: string; timeZone: string }
      companyName: string
    }
  | {
      implemented: true
      kind: 'standard-trial-balance'
      snapshot: BalanceSnapshot
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'prior-period-trial-balance'
      snapshot: BalanceSnapshot
      unitTimeZone: string
      period: ReportGenerationPeriod
    }
  | {
      implemented: true
      kind: 'standard-balance-sheet' | 'comparative-balance-sheet'
      snapshot: BalanceSnapshot
      chart: BalanceSheetChart
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'prior-period-balance-sheet'
      snapshot: BalanceSnapshot
      chart: BalanceSheetChart
      unitTimeZone: string
      period: ReportGenerationPeriod
    }
  | {
      implemented: true
      kind: 'operating-basic'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'operating-budget'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      budgets: ReportBudget[]
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'operating-prior-period'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      unitTimeZone: string
      period: ReportGenerationPeriod
    }
  | {
      implemented: true
      kind: 'operating-expenditure'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      budgets: ReportBudget[]
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'operating-comparative'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      columns: OperatingStatementColumn[]
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'operating-revenue'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      budgets: ReportBudget[]
      unitTimeZone: string
    }
  | {
      implemented: true
      kind: 'operating-cross-tab'
      snapshot: BalanceSnapshot
      chart: OperatingStatementChart
      columns: OperatingStatementColumn[]
      /** Stable sub-type value: cumulative, q1 … q4. */
      subtype: string
      unitTimeZone: string
    }
  | {
      implemented: true
      /** GL Transactions: the backend rows, built into a report in the browser. */
      kind: 'gl-transactions'
      result: GlTransactionResult
      unitTimeZone: string
    }
  | {
      implemented: false
      reportTypeId: string
      reportOptionId: string
      reportSubtype: string
    }

export function buildReportGenerationRequest(input: {
  accountingUnitId: string
  selection: { typeId: string; optionId: string; subtype: string }
  params: ReportParamsState
  revalueRates?: Record<string, string>
}): ReportGenerationRequest {
  const { selection, params } = input
  const type = findReportType(selection.typeId)
  const option = type ? findReportOption(type, selection.optionId) : undefined
  let requestParams: ReportGenerationRequest['params'] = {}
  if (option) {
    const common = { accountId: params.accountId, costCenterId: params.costCenterId }
    switch (option.params) {
      case 'none':
        requestParams = {}
        break
      case 'trial-balance':
        requestParams = {
          startDate: params.startDate,
          endDate: params.endDate,
          ...common,
          accountScope: params.trialBalanceAccountScope,
          revalue: params.tbRevalue,
          ...(params.tbRevalue ? { rates: input.revalueRates ?? {} } : {}),
          gl: params.tbGl,
          ar: params.tbAr,
          ap: params.tbAp,
        }
        break
      case 'prior-period':
        requestParams = {
          selectedPeriodId: params.selectedPeriodId,
          ...common,
          withoutTransactions: params.priorWithoutTransactions,
        }
        break
      case 'balance-sheet':
        requestParams = {
          endDate: params.endDate,
          costCenterId: params.costCenterId,
          gl: params.bsGl,
          ar: params.bsAr,
          ap: params.bsAp,
        }
        break
      case 'balance-sheet-prior-period':
        requestParams = { selectedPeriodId: params.selectedPeriodId, costCenterId: params.costCenterId }
        break
      case 'comparative-balance-sheet':
        requestParams = {
          firstMonth: params.bsFirstMonth,
          secondMonth: params.bsSecondMonth,
          costCenterId: params.costCenterId,
          accountScope: params.bsAccountScope,
        }
        break
      case 'operating-basic':
        requestParams = {
          endDate: params.endDate,
          costCenterId: params.costCenterId,
          gl: params.osGl,
          ar: params.osAr,
          ap: params.osAp,
          withoutTransactions: params.osWithoutTransactions,
        }
        break
      case 'operating-budget':
        requestParams = {
          endDate: params.endDate,
          costCenterId: params.costCenterId,
          withoutTransactions: params.osWithoutTransactions,
        }
        break
      case 'operating-prior-period':
        requestParams = {
          selectedPeriodId: params.selectedPeriodId,
          costCenterId: params.costCenterId,
          withoutTransactions: params.osWithoutTransactions,
        }
        break
      case 'operating-expenditure':
        requestParams = { endDate: params.endDate, costCenterId: params.costCenterId }
        break
      case 'operating-comparative':
        requestParams = {
          firstMonth: params.osFirstMonth,
          secondMonth: params.osSecondMonth,
          costCenterId: params.costCenterId,
        }
        break
      case 'operating-revenue':
        requestParams = { endDate: params.endDate, costCenterId: params.costCenterId }
        break
      case 'operating-crosstab':
        requestParams = {
          endDate: params.endDate,
          costCenterId: params.costCenterId,
          gl: params.osGl,
          ar: params.osAr,
          ap: params.osAp,
          withoutTransactions: params.osWithoutTransactions,
        }
        break
      case 'gl-account-ledger':
        requestParams = {
          startDate: params.startDate,
          endDate: params.endDate,
          accountId: params.accountId,
          batchNo: params.batchNo,
          costCenterId: params.costCenterId,
          localTransactions: params.glLocalTransactions,
          foreignTransactions: params.glForeignTransactions,
        }
        break
      case 'gl-batch':
        requestParams = {
          startDate: params.startDate,
          endDate: params.endDate,
          accountId: params.accountId,
          batchNo: params.batchNo,
          costCenterId: params.costCenterId,
        }
        break
      case 'gl-org-unit-date':
        requestParams = {
          startDate: params.startDate,
          endDate: params.endDate,
          costCenterId: params.costCenterId,
        }
        break
      case 'gl-date':
        requestParams = { startDate: params.startDate, endDate: params.endDate }
        break
    }
  }
  return {
    accountingUnitId: input.accountingUnitId,
    reportTypeId: selection.typeId,
    reportOptionId: selection.optionId,
    reportSubtype: selection.subtype,
    params: requestParams,
  }
}

const uuidPattern = /^[a-f\d]{8}-(?:[a-f\d]{4}-){3}[a-f\d]{12}$/i
const datePattern = /^\d{4}-\d{2}-\d{2}$/
const accountScopes: TrialBalanceAccountScope[] = ['all', 'without-transactions', 'with-transactions']

function isRecord(value: unknown): value is Record<string, unknown> {
  return !!value && typeof value === 'object' && !Array.isArray(value)
}

function assertAllowedKeys(record: Record<string, unknown>, allowed: readonly string[], label: string) {
  const unknown = Object.keys(record).filter((key) => !allowed.includes(key))
  if (unknown.length) throw new Error(`Unknown ${label}: ${unknown.join(', ')}.`)
}

function optionalId(value: unknown, label: string, allowUnassigned = false): string {
  if (value === undefined || value === null || value === '') return ''
  if (typeof value !== 'string' || !(uuidPattern.test(value) || (allowUnassigned && value === 'unassigned')))
    throw new Error(`Select a valid ${label}.`)
  return value
}

function requiredDate(value: unknown, label: string): string {
  if (typeof value !== 'string' || !datePattern.test(value)) throw new Error(`Select a valid ${label}.`)
  const parsed = new Date(`${value}T00:00:00Z`)
  if (!Number.isFinite(parsed.getTime()) || parsed.toISOString().slice(0, 10) !== value)
    throw new Error(`Select a valid ${label}.`)
  return value
}

function requiredMonth(value: unknown, label: string): string {
  if (typeof value !== 'string' || !/^\d{4}-\d{2}$/.test(value)) throw new Error(`Select a valid ${label}.`)
  return requiredDate(`${value}-01`, label).slice(0, 7)
}

function optionalScope(value: unknown): TrialBalanceAccountScope {
  if (value === undefined) return 'all'
  if (typeof value !== 'string' || !accountScopes.includes(value as TrialBalanceAccountScope))
    throw new Error('Select a valid accounts scope.')
  return value as TrialBalanceAccountScope
}

/** Batch numbers are free text on the reports page; cap length and strip whitespace. */
function optionalBatchNo(value: unknown): string {
  if (value === undefined || value === null || value === '') return ''
  if (typeof value !== 'string' || value.length > 50) throw new Error('Enter a valid batch number.')
  return value.trim()
}

function requiredPeriodId(value: unknown): string {
  if (typeof value !== 'string' || !uuidPattern.test(value)) throw new Error('Select an accounting period.')
  return value
}

function optionalBoolean(value: unknown, label: string, defaultValue = false): boolean {
  if (value === undefined) return defaultValue
  if (typeof value !== 'boolean') throw new Error(`${label} must be true or false.`)
  return value
}

/** Same limits as the journal API: positive, up to 10 whole and 10 decimal digits. */
function optionalRates(value: unknown): Record<string, string> {
  if (value === undefined) return {}
  if (!isRecord(value) || Object.keys(value).length > 200) throw new Error('Exchange rates must be listed by currency code.')
  return Object.fromEntries(
    Object.entries(value).map(([code, rate]) => {
      if (!/^.{1,3}$/.test(code)) throw new Error('Exchange rates must be listed by currency code.')
      if (typeof rate !== 'string' || !/^\d{1,10}(\.\d{1,10})?$/.test(rate) || !/[1-9]/.test(rate))
        throw new Error(`Enter a valid exchange rate for ${code}.`)
      return [code, rate]
    }),
  )
}

export function validateReportGenerationRequest(value: unknown): ValidatedReportGenerationRequest {
  if (!isRecord(value)) throw new Error('Report request must be an object.')
  assertAllowedKeys(value, ['accountingUnitId', 'reportTypeId', 'reportOptionId', 'reportSubtype', 'params'], 'report request field')
  if (typeof value.accountingUnitId !== 'string' || !uuidPattern.test(value.accountingUnitId))
    throw new Error('Select an accounting unit.')
  if (typeof value.reportTypeId !== 'string' || typeof value.reportOptionId !== 'string')
    throw new Error('Select a report type and report option.')
  const reportType = findReportType(value.reportTypeId)
  if (!reportType) throw new Error('Unknown report type.')
  const reportOption = findReportOption(reportType, value.reportOptionId)
  if (!reportOption) throw new Error('Unknown report option for the selected report type.')
  const subtype = value.reportSubtype === undefined ? '' : value.reportSubtype
  if (typeof subtype !== 'string' || (reportOption.subtypes.length ? !reportOption.subtypes.some((item) => item.value === subtype) : subtype !== ''))
    throw new Error('Select a valid sub-type for the selected report option.')
  const rawParams = value.params === undefined ? {} : value.params
  if (!isRecord(rawParams)) throw new Error('Report params must be an object.')

  const params: ReportGenerationParams = {}
  if (reportOption.params === 'none') {
    assertAllowedKeys(rawParams, [], 'report parameter')
    return { accountingUnitId: value.accountingUnitId, reportType, reportOption, reportSubtype: subtype, params }
  }

  if (reportType.id !== 'balance-sheet') params.accountId = optionalId(rawParams.accountId, 'account')
  params.costCenterId = optionalId(rawParams.costCenterId, 'cost center', true)

  switch (reportOption.params) {
    case 'trial-balance': {
      assertAllowedKeys(rawParams, ['startDate', 'endDate', 'accountId', 'costCenterId', 'accountScope', 'revalue', 'rates', 'gl', 'ar', 'ap'], 'report parameter')
      params.startDate = requiredDate(rawParams.startDate, 'start date')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      if (params.startDate > params.endDate) throw new Error('Start date must be on or before the end date.')
      params.accountScope = optionalScope(rawParams.accountScope)
      params.revalue = optionalBoolean(rawParams.revalue, 'Revalue')
      params.rates = optionalRates(rawParams.rates)
      params.gl = optionalBoolean(rawParams.gl, 'G/L', true)
      params.ar = optionalBoolean(rawParams.ar, 'A/R')
      params.ap = optionalBoolean(rawParams.ap, 'AP')
      break
    }
    case 'prior-period': {
      assertAllowedKeys(rawParams, ['selectedPeriodId', 'accountId', 'costCenterId', 'withoutTransactions'], 'report parameter')
      params.selectedPeriodId = requiredPeriodId(rawParams.selectedPeriodId)
      params.withoutTransactions = optionalBoolean(rawParams.withoutTransactions, 'Accounts without transactions')
      break
    }
    case 'balance-sheet': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId', 'gl', 'ar', 'ap'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      params.gl = optionalBoolean(rawParams.gl, 'G/L', true)
      params.ar = optionalBoolean(rawParams.ar, 'A/R')
      params.ap = optionalBoolean(rawParams.ap, 'AP')
      break
    }
    case 'balance-sheet-prior-period': {
      assertAllowedKeys(rawParams, ['selectedPeriodId', 'costCenterId'], 'report parameter')
      params.selectedPeriodId = requiredPeriodId(rawParams.selectedPeriodId)
      break
    }
    case 'comparative-balance-sheet': {
      assertAllowedKeys(rawParams, ['firstMonth', 'secondMonth', 'costCenterId', 'accountScope'], 'report parameter')
      params.firstMonth = requiredMonth(rawParams.firstMonth, '1st month')
      params.secondMonth = requiredMonth(rawParams.secondMonth, '2nd month')
      if (params.firstMonth === params.secondMonth) throw new Error('Select two different months to compare.')
      params.accountScope = optionalScope(rawParams.accountScope)
      break
    }
    case 'operating-basic': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId', 'gl', 'ar', 'ap', 'withoutTransactions'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      params.gl = optionalBoolean(rawParams.gl, 'G/L', true)
      params.ar = optionalBoolean(rawParams.ar, 'A/R')
      params.ap = optionalBoolean(rawParams.ap, 'AP')
      params.withoutTransactions = optionalBoolean(rawParams.withoutTransactions, 'Accounts without transactions')
      break
    }
    case 'operating-budget': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId', 'withoutTransactions'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      params.withoutTransactions = optionalBoolean(rawParams.withoutTransactions, 'Accounts without transactions')
      break
    }
    case 'operating-prior-period': {
      assertAllowedKeys(rawParams, ['selectedPeriodId', 'costCenterId', 'withoutTransactions'], 'report parameter')
      params.selectedPeriodId = requiredPeriodId(rawParams.selectedPeriodId)
      params.withoutTransactions = optionalBoolean(rawParams.withoutTransactions, 'Accounts without transactions')
      break
    }
    case 'operating-expenditure': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      break
    }
    case 'operating-comparative': {
      assertAllowedKeys(rawParams, ['firstMonth', 'secondMonth', 'costCenterId'], 'report parameter')
      params.firstMonth = requiredMonth(rawParams.firstMonth, '1st month')
      params.secondMonth = requiredMonth(rawParams.secondMonth, '2nd month')
      if (params.firstMonth === params.secondMonth) throw new Error('Select two different months to compare.')
      break
    }
    case 'operating-revenue': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      break
    }
    case 'operating-crosstab': {
      assertAllowedKeys(rawParams, ['endDate', 'costCenterId', 'gl', 'ar', 'ap', 'withoutTransactions'], 'report parameter')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      params.gl = optionalBoolean(rawParams.gl, 'G/L', true)
      params.ar = optionalBoolean(rawParams.ar, 'A/R')
      params.ap = optionalBoolean(rawParams.ap, 'AP')
      params.withoutTransactions = optionalBoolean(rawParams.withoutTransactions, 'Accounts without transactions')
      break
    }
    case 'gl-account-ledger': {
      assertAllowedKeys(rawParams, ['startDate', 'endDate', 'accountId', 'batchNo', 'costCenterId', 'localTransactions', 'foreignTransactions'], 'report parameter')
      params.startDate = requiredDate(rawParams.startDate, 'start date')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      if (params.startDate > params.endDate) throw new Error('Start date must be on or before the end date.')
      params.batchNo = optionalBatchNo(rawParams.batchNo)
      params.glLocal = optionalBoolean(rawParams.localTransactions, 'Local currency transactions', true)
      params.glForeign = optionalBoolean(rawParams.foreignTransactions, 'Foreign currency transactions', true)
      if (!params.glLocal && !params.glForeign) throw new Error('Select local, foreign or both currency transactions.')
      break
    }
    case 'gl-batch': {
      assertAllowedKeys(rawParams, ['startDate', 'endDate', 'accountId', 'batchNo', 'costCenterId'], 'report parameter')
      params.startDate = requiredDate(rawParams.startDate, 'start date')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      if (params.startDate > params.endDate) throw new Error('Start date must be on or before the end date.')
      params.batchNo = optionalBatchNo(rawParams.batchNo)
      break
    }
    case 'gl-org-unit-date':
    case 'gl-date': {
      assertAllowedKeys(rawParams, reportOption.params === 'gl-date' ? ['startDate', 'endDate'] : ['startDate', 'endDate', 'costCenterId'], 'report parameter')
      params.startDate = requiredDate(rawParams.startDate, 'start date')
      params.endDate = requiredDate(rawParams.endDate, 'end date')
      if (params.startDate > params.endDate) throw new Error('Start date must be on or before the end date.')
      break
    }
  }
  return { accountingUnitId: value.accountingUnitId, reportType, reportOption, reportSubtype: subtype, params }
}
