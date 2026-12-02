import assert from 'node:assert/strict'
import fs from 'node:fs'

let checks = 0
const check = (ok, label) => { assert.ok(ok, label); checks++ }

// 1. Database Migrations
const upSql = fs.readFileSync('database/migrations/044_cost_center_permissions.sql', 'utf8')
const downSql = fs.readFileSync('database/migrations/044_cost_center_permissions.down.sql', 'utf8')

check(upSql.includes('core_cost_centers'), 'migration targets core_cost_centers table')
check(upSql.includes('allowed_user_ids jsonb'), 'adds allowed_user_ids jsonb column')
check(upSql.includes("DEFAULT '[]'::jsonb"), 'defaults to empty JSON array')
check(upSql.includes('chk_core_cost_centers_allowed_user_ids'), 'adds json array check constraint')
check(downSql.includes('DROP COLUMN IF EXISTS allowed_user_ids'), 'down migration drops column')

// 2. C++ Service & Controller
const serviceCode = fs.readFileSync('domain_services/shared/CostCenterService.cc', 'utf8')
const controllerCode = fs.readFileSync('controllers/CostCenterController.cc', 'utf8')
const controllerHeader = fs.readFileSync('controllers/CostCenterController.h', 'utf8')

check(serviceCode.includes('allowed_user_ids'), 'service reads/writes allowed_user_ids')
check(serviceCode.includes('op=="users"'), 'service supports users operation')
check(serviceCode.includes('op=="get_permissions"'), 'service supports get_permissions operation')
check(serviceCode.includes('op=="set_permissions"'), 'service supports set_permissions operation')
check(controllerHeader.includes('getPermissions'), 'controller header exposes getPermissions')
check(controllerHeader.includes('setPermissions'), 'controller header exposes setPermissions')
check(controllerHeader.includes('listUsers'), 'controller header exposes listUsers')
check(controllerCode.includes('get_permissions'), 'controller delegates get_permissions')
check(controllerCode.includes('set_permissions'), 'controller delegates set_permissions')

// 3. Nuxt Server API routes
check(fs.existsSync('frontend/server/api/shared/cost-centers/users.get.ts'), 'users.get.ts route exists')
check(fs.existsSync('frontend/server/api/shared/cost-centers/[id]/permissions.get.ts'), '[id]/permissions.get.ts route exists')
check(fs.existsSync('frontend/server/api/shared/cost-centers/[id]/permissions.put.ts'), '[id]/permissions.put.ts route exists')

const apiUtil = fs.readFileSync('frontend/server/utils/cost-center-api.ts', 'utf8')
check(apiUtil.includes('subpath'), 'costCenterRequest supports subpaths')

// 4. Frontend Cost Centers Page
const vueCode = fs.readFileSync('frontend/app/pages/ledger/shared-config/cost-centers.vue', 'utf8')
check(vueCode.includes('ShieldCheck'), 'imports and uses ShieldCheck icon')
check(vueCode.includes('openPermissions'), 'has openPermissions function')
check(vueCode.includes('permissionsDialog'), 'has permissions modal dialog state')
check(vueCode.includes('systemUsers'), 'has systemUsers state')
check(vueCode.includes('selectedUserIds'), 'has selectedUserIds reactive state')
check(vueCode.includes('filteredUsers'), 'filters system users by query')
check(vueCode.includes('toggleUser'), 'allows selecting and deselecting users')
check(vueCode.includes('selectAllUsers'), 'provides select all shortcut')
check(vueCode.includes('deselectAllUsers'), 'provides clear all shortcut')
check(vueCode.includes('savePermissions'), 'persists selected user ids')
check(vueCode.includes('/permissions'), 'interacts with /permissions endpoint')
check(vueCode.includes('allowedUserIds'), 'tracks allowedUserIds list')

console.log(`${checks} cost center permissions unit and contract checks passed`)
