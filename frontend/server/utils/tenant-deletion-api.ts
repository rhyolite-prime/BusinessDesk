import {
  createError,
  getCookie,
  getHeader,
  getRouterParam,
  setHeader,
  type H3Event,
} from 'h3'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { headUuid } from './account-head-api'

interface TenantDeleteResponse {
  success: boolean
  result?: { id?: string; deleted?: boolean }
  error?: { code?: string; message?: string }
}

function deletionError(error?: { code?: string; message?: string }) {
  const status: Record<string, number> = {
    validation_error: 400,
    unauthorized: 401,
    forbidden: 403,
    not_found: 404,
    conflict: 409,
  }
  const code = error?.code || ''
  const statusCode = status[code] || 503
  const statusMessages: Record<string, string> = {
    validation_error: 'Valid tenant ID required.',
    unauthorized: 'Host sign-in has expired. Sign in again.',
    forbidden: error?.message || 'Host tenant-deletion permission is required.',
    not_found: 'Tenant account not found or already deleted.',
    conflict: error?.message || 'Tenant account could not be deleted.',
  }
  return createError({
    statusCode,
    statusMessage:
      statusMessages[code] ||
      'Tenant deletion could not be confirmed. Reload before retrying.',
    data: { code: error?.code },
  })
}

/** Delete through the native tenant lifecycle API, never the account editor. */
export async function deleteTenantAccount(event: H3Event) {
  setHeader(event, 'Cache-Control', 'no-store')
  checkAuthOrigin(event)

  const id = getRouterParam(event, 'id')
  if (!id || !headUuid(id))
    throw createError({
      statusCode: 400,
      statusMessage: 'Valid tenant ID required.',
    })
  const token = getCookie(event, 'bd_host_access')
  if (!token)
    throw createError({
      statusCode: 401,
      statusMessage: 'Host sign-in is required.',
    })
  const base = String(
    useRuntimeConfig(event).ledgerApiBaseUrl ||
      useRuntimeConfig(event).authApiBaseUrl ||
      '',
  ).replace(/\/$/, '')
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: 'Tenant API is not configured.',
    })

  let response: TenantDeleteResponse
  try {
    response = await $fetch<TenantDeleteResponse>(
      `${base}/api/v1/tenants/${encodeURIComponent(id)}`,
      {
        method: 'DELETE',
        retry: 0,
        timeout: 20000,
        headers: {
          authorization: `Bearer ${token}`,
          'x-request-id': getHeader(event, 'x-request-id') || crypto.randomUUID(),
        },
      },
    )
  } catch (error: any) {
    throw deletionError(error?.response?._data?.error || error?.data?.error)
  }

  if (!response?.success) throw deletionError(response?.error)
  if (response.result?.deleted !== true || response.result.id !== id)
    throw createError({
      statusCode: 503,
      statusMessage:
        'Tenant deletion could not be confirmed. Reload before retrying.',
    })
  return response.result
}
