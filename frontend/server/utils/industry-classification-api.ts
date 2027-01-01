import { createError, getCookie, getHeader, setHeader, type H3Event } from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'
import { headUuid } from './account-head-api'

/** Upstream call to the host or shared industry classification endpoints. */
export async function industryClassificationUpstream(
  event: H3Event,
  path: string,
  token: string,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE' = 'GET',
  query?: Record<string, unknown>,
  body?: Record<string, unknown>,
) {
  setHeader(event, 'Cache-Control', 'no-store')
  const config = useRuntimeConfig(event)
  const base = String(config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
  if (!base) throw createError({ statusCode: 503, statusMessage: 'Industry classification API is not configured.' })
  try {
    const result = await $fetch<{ success: boolean; result: any; error?: { code?: string; message?: string } }>(
      `${base}/api/v1/${path}`,
      {
        method,
        query,
        body,
        retry: 0,
        timeout: 20000,
        headers: {
          authorization: `Bearer ${token}`,
          'x-request-id': getHeader(event, 'x-request-id') || crypto.randomUUID(),
        },
      },
    )
    if (!result.success) throw createError({ statusCode: 503 })
    return result.result
  } catch (e: any) {
    const status = e?.response?.status || e?.statusCode
    const messages: Record<number, string> = {
      400: 'Check the industry classification name, code and annual report template fields.',
      401: 'Sign in again to continue.',
      403: 'Only host administrators can manage industry classifications and their annual report templates.',
      404: 'This industry classification is no longer available.',
      409: 'This code is already in use, or live businesses still reference this classification.',
    }
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage: messages[status] || 'Industry classification service unavailable. Please retry.',
    })
  }
}

export async function requireIndustryClassificationHost(event: H3Event) {
  const token = getCookie(event, 'bd_host_access')
  if (!token) throw createError({ statusCode: 401, statusMessage: 'Host sign-in is required.' })
  const identity = await industryClassificationUpstream(event, 'host/industry-classification-session', token)
  if (identity?.canManageIndustryClassifications !== true)
    throw createError({ statusCode: 403, statusMessage: 'Host administrator access required.' })
  return { token, identity }
}

export async function industryClassificationRequest(
  event: H3Event,
  host: boolean,
  resource: string,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE' = 'GET',
  query?: Record<string, unknown>,
  body?: Record<string, unknown>,
) {
  if (method !== 'GET') checkAuthOrigin(event)
  const token = host ? (await requireIndustryClassificationHost(event)).token : (await requireBusinessDeskSession(event)).accessToken
  return industryClassificationUpstream(event, `${host ? 'host' : 'shared'}/${resource}`, token, method, query, body)
}

const classificationPattern = /^[a-z][a-z0-9-]{1,39}$/

/** Whitelisted industry classification body: no tenant, audit or template fields. */
export function industryClassificationBody(body: unknown): Record<string, unknown> {
  const row = body as Record<string, unknown>
  const allowed = new Set(['code', 'name', 'description', 'sortOrder', 'isActive'])
  if (
    !row || typeof row !== 'object' || Array.isArray(row) || Object.keys(row).some(key => !allowed.has(key)) ||
    typeof row.code !== 'string' || !classificationPattern.test(row.code.trim().toLowerCase()) ||
    typeof row.name !== 'string' || !row.name.trim() || row.name.trim().length > 120 ||
    (row.description !== undefined && (typeof row.description !== 'string' || row.description.length > 600)) ||
    !Number.isInteger(row.sortOrder) || Number(row.sortOrder) < -10000 || Number(row.sortOrder) > 10000 ||
    typeof row.isActive !== 'boolean'
  ) {
    throw createError({
      statusCode: 400,
      statusMessage: 'Enter a lowercase classification code, name, optional description, sort order and boolean status.',
    })
  }
  return {
    code: row.code.trim().toLowerCase(),
    name: row.name.trim(),
    description: typeof row.description === 'string' ? row.description.trim() : '',
    sortOrder: row.sortOrder,
    isActive: row.isActive,
  }
}

/**
 * Host template body. The structure is passed through as an object; the C++
 * template schema performs the authoritative validation (section types, metric
 * and classification keys, sizes) so host and tenant copies share one contract.
 */
export function annualReportTemplateBody(body: unknown, options: { host: boolean }): Record<string, unknown> {
  const row = body as Record<string, unknown>
  const allowed = new Set(['name', 'description', 'structure', 'isActive', 'industryClassificationId', 'basedOnTemplateId'])
  if (!row || typeof row !== 'object' || Array.isArray(row) || Object.keys(row).some(key => !allowed.has(key)))
    throw createError({ statusCode: 400, statusMessage: 'Unexpected annual report template field.' })
  if (typeof row.name !== 'string' || !row.name.trim() || row.name.trim().length > 160)
    throw createError({ statusCode: 400, statusMessage: 'Enter a template name of 1–160 characters.' })
  if (row.description !== undefined && (typeof row.description !== 'string' || row.description.length > 600))
    throw createError({ statusCode: 400, statusMessage: 'Template description must be at most 600 characters.' })
  if (row.structure !== undefined) {
    if (!row.structure || typeof row.structure !== 'object' || Array.isArray(row.structure))
      throw createError({ statusCode: 400, statusMessage: 'Template structure must be a JSON object.' })
    const serialized = JSON.stringify(row.structure)
    if (serialized.length > 200000)
      throw createError({ statusCode: 400, statusMessage: 'The template is larger than 200 KB. Shorten the text.' })
  }
  if (row.isActive !== undefined && typeof row.isActive !== 'boolean')
    throw createError({ statusCode: 400, statusMessage: 'Template status must be true or false.' })
  if (options.host && row.structure === undefined)
    throw createError({ statusCode: 400, statusMessage: 'Provide the annual report template structure.' })
  if (!options.host) {
    if (!headUuid(row.industryClassificationId))
      throw createError({ statusCode: 400, statusMessage: 'Select the industry classification for this template.' })
    if (row.basedOnTemplateId !== undefined && row.basedOnTemplateId !== '' && !headUuid(row.basedOnTemplateId))
      throw createError({ statusCode: 400, statusMessage: 'basedOnTemplateId must be a host template UUID.' })
  }
  const result: Record<string, unknown> = { name: row.name.trim() }
  if (row.description !== undefined) result.description = String(row.description).trim()
  if (row.structure !== undefined) result.structure = row.structure
  if (row.isActive !== undefined) result.isActive = row.isActive
  if (!options.host) {
    result.industryClassificationId = row.industryClassificationId
    if (row.basedOnTemplateId) result.basedOnTemplateId = row.basedOnTemplateId
  }
  return result
}
