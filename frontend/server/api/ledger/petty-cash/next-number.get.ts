import { pettyCashRequest } from '../../../utils/petty-cash-api'
export default defineEventHandler((event) => pettyCashRequest(event, 'GET', 'next-number'))
