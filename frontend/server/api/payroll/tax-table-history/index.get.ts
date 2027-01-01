import { payrollRequest } from '../../../utils/payroll-api'

// Lives beside the restore wrapper because the static tax-table-history/
// directory shadows the [resource] catch-all for its whole subtree — without
// these files the list/save/get/delete calls never reach a handler.
export default defineEventHandler((event) => payrollRequest(event, 'GET', 'tax-table-history'))
