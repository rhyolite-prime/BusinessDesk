import {
  createError,
  getQuery,
  readBody,
  setHeader,
  type H3Event,
} from 'h3'
import { requireBusinessDeskSession } from './auth'
import { checkAuthOrigin } from '../../layers/shared/server/utils/tenant-auth'

export const payrollResources = new Set([
  'employee-categories',
  'employee-ranks',
  'employee-statuses',
  'loan-types',
  'gratuities',
  'tax-reliefs',
  'tax-tables',
  'tax-table-history',
  'allowance-types',
  'allowance-rates',
  'deduction-types',
  'deduction-rates',
  'overtime-types',
  'overtime-rates',
  'bik-types',
  'bik-rates',
  'salary-grades',
  'salary-notches',
  'pay-calendars',
  'pay-calendar-details',
  'irs-signature',
  'pay-month',
  // Employee records (migration 065), served by the same payroll service.
  'employee-salary-info',
  'employee-days-worked',
  'employee-allowances',
  'employee-deductions',
  'employee-benefits-in-kind',
  'employee-ssnit',
  'employee-overtime',
  'employee-reliefs',
  'employee-loans',
  'employee-salary-advances',
  'loan-repayment-schedules',
  'loan-amortization-history',
  'bonus-onetime-allowances',
  'onetime-deductions',
  // Salary increments (migration 066), served by the same payroll service.
  'salary-increments',
  'salary-increment-candidates',
  'salary-increment-batches',
  'salary-increment-history',
])

const uuidPattern = /^[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}$/i

const statusForCode: Record<string, number> = {
  validation_error: 400,
  unauthorized: 401,
  forbidden: 403,
  not_found: 404,
  conflict: 409,
}

function failure(status: number, fallback: string): never {
  const messages: Record<number, string> = {
    400: 'Check the payroll setup fields and decimal values.',
    401: 'Sign in again to continue.',
    403: 'You do not have permission to change payroll setups.',
    404: 'The payroll setup record is no longer available.',
    409:
      'The setup conflicts with an existing record or is referenced by other payroll data.',
  }
  throw createError({
    statusCode: messages[status] ? status : 503,
    statusMessage: messages[status] || fallback,
  })
}

// Same-origin BFF adapter for the C++ payroll setup API. Browser requests
// never carry the tenant token; the server attaches it to the upstream call.
export async function payrollRequest(
  event: H3Event,
  method: 'GET' | 'POST' | 'PUT' | 'DELETE',
  resource: string,
  id = '',
  action = '',
) {
  setHeader(event, 'Cache-Control', 'no-store')
  if (method !== 'GET') checkAuthOrigin(event)
  const { accessToken } = await requireBusinessDeskSession(event)
  if (!payrollResources.has(resource))
    throw createError({
      statusCode: 400,
      statusMessage: 'Unknown payroll setup resource.',
    })
  if (id && !uuidPattern.test(id))
    throw createError({ statusCode: 400, statusMessage: 'Invalid record ID.' })
  if (action && action !== 'restore')
    throw createError({ statusCode: 400, statusMessage: 'Invalid action.' })
  // Every payroll setup call is scoped to one business (accounting unit).
  const query = getQuery(event)
  const accountingUnitId = String(query.accountingUnitId || '')
  if (!uuidPattern.test(accountingUnitId))
    throw createError({
      statusCode: 400,
      statusMessage: 'Select a business before using payroll setups.',
    })

  const config = useRuntimeConfig(event)
  const base = String(
    config.ledgerApiBaseUrl || config.authApiBaseUrl || '',
  ).replace(/\/$/, '')
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: 'Payroll API is not configured.',
    })

  const path = [`${base}/api/v1/payroll/${resource}`]
  if (id) path.push(id)
  if (action) path.push(action)

  let response: {
    success: boolean
    result?: unknown
    error?: { code?: string; message?: string }
  }
  try {
    response = await $fetch(path.join('/'), {
      method,
      body: method === 'GET' ? undefined : await readBody(event),
      query: { ...query, accountingUnitId },
      retry: 0,
      timeout: 20000,
      headers: { authorization: `Bearer ${accessToken}` },
    })
  } catch (error: unknown) {
    const e = error as {
      response?: { status?: number }
      statusCode?: number
      data?: { error?: { message?: string } }
    }
    const status = e.response?.status || e.statusCode || 503
    // Server-side only: makes an unreachable/misconfigured payroll API
    // diagnosable from the Nuxt console instead of a bare 503.
    console.error(
      `[payroll] ${method} ${resource} upstream request failed (status ${status}):`,
      e.data?.error?.message || (error as Error)?.message || error,
    )
    failure(status, 'Payroll service unavailable. Please retry.')
  }

  if (!response || !response.success) {
    const code = response?.error?.code || ''
    const status = statusForCode[code] || 503
    // database_error messages are curated server-side (e.g. naming the
    // migrations to apply), so pass them through instead of masking them
    // behind the generic unavailable text.
    if (status === 400 || status === 409 || code === 'database_error') {
      throw createError({
        statusCode: status,
        statusMessage:
          response?.error?.message ||
          (status === 409
            ? 'The setup conflicts with an existing record.'
            : code === 'database_error'
              ? 'Payroll setup service unavailable. Apply migrations 059, 060, 065, 066 and 070 and retry.'
              : 'Check the payroll setup fields.'),
      })
    }
    failure(status, 'Payroll service unavailable. Please retry.')
  }
  return response.result
}
