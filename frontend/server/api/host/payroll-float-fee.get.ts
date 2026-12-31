import { payrollHostFeeRequest } from '../../utils/payroll-processing-api'

export default defineEventHandler(event => payrollHostFeeRequest(event, 'GET'))
