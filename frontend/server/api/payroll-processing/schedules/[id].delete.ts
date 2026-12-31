import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'DELETE', 'schedule', {
    id: getRouterParam(event, 'id') || '',
  }),
)
