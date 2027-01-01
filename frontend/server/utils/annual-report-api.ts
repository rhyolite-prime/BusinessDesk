import { createError, getHeader, setHeader, type H3Event } from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { headUuid } from './account-head-api'

/** Upstream call to the tenant annual report endpoints. */
export async function annualReportUpstream(
  event: H3Event,
  path: string,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE' = 'GET',
  query?: Record<string, unknown>,
  body?: Record<string, unknown>,
) {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') checkAuthOrigin(event)
  const { accessToken } = await requireBusinessDeskSession(event)
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Annual report API is not configured.' })
  try {
    const result = await $fetch<{ success: boolean; result: any; error?: { code?: string; message?: string } }>(
      `${base}/api/v1/ledger/${path}`,
      {
        method,
        query,
        body,
        retry: 0,
        timeout: 60000,
        headers: {
          authorization: `Bearer ${accessToken}`,
          'x-request-id': getHeader(event, 'x-request-id') || crypto.randomUUID(),
        },
      },
    )
    if (!result.success) throw createError({ statusCode: 503 })
    return result.result
  } catch (e: any) {
    const status = e?.response?.status || e?.statusCode
    const messages: Record<number, string> = {
      400: 'Check the business, fiscal year and annual report template fields.',
      401: 'Sign in again to continue.',
      403: 'Tenant access is required for annual reports.',
      404: 'The business, its industry classification or the template is no longer available.',
      409: 'A custom annual report template with this name already exists.',
    }
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage: messages[status] || 'Annual report service unavailable. Please retry.',
    })
  }
}

export function annualReportRequest(
  event: H3Event,
  resource: string,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE' = 'GET',
  query?: Record<string, unknown>,
  body?: Record<string, unknown>,
) {
  return annualReportUpstream(event, resource, method, query, body)
}

export function annualReportUnitId(value: unknown): string {
  if (!headUuid(value)) throw createError({ statusCode: 400, statusMessage: 'Select a valid business for the annual report.' })
  return value
}

export function annualReportTemplateId(value: unknown): string {
  if (!headUuid(value)) throw createError({ statusCode: 400, statusMessage: 'Invalid annual report template UUID.' })
  return value
}
