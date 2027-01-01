import { industryClassificationRequest, industryClassificationBody } from '../../utils/industry-classification-api'
export default defineEventHandler(async event =>
  industryClassificationRequest(event, true, 'industry-classifications', 'POST', undefined, industryClassificationBody(await readBody(event))))
