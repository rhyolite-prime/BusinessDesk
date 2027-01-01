import { annualReportRequest } from '../../utils/annual-report-api'
import { annualReportTemplateBody } from '../../utils/industry-classification-api'
export default defineEventHandler(async event =>
  annualReportRequest(event, 'annual-report-templates', 'POST', undefined, annualReportTemplateBody(await readBody(event), { host: false })))
