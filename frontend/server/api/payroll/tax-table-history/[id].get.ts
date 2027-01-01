import { getRouterParam } from 'h3'
import { payrollRequest } from '../../../utils/payroll-api'

// Read one snapshot (the static tax-table-history/ directory shadows the
// [resource] catch-all, so this handler is required).
export default defineEventHandler((event) =>
  payrollRequest(event, 'GET', 'tax-table-history', getRouterParam(event, 'id') || ''),
)
