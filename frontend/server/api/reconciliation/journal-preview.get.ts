import { getQuery } from 'h3'
import { reconciliationRequest } from '../../utils/reconciliation-api'

export default defineEventHandler(async event => {
  const query = getQuery(event)
  return reconciliationRequest(event, '/journal-preview', {
    query: {
      accountingUnitId: query.accountingUnitId,
      accountId: query.accountId,
      dateFrom: query.dateFrom,
      dateTo: query.dateTo,
    },
  })
})
