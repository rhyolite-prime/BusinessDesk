import assert from 'node:assert/strict'
import fs from 'node:fs'
import { isBusinessAllowed } from '../../frontend/app/features/ledger/unit-permissions.ts'

let checks = 0
const check = (ok, label) => { assert.ok(ok, label); checks++ }
const read = (path) => fs.readFileSync(path, 'utf8')

// 1. Unit tests for the business permission rule (mirrors isCostCenterAllowed)
check(!isBusinessAllowed(null, 'u-1'), 'null business is rejected')
check(!isBusinessAllowed(undefined, 'u-1'), 'undefined business is rejected')

const openBusiness = { id: 'b-1', name: 'Open' }
check(isBusinessAllowed(openBusiness, 'u-1'), 'business without allowedUserIds is unrestricted for any user')
check(isBusinessAllowed(openBusiness, null), 'business without allowedUserIds is unrestricted even for anonymous')

const emptyList = { id: 'b-2', name: 'General', allowedUserIds: [] }
check(isBusinessAllowed(emptyList, 'u-1'), 'business with empty allowedUserIds is unrestricted')
check(isBusinessAllowed(emptyList, null), 'empty allow-list stays open for a null user')

const restricted = { id: 'b-3', name: 'Client books', allowedUserIds: ['user-100', 'user-200'] }
check(isBusinessAllowed(restricted, 'user-100'), 'listed user is permitted')
check(isBusinessAllowed(restricted, 'user-200'), 'second listed user is permitted')
check(!isBusinessAllowed(restricted, 'user-300'), 'unlisted user is denied')
check(!isBusinessAllowed(restricted, null), 'null user is denied on a restricted business')
check(!isBusinessAllowed(restricted, ''), 'empty user is denied on a restricted business')
console.log('Business permission rule checks passed')

// 2. Migration: user_accounting_units + reset-registry membership
const upSql = read('database/migrations/051_multi_business_unit_permissions.sql')
const downSql = read('database/migrations/051_multi_business_unit_permissions.down.sql')
check(upSql.includes('CREATE TABLE IF NOT EXISTS user_accounting_units'), 'migration creates the grants table')
check(upSql.includes('PRIMARY KEY (tenant_id, accounting_unit_id, user_id)'), 'grants are unique per tenant/business/user')
check(upSql.includes('REFERENCES core_accounting_units (tenant_id, id)'), 'grants reference the unit through the composite key')
check(upSql.includes('REFERENCES users (id)'), 'grants reference tenant users')
check(upSql.includes('ix_user_accounting_units_user'), 'user-side lookup index exists')
check(upSql.includes("INSERT INTO core_tenant_reset_registry"), 'table joins the reset registry so unit and tenant resets cover it')
check(upSql.includes("'user_accounting_units'"), 'registry row names the grants table')
check(downSql.includes('DROP TABLE IF EXISTS user_accounting_units'), 'down migration drops the grants table')
check(downSql.includes('DELETE FROM core_tenant_reset_registry'), 'down migration unregisters the table')
console.log('Migration checks passed')

// 3. C++ guard: ownership overload + grants overload
const guardH = read('domain_services/shared/AccountingUnitGuard.h')
const guardCc = read('domain_services/shared/AccountingUnitGuard.cc')
check(guardH.includes('unitPermittedFor'), 'guard header exposes the grants-only check')
check(guardH.includes('const std::string &userId'), 'guard header declares the four-argument overload')
check(guardCc.includes('user_accounting_units'), 'grants query targets the grants table')
check(guardCc.includes('AS restricted') && guardCc.includes('AS granted'), 'single round trip reads restricted and granted flags')
check(guardCc.includes('!restricted || granted'), 'unrestricted or listed user passes')
check(guardCc.includes('co_await db->execSqlCoro(kGrantsSql, tenantId, unitId, userId)'), 'grants run as a single round trip')
check(guardCc.includes('if (owned.empty()) co_return false;'), 'four-argument overload gates on ownership before grants')

// Every guard call site passes the signed-in user so grants are enforced.
for (const [file, needle] of [
  ['domain_services/dm/DmService.cc', 'unit_guard::activeUnitOwned(db, tenantId, unitId, who.userId)'],
  ['domain_services/reconciliation/ReconciliationHistoryService.cc', 'unitId, identity.userId'],
  ['domain_services/reconciliation/ReconciliationJobService.cc', 'accountingUnitId, identity.userId'],
  ['controllers/ReconciliationController.cc', 'identity.userId'],
]) {
  check(read(file).includes(needle), `${file} passes the user into the guard`)
}
console.log('Guard and call-site checks passed')

// 4. Transaction enforcement: journals and supplier vouchers
const journalService = read('domain_services/gl/JournalService.cc')
check(journalService.includes('unit_guard::unitPermittedFor(db,who.tenantId,unit,who.userId)'), 'JournalService checks unit grants')
check(journalService.includes('You do not have permission to post to this business.'), 'JournalService denial message is explicit')
const voucherService = read('domain_services/gl/SupplierVoucherService.cc')
check(voucherService.includes('unit_guard::unitPermittedFor(db, who.tenantId, unit, who.userId)'), 'SupplierVoucherService checks unit grants')
check(voucherService.includes('You do not have permission to post to this business.'), 'SupplierVoucherService denial message is explicit')
console.log('Backend transaction enforcement checks passed')

// 5. AccountingUnitService permission operations
const unitService = read('domain_services/gl/AccountingUnitService.cc')
check(unitService.includes('operation=="users"'), 'service supports the users operation')
check(unitService.includes('operation=="get_permissions"'), 'service supports get_permissions')
check(unitService.includes('operation=="set_permissions"'), 'service supports set_permissions')
check(unitService.includes('FROM user_accounting_units'), 'service reads the grants table')
check(unitService.includes('DELETE FROM user_accounting_units WHERE tenant_id=$1 AND accounting_unit_id=$2'), 'set_permissions replaces the allow-list')
check(unitService.includes('jsonb_array_elements_text'), 'set_permissions expands the validated id array')
check(unitService.includes('Each allowed user must belong to this tenant.'), 'set_permissions validates tenant membership')
check(unitService.includes('operation=="users"||operation=="get_permissions"'), 'read-only permission ops skip the write transaction')
check(unitService.includes('operation!="get_permissions"'), 'get_permissions does not take a write lock')
const unitServiceList = read('domain_services/gl/GlService.cc')
check(unitServiceList.includes('allowedByUnit'), 'unit list loads the per-unit allow-list')
check(unitServiceList.includes('camelCaseAccountingUnit["allowedUserIds"]'), 'unit list responses carry allowedUserIds')
console.log('AccountingUnitService permission operations checks passed')

// 6. Controller routes
const unitControllerH = read('controllers/AccountingUnitController.h')
check(unitControllerH.includes('/api/v1/ledger/accounting-units/users'), 'users route registered')
check(unitControllerH.includes('/api/v1/ledger/accounting-units/{1}/permissions'), 'permissions routes registered')
check(unitControllerH.includes('drogon::Get') && unitControllerH.includes('drogon::Put'), 'permissions expose GET and PUT')
const unitControllerCc = read('controllers/AccountingUnitController.cc')
check(unitControllerCc.includes('handle(req,"get_permissions",id)'), 'controller delegates get_permissions')
check(unitControllerCc.includes('handle(req,"set_permissions",id)'), 'controller delegates set_permissions')
check(unitControllerCc.includes('handle(req,"users")'), 'controller delegates users')
check(unitControllerCc.includes('code=="forbidden"?drogon::k403Forbidden'), 'forbidden maps to 403')
console.log('Controller route checks passed')

// 7. Nuxt server routes + validation
check(fs.existsSync('frontend/server/api/ledger/accounting-units/users.get.ts'), 'users.get.ts exists')
check(fs.existsSync('frontend/server/api/ledger/accounting-units/[id]/permissions.get.ts'), 'permissions.get.ts exists')
check(fs.existsSync('frontend/server/api/ledger/accounting-units/[id]/permissions.put.ts'), 'permissions.put.ts exists')
check(read('frontend/server/api/ledger/accounting-units/users.get.ts').includes("'accounting-units/users'"), 'users route proxies the backend users op')
check(read('frontend/server/api/ledger/accounting-units/[id]/permissions.put.ts').includes('validatePermissionsBody'), 'permissions PUT validates the body')
const unitApi = read('frontend/server/utils/accounting-unit-api.ts')
check(unitApi.includes('export function validatePermissionsBody'), 'validator exported')
check(unitApi.includes('allowedUserIds must be an array of user UUIDs'), 'validator rejects non-uuid entries')
check(unitApi.includes('Provide allowedUserIds only.'), 'validator rejects extra fields')
console.log('BFF route checks passed')

// 8. Global switcher filtering
const activeBusiness = read('frontend/app/composables/useActiveBusiness.ts')
check(activeBusiness.includes("import { isBusinessAllowed } from '../features/ledger/unit-permissions'"), 'composable imports the rule')
check(activeBusiness.includes('business.isActive !== false && isBusinessAllowed(business, currentUserId.value)'), 'businesses computed filters by permission')
check(activeBusiness.includes('businesses.value.some(business => business.id === id)'), 'selectBusiness refuses restricted businesses')
check(activeBusiness.includes('allowedUserIds?: string[]'), 'BusinessOption carries the allow-list')
console.log('Switcher filtering checks passed')

// 9. Journal page enforcement
const journalVue = read('frontend/app/pages/ledger/journals/new.vue')
check(journalVue.includes("import { isBusinessAllowed } from '../../../features/ledger/unit-permissions'"), 'journal page imports the rule')
check(journalVue.includes('allowedUnits = computed'), 'journal page computes permitted units')
check(journalVue.includes('You do not have permission to post to this business.'), 'journal page validates the active business on save')
check(journalVue.includes('v-for="u in allowedUnits"'), 'journal unit selector only lists permitted businesses')
check(journalVue.includes('You do not have permission to use this business.'), 'journal page rejects a restricted deep-linked unit')
console.log('Journal page checks passed')

// 10. Voucher page enforcement
const voucherLookups = read('frontend/app/features/ledger/useVoucherLookups.ts')
check(voucherLookups.includes("import { isBusinessAllowed } from './unit-permissions'"), 'voucher lookups import the rule')
check(voucherLookups.includes('x.isActive && isBusinessAllowed(x, currentUserId.value)'), 'voucher unit catalog filters by permission')
const voucherVue = read('frontend/app/pages/ledger/vouchers/new/[type].vue')
check(voucherVue.includes("import { isBusinessAllowed } from '../../../../features/ledger/unit-permissions'"), 'voucher page imports the rule')
check(voucherVue.includes('You do not have permission to post to this business.'), 'voucher page validates the active business')
console.log('Voucher page checks passed')

// 11. Accounting Units screen: permissions modal
const unitsPage = read('frontend/app/pages/ledger/accounting-units/index.vue')
check(unitsPage.includes('openPermissions'), 'units page can open the permissions dialog')
check(unitsPage.includes('savePermissions'), 'units page saves permissions')
check(unitsPage.includes('/permissions'), 'units page calls the permissions endpoints')
check(unitsPage.includes('allowedUserIds?: string[]'), 'unit rows carry the allow-list')
check(unitsPage.includes('Business permissions'), 'permissions dialog title present')
check(unitsPage.includes('Restricted to the selected users'), 'dialog explains the restricted state')
check(unitsPage.includes('the business stays open to every user'), 'dialog explains the open state')
check(unitsPage.includes('ShieldCheck'), 'rows expose the permissions action and badge')
console.log('Accounting Units permissions dialog checks passed')

// 12. Guard harness covers grants
const guardTest = read('test/users/unit_guard_test.cc')
check(guardTest.includes('granted user accepted on restricted unit'), 'harness accepts a listed user')
check(guardTest.includes('unlisted user denied on restricted unit'), 'harness denies an unlisted user')
check(guardTest.includes('empty user denied on restricted unit'), 'harness denies an empty user on a restricted unit')
check(guardTest.includes('unrestricted unit accepts any user'), 'harness keeps open businesses open')
check(guardTest.includes('unitPermittedFor'), 'harness exercises the grants-only check')
console.log('Guard harness checks passed')

console.log(`All unit-permission checks passed (${checks} assertions)`)
