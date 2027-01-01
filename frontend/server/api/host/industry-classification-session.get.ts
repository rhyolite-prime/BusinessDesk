import { requireIndustryClassificationHost } from '../../utils/industry-classification-api'
export default defineEventHandler(async event => ({ authenticated: true, ...(await requireIndustryClassificationHost(event)).identity }))
