import { industryClassificationRequest } from '../../utils/industry-classification-api'
export default defineEventHandler(event => {
  const q = getQuery(event)
  return industryClassificationRequest(event, false, 'industry-classifications', 'GET', {
    pageNo: q.pageNo || 1,
    pageSize: q.pageSize || 100,
    query: typeof q.query === 'string' ? q.query : '',
  })
})
