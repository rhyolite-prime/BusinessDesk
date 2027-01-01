import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'POST', 'special-earning-preview', {
    id: getRouterParam(event, 'id') || '',
    action: 'preview',
}),
)
