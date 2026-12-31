import { getRouterParam } from 'h3'
import { payrollRequest } from '../../../utils/payroll-api'

export default defineEventHandler((event) =>
  payrollRequest(event, 'POST', getRouterParam(event, 'resource') || ''),
)
