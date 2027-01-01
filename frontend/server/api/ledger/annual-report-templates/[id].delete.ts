import { annualReportRequest, annualReportTemplateId } from '../../../utils/annual-report-api'
export default defineEventHandler(event => annualReportRequest(event, `annual-report-templates/${annualReportTemplateId(getRouterParam(event, 'id'))}`, 'DELETE'))
