import { getRouterParam } from 'h3'
import { payrollRequest } from '../../../utils/payroll-api'

// Soft-delete a snapshot (the static tax-table-history/ directory shadows the
// [resource] catch-all, so this handler is required).
export default defineEventHandler((event) =>
  payrollRequest(event, 'DELETE', 'tax-table-history', getRouterParam(event, 'id') || ''),
)
