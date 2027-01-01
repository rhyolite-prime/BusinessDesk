// Special earnings (migration 069) contract tests: named earnings with
// Excel-like formulas, processed like Process Pay with category / grade-notch
// / manual-employee exemptions. Run with:
//   node --test test/payroll/special-earnings.test.mjs
import test from 'node:test'
import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'

const root = new URL('../../', import.meta.url)
const read = (path) => readFileSync(new URL(path, root), 'utf8')
const has = (text, needle) => assert.ok(text.includes(needle), needle)

// ---------------------------------------------------------------------------
// Migration 069
// ---------------------------------------------------------------------------

test('migration 069 creates the special earning definitions and exemptions', () => {
  const up = read('database/migrations/069_payroll_special_earnings.sql')
  has(up, 'CREATE TABLE pay_special_earnings')
  has(up, 'formula varchar(2000) NOT NULL CHECK (btrim(formula) <> \'\')')
  has(up, 'earning_type_id uuid NOT NULL REFERENCES pay_allowance_types(id)')
  has(up, "scope varchar(20) NOT NULL\n        CHECK (scope IN ('category', 'grade', 'notch', 'employee'))")
  has(up, 'special_earning_id uuid NOT NULL REFERENCES pay_special_earnings(id) ON DELETE CASCADE')
  has(up, 'uq_pay_special_earnings_live_name')
  // Generated bonus rows keep provenance and survive definition deletion.
  has(up, 'ADD COLUMN is_special_earning boolean NOT NULL DEFAULT false')
  has(up, 'ADD COLUMN special_earning_id uuid REFERENCES pay_special_earnings(id) ON DELETE SET NULL')
  has(up, "('pay_special_earnings','Payroll','payroll')")
  has(up, "('pay_special_earning_exemptions','Payroll','payroll')")

  const down = read('database/migrations/069_payroll_special_earnings.down.sql')
  has(down, 'DROP TABLE IF EXISTS pay_special_earning_exemptions')
  has(down, 'DROP TABLE IF EXISTS pay_special_earnings')
  has(down, 'DROP COLUMN IF EXISTS special_earning_id')
  has(down, 'DROP COLUMN IF EXISTS is_special_earning')
})

// ---------------------------------------------------------------------------
// Engine: formula language, tokens, exemptions, processing
// ---------------------------------------------------------------------------

test('the engine registers the searchable formula tokens the UI offers', () => {
  const engine = read('domain_services/payroll/PayrollSpecialEarnings.cc')
  for (const token of [
    'basic salary',
    'previous salary',
    'basic salary earned',
    'daily rate',
    'hourly rate',
    'days worked',
    'days in month',
    'hours worked',
    'taxable allowances',
    'non taxable allowances',
    'total allowances',
    'overtime amount',
    'benefits in kind',
    'tax reliefs',
  ]) {
    has(engine, `{"${token}",`)
  }
  // Excel-like function set and the operator surface.
  for (const fn of ['"MIN"', '"MAX"', '"ROUND"', '"ABS"', '"IF"']) has(engine, fn)
  has(engine, 'Unknown variable')
})

test('the formula parser is Excel-like and IF evaluates only the chosen branch', () => {
  const engine = read('domain_services/payroll/PayrollSpecialEarnings.cc')
  has(engine, 'class FormulaParser')
  has(engine, 'IF needs a condition and two values: IF(condition, a, b).')
  has(engine, 'Division by zero in the formula.')
  has(engine, 'A space belongs to the identifier only when a further identifier')
  has(engine, 'validateFormula(formula)')
})

test('exemptions exclude by category, grade, notch or manual employee; default is all-inclusive', () => {
  const engine = read('domain_services/payroll/PayrollSpecialEarnings.cc')
  has(engine, "rule.scope == \"employee\"")
  has(engine, "rule.scope == \"category\"")
  has(engine, "rule.scope == \"grade\"")
  has(engine, "rule.scope == \"notch\"")
  has(engine, 'Manually exempted')
  // The file header states the default contract.
  has(engine, 'with no exemption rows every eligible employee is included')
  // Category/grade matching honours the pre-063 biodata name fallback.
  has(engine, 'lowerCopy(employee.categoryName) == lowerCopy(rule.referenceName)')
})

test('processing writes generated values into pay_bonus_onetime_allowances and is idempotent', () => {
  const engine = read('domain_services/payroll/PayrollSpecialEarnings.cc')
  has(engine, 'INSERT INTO pay_bonus_onetime_allowances')
  has(engine, 'is_special_earning, ')
  has(engine, 'special_earning_id')
  // Re-processing soft-deletes the earning's previous generated rows first.
  has(engine, 'UPDATE pay_bonus_onetime_allowances SET is_deleted=true')
  // The wizard's exemption draft is persisted with the run.
  has(engine, 'storeExemptions(tx, who.tenantId, unit, d.id, rules, who.userId)')
  has(engine, 'last_processed_month=$3')
  // Legacy behavioural reference: Process13thMonth in ProcessPayManager.cs.
  has(engine, 'ProcessPayManager.cs Process13thMonth')
})

test('the processing service dispatches special-earnings beside schedules', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  has(service, '#include "PayrollSpecialEarningsInternal.h"')
  has(service, 'if (resource == "special-earnings")')
  has(service, 'payroll_special::execute(resource, action, id, body,')
})

// ---------------------------------------------------------------------------
// Upstream controller + BFF wiring
// ---------------------------------------------------------------------------

test('the controller exposes the special earnings CRUD and run routes', () => {
  const header = read('controllers/PayrollProcessingController.h')
  has(header, '"/api/v1/payroll-processing/special-earnings", drogon::Get')
  has(header, '"/api/v1/payroll-processing/special-earnings", drogon::Post')
  has(header, '"/api/v1/payroll-processing/special-earnings/{1}", drogon::Get')
  has(header, '"/api/v1/payroll-processing/special-earnings/{1}", drogon::Put')
  has(header, '"/api/v1/payroll-processing/special-earnings/{1}",\n                drogon::Delete')
  has(header, '"/api/v1/payroll-processing/special-earnings/{1}/preview"')
  has(header, '"/api/v1/payroll-processing/special-earnings/{1}/process"')

  const controller = read('controllers/PayrollProcessingController.cc')
  has(controller, '"special-earnings", "preview", id, body')
  has(controller, '"special-earnings", "process", id, body')
})

test('the BFF allow-lists the special earnings routes and thin wrappers exist', () => {
  const util = read('frontend/server/utils/payroll-processing-api.ts')
  for (const key of [
    "'GET special-earnings'",
    "'POST special-earnings'",
    "'GET special-earning'",
    "'PUT special-earning'",
    "'DELETE special-earning'",
    "'POST special-earning-preview'",
    "'POST special-earning-process'",
  ]) {
    has(util, key)
  }
  // The action guard accepts the two run actions beside run-now.
  has(util, "action !== 'run-now' && action !== 'preview' && action !== 'process'")

  for (const path of [
    'frontend/server/api/payroll-processing/special-earnings/index.get.ts',
    'frontend/server/api/payroll-processing/special-earnings/index.post.ts',
    'frontend/server/api/payroll-processing/special-earnings/[id].get.ts',
    'frontend/server/api/payroll-processing/special-earnings/[id].put.ts',
    'frontend/server/api/payroll-processing/special-earnings/[id].delete.ts',
    'frontend/server/api/payroll-processing/special-earnings/[id]/preview/index.post.ts',
    'frontend/server/api/payroll-processing/special-earnings/[id]/process/index.post.ts',
  ]) {
    assert.ok(existsSync(new URL(path, root)), path)
  }
})

// ---------------------------------------------------------------------------
// Frontend page
// ---------------------------------------------------------------------------

test('the special earnings page is registered and rendered from a dedicated file', () => {
  const catalog = read('frontend/app/features/payroll/catalog.ts')
  has(catalog, '"id": "process-special-earnings"')
  has(catalog, '"path": "/payroll/process/special-earnings"')
  has(catalog, 'Excel-like formulas')
  has(catalog, 'exempt employees by category, grade/notch or manual selection')

  const page = read('frontend/app/pages/payroll/process/special-earnings.vue')
  has(page, "layout: 'admin-payroll'")
  has(page, '<PayrollSpecialEarningsPage />')
})

test('the page offers suggestive token search and the exemption editor', () => {
  const page = read('frontend/app/components/payroll/PayrollSpecialEarningsPage.vue')
  // Suggestive search inserts tokens at the cursor.
  has(page, 'function insertToken(')
  has(page, 'tokenSearch')
  has(page, 'placeholder="Search tokens…"')
  has(page, 'PayrollSpecialEarningExemptions')
  // The wizard previews before applying.
  has(page, '/preview`')
  has(page, '/process`')
  has(page, 'Apply to')

  const exemptions = read('frontend/app/components/payroll/PayrollSpecialEarningExemptions.vue')
  has(exemptions, "value=\"category\">Employee category")
  has(exemptions, "value=\"grade-notch\">Salary grade &amp; notch")
  has(exemptions, "value=\"employee\">Individual employees")
  has(exemptions, 'All employees are included.')
})

test('the design note documents the feature and its legacy reference', () => {
  const doc = read('docs/payroll-special-earnings.md')
  has(doc, 'Process13thMonth')
  has(doc, 'basic salary*2')
  has(doc, 'category | grade | notch | employee')
})
