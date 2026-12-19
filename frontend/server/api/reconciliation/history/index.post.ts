import { reconciliationRequest } from '../../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const body = await readBody<{ name?: string; result?: unknown }>(event)
  const result = await reconciliationRequest(event, '/history', {
    method: 'POST',
    timeout: 60_000,
    body: {
      name: typeof body?.name === 'string' ? body.name : '',
      result: body?.result,
    },
  })
  event.node.res.statusCode = 201
  return result
})
