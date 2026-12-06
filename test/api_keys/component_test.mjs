// Exercises the real Vue component in a DOM seam; run after frontend dependencies are installed.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { createRequire } from 'node:module'
const require = createRequire(new URL('../../frontend/package.json', import.meta.url))
const { Window } = require('happy-dom')
const window = new Window({ url: 'http://localhost/account' })
for (const name of ['window', 'document', 'navigator', 'HTMLElement', 'SVGElement', 'Element', 'Node', 'Event', 'MouseEvent']) Object.defineProperty(globalThis, name, { value: window[name], configurable: true, writable: true })
const vue = require('vue')
Object.assign(globalThis, { ref: vue.ref, nextTick: vue.nextTick, onMounted: vue.onMounted })
let scrollOptions
window.HTMLElement.prototype.scrollIntoView = function (options) { scrollOptions = options }
let rejectCreate = false, pendingCreate, rejectRevoke = false, pendingRevoke
const revokeCalls = []
let counter = 0
const group = { systemName: 'journals.manage', friendlyName: 'Journals', description: 'Manage journals', subPermissions: [{ systemName: 'journals.view', friendlyName: 'View journals', description: 'Read journals' }] }
const existing = { id: 'old', label: 'Old key', clientId: 'old-client', scopes: ['journals.view'], isActive: true, createdAt: null, lastUsedAt: null }
const key = { id: 'new', label: 'Integration', clientId: 'client', clientSecret: 'secret-once', scopes: ['journals.view'], isActive: true, createdAt: null, lastUsedAt: null }
globalThis.$fetch = async (url, options) => {
  if (!options) return { keys: [existing], permissionGroups: [group] }
  if (url.endsWith('/revoke')) {
    revokeCalls.push(url)
    if (pendingRevoke) await pendingRevoke
    if (rejectRevoke) throw { data: { statusMessage: 'Revocation denied' } }
    return { revoked: true }
  }
  assert.deepEqual(options.body, { label: 'Integration', scopes: ['journals.view'] })
  if (rejectCreate) throw { data: { statusMessage: 'Creation denied' } }
  if (pendingCreate) await pendingCreate
  counter++
  return { ...key, id: `new-${counter}` }
}
const { parse, compileScript } = require('vue/compiler-sfc')
const ts = require('typescript')
const source = readFileSync(new URL('../../frontend/app/components/AccountApiKeys.vue', import.meta.url), 'utf8')
const { descriptor, errors } = parse(source)
assert.deepEqual(errors, [])
const compiled = compileScript(descriptor, { id: 'api-key-test', inlineTemplate: true })
const js = ts.transpileModule(compiled.content, { compilerOptions: { module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020 } }).outputText
const componentModule = { exports: {} }
new Function('require', 'module', 'exports', js)(require, componentModule, componentModule.exports)
const root = document.createElement('div'); document.body.append(root)
const app = vue.createApp(componentModule.exports.default); app.mount(root)
const flush = async () => { await vue.nextTick(); await new Promise(resolve => setTimeout(resolve, 0)); await vue.nextTick() }
const click = el => { assert.ok(el); el.click() }
const button = (text, context = document) => [...context.querySelectorAll('button')].find(el => el.textContent.trim() === text)
await flush()
assert.equal(document.querySelectorAll('table tbody tr').length, 1)
assert.match(document.querySelector('table').textContent, /Old key/)
click(button('Generate a key')); await flush()
let dialog = document.querySelector('dialog')
assert.ok(dialog?.open, 'dialog opens modally')
assert.ok(dialog.querySelector('form'))
click(button('Cancel', dialog)); await flush()
assert.equal(document.querySelector('dialog'), null)
assert.equal(document.activeElement, button('Generate a key'), 'focus returns to trigger')
click(button('Generate a key')); await flush()
dialog = document.querySelector('dialog')
dialog.dispatchEvent(new window.Event('cancel', { cancelable: true }))
await flush()
assert.equal(document.querySelector('dialog'), null, 'Escape cancels dialog')
click(button('Generate a key')); await flush()
dialog = document.querySelector('dialog')
click(dialog); await flush()
assert.equal(document.querySelector('dialog'), null, 'backdrop closes dialog')
click(button('Generate a key')); await flush()
dialog = document.querySelector('dialog')
const input = dialog.querySelector('input[placeholder]'); input.value = 'Integration'; input.dispatchEvent(new window.Event('input', { bubbles: true }))
const checkbox = dialog.querySelector('input[value="journals.view"]'); checkbox.click(); await flush()
rejectCreate = true
click(button('Generate API key', dialog)); await flush()
assert.match(dialog.querySelector('[role="alert"]').textContent, /Creation denied/)
assert.ok(dialog.open, 'failed request keeps form open')
rejectCreate = false
let complete
pendingCreate = new Promise(resolve => { complete = resolve })
click(button('Generate API key', dialog)); await flush()
assert.equal(button('Cancel', dialog).disabled, true)
dialog.dispatchEvent(new window.Event('cancel', { cancelable: true }))
assert.ok(dialog.open, 'in-flight creation cannot be dismissed')
complete(); pendingCreate = null; await flush()
assert.equal(document.querySelector('dialog'), null)
const credentials = document.querySelector('[aria-label="New API credentials"]')
assert.ok(credentials.textContent.includes('secret-once'))
assert.equal(document.activeElement, credentials)
assert.equal(scrollOptions.behavior, 'smooth')
assert.equal(scrollOptions.block, 'start')
assert.equal(document.querySelectorAll('table tbody tr').length, 2)
assert.ok(!document.querySelector('table').textContent.includes('secret-once'))
assert.equal(button('Generate a key').disabled, true, 'one-time secret must be acknowledged')
click(button('I have saved these credentials')); await flush()
assert.equal(button('Generate a key').disabled, false)
assert.equal(document.querySelector('[aria-label="New API credentials"]'), null)
window.confirm = () => { throw new Error('Native confirmation must not be used') }
const revokeButton = document.querySelector('button[aria-label="Revoke Old key"]')
click(revokeButton); await flush()
dialog = document.querySelector('dialog')
assert.ok(dialog?.open, 'revoke confirmation opens as a modal')
assert.match(dialog.textContent, /Old key/)
assert.match(dialog.textContent, /cannot be undone/)
assert.equal(revokeCalls.length, 0, 'opening the dialog does not revoke')
click(button('Cancel', dialog)); await flush()
assert.equal(document.querySelector('dialog'), null)
assert.equal(document.activeElement, revokeButton, 'cancel restores focus')
assert.equal(revokeCalls.length, 0)
click(revokeButton); await flush()
dialog = document.querySelector('dialog')
dialog.dispatchEvent(new window.Event('cancel', { cancelable: true })); await flush()
assert.equal(document.querySelector('dialog'), null, 'Escape cancels revocation')
click(revokeButton); await flush()
dialog = document.querySelector('dialog'); click(dialog); await flush()
assert.equal(document.querySelector('dialog'), null, 'backdrop cancels revocation')
assert.equal(revokeCalls.length, 0)
click(revokeButton); await flush()
dialog = document.querySelector('dialog'); rejectRevoke = true
click(button('Revoke key', dialog)); await flush()
assert.equal(revokeCalls.length, 1)
assert.match(dialog.querySelector('[role="alert"]').textContent, /Revocation denied/)
assert.ok(dialog.open, 'failed revoke remains open for retry')
assert.ok(document.querySelector('button[aria-label="Revoke Old key"]'), 'failure keeps key active')
rejectRevoke = false
let finishRevoke
pendingRevoke = new Promise(resolve => { finishRevoke = resolve })
click(button('Revoke key', dialog)); await flush()
assert.equal(button('Cancel', dialog).disabled, true)
assert.equal(button('Revoking…', dialog).disabled, true)
dialog.dispatchEvent(new window.Event('cancel', { cancelable: true }))
assert.ok(dialog.open, 'in-flight revoke cannot be dismissed')
finishRevoke(); pendingRevoke = null; await flush()
assert.equal(revokeCalls.length, 2)
assert.equal(revokeCalls[1], '/api/account/api-keys/old/revoke')
assert.equal(document.querySelector('dialog'), null)
assert.match(document.querySelector('table').textContent, /Revoked/)
assert.equal(document.activeElement.textContent.trim(), 'Existing keys', 'success moves focus to the list')
window.matchMedia = () => ({ matches: true })
click(button('Generate a key')); await flush()
dialog = document.querySelector('dialog')
const secondInput = dialog.querySelector('input[placeholder]'); secondInput.value = 'Integration'; secondInput.dispatchEvent(new window.Event('input', { bubbles: true }))
dialog.querySelector('input[value="journals.view"]').click(); await flush()
click(button('Generate API key', dialog)); await flush()
assert.equal(scrollOptions.behavior, 'auto', 'respects reduced-motion preference')
app.unmount(); window.happyDOM.abort()
console.log('API key component tests passed')
