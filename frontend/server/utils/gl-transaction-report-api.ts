import { createError, type H3Event } from 'h3'
import type { GlTransactionResult } from '../../app/features/reports/gl-transactions'
import type { ValidatedReportGenerationRequest } from '../../app/features/reports/report-generation'
import { ledgerSetupRequest } from './account-head-api'
import { requireBusinessDeskSession } from './auth'

/**
 * Runs one GL transaction report on the backend (one server-side SQL statement
 * per report). The browser only receives the finished rows and totals.
 */
export async function glTransactionReport(
  event: H3Event,
  request: ValidatedReportGenerationRequest,
): Promise<{ result: GlTransactionResult; unitTimeZone: string }> {
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'GL transaction report API is not configured.' })

  const { accountingUnitId, reportOption, reportSubtype, params } = request
  // Only the filters the option offers are sent; the backend ignores the rest.
  const query: Record<string, string | boolean> = {
    option: reportOption.id,
    subtype: reportSubtype,
    accountingUnitId,
    startDate: params.startDate ?? '',
    endDate: params.endDate ?? '',
    localTransactions: params.glLocal ?? true,
    foreignTransactions: params.glForeign ?? true,
  }
  if (params.accountId) query.accountId = params.accountId
  if (params.batchNo) query.batchNo = params.batchNo
  if (params.costCenterId) query.costCenterId = params.costCenterId

  const unitTimeZone = await ledgerSetupRequest(event, `accounting-units/${accountingUnitId}`, 'GET', undefined, undefined, 'accounting-units')
    .then((unit: any) => String(unit?.timeZone || 'UTC'))
    .catch(() => 'UTC')

  try {
    const response = await $fetch<{ success: boolean; result?: GlTransactionResult; error?: { code?: string; message?: string } }>(
      `${base}/api/v1/ledger/gl-transactions/reports`,
      {
        method: 'GET',
        query,
        headers: { authorization: `Bearer ${accessToken}` },
        retry: 0,
        timeout: 60000,
      },
    )
    if (!response.success || !response.result) {
      throw createError({ statusCode: response.error?.code === 'validation_error' ? 400 : 503, statusMessage: response.error?.message || 'GL transaction report service unavailable.' })
    }
    return { result: response.result, unitTimeZone }
  } catch (e: any) {
    if (e?.statusCode) throw e
    const status: number | undefined = e?.response?.status
    const messages: Record<number, string> = {
      400: 'Check the report dates and filters.',
      401: 'Sign in again.',
      403: 'Tenant access required.',
      404: 'Active unit or base currency not found.',
    }
    throw createError({
      statusCode: status && messages[status] ? status : 503,
      statusMessage: (status && messages[status]) || 'GL transaction report service unavailable. Verify ledger prerequisites.',
    })
  }
}
