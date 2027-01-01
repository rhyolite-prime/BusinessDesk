import { createError, getCookie, getQuery, readBody, setHeader, type H3Event } from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'

// Same-origin BFF adapter for the payroll processing, scheduling and float
// account API. Everything is allow-listed: a browser request can only reach the
// C++ paths enumerated here, always as GET/POST/PUT/DELETE, and always scoped to
// one business (accounting unit).

const uuidPattern = /^[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}$/i

const tenantRoutes: Record<string, { method: string; path: string; page?: boolean }> = {
  'GET checklist': { method: 'GET', path: 'payroll-processing/checklist' },
  'GET runs': { method: 'GET', path: 'payroll-processing/runs', page: true },
  'POST runs': { method: 'POST', path: 'payroll-processing/runs' },
  'GET run': { method: 'GET', path: 'payroll-processing/runs' },
  'GET posting': { method: 'GET', path: 'payroll-processing/runs' },
  'POST post': { method: 'POST', path: 'payroll-processing/runs' },
  'GET posting-accounts': { method: 'GET', path: 'payroll-processing/posting-accounts' },
  'PUT posting-accounts': { method: 'PUT', path: 'payroll-processing/posting-accounts' },
  'GET special-earnings': { method: 'GET', path: 'payroll-processing/special-earnings' },
  'POST special-earnings': { method: 'POST', path: 'payroll-processing/special-earnings' },
  'GET special-earning': { method: 'GET', path: 'payroll-processing/special-earnings' },
  'PUT special-earning': { method: 'PUT', path: 'payroll-processing/special-earnings' },
  'DELETE special-earning': { method: 'DELETE', path: 'payroll-processing/special-earnings' },
  'POST special-earning-preview': { method: 'POST', path: 'payroll-processing/special-earnings' },
  'POST special-earning-process': { method: 'POST', path: 'payroll-processing/special-earnings' },
  'GET schedules': { method: 'GET', path: 'payroll-processing/schedules' },
  'POST schedules': { method: 'POST', path: 'payroll-processing/schedules' },
  'PUT schedule': { method: 'PUT', path: 'payroll-processing/schedules' },
  'DELETE schedule': { method: 'DELETE', path: 'payroll-processing/schedules' },
  'POST run-now': { method: 'POST', path: 'payroll-processing/schedules' },
  'GET float': { method: 'GET', path: 'payroll-float/account' },
  'GET float-transactions': { method: 'GET', path: 'payroll-float/transactions' },
  'POST fund': { method: 'POST', path: 'payroll-float/fund' },
  'POST payout': { method: 'POST', path: 'payroll-float/payout' },
}

const hostRoutes: Record<string, { method: string; path: string }> = {
  'GET fee': { method: 'GET', path: 'host/payroll-float-fee' },
  'PUT fee': { method: 'PUT', path: 'host/payroll-float-fee' },
}

const statusForCode: Record<string, number> = {
  validation_error: 400,
  unauthorized: 401,
  forbidden: 403,
  not_found: 404,
  conflict: 409,
}

const failureMessages: Record<number, string> = {
  400: 'Check the payroll processing fields and try again.',
  401: 'Sign in again to continue.',
  403: 'You do not have permission to run payroll for this business.',
  404: 'That payroll record is no longer available.',
  409: 'The payroll run conflicts with the current state. Refresh and try again.',
}

function apiBase(event: H3Event): string {
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base)
    throw createError({ statusCode: 503, statusMessage: 'Payroll API is not configured.' })
  return base
}

function routeFor(table: Record<string, { method: string; path: string; page?: boolean }>, method: string, key: string) {
  const route = table[`${method} ${key}`]
  if (!route)
    throw createError({ statusCode: 400, statusMessage: 'Unsupported payroll operation.' })
  return route
}

async function upstream(
  event: H3Event,
  path: string,
  method: string,
  token: string,
  query: Record<string, unknown>,
  body?: Record<string, unknown>,
) {
  setHeader(event, 'Cache-Control', 'no-store')
  try {
    const response = await $fetch<{
      success: boolean
      result?: unknown
      error?: { code?: string; message?: string }
    }>(`${apiBase(event)}/api/v1/${path}`, {
      method: method as 'GET' | 'POST' | 'PUT' | 'DELETE',
      query,
      body: method === 'GET' ? undefined : body,
      retry: 0,
      timeout: 30000,
      headers: {
        authorization: `Bearer ${token}`,
        'x-request-id': String(query.requestId || '') || crypto.randomUUID(),
      },
    })
    if (!response?.success) {
      const code = response?.error?.code || ''
      const status = statusForCode[code] || 503
      throw createError({
        statusCode: status,
        statusMessage:
          response?.error?.message ||
          failureMessages[status] ||
          'Payroll processing service unavailable. Please retry.',
      })
    }
    return response.result
  } catch (error: unknown) {
    if ((error as { statusCode?: number })?.statusCode && !(error as { response?: unknown })?.response)
      throw error
    const e = error as {
      response?: { status?: number }
      statusCode?: number
      data?: { error?: { message?: string } }
    }
    const status = e.response?.status || e.statusCode || 503
    console.error(
      `[payroll-processing] ${method} ${path} upstream failed (status ${status}):`,
      e.data?.error?.message || (error as Error)?.message || error,
    )
    throw createError({
      statusCode: failureMessages[status] ? status : 503,
      statusMessage:
        e.data?.error?.message || failureMessages[status] || 'Payroll processing service unavailable. Please retry.',
    })
  }
}

function requestBody(body: unknown): Record<string, unknown> {
  if (!body || typeof body !== 'object' || Array.isArray(body))
    return {}
  return body as Record<string, unknown>
}

/** Business-scoped call from a signed-in tenant user. */
export async function payrollProcessingRequest<T = unknown>(
  event: H3Event,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE',
  key: string,
  options: { id?: string; action?: string; query?: Record<string, unknown>; body?: unknown } = {},
): Promise<T> {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') checkAuthOrigin(event)
  const route = routeFor(tenantRoutes, method, key)
  const { accessToken } = await requireBusinessDeskSession(event)

  const id = String(options.id || '')
  if (id && !uuidPattern.test(id))
    throw createError({ statusCode: 400, statusMessage: 'Invalid payroll record ID.' })
  const action = String(options.action || '')
  if (action && action !== 'run-now' && action !== 'preview' && action !== 'process')
    throw createError({ statusCode: 400, statusMessage: 'Invalid payroll action.' })

  const query = { ...getQuery(event), ...(options.query || {}) }
  const accountingUnitId = String(query.accountingUnitId || '')
  if (!uuidPattern.test(accountingUnitId))
    throw createError({
      statusCode: 400,
      statusMessage: 'Select a business before running payroll.',
    })

  const segments = [route.path]
  if (id) segments.push(encodeURIComponent(id))
  if (action) segments.push(action)
  if (key === 'GET posting' && id) segments.push('posting')

  const body = method === 'GET' ? undefined : requestBody(options.body ?? (await readBody(event).catch(() => ({}))))
  return upstream(event, segments.join('/'), route.method, accessToken, { ...query, accountingUnitId }, body) as Promise<T>
}

/** Host-administrator call (platform fee settings). */
export async function payrollHostFeeRequest<T = unknown>(
  event: H3Event,
  method: 'GET' | 'PUT',
  body?: unknown,
): Promise<T> {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') checkAuthOrigin(event)
  const route = routeFor(hostRoutes, method, 'fee')
  const token = getCookie(event, 'bd_host_access')
  if (!token)
    throw createError({ statusCode: 401, statusMessage: 'Host sign-in is required.' })
  return upstream(
    event,
    route.path,
    route.method,
    token,
    {},
    method === 'GET' ? undefined : requestBody(body ?? (await readBody(event).catch(() => ({})))),
  ) as Promise<T>
}

export { requestBody as payrollRequestBody }
