import { getRouterParam } from 'h3'
import { payrollProcessingRequest } from '../../../../utils/payroll-processing-api'

export default defineEventHandler(event =>
  payrollProcessingRequest(event, 'GET', 'posting', {
    id: getRouterParam(event, 'id') || '',
  }),
)
