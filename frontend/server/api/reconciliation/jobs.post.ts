import { reconciliationForm, reconciliationRequest } from '../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const form = await reconciliationForm(event)
  const result = await reconciliationRequest(event, '/jobs', { method: 'POST', body: form, timeout: 60_000 })
  // Job creation is asynchronous upstream; preserve its 202 Accepted contract
  // instead of letting Nitro turn the unwrapped result into a 200 response.
  event.node.res.statusCode = 202
  return result
})
