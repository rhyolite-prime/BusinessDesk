import { pettyCashRequest } from '../../../utils/petty-cash-api'
export default defineEventHandler((event) => pettyCashRequest(event, 'DELETE', 'delete'))
