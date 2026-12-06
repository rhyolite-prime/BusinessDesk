// Nuxt proxy integration with a mocked tenant-auth/API upstream (not a DB test).
import http from 'node:http'
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
const id = '11111111-1111-4111-8111-111111111111'
const records = []
const upstream = http.createServer(async (req, res) => {
  const send = (status, obj) => { res.writeHead(status, { 'content-type': 'application/json' }); res.end(JSON.stringify(obj)) }
  if (req.url === '/api/v1/auth/tenant-login') return send(200, { success: true, result: { token: 'tenant-token', requiresTwoFactorAuth: false, expiresIn: 3600 } })
  if (req.url === '/api/v1/auth/me') return send(200, { success: true, result: { userId: id, username: 'admin', accountId: 'acme', displayName: 'Admin' } })
  if (req.headers.authorization !== 'Bearer tenant-token') return send(401, { success: false, error: { code: 'unauthorized' } })
  if (req.url === '/api/v1/account/api-keys' && req.method === 'GET') return send(200, { success: true, result: { keys: records, permissionGroups: [] } })
  if (req.url === '/api/v1/account/api-keys' && req.method === 'POST') {
    let raw = ''; for await (const chunk of req) raw += chunk
    const body = JSON.parse(raw); assert.deepEqual(body.scopes, ['journals.view'])
    const record = { id, clientId: 'bd_client', label: body.label, scopes: body.scopes, isActive: true }
    records.push(record); return send(201, { success: true, result: { ...record, clientSecret: 'once' } })
  }
  if (req.url === `/api/v1/account/api-keys/${id}/revoke` && req.method === 'POST') {
    records[0].isActive = false; return send(200, { success: true, result: { id, revoked: true } })
  }
  return send(404, { success: false, error: { code: 'not_found' } })
})
await new Promise(resolve => upstream.listen(0, '0.0.0.0', resolve))
const reserve = http.createServer(); await new Promise(resolve => reserve.listen(0, '0.0.0.0', resolve))
const port = reserve.address().port; await new Promise(resolve => reserve.close(resolve))
const base = `http://127.0.0.1:${port}`, backend = `http://127.0.0.1:${upstream.address().port}`
const app = spawn('npx', ['nuxt', 'dev', '--host', '0.0.0.0', '--port', String(port)], { cwd: 'frontend', env: { ...process.env, PORT: String(port), NUXT_IGNORE_LOCK: '1', NUXT_AUTH_API_BASE_URL: backend, NUXT_LEDGER_API_BASE_URL: backend }, detached: true, stdio: ['ignore', 'pipe', 'pipe'] })
let log = ''; app.stdout.on('data', d => log += d); app.stderr.on('data', d => log += d)
try {
  await new Promise((resolve, reject) => {
    const timer = setTimeout(() => { clearInterval(poll); reject(new Error(log || 'Nuxt timed out')) }, 90000)
    const poll = setInterval(async () => { try { if ((await fetch(`${base}/api/auth/me`)).status === 401) { clearInterval(poll); clearTimeout(timer); resolve() } } catch {} }, 500)
    app.on('exit', code => { clearInterval(poll); clearTimeout(timer); reject(new Error(`Nuxt exited ${code}: ${log}`)) })
  })
  assert.equal((await fetch(`${base}/api/account/api-keys`)).status, 401)
  const login = await fetch(`${base}/api/auth/login`, { method: 'POST', headers: { origin: base, 'content-type': 'application/json' }, body: JSON.stringify({ accountId: 'acme', usernameOrEmail: 'admin', password: 'test-password' }) })
  assert.equal(login.status, 200)
  const cookie = login.headers.getSetCookie().find(c => c.startsWith('bd_access=')).split(';')[0]
  const call = (path, method = 'GET', body, origin = base) => fetch(base + path, { method, headers: { cookie, origin, 'content-type': 'application/json' }, body: body === undefined ? undefined : JSON.stringify(body) })
  assert.equal((await call('/api/account/api-keys', 'POST', {}, 'https://evil.example')).status, 403)
  assert.equal((await call('/api/account/api-keys/not-a-uuid/revoke', 'POST')).status, 400)
  let r = await call('/api/account/api-keys', 'POST', { label: 'Test', scopes: ['journals.view'] })
  assert.equal(r.status, 200); assert.equal(r.headers.get('cache-control'), 'no-store'); assert.equal((await r.json()).clientSecret, 'once')
  r = await call('/api/account/api-keys'); const result = await r.json(); assert.equal(result.keys.length, 1); assert.equal(result.keys[0].clientSecret, undefined)
  r = await call(`/api/account/api-keys/${id}/revoke`, 'POST'); assert.equal(r.status, 200); assert.equal(records[0].isActive, false)
  console.log('API key Nuxt proxy tests passed')
} finally { try { process.kill(-app.pid, 'SIGTERM') } catch { app.kill('SIGTERM') }; upstream.close() }
