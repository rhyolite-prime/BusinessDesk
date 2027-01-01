import { annualReportRequest } from '../../utils/annual-report-api'
export default defineEventHandler(event => annualReportRequest(event, 'annual-report-templates'))
