// Tax table + history/restoration contract tests (migrations 059 + 070).
// Covers the regression where the Add button disappeared on the Tax Table
// page once history was enabled, and the full history/restoration API and
// frontend surface. Run with:
//   node --test test/payroll/tax-table.test.mjs
import test from 'node:test'
import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'

const root = new URL('../../', import.meta.url)
const read = (path) => readFileSync(new URL(path, root), 'utf8')
const has = (text, needle) => assert.ok(text.includes(needle), needle)

// ---------------------------------------------------------------------------
// Schema
// ---------------------------------------------------------------------------

test('migration 059 creates the live tax table and the snapshot history', () => {
  const migration = read('database/migrations/059_payroll_setups.sql')
  has(migration, 'CREATE TABLE pay_tax_tables')
  has(migration, 'rate numeric(9,4) NOT NULL DEFAULT 0 CHECK (rate >= 0 AND rate <= 100)')
  has(migration, 'upper_limit_of_amount numeric(20,4) NOT NULL DEFAULT 0 CHECK (upper_limit_of_amount >= 0)')
  has(migration, 'CREATE TABLE pay_tax_table_history')
  has(migration, "tax_tables jsonb NOT NULL DEFAULT '[]'::jsonb")
  has(migration, "CHECK (jsonb_typeof(tax_tables) = 'array')")
  has(migration, 'ix_pay_tax_table_history_live')
})

test('migration 070 adds the restoration audit columns', () => {
  const up = read('database/migrations/070_payroll_tax_table_history_restore.sql')
  has(up, 'ADD COLUMN IF NOT EXISTS last_restored_at timestamptz')
  has(up, 'ADD COLUMN IF NOT EXISTS last_restored_by_user_id uuid REFERENCES users(id)')
  const down = read('database/migrations/070_payroll_tax_table_history_restore.down.sql')
  has(down, 'DROP COLUMN IF EXISTS last_restored_by_user_id')
  has(down, 'DROP COLUMN IF EXISTS last_restored_at')
})

// ---------------------------------------------------------------------------
// Engine: the tax-table-history resource
// ---------------------------------------------------------------------------

test('the engine serves the full history lifecycle: list, save, get, restore, delete', () => {
  const service = read('domain_services/payroll/PayrollService.cc')
  has(service, 'if (resource == "tax-table-history") {')
  has(service, 'if (action == "save" || action == "create") {')
  has(service, 'if (action == "get") {')
  has(service, 'if (action == "restore") {')
  has(service, 'if (action == "delete") {')
  // Dispatch treats tax-table-history as a special resource with the id
  // validation for get/update/delete/restore.
  has(service, 'resource == "tax-table-history" || increments;')
})

test('saving refuses an empty live table and restoring refuses an empty snapshot', () => {
  const service = read('domain_services/payroll/PayrollService.cc')
  has(service, 'The live tax table has no bands to snapshot. Add the ')
  has(service, 'This snapshot has no tax bands to restore.')
})

test('restore replaces the live bands inside one transaction and stamps the audit trail', () => {
  const service = read('domain_services/payroll/PayrollService.cc')
  // The snapshot row is locked, the live bands are removed, and the snapshot's
  // bands are reinserted — all in the same transaction.
  has(service, 'id=$3 AND is_deleted=false FOR UPDATE')
  has(service, 'DELETE FROM pay_tax_tables WHERE tenant_id=$1 AND ')
  has(service, 'INSERT INTO pay_tax_tables(tenant_id,accounting_unit_id,rate,')
  has(service, 'UPDATE pay_tax_table_history SET last_restored_at=now(), ')
  has(service, 'last_restored_by_user_id=$4, version=$5')
})

test('restore and delete guard against a stale snapshot with optimistic versions', () => {
  const service = read('domain_services/payroll/PayrollService.cc')
  const block = service.slice(
    service.indexOf('if (resource == "tax-table-history") {'),
    service.indexOf('co_return fail("validation_error", "Unknown payroll setup resource.")'),
  )
  assert.match(
    block,
    /b\.isMember\("version"\) && b\["version"\]\.isInt\(\) &&\n.*rows\[0\]\["version"\]\.as<int>\(\) != b\["version"\]\.asInt\(\)/,
  )
  assert.equal(block.match(/Snapshot changed\. Reload before (restoring|deleting)\./g)?.length, 2)
})

test('the list and get endpoints surface the restoration provenance', () => {
  const service = read('domain_services/payroll/PayrollService.cc')
  has(service, 'COALESCE(last_restored_at::text,\'\') AS last_restored_at')
  assert.equal(service.match('item\\["lastRestoredAt"\\] = row\\["last_restored_at"\\]') !== null ||
    service.includes('item["lastRestoredAt"] = row["last_restored_at"].as<std::string>();'), true)
  assert.equal(service.includes('item["lastRestoredAt"] = rows[0]["last_restored_at"].as<std::string>();'), true)
  has(service, 'item["lastRestoredBy"] = row["last_restored_by"].as<std::string>();')
})

// ---------------------------------------------------------------------------
// BFF wiring
// ---------------------------------------------------------------------------

test('the BFF allow-lists both resources and only permits the restore action', () => {
  const util = read('frontend/server/utils/payroll-api.ts')
  has(util, "'tax-tables'")
  has(util, "'tax-table-history'")
  has(util, "action !== 'restore'")
})

test('the tax-table-history wrappers exist beside the restore action', () => {
  for (const path of [
    'frontend/server/api/payroll/[resource]/index.get.ts',
    'frontend/server/api/payroll/[resource]/index.post.ts',
    'frontend/server/api/payroll/[resource]/[id].get.ts',
    'frontend/server/api/payroll/[resource]/[id].put.ts',
    'frontend/server/api/payroll/[resource]/[id].delete.ts',
    // The static tax-table-history/ directory shadows the [resource]
    // catch-all for its whole subtree, so every history operation needs a
    // dedicated handler inside that directory.
    'frontend/server/api/payroll/tax-table-history/index.get.ts',
    'frontend/server/api/payroll/tax-table-history/index.post.ts',
    'frontend/server/api/payroll/tax-table-history/[id].get.ts',
    'frontend/server/api/payroll/tax-table-history/[id].delete.ts',
    'frontend/server/api/payroll/tax-table-history/[id]/restore.post.ts',
  ]) {
    assert.ok(existsSync(new URL(path, root)), path)
  }
  for (const path of [
    'frontend/server/api/payroll/tax-table-history/index.get.ts',
    'frontend/server/api/payroll/tax-table-history/index.post.ts',
    'frontend/server/api/payroll/tax-table-history/[id].get.ts',
    'frontend/server/api/payroll/tax-table-history/[id].delete.ts',
    'frontend/server/api/payroll/tax-table-history/[id]/restore.post.ts',
  ]) {
    const wrapper = read(path)
    has(wrapper, "'tax-table-history'")
  }
  const restore = read('frontend/server/api/payroll/tax-table-history/[id]/restore.post.ts')
  has(restore, "'POST'")
  has(restore, "'restore'")
  // History snapshots are immutable: no PUT/update handler on purpose.
  assert.ok(
    !existsSync(new URL('frontend/server/api/payroll/tax-table-history/[id].put.ts', root)),
    'tax-table-history must not accept updates',
  )
})

test('the upstream controller routes the restore action before the generic routes', () => {
  const header = read('controllers/PayrollController.h')
  has(header, '"/api/v1/payroll/tax-table-history/{1}/restore", drogon::Post')
  has(header, '"/api/v1/payroll/{1}", drogon::Get')
  const controller = read('controllers/PayrollController.cc')
  has(controller, 'co_return co_await run(req, "tax-table-history", "restore", id);')
})

// ---------------------------------------------------------------------------
// Frontend
// ---------------------------------------------------------------------------

test('the tax table setup config enables history and the bands CRUD', () => {
  const config = read('frontend/app/features/payroll/setup-config.ts')
  has(config, "resource: 'tax-tables'")
  has(config, 'history: true')
  has(config, 'Save a snapshot to history before replacing the live table')
})

test('the Add button renders beside Save to history on the tax table page', () => {
  const page = read('frontend/app/components/payroll/PayrollSetupPage.vue')
  // Regression: the header used v-if / v-else-if, so enabling history removed
  // the Add button entirely. Both must be independent renders.
  assert.doesNotMatch(
    page,
    /v-if="config\.history"[\s\S]{0,400}Save to history[\s\S]{0,200}<BaseButton\s+v-else-if="config\.mode !== 'singleton'"/,
  )
  has(page, 'v-if="config.mode !== \'singleton\'"')
  has(page, 'v-if="config.history"')
  has(page, '@click="openCreate"')
  has(page, '@click="historyOpen = true"')
})

test('the history surface previews, restores and deletes snapshots', () => {
  const page = read('frontend/app/components/payroll/PayrollSetupPage.vue')
  // Save: refuses to snapshot an empty live table.
  has(page, 'The live tax table has no bands to snapshot. Add the bands first.')
  has(page, "'/api/payroll/tax-table-history', {\n      method: 'POST',")
  // Restore: sends the previewed version for the optimistic check.
  has(page, 'body: { version: selectedHistory.value.version }')
  has(page, '/restore`')
  // Delete: soft deletion through the same API, with the version guard.
  has(page, '`/api/payroll/tax-table-history/${selectedHistory.value.id}`, {')
  has(page, "method: 'DELETE',")
  has(page, 'body: { version: selectedHistory.value.version },')
  // Provenance: the select labels and the section show the last restore.
  has(page, 'restored ${formatDate(item.lastRestoredAt)}')
  has(page, 'last restored as the live table on')
  // Preview of the selected snapshot's bands.
  has(page, 'selectedHistory.taxTableList || []')
})
