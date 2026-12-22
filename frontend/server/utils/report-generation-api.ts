import { createError, readBody, setHeader, type H3Event } from 'h3'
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

async function financialSnapshot(event: H3Event, accountingUnitId: string, through: string) {
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Financial reporting API is not configured.' })
  try {
    const result = await $fetch<{ success: boolean; result: any; error?: { code: string; message: string } }>(
      `${base}/api/v1/ledger/financial-reports`,
      {
        method: 'GET',
        query: { accountingUnitId, through },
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
    const detail = e?.response?._data?.error?.message
    const safe = typeof detail === 'string' && detail.startsWith('Report exceeds 50,000 posted lines') ? detail : undefined
    const messages: Record<number, string> = {
      400: 'Check the dates and report size limit.',
      401: 'Sign in again.',
      403: 'Tenant access required.',
      404: 'Active unit or base currency not found.',
    }
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage: safe || messages[status] || 'Financial report service unavailable. Verify ledger prerequisites.',
    })
  }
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
    const through = params.endDate!
    const [snapshot, unit] = await Promise.all([
      financialSnapshot(event, accountingUnitId, through),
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

  return {
    implemented: false,
    reportTypeId: reportType.id,
    reportOptionId: reportOption.id,
    reportSubtype,
  }
}
