import { deleteTenantAccount } from '../../../utils/tenant-deletion-api'
export default defineEventHandler(event => deleteTenantAccount(event))
