import { getQuery } from 'h3'
import { reconciliationRequest } from '../../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const query = getQuery(event)
  return reconciliationRequest(event, '/history', {
    query: {
      pageNo: query.pageNo ?? '1',
      pageSize: query.pageSize ?? '20',
      ...(typeof query.accountingUnitId === 'string' && query.accountingUnitId
        ? { accountingUnitId: query.accountingUnitId }
        : {}),
    },
  })
})
