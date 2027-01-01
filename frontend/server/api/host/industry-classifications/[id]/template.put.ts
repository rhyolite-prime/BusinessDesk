import { industryClassificationRequest, annualReportTemplateBody } from '../../../../utils/industry-classification-api'
import { headUuid } from '../../../../utils/account-head-api'
import { createError } from 'h3'
export default defineEventHandler(async event => {
  const id = getRouterParam(event, 'id')
  if (!headUuid(id)) throw createError({ statusCode: 400, statusMessage: 'Invalid industry classification UUID.' })
  return industryClassificationRequest(event, true, `industry-classifications/${id}/template`, 'PUT', undefined, annualReportTemplateBody(await readBody(event), { host: true }))
})
