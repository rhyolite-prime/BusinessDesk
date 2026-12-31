import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { voucherRateDisplay, voucherRateInput } from '../../frontend/app/features/ledger/voucher-rate-input.ts'

let checks = 0

// Test 1: Exchange rate formatting (4 dp)
assert.equal(voucherRateDisplay('1'), '1.0000')
assert.equal(voucherRateDisplay('1.0000000000'), '1.0000')
assert.equal(voucherRateDisplay('12.5'), '12.5000')
assert.equal(voucherRateDisplay('13.4000000000'), '13.4000')
assert.equal(voucherRateDisplay('16'), '16.0000')
assert.equal(voucherRateInput('1.2345'), '1.2345')
assert.equal(voucherRateInput('1.23456'), '1.2346')
checks += 7

// Test 2: Read petty-cash-data.ts and verify seed data has 4 dp exchange rate and optional batchOriginator
const dataContent = fs.readFileSync('frontend/app/features/ledger/petty-cash-data.ts', 'utf8')
assert.ok(dataContent.includes("exchangeRate: '1.0000'"), 'Seed data should use 4 dp exchange rate')
assert.ok(!dataContent.includes("exchangeRate: '1.0000000000'"), 'Old 10 dp exchange rate should be removed from seed data')
assert.ok(dataContent.includes('batchOriginator?: string'), 'batchOriginator should be optional in batch interface')
assert.ok(dataContent.includes("'/api/shared/currencies'"), 'petty-cash-data.ts should load currencies from /api/shared/currencies')
assert.ok(dataContent.includes('loadCurrencies'), 'petty-cash-data.ts should expose loadCurrencies')
checks += 5

// Test 3: Check entry forms (new.vue and index.vue)
for (const filePath of ['frontend/app/pages/ledger/petty-cash/new.vue', 'frontend/app/pages/ledger/petty-cash/index.vue']) {
  const content = fs.readFileSync(filePath, 'utf8')

  // Requirement 1: Remove batchOriginator from petty cash form
  assert.ok(!content.includes('form.batchOriginator'), `${filePath} must not bind form.batchOriginator`)
  assert.ok(!content.includes('batchOriginator:'), `${filePath} PettyCashForm interface must not include batchOriginator`)
  assert.ok(!content.includes('Enter a batch originator'), `${filePath} must not validate batchOriginator`)

  // Requirement 2: Exchange rate 4 dp
  assert.ok(content.includes('voucherRateDisplay'), `${filePath} must use voucherRateDisplay`)
  assert.ok(content.includes('exchangeRateInput'), `${filePath} must have exchangeRateInput`)
  assert.ok(content.includes('Exchange rate · 4 dp') || content.includes('Exchange rate'), `${filePath} must have exchange rate field`)

  // Requirement 4: Proposed journal entries must be below Batch details card
  const batchDetailsIndex = content.indexOf('Batch details')
  const proposedJournalIndex = content.indexOf('Proposed journal entry')
  assert.ok(batchDetailsIndex > 0, `${filePath} must contain Batch details`)
  assert.ok(proposedJournalIndex > 0, `${filePath} must contain Proposed journal entry`)
  assert.ok(
    proposedJournalIndex > batchDetailsIndex,
    `${filePath} Proposed journal entry must appear after/below Batch details card`,
  )
  assert.ok(!content.includes('2xl:grid-cols-[minmax(0,1.55fr)_minmax(390px,0.9fr)]'), `${filePath} must not use 2-column sidebar grid for proposed journal`)

  // Requirement 5: Searchable AccountControlPicker for Petty Cash G/L, Expense G/L, and Organizational unit
  assert.ok(content.includes('costCenterOptions'), `${filePath} must use costCenterOptions for organizational unit picker`)
  assert.ok(content.includes('parentId: c.parentId || null'), `${filePath} must preserve parentId when mapping cost centers`)
  assert.ok(content.includes('label="Petty Cash G/L *"'), `${filePath} must use AccountControlPicker for Petty Cash G/L`)
  assert.ok(content.includes(':options="pettyCashAccountChoices"'), `${filePath} must pass pettyCashAccountChoices`)
  assert.ok(content.includes(':options="expenseAccountChoices"'), `${filePath} must pass expenseAccountChoices`)
  assert.ok(content.includes(':options="organizationalUnitChoices"'), `${filePath} must pass organizationalUnitChoices`)
  assert.ok(!/<select\b[^>]*v-model="form\.pettyCashAccountId"/.test(content), `${filePath} must not use native select for Petty Cash G/L`)
  assert.ok(!/<select\b[^>]*v-model="line\.expenseAccountId"/.test(content), `${filePath} must not use native select for Expense G/L`)
  assert.ok(!/<select\b[^>]*v-model="line\.organizationUnitId"/.test(content), `${filePath} must not use native select for Organizational unit`)
  assert.ok(/<AccountControlPicker\b[^>]*v-model="line\.expenseAccountId"/.test(content), `${filePath} must use AccountControlPicker for Expense G/L`)
  assert.ok(/<AccountControlPicker\b[^>]*v-model="line\.organizationUnitId"/.test(content), `${filePath} must use AccountControlPicker for Organizational unit`)
  assert.ok((content.match(/<AccountControlPicker\b/g) || []).length === 4, `${filePath} must render 4 AccountControlPicker instances`)

  // Requirement 6: Batch number is picked from system numbers (petty-cash-batch-id)
  assert.ok(content.includes('nextBatchNumberFromServer'), `${filePath} must load batch number preview from server`)
  assert.ok(content.includes('petty-cash-batch-id'), `${filePath} must reference petty-cash-batch-id system number`)
  assert.ok(!content.includes('pettyCash.nextBatchNumber('), `${filePath} must not use local hardcoded nextBatchNumber`)
  assert.ok(/readonly[\s\S]{0,120}aria-label="Batch number"/.test(content), `${filePath} batch number field must be readonly`)

  // Requirement 7: Amount input stays a decimal string so parseLedgerAmount never receives a coerced number
  assert.ok(!/v-model="line\.amount"[\s\S]{0,60}type="number"/.test(content), `${filePath} amount input must not use type="number"`)
  assert.ok(/v-model="line\.amount"[\s\S]{0,80}inputmode="decimal"/.test(content), `${filePath} amount input must use inputmode="decimal"`)

  // Requirement 8: Currency dropdown loads active currencies from the API (matching journals/new.vue)
  assert.ok(!content.includes('ledgerCurrencyOptions'), `${filePath} must not use hardcoded ledgerCurrencyOptions`)
  assert.ok(content.includes('pettyCash.loadCurrencies()'), `${filePath} must load currencies from the API`)
  assert.ok(content.includes('currency.id'), `${filePath} must key currency options by id`)
  assert.ok(content.includes('Unavailable'), `${filePath} must show unavailable fallback for missing currency`)

  // Requirement 9: Recipient field is a searchable AccountControlPicker populated from petty cash recipient setup
  assert.ok(content.includes('usePettyCashRecipients'), `${filePath} must use usePettyCashRecipients`)
  assert.ok(!content.includes('petty-cash-recipient-options'), `${filePath} must not use text datalist for recipients`)
  assert.ok(!content.includes('setup.pettyCashRecipients'), `${filePath} must not use hardcoded setup.pettyCashRecipients`)
  assert.ok(/<AccountControlPicker[\s\S]{0,200}kind="recipients"[\s\S]{0,200}Recipient for expense/.test(content), `${filePath} must render a searchable AccountControlPicker for recipients`)
  assert.ok(!/<select\b[\s\S]{0,400}Recipient for expense/.test(content), `${filePath} must not use native select for recipients`)

  checks += 34
}

// Test 4: Check dedicated pages and register component
const indexContent = fs.readFileSync('frontend/app/pages/ledger/petty-cash/index.vue', 'utf8')
assert.ok(/@click="saveDraft"[\s\S]{0,120}Save Petty Cash/.test(indexContent), 'index.vue Save Petty Cash button must call saveDraft')
assert.ok(!/@click="requestPost"[\s\S]{0,120}Save Petty Cash/.test(indexContent), 'index.vue Save Petty Cash button must not call requestPost without a confirmation modal')
assert.ok(/async function saveDraft\(\)[\s\S]{0,160}navigateTo\('\/ledger\/petty-cash\/history'\)/.test(indexContent), 'index.vue saveDraft must navigate to petty cash history on success')

const newContent = fs.readFileSync('frontend/app/pages/ledger/petty-cash/new.vue', 'utf8')
assert.ok(/async function saveDraft\(\)[\s\S]{0,200}isEdit[\s\S]{0,120}navigateTo\('\/ledger\/petty-cash\/history'\)/.test(newContent), 'new.vue saveDraft must navigate to petty cash history after updating in edit mode')

const registerContent = fs.readFileSync('frontend/app/pages/ledger/petty-cash/register.vue', 'utf8')
assert.ok(registerContent.includes('PettyCashRegister'), 'register.vue must render PettyCashRegister')

const historyContent = fs.readFileSync('frontend/app/pages/ledger/petty-cash/history.vue', 'utf8')
assert.ok(historyContent.includes('PettyCashRegister'), 'history.vue must render PettyCashRegister')

const compContent = fs.readFileSync('frontend/app/features/ledger/components/PettyCashRegister.vue', 'utf8')
assert.ok(compContent.includes('Batches in view'), 'PettyCashRegister must have summary cards')
assert.ok(compContent.includes('exportCsv'), 'PettyCashRegister must support CSV export')
assert.ok(compContent.includes('Proposed journal entry'), 'PettyCashRegister must show proposed journal entry in detail modal')
assert.ok(compContent.includes('ensureBusiness'), 'PettyCashRegister must ensure active business before loading batches')
assert.ok(compContent.includes('useAsyncData'), 'PettyCashRegister must load batches on initial render')
assert.ok(compContent.includes('onMounted'), 'PettyCashRegister must refresh batches on mount')
assert.ok(!compContent.includes("if (props.history && batch.status !== 'posted') return false"), 'PettyCashRegister history must display all petty cash records matching the status tabs')
assert.ok(!/v-if="!history && batch\.status === 'draft'"/.test(compContent), 'PettyCashRegister must show edit, post, and delete actions for draft batches on history page too')
checks += 14

console.log(`${checks} petty cash checks passed successfully!`)
