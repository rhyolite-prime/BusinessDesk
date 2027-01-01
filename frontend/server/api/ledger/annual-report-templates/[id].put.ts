import { annualReportRequest, annualReportTemplateId } from '../../../utils/annual-report-api'
import { annualReportTemplateBody } from '../../../utils/industry-classification-api'
export default defineEventHandler(async event =>
  annualReportRequest(event, `annual-report-templates/${annualReportTemplateId(getRouterParam(event, 'id'))}`, 'PUT', undefined, annualReportTemplateBody(await readBody(event), { host: false })))
