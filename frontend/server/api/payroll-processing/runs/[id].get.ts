import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'GET', 'run', { id: getRouterParam(event, 'id') || '' }),
)
