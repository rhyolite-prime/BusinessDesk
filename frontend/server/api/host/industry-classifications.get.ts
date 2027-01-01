import { industryClassificationRequest } from '../../utils/industry-classification-api'
export default defineEventHandler(event => {
  const q = getQuery(event)
  return industryClassificationRequest(event, true, 'industry-classifications', 'GET', {
    pageNo: q.pageNo || 1,
    pageSize: q.pageSize || 50,
    query: typeof q.query === 'string' ? q.query : '',
  })
})
