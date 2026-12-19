import { reconciliationForm, reconciliationRequest } from '../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const form = await reconciliationForm(event)
  return reconciliationRequest(event, '/preview', { method: 'POST', body: form, timeout: 60_000 })
})
