import { createError, readBody, setHeader, type H3Event } from 'h3'
import { monthEnd, type BalanceSheetChart } from '../../app/features/reports/balance-sheet'
import type { BalanceSnapshot } from '../../app/features/reports/financial-reports'
import {
  validateReportGenerationRequest,
  type ReportGenerationResponse,
} from '../../app/features/reports/report-generation'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { ledgerSetupRequest } from './account-head-api'
import { companyProfileRequest } from './company-profile-api'
import { requireBusinessDeskSession } from './auth'

const pageSize = 200
const maxPages = 500

async function allSetupPages(event: H3Event, resource: 'accounts' | 'account-controls' | 'account-heads', accountingUnitId: string) {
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
async function balanceSheetChart(event: H3Event, accountingUnitId: string): Promise<BalanceSheetChart> {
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
async function postedBalances(event: H3Event, accountingUnitId: string, query: BalanceQuery): Promise<BalanceSnapshot> {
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

  return {
    implemented: false,
    reportTypeId: reportType.id,
    reportOptionId: reportOption.id,
    reportSubtype,
  }
}
