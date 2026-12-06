import { createError, getRouterParam } from 'h3'
import { tenantAccountRequest } from '../../../../utils/tenant-account-api'
import { headUuid } from '../../../../utils/account-head-api'
export default defineEventHandler(event => {
  const id = getRouterParam(event, 'id') || ''
  if (!headUuid(id)) throw createError({ statusCode: 400, statusMessage: 'Valid API key ID required.' })
  return tenantAccountRequest(event, false, 'POST', `api-keys/${id}/revoke`)
})
