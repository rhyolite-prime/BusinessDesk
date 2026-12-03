import assert from 'node:assert/strict'
import fs from 'node:fs'
import { isCostCenterAllowed } from '../../frontend/app/features/ledger/cost-center-permissions.ts'
import { validatePettyCashLinePermissions } from '../../frontend/app/features/ledger/petty-cash-data.ts'
import { validateImprestUnitPermissions } from '../../frontend/app/features/ledger/imprest-data.ts'

let checks = 0
const check = (ok, label) => { assert.ok(ok, label); checks++ }

// 1. Unit Tests for Cost Center Permission Rules
check(!isCostCenterAllowed(null, 'u-1'), 'null cost center is rejected')
check(!isCostCenterAllowed(undefined, 'u-1'), 'undefined cost center is rejected')

const unrestrictedNoArray = { id: 'cc-1', name: 'Open Unit' }
check(isCostCenterAllowed(unrestrictedNoArray, 'u-1'), 'unit without allowedUserIds is unrestricted for any user')
check(isCostCenterAllowed(unrestrictedNoArray, null), 'unit without allowedUserIds is unrestricted even for anonymous')

const unrestrictedEmptyArray = { id: 'cc-2', name: 'General', allowedUserIds: [] }
check(isCostCenterAllowed(unrestrictedEmptyArray, 'u-1'), 'unit with empty allowedUserIds is unrestricted for u-1')
check(isCostCenterAllowed(unrestrictedEmptyArray, 'u-2'), 'unit with empty allowedUserIds is unrestricted for u-2')
check(isCostCenterAllowed(unrestrictedEmptyArray, null), 'unit with empty allowedUserIds is unrestricted for null user')

const restrictedUnit = { id: 'cc-3', name: 'Finance Exec', allowedUserIds: ['user-100', 'user-200'] }
check(isCostCenterAllowed(restrictedUnit, 'user-100'), 'user-100 is permitted in restricted unit')
check(isCostCenterAllowed(restrictedUnit, 'user-200'), 'user-200 is permitted in restricted unit')
check(!isCostCenterAllowed(restrictedUnit, 'user-300'), 'user-300 is denied in restricted unit')
check(!isCostCenterAllowed(restrictedUnit, null), 'null user is denied in restricted unit')
check(!isCostCenterAllowed(restrictedUnit, ''), 'empty user is denied in restricted unit')

// 2. Database Migrations
const upSql = fs.readFileSync('database/migrations/044_cost_center_permissions.sql', 'utf8')
const downSql = fs.readFileSync('database/migrations/044_cost_center_permissions.down.sql', 'utf8')

check(upSql.includes('core_cost_centers'), 'migration targets core_cost_centers table')
check(upSql.includes('allowed_user_ids jsonb'), 'adds allowed_user_ids jsonb column')
check(upSql.includes("DEFAULT '[]'::jsonb"), 'defaults to empty JSON array')
check(upSql.includes('chk_core_cost_centers_allowed_user_ids'), 'adds json array check constraint')
check(downSql.includes('DROP COLUMN IF EXISTS allowed_user_ids'), 'down migration drops column')

// 3. C++ Shared CostCenterService & Controller
const costCenterServiceCode = fs.readFileSync('domain_services/shared/CostCenterService.cc', 'utf8')
const costCenterControllerCode = fs.readFileSync('controllers/CostCenterController.cc', 'utf8')
const costCenterControllerHeader = fs.readFileSync('controllers/CostCenterController.h', 'utf8')

check(costCenterServiceCode.includes('allowed_user_ids'), 'service reads/writes allowed_user_ids')
check(costCenterServiceCode.includes('op=="users"'), 'service supports users operation')
check(costCenterServiceCode.includes('op=="get_permissions"'), 'service supports get_permissions operation')
check(costCenterServiceCode.includes('op=="set_permissions"'), 'service supports set_permissions operation')
check(costCenterControllerHeader.includes('getPermissions'), 'controller header exposes getPermissions')
check(costCenterControllerHeader.includes('setPermissions'), 'controller header exposes setPermissions')
check(costCenterControllerHeader.includes('listUsers'), 'controller header exposes listUsers')
check(costCenterControllerCode.includes('get_permissions'), 'controller delegates get_permissions')
check(costCenterControllerCode.includes('set_permissions'), 'controller delegates set_permissions')

// 4. Nuxt Server API routes for Cost Center Permissions
check(fs.existsSync('frontend/server/api/shared/cost-centers/users.get.ts'), 'users.get.ts route exists')
check(fs.existsSync('frontend/server/api/shared/cost-centers/[id]/permissions.get.ts'), '[id]/permissions.get.ts route exists')
check(fs.existsSync('frontend/server/api/shared/cost-centers/[id]/permissions.put.ts'), '[id]/permissions.put.ts route exists')

const apiUtil = fs.readFileSync('frontend/server/utils/cost-center-api.ts', 'utf8')
check(apiUtil.includes('subpath'), 'costCenterRequest supports subpaths')

// 5. Backend Transaction Enforcement: Journals (JournalService.cc)
const journalServiceCode = fs.readFileSync('domain_services/gl/JournalService.cc', 'utf8')
check(journalServiceCode.includes('allowed_user_ids'), 'JournalService selects allowed_user_ids from core_cost_centers')
check(journalServiceCode.includes('centerAllowed'), 'JournalService tracks cost center permission state')
check(journalServiceCode.includes('You do not have permission to post to this cost center.'), 'JournalService validates cost center user permissions on journal lines')
check(journalServiceCode.includes('v["allowedUserIds"]'), 'JournalService options endpoint includes allowedUserIds on cost center catalog')

// 6. Backend Transaction Enforcement: Vouchers (SupplierVoucherService.cc)
const voucherServiceCode = fs.readFileSync('domain_services/gl/SupplierVoucherService.cc', 'utf8')
check(voucherServiceCode.includes('allowed_user_ids'), 'SupplierVoucherService selects allowed_user_ids from core_cost_centers')
check(voucherServiceCode.includes('centerAllowed'), 'SupplierVoucherService tracks cost center permission state')
check(voucherServiceCode.includes('You do not have permission to post to this cost center.'), 'SupplierVoucherService throws when user lacks permission on voucher cost center')

// 7. Frontend Transaction Enforcement: Journals (journals/new.vue)
const journalVue = fs.readFileSync('frontend/app/pages/ledger/journals/new.vue', 'utf8')
check(journalVue.includes('isCostCenterAllowed'), 'journal page imports isCostCenterAllowed')
check(journalVue.includes('allowedCostCenters'), 'journal page filters selectable cost centers based on user permissions')
check(journalVue.includes('centerChoices'), 'journal page binds centerChoices to permitted cost centers')
check(journalVue.includes('You do not have permission to post to cost center'), 'journal page validates lines and header against cost center permissions')

// 8. Frontend Transaction Enforcement: Vouchers (vouchers/new/[type].vue)
const voucherVue = fs.readFileSync('frontend/app/pages/ledger/vouchers/new/[type].vue', 'utf8')
check(voucherVue.includes('isCostCenterAllowed'), 'voucher page imports isCostCenterAllowed')
check(voucherVue.includes('allowedOrganizationalUnits'), 'voucher page filters selectable organizational units based on user permissions')
check(voucherVue.includes('organizationChoices'), 'voucher page binds organizationChoices to permitted organizational units')
check(voucherVue.includes('You do not have permission to post to organizational unit'), 'voucher page validates lines against organizational unit permissions')

// 9. Frontend Transaction Enforcement: Petty Cash (petty-cash/new.vue & index.vue & petty-cash-data.ts)
const pettyCashNewVue = fs.readFileSync('frontend/app/pages/ledger/petty-cash/new.vue', 'utf8')
const pettyCashIndexVue = fs.readFileSync('frontend/app/pages/ledger/petty-cash/index.vue', 'utf8')
const pettyCashDataCode = fs.readFileSync('frontend/app/features/ledger/petty-cash-data.ts', 'utf8')

check(pettyCashNewVue.includes('isCostCenterAllowed'), 'petty cash new form imports isCostCenterAllowed')
check(pettyCashNewVue.includes('allowedOrganizationalUnits'), 'petty cash new form computes allowedOrganizationalUnits')
check(pettyCashNewVue.includes('You do not have permission to post to organizational unit'), 'petty cash new form validates expense lines against permissions')

check(pettyCashIndexVue.includes('isCostCenterAllowed'), 'petty cash index form imports isCostCenterAllowed')
check(pettyCashIndexVue.includes('allowedOrganizationalUnits'), 'petty cash index form computes allowedOrganizationalUnits')
check(pettyCashIndexVue.includes('You do not have permission to post to organizational unit'), 'petty cash index form validates expense lines against permissions')

check(pettyCashDataCode.includes('validatePettyCashLinePermissions'), 'petty-cash-data exports validatePettyCashLinePermissions')

const dummyUnits = [
  { id: 'ou-open', name: 'Open Unit', allowedUserIds: [] },
  { id: 'ou-locked', name: 'Locked Unit', allowedUserIds: ['user-100'] },
]
check(validatePettyCashLinePermissions({ organizationUnitId: 'ou-open' }, 'user-999', dummyUnits), 'petty cash line with unrestricted unit allows any user')
check(validatePettyCashLinePermissions({ organizationUnitId: 'ou-locked' }, 'user-100', dummyUnits), 'petty cash line with restricted unit allows listed user')
check(!validatePettyCashLinePermissions({ organizationUnitId: 'ou-locked' }, 'user-999', dummyUnits), 'petty cash line with restricted unit blocks unlisted user')

// 10. Frontend Transaction Enforcement: Accountable Imprests (imprests/index.vue & imprest-data.ts)
const imprestsIndexVue = fs.readFileSync('frontend/app/pages/ledger/imprests/index.vue', 'utf8')
const imprestDataCode = fs.readFileSync('frontend/app/features/ledger/imprest-data.ts', 'utf8')

check(imprestsIndexVue.includes('isCostCenterAllowed'), 'imprests index page imports isCostCenterAllowed')
check(imprestsIndexVue.includes('allowedOrganizationalUnits'), 'imprests index page computes allowedOrganizationalUnits')
check(imprestsIndexVue.includes('You do not have permission to post to organizational unit'), 'imprests index page validates saveImprest and saveSettlement against permissions')

check(imprestDataCode.includes('validateImprestUnitPermissions'), 'imprest-data exports validateImprestUnitPermissions')
check(validateImprestUnitPermissions('ou-open', 'user-999', dummyUnits), 'imprest validator permits unrestricted unit')
check(validateImprestUnitPermissions('ou-locked', 'user-100', dummyUnits), 'imprest validator permits authorized user')
check(!validateImprestUnitPermissions('ou-locked', 'user-999', dummyUnits), 'imprest validator denies unauthorized user')

// 11. C++ Backend Test Coverage Verification
const journalTestCode = fs.readFileSync('test/journals/service_pg_test.cc', 'utf8')
const voucherTestCode = fs.readFileSync('test/vouchers/service_pg_test.cc', 'utf8')

check(journalTestCode.includes('disallowed cost center rejected on journal create'), 'journals service_pg_test tests rejection of disallowed cost center')
check(journalTestCode.includes('allowed cost center permitted on journal create'), 'journals service_pg_test tests approval of allowed cost center')
check(voucherTestCode.includes('disallowed cost center rejected on voucher preview'), 'vouchers service_pg_test tests rejection of disallowed cost center')
check(voucherTestCode.includes('allowed cost center permitted on voucher preview'), 'vouchers service_pg_test tests approval of allowed cost center')

console.log(`${checks} cost center transaction permission checks passed successfully!`)
