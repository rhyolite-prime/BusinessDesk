import { getRouterParam } from 'h3'
import { reconciliationRequest } from '../../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const id = getRouterParam(event, 'id')
  if (!id) throw createError({ statusCode: 400, statusMessage: 'A reconciliation job ID is required.' })
  return reconciliationRequest(event, `/jobs/${encodeURIComponent(id)}`)
})
