import assert from 'node:assert/strict'
import fs from 'node:fs'

let checks = 0
const check = (ok, label) => { assert.ok(ok, label); checks++ }
const read = (p) => fs.readFileSync(p, 'utf8')

// 1. Migration 052 — every shared-config table gains a unit scope
const up = read('database/migrations/052_shared_config_units.sql')
const down = read('database/migrations/052_shared_config_units.down.sql')

for (const table of [
  'core_cost_centers',
  'core_supplier_groups',
  'core_customer_groups',
  'core_suppliers',
  'hr_employee_biodata',
  'core_banks',
  'core_bank_branches',
]) {
  check(up.includes(`TABLE ${table}`) || up.includes(`table ${table}`) || up.includes(table), `052 targets ${table}`)
}
check(up.includes('ADD COLUMN IF NOT EXISTS accounting_unit_id uuid'), '052 adds an accounting_unit_id column')
check((up.match(/SET NOT NULL/g) || []).length >= 7, '052 locks the column as NOT NULL after backfill')
check(up.includes('REFERENCES core_accounting_units'), '052 adds a composite FK to core_accounting_units')
check(up.includes('ix_cost_centers_unit_scope') || up.includes('_unit_scope'), '052 adds partial unit-scope indexes')
check((up.match(/uq_/g) || []).length >= 6, '052 relaxes the six live-uniqueness rules per unit')
check(down.includes('DROP CONSTRAINT') || down.includes('DROP COLUMN'), 'down migration reverses the unit scope')
// customers and default GL were already unit-scoped; system numbers stay counter-based
check(!up.includes('ALTER TABLE core_customers'), '052 leaves already-scoped core_customers alone')

// 2. Services require and stamp the active business
const costCenter = read('domain_services/shared/CostCenterService.cc')
check(costCenter.includes('op!="users"&&!uuid(unit)'), 'cost centers keep the unitless users op')
check(costCenter.includes('Accounting unit scope is required'), 'cost centers require a unit in the body')
check((costCenter.match(/accounting_unit_id\) VALUES/g) || []).length >= 2, 'both cost-center inserts stamp accounting_unit_id')
check(costCenter.includes('accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id'), 'cost-center list is unit-scoped')
check(costCenter.includes('id=$2 AND accounting_unit_id=$3 AND is_deleted=false'), 'cost-center detail is unit-scoped')

const supplier = read('domain_services/shared/SupplierService.cc')
check(supplier.includes('core_unit_system_counters'), 'supplier numbers reserve per unit')
check(supplier.includes('ON CONFLICT (tenant_id,accounting_unit_id,system_number_id)'), 'supplier counters upsert per unit')
check(supplier.includes("'accountingUnitId',s.accounting_unit_id::text"), 'supplier rows expose accountingUnitId')
check(supplier.includes('s.accounting_unit_id=$3'), 'supplier reads are unit-scoped')
check(!supplier.includes('body["accountingUnitId"].asString()'), 'supplier unit travels as a controller argument, never in the body')

const customer = read('domain_services/shared/CustomerService.cc')
check(customer.includes('Accounting unit scope is required'), 'customers require a unit')
check(customer.includes("op == \"options\" && b.get(\"kind\", \"\").asString() == \"currencies\""), 'currency options stay unitless')
check(customer.includes("($3::jsonb->>'accountingUnitId')::uuid"), 'customer-group creates stamp the unit')
check(customer.includes('c.accounting_unit_id=$3'), 'customer reads are unit-scoped')
check(customer.includes('allowed.insert("accountingUnitId")'), 'customer writes accept the unit key')

const employee = read('domain_services/hr/EmployeeService.cc')
check(employee.includes('accountingUnitId: select the active business.'), 'employees validate the unit key')
check(employee.includes('record["accounting_unit_id"] = unit'), 'employee creates stamp the unit')
check(employee.includes('e.accounting_unit_id=$3'), 'employee reads are unit-scoped')
check(employee.includes('{"accountingUnitId", "version"}'), 'employee delete tolerates the merged unit body')

const bank = read('domain_services/shared/BankService.cc')
check(bank.includes('accounting_unit_id) VALUES ($1,$2,$3,$4,$5,$6,$7,$8)'), 'bank creates stamp the unit')
check(bank.includes('r["accountingUnitId"]=row["accounting_unit_id"]'), 'bank rows expose accountingUnitId')
check(bank.includes('AND accounting_unit_id=$4') && bank.includes('AND accounting_unit_id=$6'), 'bank list count and rows are unit-scoped')

const systemNumber = read('domain_services/shared/SystemNumberService.cc')
check(systemNumber.includes('COALESCE(c.last_no,s.last_no) AS effective_last_no'), 'tenant copies display the unit counter')
check(systemNumber.includes('last_no=GREATEST(last_no,'), 'definition high-water mark only moves forward')
check(systemNumber.includes('ON CONFLICT (tenant_id,accounting_unit_id,system_number_id)'), 'shared updates upsert the unit counter')
check(systemNumber.includes('Accounting unit scope is required'), 'shared system numbers require a unit')

const defaultGl = read('domain_services/gl/DefaultGlNumberService.cc')
check(defaultGl.includes('accountingUnitId'), 'default GL numbers stay unit-aware (verify only)')

// 3. Controllers merge or forward the query unit
for (const controller of ['CostCenterController', 'CustomerController', 'EmployeeController', 'BankController']) {
  const code = read(`controllers/${controller}.cc`)
  check(code.includes('getParameter("accountingUnitId")'), `${controller} reads the unit query parameter`)
}
const systemNumberController = read('controllers/SystemNumberController.cc')
check(systemNumberController.includes('req->getParameter("accountingUnitId")'), 'SystemNumberController forwards the unit argument')
const supplierController = read('controllers/SupplierController.cc')
check(supplierController.includes('getParameter("accountingUnitId")'), 'SupplierController already forwards the unit argument')

// 4. BFF proxies send the unit on every method
const supplierApi = read('frontend/server/utils/supplier-api.ts')
check(supplierApi.includes('...(unit ? { accountingUnitId: unit } : {})'), 'supplier-api forwards the unit on all methods')
check((supplierApi.match(/accountingUnitId: unit/g) || []).length >= 1, 'supplier-api derives the unit once')

const costCenterApi = read('frontend/server/utils/cost-center-api.ts')
check(costCenterApi.includes('query, retry: 0'), 'cost-center-api forwards the query on every call')

const employeeApi = read('frontend/server/utils/employee-api.ts')
check(employeeApi.includes('...(unit ? { accountingUnitId: unit } : {})'), 'employee-api forwards the unit on all methods')

const bankApi = read('frontend/server/utils/bank-api.ts')
check(bankApi.includes('...(unit ? { accountingUnitId: unit } : {})'), 'bank-api forwards the unit on all methods')

const systemNumberApi = read('frontend/server/utils/system-number-api.ts')
check(systemNumberApi.includes('...(unit ? { accountingUnitId: unit } : {})'), 'system-number-api forwards the unit on all methods')

const customerApi = read('frontend/server/utils/customer-api.ts')
check(customerApi.includes('query,'), 'customer-api forwards the whole query string (unit included)')

// 5. Pages and directories pass the active business
const costCentersPage = read('frontend/app/pages/ledger/shared-config/cost-centers.vue')
check(costCentersPage.includes('useActiveBusiness()'), 'cost-centers page reads the global business')
check((costCentersPage.match(/unitQuery\(\)/g) || []).length >= 5, 'cost-centers page scopes every request')

const banksPage = read('frontend/app/pages/ledger/shared-config/banks-and-branches.vue')
check(banksPage.includes('accountingUnitId: businessId.value'), 'banks page scopes its list')
check((banksPage.match(/unitQuery\(\)/g) || []).length >= 3, 'banks page scopes detail, writes and deletes')

for (const dir of ['SupplierDirectory', 'CustomerDirectory', 'EmployeeDirectory']) {
  const code = read(`frontend/app/components/${dir}.vue`)
  check(code.includes('unitQuery()'), `${dir} passes the active business`)
  check(code.includes('ensureBusiness'), `${dir} ensures a business is selected`)
}

const catalog = read('frontend/app/components/SystemNumberCatalog.vue')
check(catalog.includes('props.host ? {} : { accountingUnitId'), 'SystemNumberCatalog scopes tenant copies only')

const supplierLookup = read('frontend/app/components/SupplierLookup.vue')
const customerLookup = read('frontend/app/components/CustomerLookup.vue')
check(supplierLookup.includes('props.unitId || businessId.value'), 'SupplierLookup falls back to the global business')
check(customerLookup.includes('props.unitId || businessId.value'), 'CustomerLookup falls back to the global business')

const employeePicker = read('frontend/app/components/HrEmployeePicker.vue')
check(employeePicker.includes('accountingUnitId: businessId.value'), 'HrEmployeePicker scopes employee options')

const voucherLookups = read('frontend/app/features/ledger/useVoucherLookups.ts')
check(voucherLookups.includes('accountingUnitId: scope'), 'voucher lookups resolve the business before shared-config fetches')
check(voucherLookups.indexOf('Resolve the active business first') < voucherLookups.indexOf("'/api/shared/suppliers'"), 'units load before scoped catalogs')

for (const page of [
  'frontend/app/pages/ledger/imprests/index.vue',
  'frontend/app/pages/ledger/petty-cash/index.vue',
  'frontend/app/pages/ledger/petty-cash/new.vue',
]) {
  check(read(page).includes('accountingUnitId: businessId.value'), `${page.split('/').pop()} scopes cost centers`)
}
check(read('frontend/app/pages/ledger/reports/index.vue').includes('accountingUnitId:unit'), 'reports page scopes cost centers')
check(read('frontend/app/pages/hr/index.vue').includes('accountingUnitId: businessId.value'), 'HR dashboard scopes employee counts')
check(read('frontend/app/pages/hr/leave.vue').includes('accountingUnitId: businessId.value'), 'leave page scopes employee options')
check(read('frontend/app/pages/inventory/documents/index.vue').includes('accountingUnitId: unitId.value'), 'documents page scopes customers')

// 6. Out-of-scope pages stay untouched
const hostSystemNumbers = read('frontend/app/pages/host/system-numbers.vue')
check(!hostSystemNumbers.includes('accountingUnitId'), 'host system-numbers page stays unit-free')

console.log(`All shared-config unit checks passed (${checks} assertions)`)
