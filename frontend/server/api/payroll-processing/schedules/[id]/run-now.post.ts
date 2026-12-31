import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'POST', 'run-now', {
    id: getRouterParam(event, 'id') || '',
    action: 'run-now',
  }),
)
