import { payrollRequest } from '../../../utils/payroll-api'

// Save a snapshot of the live tax table (the static tax-table-history/
// directory shadows the [resource] catch-all, so this handler is required).
export default defineEventHandler((event) => payrollRequest(event, 'POST', 'tax-table-history'))
