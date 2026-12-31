import {
  createError,
  getQuery,
  getRouterParam,
  readBody,
  setHeader,
  type H3Event,
} from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { headUuid } from './account-head-api'

export type AccountingPeriodOperation =
  | 'list'
  | 'create'
  | 'open'
  | 'close'
  | 'history'
  | 'closeRunStart'
  | 'closeRunList'
  | 'closeRunGet'
  | 'closeRunReview'
  | 'closeRunExecute'
  | 'closeRunCancel'

const writeOperations = [
  'create',
  'open',
  'close',
  'closeRunStart',
  'closeRunReview',
  'closeRunExecute',
  'closeRunCancel',
]
const periodOperations = [
  'open',
  'close',
  'history',
  'closeRunStart',
  'closeRunList',
  'closeRunGet',
  'closeRunReview',
  'closeRunExecute',
  'closeRunCancel',
]
const runOperations = [
  'closeRunGet',
  'closeRunReview',
  'closeRunExecute',
  'closeRunCancel',
]

export async function accountingPeriodRequest(
  event: H3Event,
  operation: AccountingPeriodOperation,
) {
  setHeader(event, 'Cache-Control', 'no-store')
  const write = writeOperations.includes(operation)
  if (write) checkAuthOrigin(event)
  const { accessToken } = await requireBusinessDeskSession(event)
  const query = getQuery(event),
    id = getRouterParam(event, 'id'),
    runId = getRouterParam(event, 'runId')
  const body = write ? await readBody(event) : undefined
  const unit = write ? body?.accountingUnitId : query.accountingUnitId
  if (
    !headUuid(unit) ||
    (periodOperations.includes(operation) && !headUuid(id)) ||
    (runOperations.includes(operation) && !headUuid(runId)) ||
    (query.accountingUnitId !== undefined && query.accountingUnitId !== unit)
  )
    throw createError({
      statusCode: 400,
      statusMessage: 'Valid accounting unit and period IDs are required.',
    })
  const suffix =
    operation === 'closeRunStart' || operation === 'closeRunList'
      ? `/${id}/close-runs`
      : operation === 'closeRunGet'
        ? `/${id}/close-runs/${runId}`
        : operation === 'closeRunReview'
          ? `/${id}/close-runs/${runId}/review`
          : operation === 'closeRunExecute'
            ? `/${id}/close-runs/${runId}/execute`
            : operation === 'closeRunCancel'
              ? `/${id}/close-runs/${runId}/cancel`
              : ['open', 'close', 'history'].includes(operation)
                ? `/${id}/${operation}`
                : ''
  const config = useRuntimeConfig(event),
    base = String(
      config.ledgerApiBaseUrl || config.authApiBaseUrl || '',
    ).replace(/\/$/, '')
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: 'Accounting period API is not configured.',
    })
  try {
    const result = await $fetch<{
      success: boolean
      result: unknown
      error?: { code: string; message?: string }
    }>(`${base}/api/v1/ledger/accounting-periods${suffix}`, {
      method: write ? 'POST' : 'GET',
      body,
      query: {
        accountingUnitId: unit,
        ...(operation === 'list' && query.year !== undefined
          ? { year: query.year }
          : {}),
      },
      retry: 0,
      timeout: 15000,
      headers: { authorization: `Bearer ${accessToken}` },
    })
    if (!result.success)
      throw createError({ statusCode: 503, data: { error: result.error } })
    return result.result
  } catch (error: any) {
    const code = error?.data?.error?.code || error?.response?._data?.error?.code
    if (code === 'schema_not_ready')
      throw createError({
        statusCode: 503,
        statusMessage:
          'Apply migrations 013_accounting_period_management.sql and 054_gl_period_closing_runs.sql to manage accounting periods.',
      })
    const byCode: Record<string, number> = {
      validation_error: 400,
      unauthorized: 401,
      forbidden: 403,
      not_found: 404,
      conflict: 409,
      blocked: 409,
      confirmation_required: 409,
    }
    const status = byCode[code] || error?.response?.status || error?.statusCode
    const serverMessage =
      error?.response?._data?.error?.message ||
      error?.data?.error?.message ||
      (typeof error?.data?.statusMessage === 'string'
        ? error.data.statusMessage
        : undefined)
    const messages: Record<number, string> = {
      400: 'Check the period code (YYYYMM), real ordered dates, current version and a reason of 1–500 bytes. Status and audit fields cannot be supplied.',
      401: 'Sign in again to continue.',
      403: 'This operation is not permitted.',
      404: 'The live accounting unit or period was not found.',
      409: 'Period changed, is locked, has overlapping dates, or its code already exists. Refresh and review existing periods.',
    }
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage:
        status === 409 && serverMessage
          ? serverMessage
          : messages[status] ||
            'Accounting period service unavailable. Please retry.',
    })
  }
}
