import { payrollProcessingRequest } from '../../../utils/payroll-processing-api'

export default defineEventHandler(event => payrollProcessingRequest(event, 'POST', 'special-earnings'))
