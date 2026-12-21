import { accountingUnitRequest, unitId, validatePermissionsBody } from '../../../../utils/accounting-unit-api'
export default defineEventHandler(async event => accountingUnitRequest(event, `accounting-units/${unitId(getRouterParam(event, 'id'))}/permissions`, 'PUT', undefined, validatePermissionsBody(await readBody(event))))
