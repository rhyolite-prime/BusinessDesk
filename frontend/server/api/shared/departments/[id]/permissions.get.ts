import { departmentRequest } from '../../../../utils/department-api'

export default defineEventHandler((event) =>
  departmentRequest(event, 'GET', true, 'permissions'),
)
