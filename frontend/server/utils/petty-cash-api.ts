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

const uuidPattern = /^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i

// The ledger services answer with user-facing, non-technical messages for these
// codes; anything else is replaced by a fixed message below so database or
// transport internals never reach the browser.
const internalShape =
  /[\n\r\t]|\bsql\b|\bpg_|postgres|constraint|syntax error|\brelation\b|\btable\b|\bcolumn\b|stack trace/i

function safeDetail(code: unknown, message: unknown) {
  if (code !== 'validation_error' && code !== 'conflict') return ''
  if (typeof message !== 'string') return ''
  const text = message.trim()
  if (!text || text.length > 400 || internalShape.test(text)) return ''
  return text
}

function upstreamError(error: { code?: unknown; message?: unknown } | undefined) {
  const codes: Record<string, number> = {
    validation_error: 400,
    unauthorized: 401,
    forbidden: 403,
    not_found: 404,
    conflict: 409,
    approval_required: 409,
  }
  const code = typeof error?.code === 'string' ? error.code : ''
  const detail = safeDetail(code, error?.message)
  throw createError({
    statusCode: codes[code] || 503,
    statusMessage: detail || undefined,
    data: { code },
  })
}

async function upstreamBase(event: H3Event, label: string) {
  const config = useRuntimeConfig(event)
  const base = String(
    config.ledgerApiBaseUrl || config.authApiBaseUrl || '',
  ).replace(/\/$/, '')
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: `${label} API is not configured.`,
    })
  return base
}

interface PettyCashCall {
  event: H3Event
  method: 'GET' | 'POST' | 'PUT' | 'DELETE'
  path: string
  label: string
  fallback: string
  body?: any
  query?: Record<string, unknown>
}

async function call({
  event,
  method,
  path,
  label,
  fallback,
  body,
  query,
}: PettyCashCall) {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') checkAuthOrigin(event)
  const { accessToken } = await requireBusinessDeskSession(event)
  const base = await upstreamBase(event, label)
  let response: {
    success: boolean
    result: any
    error?: { code?: string; message?: string }
  }
  try {
    response = await $fetch(`${base}${path}`, {
      method,
      body,
      query,
      retry: 0,
      timeout: 20000,
      headers: { authorization: `Bearer ${accessToken}` },
    })
  } catch (error: any) {
    // A rejected HTTP status still carries the service envelope.
    const envelope = error?.data ?? error?.response?._data
    if (envelope && typeof envelope === 'object' && envelope.success === false)
      upstreamError(envelope.error)
    const status = error?.response?.status ?? error?.statusCode
    const codes: Record<number, string> = {
      400: 'Check the petty cash details and try again.',
      401: 'Sign in again to continue.',
      403: 'Tenant access is required for petty cash.',
      404: 'This petty cash record is no longer available.',
      409: 'The petty cash record changed, or a posting rule prevents this action.',
    }
    if (status && codes[status])
      throw createError({ statusCode: status, statusMessage: codes[status] })
    throw createError({
      statusCode: 503,
      statusMessage: `${fallback} Please retry.`,
    })
  }
  if (!response?.success) upstreamError(response?.error)
  return response.result
}

/**
 * Petty cash recipient directory proxy: /api/ledger/petty-cash-recipients.
 * Session bearer tokens stay server-side; no demo fallback exists here.
 */
export async function pettyCashRecipientRequest(
  event: H3Event,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE',
  mode: 'list' | 'detail' = 'list',
) {
  const id = getRouterParam(event, 'id')
  const query = getQuery(event)
  if (mode === 'detail' && !uuidPattern.test(String(id || '')))
    throw createError({
      statusCode: 400,
      statusMessage: 'Invalid petty cash recipient ID.',
    })
  const body =
    method === 'POST' || method === 'PUT' || method === 'DELETE'
      ? await readBody(event).catch(() => ({}))
      : undefined
  const unit = mode === 'list' ? query.accountingUnitId : body?.accountingUnitId
  if (unit !== undefined && unit !== '' && !uuidPattern.test(String(unit)))
    throw createError({
      statusCode: 400,
      statusMessage: 'Select a business before managing petty cash recipients.',
    })
  const path = `/api/v1/ledger/petty-cash-recipients${mode === 'detail' ? `/${id}` : ''}`
  return call({
    event,
    method,
    path,
    label: 'Petty cash recipient',
    fallback: 'Petty cash recipient service unavailable.',
    body,
    query:
      mode === 'list' && method === 'GET'
        ? { accountingUnitId: String(unit || '') }
        : undefined,
  })
}

/**
 * Petty cash batch proxy: register, entry form, GL posting.
 * /api/ledger/petty-cash, /api/ledger/petty-cash/{id}, .../post.
 */
export async function pettyCashRequest(
  event: H3Event,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE',
  mode:
    | 'list'
    | 'detail'
    | 'options'
    | 'next-number'
    | 'create'
    | 'update'
    | 'delete'
    | 'post' = 'list',
) {
  const id = getRouterParam(event, 'id')
  const query = getQuery(event)
  if (
    (mode === 'detail' || mode === 'update' || mode === 'delete' || mode === 'post') &&
    !uuidPattern.test(String(id || ''))
  )
    throw createError({
      statusCode: 400,
      statusMessage: 'Invalid petty cash batch ID.',
    })
  const body =
    method === 'POST' || method === 'PUT' || method === 'DELETE'
      ? await readBody(event).catch(() => ({}))
      : undefined
  const unit =
    mode === 'list' || mode === 'detail' || mode === 'options' || mode === 'next-number'
      ? query.accountingUnitId
      : body?.accountingUnitId ?? query.accountingUnitId
  if (!uuidPattern.test(String(unit || '')))
    throw createError({
      statusCode: 400,
      statusMessage: 'Select a business before using petty cash.',
    })
  const route =
    mode === 'options'
      ? '/options'
      : mode === 'next-number'
        ? '/next-number'
        : mode === 'detail' || mode === 'update' || mode === 'delete'
          ? `/${id}`
          : mode === 'post'
            ? `/${id}/post`
            : ''
  const listQuery =
    mode === 'list' && method === 'GET'
      ? {
          accountingUnitId: String(unit),
          ...(query.status ? { status: String(query.status) } : {}),
          ...(query.search ? { search: String(query.search) } : {}),
          ...(query.dateFrom ? { dateFrom: String(query.dateFrom) } : {}),
          ...(query.dateTo ? { dateTo: String(query.dateTo) } : {}),
          ...(query.pageNo ? { pageNo: String(query.pageNo) } : {}),
          ...(query.pageSize ? { pageSize: String(query.pageSize) } : {}),
        }
      : { accountingUnitId: String(unit) }
  return call({
    event,
    method,
    path: `/api/v1/ledger/petty-cash${route}`,
    label: 'Petty cash',
    fallback: 'Petty cash service unavailable.',
    body,
    query: method === 'GET' ? listQuery : undefined,
  })
}
