import { createError, getHeader, getQuery, getRouterParam, readBody, setHeader, type H3Event } from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'

export type UserManagementResource = 'permissions' | 'roles' | 'user-groups' | 'users'

const UUID_PATTERN = /^[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}$/i

export async function userManagementRequest(
  event: H3Event,
  resource: UserManagementResource,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE',
  detail = false,
) {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') {
    checkAuthOrigin(event)
  }

  const { accessToken } = await requireBusinessDeskSession(event)
  const id = detail ? getRouterParam(event, 'id') : undefined
  if (detail && (!id || !UUID_PATTERN.test(id))) {
    throw createError({ statusCode: 400, statusMessage: 'Invalid identifier.' })
  }

  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) {
    throw createError({ statusCode: 503, statusMessage: 'User management API is not configured.' })
  }

  const query = method === 'GET' ? getQuery(event) : undefined
  const body = method === 'POST' || method === 'PUT' ? await readBody(event) : undefined

  try {
    const res = await $fetch<{ success: boolean; message?: string; result?: any; error?: { code?: number | string; message?: string } }>(
      `${base}/api/v1/${resource}${id ? `/${id}` : ''}`,
      {
        method,
        query,
        body,
        retry: 0,
        timeout: 15000,
        headers: {
          authorization: `Bearer ${accessToken}`,
          'x-request-id': getHeader(event, 'x-request-id') || crypto.randomUUID(),
        },
      },
    )

    if (!res?.success) {
      throw createError({
        statusCode: 400,
        statusMessage: res?.error?.message || res?.message || 'Request failed.',
        data: res?.error,
      })
    }

    return res.result ?? {}
  } catch (e: any) {
    const status = e?.response?.status || e?.statusCode || 503
    const payload = e?.response?._data || e?.data
    const backendMessage = payload?.error?.message || payload?.message || e?.statusMessage
    const fallbackMessages: Record<number, string> = {
      400: 'Invalid request payload.',
      401: 'Sign in again to continue.',
      403: 'You do not have permission to perform this action.',
      404: 'Requested record was not found.',
      409: 'A conflicting record already exists or is currently in use.',
    }
    throw createError({
      statusCode: status >= 400 && status < 600 ? status : 503,
      statusMessage: backendMessage || fallbackMessages[status] || 'User management service unavailable. Please retry.',
    })
  }
}
