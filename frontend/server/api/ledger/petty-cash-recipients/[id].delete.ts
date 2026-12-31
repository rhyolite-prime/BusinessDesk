import { pettyCashRecipientRequest } from '../../../utils/petty-cash-api'
export default defineEventHandler((event) =>
  pettyCashRecipientRequest(event, 'DELETE', 'detail'),
)
