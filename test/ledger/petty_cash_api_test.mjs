// Static wiring test for the petty cash vertical slice: the ledger services, the
// Drogon routes, the Nuxt proxies and the frontend stores must stay connected.
// Run from the repository root: node test/ledger/petty_cash_api_test.mjs
import assert from 'node:assert/strict'
import fs from 'node:fs'

let checks = 0
const read = (file) => {
  assert.ok(fs.existsSync(file), `${file} must exist`)
  checks++
  return fs.readFileSync(file, 'utf8')
}
const want = (content, needle, label) => {
  assert.ok(content.includes(needle), label)
  checks++
}
const reject = (content, needle, label) => {
  assert.ok(!content.includes(needle), label)
}

// --- migrations -------------------------------------------------------------
const up = read('database/migrations/056_petty_cash_posting.sql')
const down = read('database/migrations/056_petty_cash_posting.down.sql')
want(up, 'ALTER TABLE gl_petty_cash_transactions', '056 must extend the 001 batch table')
want(up, 'ALTER TABLE gl_petty_cash_recipients', '056 must extend the 001 recipient table')
want(up, "'consolidated', 'non-consolidated'", 'journal_mode must match the form values')
want(up, 'posted_at', '056 must record when a batch was posted')
want(up, 'journal_batch_id IS NOT NULL', 'a posted batch must keep its journal link')
want(down, 'DROP', '056 must have a rollback')
reject(up, 'INSERT INTO gl_petty_cash', 'the migration must not seed petty cash rows')

const sysNumUp = read('database/migrations/057_petty_cash_system_number.sql')
const sysNumDown = read('database/migrations/057_petty_cash_system_number.down.sql')
want(sysNumUp, "'petty-cash-batch-id'", '057 must seed the petty-cash-batch-id system number')
want(sysNumUp, "'Petty Cash Batch'", '057 must name the system number entry')
want(sysNumUp, 'core_unit_system_counters', '057 must seed per-business counters')
want(sysNumUp, 'tenant_id IS NULL', '057 must create the host template')
want(sysNumUp, 'FROM tenants t', '057 must propagate the template to live tenants')
want(sysNumDown, 'DELETE FROM core_unit_system_counters', '057 rollback must remove unit counters first')
want(sysNumDown, "'petty-cash-batch-id'", '057 rollback must remove petty-cash-batch-id')

// --- recipient service ------------------------------------------------------
const recipients = read('domain_services/gl/PettyCashRecipientService.cc')
want(recipients, 'gl_petty_cash_recipients', 'the recipient service uses the 001 table')
want(recipients, '"recipient"', 'recipient names use the stored column name')
want(recipients, 'phone_number', 'phones use the stored column name')
want(recipients, 'FOR UPDATE', 'recipient writes must lock the row')
want(recipients, 'is_deleted = true', 'recipient delete must be soft')

// --- batch service ----------------------------------------------------------
const service = read('domain_services/gl/PettyCashService.cc')
const header = read('domain_services/gl/PettyCashService.h')
want(header, 'execute(', 'the service exposes one entry point')
want(service, 'gl_petty_cash_transactions', 'the batch service uses the 001 table')
want(service, 'gl_petty_cash_transaction_lines', 'expense lines use the 001 table')
want(
  service,
  '"tenant_id=$2 AND is_deleted=false AND is_active=true",\n      unit, who.tenantId);',
  'the accounting-unit lookup must bind the unit ID before the tenant ID',
)
for (const op of ['options', 'next-number', 'list', 'get', 'create', 'update', 'delete', 'post'])
  want(service, `"${op}"`, `the batch service must implement the ${op} operation`)
want(service, 'JournalService::createAndPost', 'posting must write the journal through the journal service')
want(service, 'petty_cash_recipient_id', 'journal lines must carry the petty cash recipient')
want(service, "status='posted'", 'posting must mark the batch posted')
want(service, 'journal_batch_id=$4::uuid', 'the batch must store its journal link')
want(service, 'LOCK TABLE gl_petty_cash_transactions', 'batch numbering must be serialised')
want(service, "petty-cash-batch-id", 'numbering must honour the system number definition')
want(service, 'SystemNumberService::peekUnitNumber', 'next-number must preview without consuming the counter')
want(service, 'previewCounter(', 'create must validate previewed batch numbers against the system number config')
reject(service, '^PC-" + year', 'service must not fall back to hardcoded PC-YYYY numbering')
want(service, 'else if (!parsed.empty())', 'empty allowed_user_ids array must permit all tenant users')
reject(service, 'Json::Reader reader;\n      permitted = false;', 'must not deny empty allowed_user_ids before checking parsed.empty()')
reject(service, '(l.ctid).block_number', 'must not apply composite notation to PostgreSQL tid column ctid')
reject(service, '(l.ctid).offset_number', 'must not apply composite notation to PostgreSQL tid column ctid')
want(service, 'l.line_number NULLS LAST,l.created_at,l.id', 'recipient stamps must order journal lines by line_number')
want(service, "transaction_type='petty_cash'", 'an approval policy must block direct posting')
want(service, "allow_manual_posting", 'only manually postable accounts may be used')
want(service, 'is_control_account', 'control accounts must be refused')
want(service, 'allowed_user_ids', 'cost centre grants must be enforced')
want(service, 'gl_accounting_periods', 'posting must require an open period')
want(service, 'version=version+1', 'writes must bump the optimistic version')
assert.ok(
  /"(pending_approval|approved)"/.test(service) || service.includes("status='draft'"),
  'only draft batches may be edited or posted',
)
checks++

// --- controllers ------------------------------------------------------------
const controller = read('controllers/PettyCashController.cc')
const controllerRoutes = read('controllers/PettyCashController.h')
want(controllerRoutes, '/api/v1/ledger/petty-cash', 'batch routes must be registered')
want(controllerRoutes, '/api/v1/ledger/petty-cash/{1}/post', 'the post route must exist')
want(controllerRoutes, 'TenantJwtAuthFilter', 'batch routes must require a tenant session')
for (const code of ['k400BadRequest', 'k401Unauthorized', 'k403Forbidden', 'k404NotFound', 'k409Conflict', 'k503ServiceUnavailable'])
  want(controller, code, `the batch controller must map ${code}`)
const recipientController = read('controllers/PettyCashRecipientController.h')
want(recipientController, '/api/v1/ledger/petty-cash-recipients', 'recipient routes must be registered')
want(recipientController, 'TenantJwtAuthFilter', 'recipient routes must require a tenant session')

// --- build ------------------------------------------------------------------
const cmake = read('CMakeLists.txt')
want(cmake, 'domain_services/gl/PettyCashService.cc', 'the batch service must be compiled')
want(cmake, 'domain_services/gl/PettyCashRecipientService.cc', 'the recipient service must be compiled')

// --- nuxt proxies -----------------------------------------------------------
const proxy = read('frontend/server/utils/petty-cash-api.ts')
want(proxy, 'requireBusinessDeskSession', 'proxies must require the session')
want(proxy, 'checkAuthOrigin', 'writes must check the origin')
want(proxy, "'Cache-Control', 'no-store'", 'petty cash responses must not be cached')
want(proxy, '/api/v1/ledger/petty-cash-recipients', 'the recipient proxy must target the service route')
want(proxy, '/api/v1/ledger/petty-cash', 'the batch proxy must target the service route')
want(
  proxy,
  "mode === 'list' || mode === 'detail' || mode === 'options' || mode === 'next-number'",
  'detail GET must read accountingUnitId from the query string',
)
for (const route of [
  'frontend/server/api/ledger/petty-cash/index.get.ts',
  'frontend/server/api/ledger/petty-cash/index.post.ts',
  'frontend/server/api/ledger/petty-cash/options.get.ts',
  'frontend/server/api/ledger/petty-cash/next-number.get.ts',
  'frontend/server/api/ledger/petty-cash/[id].get.ts',
  'frontend/server/api/ledger/petty-cash/[id].put.ts',
  'frontend/server/api/ledger/petty-cash/[id].delete.ts',
  'frontend/server/api/ledger/petty-cash/[id]/post.post.ts',
  'frontend/server/api/ledger/petty-cash-recipients/index.get.ts',
  'frontend/server/api/ledger/petty-cash-recipients/index.post.ts',
  'frontend/server/api/ledger/petty-cash-recipients/[id].get.ts',
  'frontend/server/api/ledger/petty-cash-recipients/[id].put.ts',
  'frontend/server/api/ledger/petty-cash-recipients/[id].delete.ts',
])
  want(read(route), 'petty-cash-api', `${route} must use the petty cash proxy`)

// --- frontend stores --------------------------------------------------------
const data = read('frontend/app/features/ledger/petty-cash-data.ts')
want(data, "useState<LedgerPettyCashBatch[]>", 'the batch store must be shared state')
want(data, "'/api/ledger/petty-cash'", 'the batch store must call the proxy')
want(data, '/post`', 'the batch store must call the post endpoint')
want(data, "method: 'DELETE'", 'the batch store must be able to delete a draft')
want(data, 'export function newPettyCashBatchDefaults', 'the form must have real defaults')
reject(data, 'pettyCashSeed', 'no seeded petty cash batches may remain')
reject(data, 'makeId()', 'locally generated batch ids may remain nowhere')

const store = read('frontend/app/features/ledger/usePettyCashRecipients.ts')
want(store, "'/api/ledger/petty-cash-recipients'", 'the recipient store must call the proxy')
want(store, 'version', 'recipient writes must send the row version')
const setup = read('frontend/app/features/ledger/setup-data.ts')
want(setup, 'usePettyCashRecipients()', 'the setup adapter must read the live directory')
reject(setup, 'pettyCashRecipientSeed', 'no seeded recipients may remain')

const register = read('frontend/app/features/ledger/components/PettyCashRegister.vue')
want(register, 'async function executeAction', 'register actions must await the API')
want(register, 'await pettyCash.postBatch', 'the register must post through the service')
want(register, 'await pettyCash.deleteBatch', 'the register must delete through the service')
want(register, 'openDetail', 'the register must load the stored batch for viewing')
want(register, '/ledger/petty-cash/new?id=', 'the register must deep-link to the edit form')
want(register, 'Posted journal', 'the detail panel must link to the posted journal')
want(register, '/ledger/journals?search=', 'the journal link must target the journals page')

const form = read('frontend/app/pages/ledger/petty-cash/new.vue')
const list = read('frontend/app/pages/ledger/petty-cash/index.vue')
for (const [file, content] of [['new.vue', form], ['index.vue', list]]) {
  want(content, 'await pettyCash.loadBatches()', `${file} must load stored batches`)
  want(content, 'await pettyCash.saveBatch(', `${file} must save through the API`)
  want(content, 'await pettyCash.postBatch(', `${file} must post through the API`)
  reject(content, 'local preview', `${file} must not claim local-only posting`)
  reject(content, 'saved as a local draft', `${file} must not save locally`)
}
const recipientsPage = read('frontend/app/pages/ledger/petty-cash-recipients/index.vue')
want(recipientsPage, 'await setup.savePettyCashRecipient', 'the directory page must save through the API')
want(recipientsPage, 'await setup.removePettyCashRecipient', 'the directory page must delete through the API')
reject(recipientsPage, 'demo data', 'the directory page must not advertise preview mode')
want(recipientsPage, "Loading recipients", 'the directory page must show load state')

const docs = read('docs/petty-cash.md')
want(docs, '## Deployment', 'the petty cash doc must describe the migration')
want(docs, '/post', 'the petty cash doc must document posting')
want(docs, 'gl_accounting_periods', 'the petty cash doc must document the period rule')

console.log(`${checks} petty cash API wiring checks passed successfully!`)
