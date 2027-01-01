import { industryClassificationRequest } from '../../../../utils/industry-classification-api'
import { headUuid } from '../../../../utils/account-head-api'
import { createError } from 'h3'
export default defineEventHandler(event => {
  const id = getRouterParam(event, 'id')
  if (!headUuid(id)) throw createError({ statusCode: 400, statusMessage: 'Invalid industry classification UUID.' })
  return industryClassificationRequest(event, true, `industry-classifications/${id}/template`)
})
