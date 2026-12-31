// Behavior checks for the persisted global accounting-unit selection:
// useActiveBusiness caches the selected unit in browser local storage
// (scoped to tenant/user), restores it on a fresh store (page reload), and
// revalidates it against the current user's allowed catalog.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'

const transpile = (path) => ts.transpileModule(fs.readFileSync(path, 'utf8'), {
  compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022 },
}).outputText
const dataUrl = (js) => `data:text/javascript;base64,${Buffer.from(js).toString('base64')}`

const state = new Map()
globalThis.useState = (key, initial) => {
  if (!state.has(key)) state.set(key, { value: initial() })
  return state.get(key)
}
globalThis.computed = (get) => ({ get value() { return get() } })
globalThis.watch = () => {}

const storage = new Map()
globalThis.window = {
  localStorage: {
    getItem: (key) => storage.get(key) ?? null,
    setItem: (key, value) => storage.set(key, String(value)),
    removeItem: (key) => storage.delete(key),
  },
}

const unit = (n, extra = {}) => ({
  id: `30000000-0000-4000-8000-${String(n).padStart(12, '0')}`,
  code: `U${n}`,
  name: `Unit ${n}`,
  isActive: true,
  ...extra,
})
const first = unit(1)
const second = unit(2)
const restricted = unit(3, { allowedUserIds: ['someone-else'] })
let catalog = [first, second, restricted]
globalThis.useRequestFetch = () => async () => ({ data: catalog, totalPages: 1 })

const userRef = { value: null }
globalThis.useBusinessDeskAuth = () => ({ user: userRef })

const permissionsUrl = dataUrl(transpile('frontend/app/features/ledger/unit-permissions.ts'))
const activeBusinessJs = transpile('frontend/app/composables/useActiveBusiness.ts')
  .split(`'../features/ledger/unit-permissions'`).join(JSON.stringify(permissionsUrl))
  .split('import.meta.client').join('true')
const { useActiveBusiness } = await import(dataUrl(activeBusinessJs))

const ama = { id: '20000000-0000-4000-8000-000000000001', userId: '20000000-0000-4000-8000-000000000001', accountId: '10000000-0000-4000-8000-000000000001', username: 'ama' }
const yaw = { id: '20000000-0000-4000-8000-000000000002', userId: '20000000-0000-4000-8000-000000000002', accountId: ama.accountId, username: 'yaw' }

let checks = 0
const check = (condition, label) => { assert.ok(condition, label); checks++ }

// A fresh store is a page reload: Nuxt state resets, local storage remains.
function freshStore(user) {
  state.clear()
  userRef.value = user
  return useActiveBusiness()
}

// First visit: no cached preference, ensureBusiness selects the first unit
// and caches that validated selection.
let store = freshStore(ama)
check(store.businessId.value === '', 'no selection before the catalog loads')
await store.ensureBusiness()
check(store.businessId.value === first.id, 'first allowed unit selected on first visit')
check([...storage.values()].includes(first.id), 'validated fallback selection is cached')

// Choosing from the global dropdown caches the preference.
store.selectBusiness(second.id)
check(store.businessId.value === second.id, 'dropdown selection applies')
check([...storage.values()].includes(second.id), 'dropdown selection is cached')

// Reload: the preferred unit is restored synchronously from the cache.
store = freshStore(ama)
check(store.businessId.value === second.id, 'preferred unit restored on reload')

// A stale cached id (unit removed) falls back to the first allowed unit and
// overwrites the cache.
for (const key of storage.keys()) storage.set(key, '30000000-0000-4000-8000-000000009999')
store = freshStore(ama)
await store.ensureBusiness()
check(store.businessId.value === first.id, 'unknown cached unit falls back to first allowed unit')
check(![...storage.values()].includes('30000000-0000-4000-8000-000000009999'), 'invalid cached unit overwritten')

// A cached unit the user may no longer use is likewise rejected.
for (const key of storage.keys()) storage.set(key, restricted.id)
store = freshStore(ama)
await store.ensureBusiness()
check(store.businessId.value === first.id, 'restricted cached unit falls back to first allowed unit')

// Preferences are scoped per user: another user in the same tenant starts
// from their own cache, without disturbing the first user's entry.
store.selectBusiness(second.id)
const amaKeys = [...storage.keys()]
store = freshStore(yaw)
check(store.businessId.value === '', 'second user does not inherit the first user preference')
await store.ensureBusiness()
store.selectBusiness(second.id)
check(storage.size > amaKeys.length, 'second user gets a separate cache entry')
check(amaKeys.every((key) => storage.get(key) === second.id), 'first user cache entry untouched')

// With no businesses available the selection and cache are cleared.
catalog = []
store = freshStore(ama)
await store.ensureBusiness()
check(store.businessId.value === '', 'no businesses clears the selection')
check([...storage.values()].filter((value) => value === second.id).length === 1, 'no businesses clears only that user cached preference')

console.log(`${checks} active business persistence checks passed`)
