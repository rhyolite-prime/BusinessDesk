import {
  createError,
  readMultipartFormData,
  setHeader,
  type H3Event,
} from 'h3'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { requireBusinessDeskSession } from './auth'

interface Envelope<T> {
  success: boolean
  result?: T
  error?: { code?: string; message?: string }
}

interface RequestOptions {
  method?: 'GET' | 'POST' | 'DELETE'
  query?: Record<string, unknown>
  body?: FormData | Record<string, unknown>
  timeout?: number
}

function apiBase(event: H3Event) {
  const config = useRuntimeConfig(event)
  return String(config.reconciliationApiBaseUrl || config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
}

function upstreamError(error: any) {
  const status = error?.response?.status || error?.statusCode || 503
  const data = error?.response?._data || error?.data
  const message = data?.error?.message || data?.statusMessage || error?.statusMessage || 'Reconciliation service is unavailable.'
  const code = data?.error?.code || data?.code || 'RECONCILIATION_UNAVAILABLE'
  const preserved = [400, 401, 403, 404, 409].includes(status) ? status : status === 422 ? 400 : 503
  return createError({ statusCode: preserved, statusMessage: message, data: { code } })
}

export async function reconciliationRequest<T>(event: H3Event, path: string, options: RequestOptions = {}): Promise<T> {
  const method = options.method || 'GET'
  if (method !== 'GET') checkAuthOrigin(event)
  const { accessToken } = await requireBusinessDeskSession(event)
  const base = apiBase(event)
  if (!base) {
    throw createError({
      statusCode: 503,
      statusMessage: 'Reconciliation API is not configured.',
      data: { code: 'RECONCILIATION_API_UNAVAILABLE' },
    })
  }
  setHeader(event, 'Cache-Control', 'no-store')
  let response: Envelope<T>
  try {
    response = await $fetch<Envelope<T>>(`${base}/api/v1/ledger/reconciliation${path}`, {
      method,
      query: options.query,
      body: options.body,
      headers: { authorization: `Bearer ${accessToken}` },
      retry: 0,
      timeout: options.timeout || (method === 'POST' ? 30_000 : 20_000),
    })
  } catch (error) {
    throw upstreamError(error)
  }
  if (!response?.success) {
    throw createError({
      statusCode: 502,
      statusMessage: response?.error?.message || 'Reconciliation service returned an invalid response.',
      data: { code: response?.error?.code || 'INVALID_RECONCILIATION_RESPONSE' },
    })
  }
  return response.result as T
}

/** Convert Nitro's multipart parts back into a standards-based FormData body. */
export async function reconciliationForm(event: H3Event): Promise<FormData> {
  const parts = await readMultipartFormData(event)
  if (!parts?.length) throw createError({ statusCode: 400, statusMessage: 'No reconciliation files were uploaded.' })
  const form = new FormData()
  for (const part of parts) {
    if (!part.name) continue
    if (part.filename) {
      const bytes = new Uint8Array(part.data)
      form.append(part.name, new Blob([bytes], { type: part.type || 'application/octet-stream' }), part.filename)
    } else {
      form.append(part.name, part.data.toString('utf8'))
    }
  }
  return form
}
