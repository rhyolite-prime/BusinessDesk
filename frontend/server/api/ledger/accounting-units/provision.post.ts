import { accountingUnitRequest, validateProvisionBody } from '../../../utils/accounting-unit-api'
export default defineEventHandler(async event => accountingUnitRequest(event, 'accounting-units/provision', 'POST', undefined, validateProvisionBody(await readBody(event))))
