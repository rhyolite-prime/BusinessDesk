import { payrollProcessingRequest } from '../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'PUT', 'posting-accounts'),
)
