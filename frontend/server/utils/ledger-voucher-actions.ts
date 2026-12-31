import {
  createError,
  getQuery,
  getRouterParam,
  readBody,
  type H3Event,
} from 'h3'
import type { LedgerVoucher } from '../../app/features/ledger/voucher-data'
import type { VoucherTransition } from './ledger-voucher-demo'
import {
  getDemoVoucher,
  transitionDemoVoucher,
} from './ledger-voucher-demo'
import { requireBusinessDeskSession } from './auth'
import { headUuid } from './account-head-api'
import { supplierVoucherRequest } from './supplier-voucher-api'

export async function handleVoucherTransition(
  event: H3Event,
  action: VoucherTransition,
): Promise<LedgerVoucher> {
  const config = useRuntimeConfig(event)
  const baseUrl = String(
    config.ledgerApiBaseUrl || config.authApiBaseUrl || '',
  ).replace(/\/$/, '')

  // Keep live transitions on the same proxy as the registered routes. This
  // preserves origin checks, scope validation, error mapping and result unwrap.
  if (baseUrl)
    return (await supplierVoucherRequest(
      event,
      'POST',
      action,
    )) as LedgerVoucher

  await requireBusinessDeskSession(event)
  const id = getRouterParam(event, 'id')
  if (!id) throw createError({ statusCode: 400, statusMessage: 'Voucher id is required.' })
  const query = getQuery(event)
  const body = (await readBody(event)) as Record<string, unknown> | undefined
  const bodyUnit = body?.accountingUnitId
  const queryUnit = query.accountingUnitId
  const unit = bodyUnit !== undefined ? bodyUnit : queryUnit
  if (
    (bodyUnit !== undefined && !headUuid(bodyUnit)) ||
    (queryUnit !== undefined && !headUuid(queryUnit)) ||
    (bodyUnit !== undefined && queryUnit !== undefined && bodyUnit !== queryUnit)
  )
    throw createError({
      statusCode: 400,
      statusMessage: 'Valid, matching accounting unit scope is required.',
    })

  if (process.env.NODE_ENV === 'production' && !config.public.demoMode) {
    throw createError({ statusCode: 503, statusMessage: 'Ledger API is not configured', data: { code: 'LEDGER_API_UNAVAILABLE' } })
  }
  if (!headUuid(unit)) {
    throw createError({ statusCode: 400, statusMessage: 'Select an accounting unit before continuing.' })
  }
  if (!getDemoVoucher(id, unit)) throw createError({ statusCode: 404, statusMessage: 'Voucher not found.' })
  const updated = transitionDemoVoucher(id, action, new Date().toISOString(), unit)
  if (!updated) {
    const expected = action === 'submit' ? 'Draft' : action === 'approve' ? 'Pending approval' : 'Approved'
    throw createError({ statusCode: 409, statusMessage: `This voucher can only be ${action === 'submit' ? 'submitted' : action === 'approve' ? 'approved' : 'posted'} while its status is ${expected}.` })
  }
  return updated
}
