import {
  createError,
  getCookie,
  getHeader,
  readBody,
  setHeader,
  type H3Event,
} from 'h3'
import { checkAuthOrigin } from '../../../../layers/shared/server/utils/tenant-auth'

const allowedFields = new Set([
  'tenancyName',
  'name',
  'adminEmailAddress',
  'defaultCurrencyId',
  'connectionString',
  'account',
])

function upstreamError(error: any): never {
  const detail = error?.data?.error || error?.response?._data?.error
  const code = detail?.code as string | undefined
  const status =
    (
      {
        validation_error: 400,
        unauthorized: 401,
        forbidden: 403,
        not_found: 404,
        conflict: 409,
      } as Record<string, number>
    )[code || ''] || (error?.response?.status === 401 ? 401 : 503)
  const message =
    code === 'schema_not_ready'
      ? 'Account database upgrade required: apply migration 018.'
      : status === 503
        ? 'Tenant onboarding service unavailable. No successful creation is assumed.'
        : String(detail?.message || 'Tenant onboarding was not completed.')
  throw createError({ statusCode: status, statusMessage: message, data: { code } })
}

export default defineEventHandler(async (event: H3Event) => {
  setHeader(event, 'Cache-Control', 'no-store')
  setHeader(event, 'Pragma', 'no-cache')
  checkAuthOrigin(event)
  const token = getCookie(event, 'bd_host_access')
  if (!token)
    throw createError({ statusCode: 401, statusMessage: 'Host sign-in is required.' })

  const body = await readBody<Record<string, unknown>>(event)
  if (
    !body ||
    typeof body !== 'object' ||
    Array.isArray(body) ||
    Object.keys(body).some((key) => !allowedFields.has(key)) ||
    !body.account ||
    typeof body.account !== 'object' ||
    Array.isArray(body.account)
  )
    throw createError({
      statusCode: 400,
      statusMessage: 'Organization details and account settings are required.',
    })
  for (const field of [
    'tenancyName',
    'name',
    'adminEmailAddress',
    'defaultCurrencyId',
    'connectionString',
  ]) {
    const value = body[field]
    if (
      value !== undefined &&
      typeof value !== 'string' &&
      !(field === 'connectionString' && value === null)
    )
      throw createError({
        statusCode: 400,
        statusMessage: `${field} must be a string${field === 'connectionString' ? ' or null' : ''}.`,
      })
  }

  const config = useRuntimeConfig(event)
  const base = String(
    config.ledgerApiBaseUrl || config.authApiBaseUrl || '',
  ).replace(/\/$/, '')
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: 'Tenant onboarding API is not configured.',
    })

  let response: {
    success: boolean
    result: unknown
    error?: { code: string; message: string }
  }
  try {
    response = await $fetch<typeof response>(
      `${base}/api/v1/host/tenant-onboarding`,
      {
        method: 'POST',
        body,
        headers: {
          authorization: `Bearer ${token}`,
          'x-request-id': getHeader(event, 'x-request-id') || crypto.randomUUID(),
        },
        retry: 0,
        timeout: 20000,
      },
    )
  } catch (error: any) {
    upstreamError(error)
  }
  if (!response.success) upstreamError({ data: response })
  return response.result
})
