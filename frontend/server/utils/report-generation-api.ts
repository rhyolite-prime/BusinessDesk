import { createError, readBody, setHeader, type H3Event } from 'h3'
import { monthEnd, type BalanceSheetChart } from '../../app/features/reports/balance-sheet'
import type { BalanceSnapshot, ReportBudget } from '../../app/features/reports/financial-reports'
import {
  crossTabMonths,
  crossTabQuarters,
} from '../../app/features/reports/operating-statement'
import {
  validateReportGenerationRequest,
  type OperatingStatementChart,
  type ReportGenerationResponse,
} from '../../app/features/reports/report-generation'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { ledgerSetupRequest } from './account-head-api'
import { glTransactionReport } from './gl-transaction-report-api'
import { companyProfileRequest } from './company-profile-api'
import { requireBusinessDeskSession } from './auth'

const pageSize = 200
const maxPages = 500

export async function allSetupPages(event: H3Event, resource: 'accounts' | 'account-controls' | 'account-heads', accountingUnitId: string) {
  const rows: any[] = []
  for (let pageNo = 1; pageNo <= maxPages; pageNo++) {
    const result = await ledgerSetupRequest(event, resource, 'GET', {
      accountingUnitId,
      pageNo,
      pageSize,
      query: '',
    }, undefined, resource)
    if (!Array.isArray(result?.data)) throw createError({ statusCode: 503, statusMessage: 'Report data service returned an unexpected response.' })
    rows.push(...result.data)
    if (!result.data.length || pageNo >= Number(result.totalPages || pageNo)) return rows
  }
  throw createError({ statusCode: 400, statusMessage: 'This chart exceeds 100,000 records. Contact your administrator.' })
}

/** Chart headings and Default GL earnings mappings for the balance sheets. */
export async function balanceSheetChart(event: H3Event, accountingUnitId: string): Promise<BalanceSheetChart> {
  const [controls, heads, defaults] = await Promise.all([
    allSetupPages(event, 'account-controls', accountingUnitId),
    allSetupPages(event, 'account-heads', accountingUnitId),
    // Not required: without it, earnings print as an unnumbered line and the
    // report says why. The totals are the same either way.
    ledgerSetupRequest(event, 'default-gl-numbers', 'GET', { accountingUnitId }).catch(() => null),
  ])
  const mapping = defaults?.data?.[0]
  return {
    controls: controls.map(({ id, accountHeaderName, accountGroupId, parentAccountHeaderId }) => ({ id, accountHeaderName, accountGroupId, parentAccountHeaderId })),
    heads: heads.map(({ id, name, parentId }) => ({ id, name, parentId })),
    currentEarningsAccountId: String(mapping?.currentEarningsAccountId || ''),
    retainedEarningsAccountId: String(mapping?.retainedEarningsAccountId || ''),
    earningsMappingsUnavailable: !defaults,
  }
}

interface BalanceQuery {
  /** First day of the period; earlier postings are totalled separately. */
  from?: string
  /** Last posting date included. */
  through: string
  accountId?: string
  costCenterId?: string
  /** Posted G/L transaction sources only (the default). */
  gl?: boolean
  /** Also restate foreign-currency lines of the period at `rates`. */
  revalue?: boolean
  rates?: Record<string, string>
}

/** Posted totals per account: the database filters and adds up the ledger lines. */
export async function postedBalances(event: H3Event, accountingUnitId: string, query: BalanceQuery): Promise<BalanceSnapshot> {
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Financial reporting API is not configured.' })
  try {
    const result = await $fetch<{ success: boolean; result: BalanceSnapshot; error?: { code: string; message: string } }>(
      `${base}/api/v1/ledger/financial-reports/balances`,
      {
        method: 'GET',
        query: {
          accountingUnitId,
          from: query.from,
          through: query.through,
          accountId: query.accountId || undefined,
          costCenterId: query.costCenterId || undefined,
          gl: query.gl ?? true,
          ...(query.revalue ? { revalue: true, rates: JSON.stringify(query.rates ?? {}) } : {}),
        },
        headers: { authorization: `Bearer ${accessToken}` },
        retry: 0,
        timeout: 60000,
      },
    )
    if (!result.success)
      throw createError({ statusCode: result.error?.code === 'validation_error' ? 400 : result.error?.code === 'forbidden' ? 403 : 503 })
    return result.result
  } catch (e: any) {
    const status = e?.response?.status || e?.statusCode
    const messages: Record<number, string> = {
      400: 'Check the report dates and filters.',
      401: 'Sign in again.',
      403: 'Tenant access required.',
      404: 'Active unit or base currency not found.',
    }
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage: messages[status] || 'Financial report service unavailable. Verify ledger prerequisites.',
    })
  }
}

/** Chart headings for the operating statements: controls and account heads. */
async function statementChart(event: H3Event, accountingUnitId: string): Promise<OperatingStatementChart> {
  const [controls, heads] = await Promise.all([
    allSetupPages(event, 'account-controls', accountingUnitId),
    allSetupPages(event, 'account-heads', accountingUnitId),
  ])
  return {
    controls: controls.map(({ id, accountHeaderName, accountGroupId, parentAccountHeaderId }) => ({
      id,
      accountHeaderName,
      accountGroupId,
      parentAccountHeaderId,
    })),
    heads: heads.map(({ id, name, parentId }) => ({ id, name, parentId })),
  }
}

/**
 * Approved/closed monthly budgets as the financial snapshot reports them,
 * limited to months up to `through` (the same cut-off the line snapshot
 * applies). Cost-center and period scoping happen in the report builder.
 */
async function approvedBudgets(event: H3Event, accountingUnitId: string, through: string): Promise<ReportBudget[]> {
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Budget API is not configured.' })
  const cutoff = through.slice(0, 7)
  try {
    const result = await $fetch<{ success: boolean; result?: { data?: unknown[] }; error?: { code?: string; message?: string } }>(
      `${base}/api/v1/ledger/budgets`,
      {
        method: 'GET',
        query: { accountingUnitId },
        headers: { authorization: `Bearer ${accessToken}` },
        retry: 0,
        timeout: 60000,
      },
    )
    if (!result.success)
      throw createError({ statusCode: result.error?.code === 'validation_error' ? 400 : 503, statusMessage: result.error?.message || 'Budget service returned an unexpected response.' })
    const rows: ReportBudget[] = []
    for (const budget of Array.isArray(result.result?.data) ? result.result!.data! : []) {
      const record = budget as { status?: unknown; accountId?: unknown; costCenterId?: unknown; details?: unknown }
      if (!['approved', 'closed'].includes(String(record.status))) continue
      if (typeof record.accountId !== 'string') continue
      for (const detail of Array.isArray(record.details) ? record.details : []) {
        const line = detail as { year?: unknown; month?: unknown; budgetAmount?: unknown; revisedAmount?: unknown }
        const year = Number(line.year),
          month = Number(line.month)
        if (!Number.isInteger(year) || !Number.isInteger(month) || month < 1 || month > 12) continue
        const key = `${year}-${String(month).padStart(2, '0')}`
        if (key > cutoff) continue
        rows.push({
          accountId: record.accountId,
          costCenterId: typeof record.costCenterId === 'string' && record.costCenterId ? record.costCenterId : null,
          year,
          month,
          original: String(line.budgetAmount ?? '0'),
          revised: String(line.revisedAmount ?? '0'),
        })
      }
    }
    return rows
  } catch (e: any) {
    if (e?.statusCode || e?.status) throw e
    const status = e?.response?.status
    const code = e?.data?.error?.code || e?.response?._data?.error?.code
    if (code === 'schema_not_ready')
      throw createError({
        statusCode: 503,
        statusMessage: 'Budget database upgrade required. Apply migrations 011_budgets.sql, 048_budget_approval.sql, 049_budgets_cost_center.sql and 050_budget_schedule_index.sql to the backend database.',
      })
    const messages: Record<number, string> = {
      400: 'Check the report dates and budget scope.',
      401: 'Sign in again.',
      403: 'Tenant access required.',
      404: 'Active accounting unit not found.',
    }
    throw createError({ statusCode: messages[status] ? status : 503, statusMessage: messages[status] || 'Budget service unavailable. Please retry.' })
  }
}

/** First day of the calendar month containing an ISO date. */
const monthStartOf = (date: string) => `${date.slice(0, 7)}-01`

/** Last day of the YYYY-MM month. */
function monthEndOf(month: string): string {
  const date = new Date(`${month}-01T00:00:00Z`)
  date.setUTCMonth(date.getUTCMonth() + 1, 0)
  return date.toISOString().slice(0, 10)
}

/**
 * One snapshot for a multi-column report: the latest column's metadata with
 * the cost centers and posted accounts of every column. The amounts live on
 * the columns; the builder never reads `balances` for these kinds.
 */
function mergedColumnSnapshot(snapshots: BalanceSnapshot[], through: string): BalanceSnapshot {
  const base = snapshots.reduce((latest, item) => (item.through > latest.through ? item : latest), snapshots[0]!)
  const centers = new Map(snapshots.flatMap((item) => item.costCenters).map((center) => [center.id, center]))
  const posted = new Map(
    snapshots.flatMap((item) => item.postedAccounts).map((account) => [`${account.id}:${account.type}`, account]),
  )
  return { ...base, through, balances: [], costCenters: [...centers.values()], postedAccounts: [...posted.values()] }
}

/** The unit's first fiscal-year month; a missing profile means January. */
async function fiscalMonthFor(event: H3Event): Promise<number> {
  const profile = await companyProfileRequest(event, 'GET').catch((e: any) => {
    if (e?.statusCode === 404 || e?.status === 404) return null
    throw e
  })
  const month = Number((profile as { firstMonthOfFiscalYear?: unknown } | null)?.firstMonthOfFiscalYear)
  return Number.isInteger(month) && month >= 1 && month <= 12 ? month : 1
}

interface ReportAccountingPeriod {
  id: string
  period: number
  beginDate: string
  endDate: string
  status: string
}

function isValidReportDate(value: unknown): value is string {
  if (typeof value !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(value)) return false
  const parsed = new Date(`${value}T00:00:00Z`)
  return Number.isFinite(parsed.getTime()) && parsed.toISOString().slice(0, 10) === value
}

function dayAfter(date: string): string {
  const next = new Date(`${date}T00:00:00Z`)
  next.setUTCDate(next.getUTCDate() + 1)
  return next.toISOString().slice(0, 10)
}

/**
 * Resolve the selected accounting period server-side from its ID. The
 * period list API is year-scoped, so search the same window offered by the
 * reports page (with one future year for timezone/new-year edge cases).
 */
async function accountingPeriodForReport(
  event: H3Event,
  accountingUnitId: string,
  periodId: string,
): Promise<ReportAccountingPeriod> {
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Accounting period API is not configured.' })

  const currentYear = new Date().getUTCFullYear()
  const years = [currentYear + 1, currentYear, currentYear - 1, currentYear - 2]
  const settled = await Promise.allSettled(
    years.map((year) =>
      $fetch<{ success: boolean; result: any; error?: { code?: string; message?: string } }>(
        `${base}/api/v1/ledger/accounting-periods`,
        {
          method: 'GET',
          query: { accountingUnitId, year },
          headers: { authorization: `Bearer ${accessToken}` },
          retry: 0,
          timeout: 15000,
        },
      ),
    ),
  )

  let sawSuccessfulList = false
  let firstError: any
  for (const result of settled) {
    if (result.status === 'rejected') {
      firstError ||= result.reason
      continue
    }
    if (!result.value?.success || !Array.isArray(result.value.result?.items)) continue
    sawSuccessfulList = true
    const found = result.value.result.items.find(
      (item: any) => item && typeof item === 'object' && item.id === periodId,
    )
    if (!found) continue
    if (
      found.accountingUnitId !== accountingUnitId ||
      !Number.isInteger(found.period) ||
      !isValidReportDate(found.beginDate) ||
      !isValidReportDate(found.endDate) ||
      found.beginDate > found.endDate ||
      typeof found.status !== 'string' ||
      !found.status.trim()
    )
      throw createError({ statusCode: 503, statusMessage: 'Accounting period service returned an invalid period.' })
    return {
      id: periodId,
      period: found.period,
      beginDate: found.beginDate,
      endDate: found.endDate,
      status: found.status,
    }
  }

  if (sawSuccessfulList)
    throw createError({ statusCode: 400, statusMessage: 'Selected accounting period is no longer available for this accounting unit.' })

  const code = firstError?.data?.error?.code || firstError?.response?._data?.error?.code
  if (code === 'schema_not_ready')
    throw createError({
      statusCode: 503,
      statusMessage: 'Apply migration 013_accounting_period_management.sql to manage accounting periods.',
    })
  const status = firstError?.response?.status || firstError?.statusCode
  const messages: Record<number, string> = {
    400: 'Check the selected accounting unit and accounting period.',
    401: 'Sign in again.',
    403: 'Tenant access required.',
    404: 'Active accounting unit not found.',
  }
  throw createError({
    statusCode: messages[status] ? status : 503,
    statusMessage: messages[status] || 'Accounting period service unavailable. Please retry.',
  })
}

/**
 * POST-only report generation. The browser sends report type, option,
 * sub-type and params in the JSON body; this handler validates that whole
 * contract against the report catalogue, then loads only the data the
 * selected report needs from the ledger API.
 */
export async function reportGenerationRequest(event: H3Event): Promise<ReportGenerationResponse> {
  setHeader(event, 'Cache-Control', 'no-store')
  checkAuthOrigin(event)
  let validated
  try {
    validated = validateReportGenerationRequest(await readBody(event))
  } catch (e: any) {
    throw createError({ statusCode: 400, statusMessage: e?.message || 'Invalid report request.' })
  }
  const { accountingUnitId, reportType, reportOption, reportSubtype, params } = validated

  if (reportType.id === 'chart-of-accounts' && reportOption.id === 'chart-of-accounts') {
    const [accounts, controls, heads, currencies, unit, company] = await Promise.all([
      allSetupPages(event, 'accounts', accountingUnitId),
      allSetupPages(event, 'account-controls', accountingUnitId),
      allSetupPages(event, 'account-heads', accountingUnitId),
      ledgerSetupRequest(event, 'accounting-unit-currencies', 'GET', undefined, undefined, 'accounting-units'),
      ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units'),
      companyProfileRequest(event, 'GET').catch((e: any) => {
        if (e?.statusCode === 404 || e?.status === 404) return null
        throw e
      }),
    ])
    return {
      implemented: true,
      kind: 'chart-of-accounts',
      accounts,
      controls,
      heads,
      currencies,
      unit: {
        name: String(unit?.name || ''),
        baseCurrencyId: String(unit?.baseCurrencyId || ''),
        timeZone: String(unit?.timeZone || 'UTC'),
      },
      companyName: String(company?.companyName || ''),
    }
  }

  if (reportType.id === 'trial-balance' && reportOption.id === 'trial-balance') {
    const { startDate, endDate, accountId, costCenterId, gl, revalue, rates } = params
    const [snapshot, unit] = await Promise.all([
      postedBalances(event, accountingUnitId, { from: startDate, through: endDate!, accountId, costCenterId, gl, revalue, rates }),
      ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units')
        .catch(() => null),
    ])
    return {
      implemented: true,
      kind: 'standard-trial-balance',
      snapshot,
      unitTimeZone: String(unit?.timeZone || 'UTC'),
    }
  }

  if (reportType.id === 'trial-balance' && reportOption.id === 'prior-period') {
    const period = await accountingPeriodForReport(event, accountingUnitId, params.selectedPeriodId!)
    const [snapshot, unit] = await Promise.all([
      // Prior Period has no G/L checkbox: reports default to G/L transactions.
      postedBalances(event, accountingUnitId, {
        from: period.beginDate,
        through: period.endDate,
        accountId: params.accountId,
        costCenterId: params.costCenterId,
      }),
      ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units')
        .catch(() => null),
    ])
    return {
      implemented: true,
      kind: 'prior-period-trial-balance',
      snapshot,
      unitTimeZone: String(unit?.timeZone || 'UTC'),
      period,
    }
  }

  if (reportType.id === 'balance-sheet') {
    const period = reportOption.id === 'prior-period'
      ? await accountingPeriodForReport(event, accountingUnitId, params.selectedPeriodId!)
      : null
    // Comparative: the later month starts the day after the earlier month ends.
    const months = params.firstMonth && params.secondMonth ? [params.firstMonth, params.secondMonth].sort() : null
    const from = months ? dayAfter(monthEnd(months[0]!)) : undefined
    const through = period?.endDate ?? params.endDate ?? monthEnd(months![1]!)
    const [snapshot, chart, unit] = await Promise.all([
      // Only the standard report has a G/L checkbox; the others use the same
      // G/L default as the trial balance, so the two reports agree.
      postedBalances(event, accountingUnitId, { from, through, costCenterId: params.costCenterId, gl: params.gl }),
      balanceSheetChart(event, accountingUnitId),
      ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units')
        .catch(() => null),
    ])
    const data = { implemented: true as const, snapshot, chart, unitTimeZone: String(unit?.timeZone || 'UTC') }
    if (period) return { ...data, kind: 'prior-period-balance-sheet', period }
    return { ...data, kind: reportOption.id === 'balance-sheet' ? 'standard-balance-sheet' : 'comparative-balance-sheet' }
  }

  // Operating Statement reports: Basic, Budget, Prior period, Expenditure
  // Returns, Comparative, Revenue and Cross Tab. Each loads the posted
  // totals the report needs — one query per amount window for the two
  // multi-column reports, so every month/quarter column is exact — plus the
  // chart headings and, where the sample budgets, the approved budgets.
  if (reportType.id === 'operating-statement') {
    const optionId = reportOption.id
    const period =
      optionId === 'prior-period' ? await accountingPeriodForReport(event, accountingUnitId, params.selectedPeriodId!) : null
    const [chart, unit] = await Promise.all([
      statementChart(event, accountingUnitId),
      ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units').catch(
        () => null,
      ),
    ])
    const unitTimeZone = String(unit?.timeZone || 'UTC')
    const through = period?.endDate ?? params.endDate!
    const costCenterId = params.costCenterId
    const load = (from: string | undefined, to: string) =>
      postedBalances(event, accountingUnitId, { from, through: to, costCenterId, gl: params.gl })

    if (optionId === 'basic') {
      const snapshot = await load(monthStartOf(through), through)
      return { implemented: true, kind: 'operating-basic', snapshot, chart, unitTimeZone }
    }

    if (optionId === 'budget') {
      const [snapshot, budgets] = await Promise.all([
        load(monthStartOf(through), through),
        approvedBudgets(event, accountingUnitId, through),
      ])
      return { implemented: true, kind: 'operating-budget', snapshot, chart, budgets, unitTimeZone }
    }

    if (optionId === 'prior-period') {
      // Prior period has no G/L checkbox: reports default to G/L transactions.
      const snapshot = await load(period!.beginDate, period!.endDate)
      return { implemented: true, kind: 'operating-prior-period', snapshot, chart, unitTimeZone, period: period! }
    }

    if (optionId === 'expenditure-returns') {
      const [snapshot, budgets] = await Promise.all([
        load(monthStartOf(through), through),
        approvedBudgets(event, accountingUnitId, through),
      ])
      return { implemented: true, kind: 'operating-expenditure', snapshot, chart, budgets, unitTimeZone }
    }

    if (optionId === 'comparative') {
      // One query per month: the posted totals only split at the period
      // start and fiscal-year boundaries, so each month needs its own window.
      const months = [params.firstMonth!, params.secondMonth!]
      const loaded = await Promise.all(
        months.map(async (month) => {
          const start = `${month}-01`
          const end = monthEndOf(month)
          const snapshot = await postedBalances(event, accountingUnitId, { from: start, through: end, costCenterId })
          return { snapshot, column: { start, end, balances: snapshot.balances } }
        }),
      )
      return {
        implemented: true,
        kind: 'operating-comparative',
        snapshot: mergedColumnSnapshot(loaded.map((item) => item.snapshot), loaded.map((item) => item.column.end).sort().at(-1)!),
        chart,
        columns: loaded.map((item) => item.column),
        unitTimeZone,
      }
    }

    if (optionId === 'revenue') {
      const [snapshot, budgets] = await Promise.all([
        postedBalances(event, accountingUnitId, { through, costCenterId }),
        approvedBudgets(event, accountingUnitId, through),
      ])
      return { implemented: true, kind: 'operating-revenue', snapshot, chart, budgets, unitTimeZone }
    }

    if (optionId === 'cross-tab') {
      // One query per month (Cumulative) or per quarter (Quarter 1..4), so
      // every column holds exactly its own window's posted totals.
      const fiscalMonth = await fiscalMonthFor(event)
      const windows =
        reportSubtype === 'cumulative'
          ? crossTabMonths(through, fiscalMonth)
          : crossTabQuarters(through, fiscalMonth, Number(reportSubtype.slice(1)) || 0)
      const loaded = await Promise.all(
        windows.map(async (window) => {
          if (window.start > through) return null
          const end = window.end < through ? window.end : through
          const snapshot = await postedBalances(event, accountingUnitId, { from: window.start, through: end, costCenterId, gl: params.gl })
          return { snapshot, column: { start: window.start, end, balances: snapshot.balances } }
        }),
      )
      const snapshots = loaded.flatMap((item) => (item ? [item.snapshot] : []))
      const meta = snapshots.length
        ? mergedColumnSnapshot(snapshots, through)
        : await postedBalances(event, accountingUnitId, { through, costCenterId, gl: params.gl })
      return {
        implemented: true,
        kind: 'operating-cross-tab',
        snapshot: meta,
        chart,
        columns: windows.map(
          (window, index) => loaded[index]?.column ?? { start: window.start, end: window.end, balances: [] },
        ),
        subtype: reportSubtype,
        unitTimeZone,
      }
    }
  }

  if (reportType.id === 'gl-transactions') {
    const { result, unitTimeZone } = await glTransactionReport(event, validated)
    return { implemented: true, kind: 'gl-transactions', result, unitTimeZone }
  }

  return {
    implemented: false,
    reportTypeId: reportType.id,
    reportOptionId: reportOption.id,
    reportSubtype,
  }
}
