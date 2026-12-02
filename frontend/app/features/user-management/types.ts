export interface PermissionItem {
  systemName: string
  friendlyName: string
  description: string
}

export interface PermissionGroup {
  systemName: string
  friendlyName: string
  description: string
  subPermissions: PermissionItem[]
}

export interface RoleRecord {
  id: string
  name: string
  description: string
  permissions: string[]
  createdAt?: string
  updatedAt?: string
}

export interface UserGroupRoleSummary {
  id: string
  name: string
  description?: string
  permissions?: string[]
}

export interface UserGroupRecord {
  id: string
  title: string
  description: string
  parentId: string | null
  roles: UserGroupRoleSummary[]
  permissionCount: number
  activeUsers: number
  blockedUsers: number
  createdAt?: string
  lastModifiedAt?: string
}

export interface UserRecord {
  id: string
  firstName: string
  lastName: string
  fullName: string
  email: string
  username: string
  phoneNumber: string
  country: string
  isActive: boolean
  isLockedOut: boolean
  lastActive?: string | null
  createdAt?: string
  lastModifiedAt?: string
  roleIds: string[]
  roles: Array<{ id: string; name: string }>
  userGroupIds: string[]
  userGroups: Array<{ id: string; title: string }>
}

export function extractErrorMessage(e: any, fallback = 'Request failed. Please retry.') {
  return e?.data?.statusMessage || e?.statusMessage || e?.data?.message || e?.message || fallback
}

export function formatShortDate(value?: string | null) {
  if (!value) return 'Never'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  return new Intl.DateTimeFormat('en-US', {
    month: 'short',
    day: 'numeric',
    year: 'numeric',
  }).format(date)
}
