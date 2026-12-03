import { defineEventHandler } from 'h3'
import { userManagementRequest } from '../../../utils/user-management-api'

export default defineEventHandler((event) => userManagementRequest(event, 'user-groups', 'DELETE', true))
