import { getRouterParam } from 'h3'
import { reconciliationRequest } from '../../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const id = getRouterParam(event, 'id')
  if (!id) throw createError({ statusCode: 400, statusMessage: 'A reconciliation history ID is required.' })
  return reconciliationRequest(event, `/history/${encodeURIComponent(id)}`, { method: 'DELETE' })
})
