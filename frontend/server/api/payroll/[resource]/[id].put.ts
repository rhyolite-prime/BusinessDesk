import { getRouterParam } from 'h3'
import { payrollRequest } from '../../../utils/payroll-api'

export default defineEventHandler((event) =>
  payrollRequest(
    event,
    'PUT',
    getRouterParam(event, 'resource') || '',
    getRouterParam(event, 'id') || '',
  ),
)
