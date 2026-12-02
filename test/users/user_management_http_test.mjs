// End-to-end Nuxt BFF + SSR verification for GL User Management (/ledger/user-management/{roles,user-groups,users}).
import http from 'node:http'
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'

let checks = 0
const check = (cond, label) => {
  assert.ok(cond, label)
  checks++
}

const uuid = (n) => `10000000-0000-4000-8000-${String(n).padStart(12, '0')}`
let nextId = 10
const permissionsCatalog = [
  {
    systemName: 'user_management.manage',
    friendlyName: 'User Management & Access Control',
    description: 'Manage roles, groups, and users.',
    subPermissions: [
      { systemName: 'user_management.roles.view', friendlyName: 'View Roles', description: 'Browse roles.' },
      { systemName: 'user_management.users.view', friendlyName: 'View Users', description: 'Browse users.' },
    ],
  },
  {
    systemName: 'journals.manage',
    friendlyName: 'Journals & Ledger Postings',
    description: 'Manage journals.',
    subPermissions: [
      { systemName: 'journals.view', friendlyName: 'View Journals', description: 'Read journals.' },
      { systemName: 'journals.post', friendlyName: 'Post Journals', description: 'Post journals.' },
    ],
  },
]

const roles = [
  {
    id: uuid(1),
    name: 'Tenant Admin',
    description: 'Full access',
    permissions: ['*'],
    createdAt: '2026-11-01T00:00:00Z',
    updatedAt: '2026-11-01T00:00:00Z',
  },
]
const groups = []
const users = []

async function readJson(req) {
  let raw = ''
  for await (const chunk of req) raw += chunk
  return raw ? JSON.parse(raw) : {}
}

const upstream = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://fixture')
  const send = (code, body) => {
    res.writeHead(code, { 'content-type': 'application/json' })
    res.end(JSON.stringify(body))
  }
  if (url.pathname === '/api/v1/auth/tenant-login') {
    return send(200, { success: true, result: { token: 'tenant-token', requiresTwoFactorAuth: false, expiresIn: 3600 } })
  }
  if (url.pathname === '/api/v1/auth/me') {
    return send(200, { success: true, result: { userId: uuid(99), username: 'admin', accountId: 'acme', displayName: 'Acme Admin' } })
  }
  if (req.headers.authorization !== 'Bearer tenant-token') {
    return send(401, { success: false, error: { code: 401, message: 'Unauthorized' } })
  }

  if (url.pathname === '/api/v1/permissions' && req.method === 'GET') {
    return send(200, { success: true, result: { data: permissionsCatalog } })
  }

  if (url.pathname === '/api/v1/roles' && req.method === 'GET') {
    return send(200, { success: true, result: { data: roles, totalCount: roles.length, pageNo: 1, pageSize: 50, totalPages: 1, lowerBound: 1, upperBound: roles.length } })
  }
  if (url.pathname === '/api/v1/roles' && req.method === 'POST') {
    const body = await readJson(req)
    if (roles.some((r) => r.name.toLowerCase() === String(body.name || '').toLowerCase())) {
      return send(409, { success: false, error: { code: 409, message: 'A role with this name already exists.' } })
    }
    const created = { id: uuid(++nextId), name: body.name, description: body.description || '', permissions: body.permissions || [] }
    roles.push(created)
    return send(201, { success: true, result: created })
  }
  if (url.pathname.startsWith('/api/v1/roles/') && req.method === 'PUT') {
    const id = url.pathname.split('/').pop()
    const body = await readJson(req)
    const row = roles.find((r) => r.id === id)
    if (!row) return send(404, { success: false, error: { message: 'Role not found.' } })
    if (body.name !== undefined) row.name = body.name
    if (body.description !== undefined) row.description = body.description
    if (body.permissions !== undefined) row.permissions = body.permissions
    return send(200, { success: true, result: row })
  }
  if (url.pathname.startsWith('/api/v1/roles/') && req.method === 'DELETE') {
    const id = url.pathname.split('/').pop()
    if (groups.some((g) => g.roles.some((r) => r.id === id))) {
      return send(409, { success: false, error: { message: 'Role is currently assigned to one or more user groups and cannot be deleted.' } })
    }
    const idx = roles.findIndex((r) => r.id === id)
    if (idx === -1) return send(404, { success: false, error: { message: 'Role not found.' } })
    roles.splice(idx, 1)
    return send(200, { success: true, result: { id, deleted: true } })
  }

  if (url.pathname === '/api/v1/user-groups' && req.method === 'GET') {
    return send(200, { success: true, result: { data: groups, totalCount: groups.length, pageNo: 1, pageSize: 50, totalPages: 1, lowerBound: 1, upperBound: groups.length } })
  }
  if (url.pathname === '/api/v1/user-groups' && req.method === 'POST') {
    const body = await readJson(req)
    const assigned = (body.roleIds || []).map((rid) => roles.find((r) => r.id === rid)).filter(Boolean)
    const created = {
      id: uuid(++nextId),
      title: body.title,
      description: body.description || '',
      parentId: body.parentId || null,
      roles: assigned,
      permissionCount: new Set(assigned.flatMap((r) => r.permissions)).size,
      activeUsers: 0,
      blockedUsers: 0,
    }
    groups.push(created)
    return send(201, { success: true, result: { id: created.id, userGroupId: created.id } })
  }
  if (url.pathname.startsWith('/api/v1/user-groups/') && req.method === 'PUT') {
    const id = url.pathname.split('/').pop()
    const body = await readJson(req)
    const row = groups.find((g) => g.id === id)
    if (!row) return send(404, { success: false, error: { message: 'User group not found.' } })
    if (body.title) row.title = body.title
    if (body.roleIds) {
      row.roles = body.roleIds.map((rid) => roles.find((r) => r.id === rid)).filter(Boolean)
      row.permissionCount = new Set(row.roles.flatMap((r) => r.permissions)).size
    }
    return send(200, { success: true, result: row })
  }
  if (url.pathname.startsWith('/api/v1/user-groups/') && req.method === 'DELETE') {
    const id = url.pathname.split('/').pop()
    const idx = groups.findIndex((g) => g.id === id)
    if (idx === -1) return send(404, { success: false, error: { message: 'User group not found.' } })
    groups.splice(idx, 1)
    return send(200, { success: true, result: { id, deleted: true } })
  }

  if (url.pathname === '/api/v1/users' && req.method === 'GET') {
    const roleFilter = url.searchParams.get('roleId') || ''
    const statusFilter = url.searchParams.get('status') || ''
    const queryFilter = (url.searchParams.get('query') || '').toLowerCase()
    const filtered = users.filter((u) => {
      if (queryFilter && !`${u.fullName} ${u.email} ${u.username}`.toLowerCase().includes(queryFilter)) return false
      if (roleFilter && !u.roleIds.includes(roleFilter)) return false
      if (statusFilter === 'active' && !u.isActive) return false
      if (statusFilter === 'inactive' && u.isActive) return false
      return true
    })
    return send(200, { success: true, result: { data: filtered, totalCount: filtered.length, pageNo: 1, pageSize: 20, totalPages: 1, lowerBound: filtered.length ? 1 : 0, upperBound: filtered.length } })
  }
  if (url.pathname === '/api/v1/users' && req.method === 'POST') {
    const body = await readJson(req)
    const username = body.username || `${body.firstName}_${body.lastName}`.toLowerCase()
    const created = {
      id: uuid(++nextId),
      firstName: body.firstName || '',
      lastName: body.lastName || '',
      fullName: `${body.firstName || ''} ${body.lastName || ''}`.trim(),
      email: body.email,
      username,
      phoneNumber: body.phoneNumber || '',
      country: body.country || '',
      isActive: body.isActive ?? true,
      isLockedOut: false,
      roleIds: body.roleIds || [],
      roles: (body.roleIds || []).map((rid) => roles.find((r) => r.id === rid)).filter(Boolean).map((r) => ({ id: r.id, name: r.name })),
      userGroupIds: body.userGroupIds || [],
      userGroups: (body.userGroupIds || []).map((gid) => groups.find((g) => g.id === gid)).filter(Boolean).map((g) => ({ id: g.id, title: g.title })),
    }
    users.push(created)
    return send(201, { success: true, result: { id: created.id, username: created.username } })
  }
  if (url.pathname.startsWith('/api/v1/users/') && req.method === 'PUT') {
    const id = url.pathname.split('/').pop()
    const body = await readJson(req)
    const row = users.find((u) => u.id === id)
    if (!row) return send(404, { success: false, error: { message: 'User not found.' } })
    if (body.isActive !== undefined) row.isActive = body.isActive
    return send(200, { success: true, result: row })
  }
  if (url.pathname.startsWith('/api/v1/users/') && req.method === 'DELETE') {
    const id = url.pathname.split('/').pop()
    const idx = users.findIndex((u) => u.id === id)
    if (idx === -1) return send(404, { success: false, error: { message: 'User not found.' } })
    users.splice(idx, 1)
    return send(200, { success: true, result: { id, deleted: true } })
  }

  send(404, { success: false, error: { message: 'Not found' } })
})

await new Promise((resolve) => upstream.listen(0, '0.0.0.0', resolve))
const reserve = http.createServer()
await new Promise((resolve) => reserve.listen(0, '0.0.0.0', resolve))
const port = reserve.address().port
await new Promise((resolve) => reserve.close(resolve))

const base = `http://127.0.0.1:${port}`
const backend = `http://127.0.0.1:${upstream.address().port}`

const app = spawn(
  'npx',
  ['nuxt', 'dev', '--host', '0.0.0.0', '--port', String(port)],
  {
    cwd: 'frontend',
    env: {
      ...process.env,
      PORT: String(port),
      HOST: '0.0.0.0',
      NUXT_IGNORE_LOCK: '1',
      NUXT_AUTH_API_BASE_URL: backend,
      NUXT_LEDGER_API_BASE_URL: backend,
      AUTH_API_BASE_URL: backend,
      LEDGER_API_BASE_URL: backend,
    },
    detached: true,
    stdio: ['ignore', 'pipe', 'pipe'],
  },
)

let log = ''
app.stdout.on('data', (d) => { log += d })
app.stderr.on('data', (d) => { log += d })

try {
  await new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(log || 'Nuxt dev timed out')), 90000)
    const poll = setInterval(async () => {
      try {
        const res = await fetch(`${base}/api/auth/me`)
        if (res.status === 401) {
          clearInterval(poll)
          clearTimeout(timer)
          resolve()
        }
      } catch {
        // waiting for Nuxt dev server
      }
    }, 500)
    app.on('exit', (code) => {
      clearInterval(poll)
      clearTimeout(timer)
      reject(new Error(`Nuxt exited ${code}: ${log}`))
    })
  })

  // 1. Unauthenticated BFF routes fail closed with 401
  for (const path of [
    '/api/user-management/permissions',
    '/api/user-management/roles',
    '/api/user-management/user-groups',
    '/api/user-management/users',
  ]) {
    const r = await fetch(base + path)
    check(r.status === 401, `${path} requires authentication`)
  }

  // 2. Authenticate via /api/auth/login
  const loginRes = await fetch(`${base}/api/auth/login`, {
    method: 'POST',
    headers: { origin: base, 'content-type': 'application/json' },
    body: JSON.stringify({ accountId: 'acme', usernameOrEmail: 'admin', password: 'test-password' }),
  })
  check(loginRes.status === 200, 'login succeeds')
  const cookie = loginRes.headers.getSetCookie().find((c) => c.startsWith('bd_access=')).split(';')[0]

  // 3. SSR routes render cleanly with User Management sidebar + headings
  for (const [route, heading] of [
    ['/ledger/user-management/roles', 'Roles &amp; Permissions'],
    ['/ledger/user-management/user-groups', 'User Groups'],
    ['/ledger/user-management/users', 'Users'],
  ]) {
    const pageRes = await fetch(base + route, { headers: { cookie } })
    const html = await pageRes.text()
    check(pageRes.status === 200 && html.includes(heading), `SSR ${route} renders ${heading}`)
    check(html.includes('/ledger/user-management/roles') && html.includes('/ledger/user-management/user-groups') && html.includes('/ledger/user-management/users'), `SSR ${route} includes User Management sidebar links`)
  }

  // 4. BFF CRUD flow across Permissions, Roles, User Groups, and Users
  const api = async (path, method = 'GET', body) => {
    const res = await fetch(base + path, {
      method,
      headers: { cookie, origin: base, 'content-type': 'application/json' },
      body: body ? JSON.stringify(body) : undefined,
    })
    return { status: res.status, headers: res.headers, body: await res.json() }
  }

  const perms = await api('/api/user-management/permissions')
  check(perms.status === 200 && perms.body.data.length === 2, 'BFF GET permissions returns modules')
  check(perms.headers.get('cache-control') === 'no-store', 'BFF responses disable caching')

  const createdRole = await api('/api/user-management/roles', 'POST', {
    name: 'Reviewer',
    description: 'Reads journals',
    permissions: ['journals.view'],
  })
  check(createdRole.status === 200 && createdRole.body.id, 'BFF POST role succeeds')

  const dupRole = await api('/api/user-management/roles', 'POST', {
    name: 'reviewer',
    permissions: ['journals.view'],
  })
  check(dupRole.status === 409 && dupRole.body.statusMessage.includes('already exists'), 'BFF propagates 409 duplicate role message')

  const createdGroup = await api('/api/user-management/user-groups', 'POST', {
    title: 'Audit Team',
    description: 'Internal audit',
    roleIds: [createdRole.body.id],
  })
  check(createdGroup.status === 200 && createdGroup.body.id, 'BFF POST user-group succeeds')

  const blockedDelete = await api(`/api/user-management/roles/${createdRole.body.id}`, 'DELETE')
  check(blockedDelete.status === 409, 'BFF propagates 409 when deleting role assigned to group')

  const createdUser = await api('/api/user-management/users', 'POST', {
    firstName: 'Kofi',
    lastName: 'Boateng',
    email: 'kofi@acme.test',
    password: 'Password123',
    roleIds: [createdRole.body.id],
    userGroupIds: [createdGroup.body.id],
    isActive: true,
  })
  check(createdUser.status === 200 && createdUser.body.username === 'kofi_boateng', 'BFF POST user auto-generates username')

  const filteredUsers = await api(`/api/user-management/users?roleId=${createdRole.body.id}&status=active&query=kofi`)
  check(filteredUsers.status === 200 && filteredUsers.body.totalCount === 1, 'BFF GET users forwards query, roleId, and status')

  const deactivated = await api(`/api/user-management/users/${createdUser.body.id}`, 'PUT', { isActive: false })
  check(deactivated.status === 200 && deactivated.body.isActive === false, 'BFF PUT user updates isActive')

  check((await api(`/api/user-management/users/${createdUser.body.id}`, 'DELETE')).status === 200, 'BFF DELETE user succeeds')
  check((await api(`/api/user-management/user-groups/${createdGroup.body.id}`, 'DELETE')).status === 200, 'BFF DELETE user-group succeeds')
  check((await api(`/api/user-management/roles/${createdRole.body.id}`, 'DELETE')).status === 200, 'BFF DELETE unused role succeeds')

  console.log(`${checks} HTTP/SSR checks passed`)
} finally {
  try { process.kill(-app.pid, 'SIGTERM') } catch { app.kill('SIGTERM') }
  upstream.close()
}
