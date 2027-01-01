import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'POST', 'special-earning-process', {
    id: getRouterParam(event, 'id') || '',
    action: 'process',
}),
)
