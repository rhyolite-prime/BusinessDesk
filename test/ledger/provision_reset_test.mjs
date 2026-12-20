import assert from 'node:assert/strict'
import fs from 'node:fs'

const read = (path) => fs.readFileSync(path, 'utf8')

// ---------------------------------------------------------------------------
// 1. BusinessProvisioningService: clone / starter / periods / system numbers
// ---------------------------------------------------------------------------
const provisioning = read('domain_services/gl/BusinessProvisioningService.cc')
assert.match(provisioning, /BusinessProvisioningService::seed\(/)
assert.match(provisioning, /options\.isMember\("chart"\)/)
assert.match(provisioning, /sourceUnitId/)

// Clone: temp map with ON COMMIT DROP, five clone groups, default-GL remap,
// and no balance copying.
assert.match(provisioning, /CREATE TEMP TABLE provision_clone_map/)
assert.match(provisioning, /ON COMMIT DROP/)
const cloneSteps = [...provisioning.matchAll(/\{\s*"(\w+)",\s*"(gl_\w+)"/g)].map(
  (m) => [m[1], m[2]],
)
assert.deepEqual(cloneSteps, [
  ['group', 'gl_account_groups'],
  ['control', 'gl_account_controls'],
  ['account', 'gl_accounts'],
  ['bank', 'gl_bank_accounts'],
  ['imprest', 'gl_imprest_categories'],
])
assert.match(provisioning, /INSERT INTO gl_default_accounts/)
assert.match(provisioning, /old_id/)

// Starter chart: one VALUES statement per table with the expected row counts.
function starterStatements(table) {
  const statements = provisioning
    .split(new RegExp(`INSERT INTO ${table}\\b`))
    .slice(1)
    .map((chunk) => chunk.split(';')[0])
    .filter((statement) => statement.includes('VALUES'))
  assert.ok(statements.length >= 1, `starter INSERT for ${table}`)
  return statements
}
const starterGroupStmts = starterStatements('gl_account_groups')
const starterControlStmts = starterStatements('gl_account_controls')
const starterAccountStmts = starterStatements('gl_accounts')
assert.equal(starterGroupStmts.length, 2) // roots, then branches
assert.equal(starterControlStmts.length, 2) // top level, then nested
assert.equal(starterAccountStmts.length, 1)
const rowCount = (statement) => (statement.match(/\(\$/g) || []).length
const totalRows = (statements) => statements.reduce((n, statement) => n + rowCount(statement), 0)
assert.equal(totalRows(starterGroupStmts), 8)
assert.equal(totalRows(starterControlStmts), 11)
assert.equal(totalRows(starterAccountStmts), 8)

// Every placeholder must be within the 17 bound parameters, and each
// statement's parameter count must not exceed the arguments passed to it
// (roots 3, branches 5, controls 9, nested 7, accounts 17).
const boundArgs = [3, 5, 9, 7, 17]
const allStmts = [...starterGroupStmts, ...starterControlStmts, ...starterAccountStmts]
assert.equal(allStmts.length, boundArgs.length)
allStmts.forEach((statement, index) => {
  const numbers = [...statement.matchAll(/\$(\d+)/g)].map((m) => Number(m[1]))
  assert.ok(numbers.length > 0)
  const max = Math.max(...numbers)
  assert.ok(max <= 17, `max placeholder ${max}`)
  assert.ok(max <= boundArgs[index], `statement ${index} needs ${max} args, bound ${boundArgs[index]}`)
})
// Starter account numbers and their types.
const starterAccounts = starterAccountStmts.join('\n')
// standard_account_type is the numeric AccountType enum: Asset 0 … Expense 4.
for (const [number, typeCode] of [
  ['1000', 0],
  ['1010', 0],
  ['1100', 0],
  ['2000', 1],
  ['3000', 2],
  ['4000', 3],
  ['5000', 4],
  ['5100', 4],
]) {
  assert.ok(starterAccounts.includes(`'${number}'`), `account ${number}`)
  assert.ok(
    starterAccounts.includes(`,'active',$3,${typeCode},true,false`),
    `account ${number} type ${typeCode}`,
  )
}
assert.ok(starterAccounts.includes("'active'"))
assert.ok(starterAccounts.includes('true')) // allow_manual_posting

// Periods: generated months, existence guard, per-period created events.
assert.match(provisioning, /generate_series\(0,11\)/)
assert.match(provisioning, /NOT EXISTS/)
assert.match(provisioning, /gl_accounting_period_events/)
assert.match(provisioning, /'created'/)
assert.match(provisioning, /'open'/)
assert.match(provisioning, /Provisioned with business setup/)

// System numbers are report-only: the three live keys decide ready/missing.
for (const key of ['journal-batch-id', 'gl-voucher-batch-id', 'gl-receipt-voucher-id']) {
  assert.ok(provisioning.includes(key), `system number key ${key}`)
}
assert.ok(provisioning.includes('"ready"') && provisioning.includes('"missing"'))
console.log('BusinessProvisioningService clone, starter chart, periods and system-number checks passed')

// ---------------------------------------------------------------------------
// 2. AccountingUnitService: provision and archive branches
// ---------------------------------------------------------------------------
const unitService = read('domain_services/gl/AccountingUnitService.cc')
assert.match(unitService, /operation\s*==\s*"provision"/)
assert.match(unitService, /BusinessProvisioningService::seed/)
assert.match(unitService, /result\.result\["seed"\]\s*=\s*seedInfo\.result/)
assert.match(unitService, /operation\s*==\s*"archive"/)
assert.match(unitService, /Business archived/)
assert.match(unitService, /is_active\s*=\s*false/)
assert.match(unitService, /INSERT INTO gl_accounting_period_events/)
assert.match(unitService, /VALUES\(\$1,\$2,\$3,'closed','open','closed'/)
assert.ok(unitService.includes('"seed"'), 'seed accepted by the field whitelist')
console.log('AccountingUnitService provision and archive checks passed')

// ---------------------------------------------------------------------------
// 3. Routes: controller headers
// ---------------------------------------------------------------------------
const unitController = read('controllers/AccountingUnitController.h')
assert.ok(unitController.includes('/api/v1/ledger/accounting-units/provision'))
assert.ok(unitController.includes('/api/v1/ledger/accounting-units/{1}/archive'))
const unitControllerCc = read('controllers/AccountingUnitController.cc')
assert.match(unitControllerCc, /op=="create"\|\|op=="provision"\?drogon::k201Created/)
const prefController = read('controllers/PreferencesController.h')
assert.ok(prefController.includes('/api/v1/preferences/unit-reset/preview'))
assert.ok(prefController.includes('/api/v1/preferences/unit-reset/execute'))
const prefControllerCc = read('controllers/PreferencesController.cc')
assert.match(prefControllerCc, /code == "not_found"\s*\? drogon::k404NotFound/)
console.log('Provision, archive and unit-reset routes registered with correct status codes')

// ---------------------------------------------------------------------------
// 4. PreferencesService: unit-preview / unit-reset validation + runUnitReset
// ---------------------------------------------------------------------------
const preferences = read('domain_services/preferences/PreferencesService.cc')
assert.match(preferences, /op == "unit-preview"/)
assert.match(preferences, /op == "unit-reset"/)
assert.match(preferences, /runUnitReset/)
// Exact field sets for the two operations.
assert.match(preferences, /fields\(body, \{"accountingUnitId"\}\)/)
assert.match(
  preferences,
  /fields\(body, \{"accountingUnitId", "password", "confirmation",\s*"reason"\}\)/,
)
// Confirmation is the typed unit CODE, not the id.
assert.match(preferences, /trimmed\(body\["confirmation"\]\.asString\(\)\) != code/)
// Unit-scoped registry via pg_constraint depth order.
assert.match(preferences, /pg_constraint/)
assert.match(preferences, /accounting_unit_id/)
assert.match(preferences, /max\(d\) AS d/)
assert.match(preferences, /DELETE FROM ONLY/)
// Table-name identifier re-check before deletion.
assert.ok(preferences.includes('[a-z_][a-z0-9_]*'))
// Counters and sequences handled explicitly; blocked tables reported.
assert.ok(preferences.includes('core_unit_system_counters'))
assert.ok(preferences.includes('gl_supplier_voucher_sequences'))
assert.match(preferences, /Unregistered unit-scoped tables/)
// Events: scope=unit for auth failures, completed event with deletedRows.
assert.match(preferences, /details\["scope"\] = "unit"/)
assert.match(preferences, /deletedRows/)
// Admin gate + rate limit + bcrypt reuse from the tenant reset path.
assert.match(preferences, /core_tenant_reset_auth_limits/)
assert.match(preferences, /bcrypt::validatePassword/)
console.log('PreferencesService unit-preview and unit-reset checks passed')

// ---------------------------------------------------------------------------
// 5. Frontend: wizard, BFF routes, archive and business-reset UI
// ---------------------------------------------------------------------------
const wizard = read('frontend/app/pages/ledger/accounting-units/provision.vue')
for (const needle of [
  'Provision business',
  'Business details',
  'Chart of accounts',
  'Accounting periods',
  'Review',
  '/api/ledger/accounting-units/provision',
  'fiscalYears',
  'starter',
  'clone',
  'none',
  'systemNumbers',
]) {
  assert.ok(wizard.includes(needle), `wizard missing ${needle}`)
}
const provisionBff = read('frontend/server/api/ledger/accounting-units/provision.post.ts')
assert.ok(provisionBff.includes('validateProvisionBody'))
assert.ok(provisionBff.includes("'accounting-units/provision'"))
const unitApi = read('frontend/server/utils/accounting-unit-api.ts')
assert.match(unitApi, /export function validateProvisionBody/)
for (const needle of ['sourceUnitId', 'fiscalYears', 'starter', 'clone', 'none']) {
  assert.ok(unitApi.includes(needle), `validator missing ${needle}`)
}
for (const file of [
  'frontend/server/api/preferences/unit-reset/preview.post.ts',
  'frontend/server/api/preferences/unit-reset/execute.post.ts',
]) {
  assert.ok(fs.existsSync(file), `missing ${file}`)
  assert.ok(read(file).includes('unit-'), `${file} must map to the unit-reset backend ops`)
}
const prefApi = read('frontend/server/utils/preferences-api.ts')
assert.ok(prefApi.includes("'unit-preview'") && prefApi.includes("'unit-reset'"))
assert.ok(prefApi.includes('/unit-reset/preview') && prefApi.includes('/unit-reset/execute'))
assert.ok(prefApi.includes('not_found'))
const unitsPage = read('frontend/app/pages/ledger/accounting-units/index.vue')
assert.ok(unitsPage.includes('/accounting-units/provision'))
assert.ok(unitsPage.includes('/archive'))
assert.ok(unitsPage.includes('archiveUnit'))
const prefsPage = read('frontend/app/pages/preferences.vue')
for (const needle of [
  '/api/preferences/unit-reset/preview',
  '/api/preferences/unit-reset/execute',
  'Reset one business',
  'unitConfirmation !== unitPreview.unit.code',
]) {
  assert.ok(prefsPage.includes(needle), `preferences page missing ${needle}`)
}
console.log('Frontend wizard, BFF routes, archive and business-reset UI checks passed')

// ---------------------------------------------------------------------------
// 6. Starter chart parity with the frontend setup-data seeds
// ---------------------------------------------------------------------------
const setupData = read('frontend/app/features/ledger/setup-data.ts')
function seedNames(blockName, field) {
  const block = setupData.split(`const ${blockName}`)[1]?.split('\n]\n')[0] ?? ''
  const names = [...block.matchAll(new RegExp(`${field}: '([^']+)'`, 'g'))].map((m) => m[1])
  assert.ok(names.length >= 8, `${blockName} names found: ${names.length}`)
  return names
}
const headSeedNames = seedNames('accountHeadSeed', 'name')
const controlSeedNames = seedNames('accountControlSeed', 'accountHeaderName')
assert.equal(headSeedNames.length, 8)
assert.equal(controlSeedNames.length, 11)
const allGroups = starterGroupStmts.join('\n')
const allControls = starterControlStmts.join('\n')
for (const name of headSeedNames) assert.ok(allGroups.includes(`'${name}'`), `group ${name} in starter chart`)
for (const name of controlSeedNames) assert.ok(allControls.includes(`'${name}'`), `control ${name} in starter chart`)
console.log('Starter chart matches setup-data account head and control seeds')
