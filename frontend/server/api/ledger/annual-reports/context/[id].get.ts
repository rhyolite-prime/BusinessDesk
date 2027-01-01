import { annualReportRequest, annualReportUnitId } from '../../../../utils/annual-report-api'
export default defineEventHandler(event => annualReportRequest(event, `annual-reports/context/${annualReportUnitId(getRouterParam(event, 'id'))}`))
