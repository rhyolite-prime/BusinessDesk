import { payrollProcessingRequest } from '../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'GET', 'posting-accounts'),
)
