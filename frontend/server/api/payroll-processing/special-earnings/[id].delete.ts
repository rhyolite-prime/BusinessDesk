import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'DELETE', 'special-earning', {
    id: getRouterParam(event, 'id') || '',
}),
)
