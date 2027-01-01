import { createError, type H3Event } from 'h3'
import { ledgerSetupRequest, headUuid } from './account-head-api'
export function accountingUnitRequest(event: H3Event, resource: string, method: 'GET' | 'POST' | 'PUT' | 'DELETE' = 'GET', query?: Record<string, unknown>, body?: Record<string, unknown>) {
  return ledgerSetupRequest(event, resource, method, query, body, 'accounting-units')
}
export function unitId(value: unknown): string {
  if (!headUuid(value)) throw createError({ statusCode: 400, statusMessage: 'Invalid accounting unit UUID.' })
  return value
}
const uuidPattern = /^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$/
export function validatePermissionsBody(body: unknown): Record<string, unknown> {
  const row = body as Record<string, unknown>
  if (!row || typeof row !== 'object' || Array.isArray(row) || Object.keys(row).some(key => key !== 'allowedUserIds'))
    throw createError({ statusCode: 400, statusMessage: 'Provide allowedUserIds only.' })
  const ids = row.allowedUserIds
  if (!Array.isArray(ids) || ids.some(id => typeof id !== 'string' || !uuidPattern.test(id)))
    throw createError({ statusCode: 400, statusMessage: 'allowedUserIds must be an array of user UUIDs.' })
  return { allowedUserIds: [...new Set(ids as string[])] }
}
export function validateProvisionBody(body: unknown): Record<string, unknown> {
  const raw = body as Record<string, unknown>
  // `seed` exists only on provision, but validateUnitBody accepts exactly the
  // six accounting unit keys — strip it first so a valid provision body is not
  // rejected as invalid unit fields before its seed options are checked.
  const unitFields = raw && typeof raw === 'object' && !Array.isArray(raw)
    ? Object.fromEntries(Object.entries(raw).filter(([key]) => key !== 'seed'))
    : raw
  const row = validateUnitBody(unitFields) as Record<string, unknown>
  if (!('seed' in raw)) return row
  const seed = raw.seed
  if (!seed || typeof seed !== 'object' || Array.isArray(seed)) {
    throw createError({ statusCode: 400, statusMessage: 'Seed options must be an object.' })
  }
  const options = seed as Record<string, unknown>,
    keys = Object.keys(options)
  if (keys.some(key => !['sourceUnitId', 'fiscalYears', 'chart'].includes(key))) {
    throw createError({ statusCode: 400, statusMessage: 'Unknown seed option.' })
  }
  if ('sourceUnitId' in options && options.sourceUnitId !== '' && !headUuid(options.sourceUnitId)) {
    throw createError({ statusCode: 400, statusMessage: 'sourceUnitId must be a business UUID.' })
  }
  if ('chart' in options && !['starter', 'clone', 'none'].includes(String(options.chart))) {
    throw createError({ statusCode: 400, statusMessage: 'chart must be starter, clone or none.' })
  }
  if ('fiscalYears' in options) {
    const years = options.fiscalYears
    if (!Array.isArray(years) || years.length > 5 ||
        years.some(year => !Number.isInteger(year) || Number(year) < 2000 || Number(year) > 2100)) {
      throw createError({ statusCode: 400, statusMessage: 'fiscalYears must be 1–5 years between 2000 and 2100.' })
    }
  }
  return { ...row, seed: options }
}
export function validateUnitBody(body: unknown): Record<string, unknown> {
  const row = body as Record<string, unknown>
  const allowed = new Set(['code', 'name', 'baseCurrencyId', 'industryClassificationId', 'timeZone', 'fiscalYearStartMonth', 'isActive'])
  if (!row || typeof row !== 'object' || Array.isArray(row) || Object.keys(row).some(key => !allowed.has(key)) ||
      typeof row.code !== 'string' || !row.code.trim() || row.code.trim().length > 40 ||
      typeof row.name !== 'string' || !row.name.trim() || row.name.trim().length > 160 || !headUuid(row.baseCurrencyId) || !headUuid(row.industryClassificationId) ||
      typeof row.timeZone !== 'string' || !row.timeZone.trim() || row.timeZone.trim().length > 80 ||
      !Number.isInteger(row.fiscalYearStartMonth) || Number(row.fiscalYearStartMonth) < 1 || Number(row.fiscalYearStartMonth) > 12 || typeof row.isActive !== 'boolean') {
    throw createError({ statusCode: 400, statusMessage: 'Provide valid accounting unit fields, including its industry classification.' })
  }
  try { new Intl.DateTimeFormat('en', { timeZone: row.timeZone.trim() }).format() }
  catch { throw createError({ statusCode: 400, statusMessage: 'Enter a valid IANA time zone, for example Africa/Accra or UTC.' }) }
  return { code: row.code.trim(), name: row.name.trim(), baseCurrencyId: row.baseCurrencyId, industryClassificationId: row.industryClassificationId, timeZone: row.timeZone.trim(), fiscalYearStartMonth: row.fiscalYearStartMonth, isActive: row.isActive }
}
