<script setup lang="ts">
import {
  AlertTriangle,
  ArrowLeft,
  Banknote,
  Check,
  Eye,
  Plus,
  ShieldCheck,
  Trash2,
  Users,
  X,
} from '@lucide/vue'
import type { AccountsResponse, LedgerAccount } from '../../../features/ledger/types'
import { formatLedgerAmount, parseLedgerAmount, parseLedgerRate } from '../../../features/ledger/money'
import { costCenterOptions } from '../../../features/ledger/cost-center-options'
import { isCostCenterAllowed } from '../../../features/ledger/cost-center-permissions'
import { voucherRateDisplay, voucherRateInput } from '../../../features/ledger/voucher-rate-input'
import { ledgerOrganizationalUnits, type LedgerOrganizationalUnit } from '../../../features/ledger/organization-data'
import {
  useLedgerPettyCash,
  type LedgerPettyCashBatch,
  type LedgerPettyCashJournalMode,
  type LedgerPettyCashLine,
  type LedgerPettyCashStatus,
  type PettyCashCurrencyOption,
} from '../../../features/ledger/petty-cash-data'
import { useLedgerSetup } from '../../../features/ledger/setup-data'
import { useLedgerApi } from '../../../features/ledger/useLedgerApi'
import { usePettyCashRecipients } from '../../../features/ledger/usePettyCashRecipients'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'New Petty Cash Batch' })

interface PettyCashForm {
  batchDate: string
  batchNumber: string
  sourceDocumentNumber: string
  pettyCashAccountId: string
  currencyCode: string
  exchangeRate: string
}

interface ProposedJournalLine {
  key: string
  accountId: string
  accountDisplay?: string
  description: string
  referenceNumber: string
  transactionDate: string
  organizationUnitName: string
  recipientName: string
  debitUnits: bigint
  creditUnits: bigint
  groupedCount: number
}

interface ValidPettyCashExpenseLine {
  line: LedgerPettyCashLine
  amount: bigint
  account: LedgerAccount
}

interface ConsolidatedAccountAllocation {
  key: string
  accountId: string
  organizationUnitId: string
  amountUnits: bigint
  transactionCount: number
}

const route = useRoute()
const router = useRouter()
const request = useRequestFetch()
const api = useLedgerApi()
const setup = useLedgerSetup()
const pettyCash = useLedgerPettyCash()
const recipientDirectory = usePettyCashRecipients()
const recipientOptions = computed(() => recipientDirectory.recipients.value)

const { data: accountResponse, error: accountError, refresh: refreshAccounts } = await useAsyncData<AccountsResponse>(
  'ledger-petty-cash-new-accounts',
  () => api.accounts(),
  { default: () => ({ items: [], total: 0 }) },
)

const accounts = computed(() => accountResponse.value?.items ?? [])
const activeAccounts = computed(() => accounts.value.filter((account) => account.status.toLowerCase() === 'active'))
const pettyCashAccounts = computed(() =>
  activeAccounts.value
    .filter((account) => account.accountType.toLowerCase() === 'asset' || account.group.toLowerCase().includes('asset'))
    .slice()
    .sort((a, b) => a.accountNumber.localeCompare(b.accountNumber, undefined, { numeric: true })),
)
const expenseAccounts = computed(() =>
  activeAccounts.value
    .filter((account) => account.accountType.toLowerCase().includes('expense') || account.group.toLowerCase().includes('expense'))
    .slice()
    .sort((a, b) => a.accountNumber.localeCompare(b.accountNumber, undefined, { numeric: true })),
)
const pettyCashAccountChoices = computed(() =>
  pettyCashAccounts.value.map((account) => ({
    id: account.id,
    label: `${account.accountNumber} · ${account.name} (${account.currency})`,
    type: 'GL accounts',
  })),
)
const expenseAccountChoices = computed(() =>
  expenseAccounts.value.map((account) => ({
    id: account.id,
    label: `${account.accountNumber} · ${account.name} (${account.currency})`,
    type: 'GL accounts',
  })),
)
const { data: currencyResponse, error: currencyError, refresh: refreshCurrencies } = await useAsyncData<PettyCashCurrencyOption[]>(
  'ledger-petty-cash-currencies',
  () => pettyCash.loadCurrencies(),
  { default: () => [] },
)
const currencyOptions = computed(() => currencyResponse.value ?? [])

const batches = pettyCash.batches
// The register and this form read the batches the ledger service has stored; an
// empty list means the business really has no petty cash yet.
await pettyCash.loadBatches().catch(() => [])
const { user } = useBusinessDeskAuth()
const currentUserId = computed(() => user.value?.id || user.value?.userId || user.value?.accountId || '')
const organizationalUnits = ref<LedgerOrganizationalUnit[]>(ledgerOrganizationalUnits)
const { businessId, ensureBusiness } = useActiveBusiness()
const loadCostCenters = async () => {
  try {
    const res = await request<{ data: Array<{ id: string; name: string; parentId: string | null; allowedUserIds?: string[] }> }>('/api/shared/cost-centers', { query: { accountingUnitId: businessId.value } })
    if (res?.data && Array.isArray(res.data) && res.data.length > 0) {
      organizationalUnits.value = res.data.map((c) => ({
        id: c.id,
        name: c.name,
        path: c.name,
        parentId: c.parentId || null,
        allowedUserIds: c.allowedUserIds || [],
      }))
    }
  } catch {}
}
const batchNumberLoading = ref(false)
const batchNumberError = ref('')
let numberRequest = 0

async function loadNextBatchNumber() {
  if (activeBatchId.value || !pettyCash.accountingUnitId.value) return
  const current = ++numberRequest
  batchNumberLoading.value = true
  batchNumberError.value = ''
  try {
    const preview = await pettyCash.nextBatchNumberFromServer()
    if (current !== numberRequest || activeBatchId.value) return
    form.batchNumber = preview
  } catch (error: any) {
    if (current !== numberRequest || activeBatchId.value) return
    form.batchNumber = ''
    batchNumberError.value =
      error?.data?.statusMessage ||
      error?.statusMessage ||
      error?.message ||
      'Configure the General Ledger system number petty-cash-batch-id before creating petty cash batches.'
  } finally {
    if (current === numberRequest) batchNumberLoading.value = false
  }
}

onMounted(async () => {
  await ensureBusiness()
  await Promise.all([loadCostCenters(), recipientDirectory.load()])
  if (!activeBatchId.value) await loadNextBatchNumber()
})
watch(businessId, () => {
  void loadCostCenters()
  void recipientDirectory.load()
  if (!activeBatchId.value) void loadNextBatchNumber()
})
watch(recipientOptions, () => {
  syncLineRecipientIds()
})
const allowedOrganizationalUnits = computed(() =>
  organizationalUnits.value.filter((unit) => isCostCenterAllowed(unit, currentUserId.value))
)
const organizationalUnitChoices = computed(() =>
  costCenterOptions(allowedOrganizationalUnits.value),
)
const journalMode = ref<LedgerPettyCashJournalMode>('non-consolidated')
const activeBatchId = ref('')
const recordStatus = ref<LedgerPettyCashStatus>('draft')
const successMessage = ref('')
const formErrors = ref<string[]>([])
const showPostConfirmation = ref(false)
const zeroAmount = BigInt(0)
let lineSequence = 0

const form = reactive<PettyCashForm>({
  batchDate: todayIso(),
  batchNumber: '',
  sourceDocumentNumber: '',
  pettyCashAccountId: '',
  currencyCode: 'GHS',
  exchangeRate: '1.0000',
})
const lines = ref<LedgerPettyCashLine[]>([])

const exchangeRateInput = ref('')
watch(
  () => form.exchangeRate,
  (value) => {
    exchangeRateInput.value = voucherRateDisplay(value)
  },
  { immediate: true, flush: 'sync' },
)

function finishRateEntry() {
  if (form.exchangeRate.endsWith('.')) {
    form.exchangeRate = form.exchangeRate.slice(0, -1)
  }
  exchangeRateInput.value = voucherRateDisplay(form.exchangeRate)
}

function onManualRateChange(event: Event) {
  const input = event.target as HTMLInputElement
  const value = voucherRateInput(input.value)
  if (value === null) {
    input.value = exchangeRateInput.value
    return
  }
  form.exchangeRate = value
  exchangeRateInput.value = value
  input.value = value
}

const isReadOnly = computed(() => recordStatus.value === 'posted')
const selectedCashAccount = computed(() =>
  activeAccounts.value.find((account) => account.id === form.pettyCashAccountId) ?? null,
)

const totalUnits = computed(() =>
  lines.value.reduce((total, line) => {
    const amount = parseLedgerAmount(line.amount)
    return amount !== null && amount > BigInt(0) ? total + amount : total
  }, BigInt(0)),
)

const incompleteLineCount = computed(() =>
  lines.value.filter((line) => {
    const amount = parseLedgerAmount(line.amount)
    const account = expenseAccounts.value.find((item) => item.id === line.expenseAccountId)
    return (
      amount === null ||
      amount <= BigInt(0) ||
      !account ||
      account.currency.toUpperCase() !== form.currencyCode ||
      !isRealIsoDate(line.transactionDate)
    )
  }).length,
)

const validExpenseLines = computed<ValidPettyCashExpenseLine[]>(() =>
  lines.value.flatMap((line) => {
    const amount = parseLedgerAmount(line.amount)
    const account = expenseAccounts.value.find((item) => item.id === line.expenseAccountId)
    if (
      amount === null ||
      amount <= BigInt(0) ||
      !account ||
      account.currency.toUpperCase() !== form.currencyCode ||
      !isRealIsoDate(line.transactionDate)
    )
      return []
    return [{ line, amount, account }]
  }),
)

const consolidatedAccountAllocations = computed<ConsolidatedAccountAllocation[]>(() => {
  const groups = new Map<string, ConsolidatedAccountAllocation>()
  for (const { line, amount, account } of validExpenseLines.value) {
    const key = `${account.id}::${line.organizationUnitId || 'unassigned'}`
    const allocation = groups.get(key)
    if (allocation) {
      allocation.amountUnits += amount
      allocation.transactionCount += 1
    } else {
      groups.set(key, {
        key,
        accountId: account.id,
        organizationUnitId: line.organizationUnitId,
        amountUnits: amount,
        transactionCount: 1,
      })
    }
  }
  return [...groups.values()]
})

const consolidatedAccountCount = computed(
  () => new Set(validExpenseLines.value.map(({ account }) => account.id)).size,
)

const consolidatedOrganizationUnitName = computed(() => {
  const names = new Set(validExpenseLines.value.map(({ line }) => organizationUnitName(line.organizationUnitId)))
  if (!names.size) return 'Not assigned'
  return names.size === 1 ? [...names][0]! : 'Multiple units'
})

const consolidatedRecipientName = computed(() => {
  const recipients = new Set(validExpenseLines.value.map(({ line }) => line.recipientName.trim()).filter(Boolean))
  return recipients.size === 1 ? [...recipients][0]! : recipients.size > 1 ? 'Multiple recipients' : ''
})

const previewLines = computed<ProposedJournalLine[]>(() => {
  const debits: ProposedJournalLine[] = []

  if (journalMode.value === 'non-consolidated') {
    for (const { line, amount, account } of validExpenseLines.value) {
      debits.push({
        key: line.id,
        accountId: account.id,
        description: line.description.trim() || 'Petty cash expense',
        referenceNumber: line.referenceNumber.trim() || form.batchNumber,
        transactionDate: line.transactionDate,
        organizationUnitName: organizationUnitName(line.organizationUnitId),
        recipientName: line.recipientName.trim(),
        debitUnits: amount,
        creditUnits: BigInt(0),
        groupedCount: 1,
      })
    }
  } else if (validExpenseLines.value.length) {
    const firstAccount = validExpenseLines.value[0]!.account
    const accountId = consolidatedAccountCount.value === 1 ? firstAccount.id : ''
    debits.push({
      key: 'petty-cash-consolidated-debit',
      accountId,
      accountDisplay:
        consolidatedAccountCount.value === 1
          ? accountLabel(firstAccount.id)
          : `Expense A/C (${consolidatedAccountCount.value} G/L accounts)`,
      description: `Consolidated petty cash expenses (${validExpenseLines.value.length} transactions)`,
      referenceNumber: form.batchNumber,
      transactionDate: form.batchDate,
      organizationUnitName: consolidatedOrganizationUnitName.value,
      recipientName: consolidatedRecipientName.value,
      debitUnits: validExpenseLines.value.reduce((total, item) => total + item.amount, BigInt(0)),
      creditUnits: BigInt(0),
      groupedCount: validExpenseLines.value.length,
    })
  }

  const creditAccount = activeAccounts.value.find(
    (account) => account.id === form.pettyCashAccountId && account.currency.toUpperCase() === form.currencyCode,
  )
  if (creditAccount && totalUnits.value > BigInt(0)) {
    debits.push({
      key: 'petty-cash-credit-line',
      accountId: creditAccount.id,
      description: `Petty cash batch ${form.batchNumber || '—'}`,
      referenceNumber: form.batchNumber,
      transactionDate: form.batchDate,
      organizationUnitName: '—',
      recipientName: '',
      debitUnits: BigInt(0),
      creditUnits: totalUnits.value,
      groupedCount: 1,
    })
  }

  return debits
})

const proposedDebitUnits = computed(() => previewLines.value.reduce((total, line) => total + line.debitUnits, BigInt(0)))
const proposedCreditUnits = computed(() => previewLines.value.reduce((total, line) => total + line.creditUnits, BigInt(0)))
const proposedJournalBalanced = computed(
  () => proposedDebitUnits.value > BigInt(0) && proposedDebitUnits.value === proposedCreditUnits.value,
)

const statusText = computed(() =>
  recordStatus.value === 'posted' ? 'Posted' : activeBatchId.value ? 'Draft' : 'New draft',
)

function todayIso() {
  const date = new Date()
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}-${String(date.getDate()).padStart(2, '0')}`
}

function isRealIsoDate(value: string) {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) return false
  const date = new Date(`${value}T00:00:00Z`)
  return !Number.isNaN(date.getTime()) && date.toISOString().slice(0, 10) === value
}

function makeLine(date = form.batchDate, expenseAccountId = defaultExpenseAccountId()): LedgerPettyCashLine {
  lineSequence += 1
  return {
    id: `petty-cash-line-${Date.now().toString(36)}-${lineSequence}`,
    transactionDate: date,
    referenceNumber: '',
    expenseAccountId,
    description: '',
    amount: '',
    organizationUnitId: '',
    recipientId: '',
    recipientName: '',
  }
}

function syncLineRecipientIds() {
  for (const line of lines.value) {
    if (line.recipientId || !line.recipientName.trim()) continue
    const match = recipientOptions.value.find(
      (item) => item.recipient.trim().toLowerCase() === line.recipientName.trim().toLowerCase(),
    )
    if (match) {
      line.recipientId = match.id
      line.recipientName = match.recipient
    }
  }
}

function onSelectRecipient(line: LedgerPettyCashLine, recipientId: string) {
  line.recipientId = recipientId
  const match = recipientOptions.value.find((item) => item.id === recipientId)
  line.recipientName = match?.recipient || ''
}

function defaultCashAccountId() {
  const preferred = setup.defaultGlNumbers.value?.pettyCashGlAccountId
  if (preferred && pettyCashAccounts.value.some((account) => account.id === preferred)) return preferred
  return pettyCashAccounts.value[0]?.id ?? ''
}

function defaultExpenseAccountId() {
  return expenseAccounts.value[0]?.id ?? ''
}

function rateForCurrency(currencyCode: string) {
  const rates: Record<string, string> = {
    GHS: '1.0000',
    USD: '12.5000',
    EUR: '13.4000',
    GBP: '16.0000',
  }
  return rates[currencyCode.toUpperCase()] ?? '1.0000'
}

function accountLabel(accountId: string) {
  const account = accounts.value.find((item) => item.id === accountId)
  return account ? `${account.accountNumber} — ${account.name}` : accountId ? 'Account unavailable' : 'Select an account'
}

function organizationUnitName(id: string) {
  return organizationalUnits.value.find((unit) => unit.id === id)?.name
    || ledgerOrganizationalUnits.find((unit) => unit.id === id)?.name
    || (id ? 'Organizational unit unavailable' : 'Not assigned')
}

function formatMoneyUnits(units: bigint, currencyCode = form.currencyCode) {
  const sign = units < 0n ? '-' : ''
  const absolute = units < 0n ? -units : units
  return formatCurrency(`${sign}${absolute / 1000000n}.${String(absolute % 1000000n).padStart(6, '0')}`, currencyCode)
}

function normalizeInputAmount(value: string) {
  const units = parseLedgerAmount(value)
  if (units === null) return value
  const [whole = '0', fraction = ''] = formatLedgerAmount(units).split('.')
  const trimmedFraction = fraction.replace(/0+$/, '')
  return `${whole}.${trimmedFraction.length < 2 ? trimmedFraction.padEnd(2, '0') : trimmedFraction}`
}

function formatDate(value: string) {
  if (!isRealIsoDate(value)) return '—'
  const [year, month, day] = value.split('-')
  return `${day}/${month}/${year}`
}

function statusClass(status: LedgerPettyCashStatus) {
  return status === 'posted'
    ? 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300'
    : 'bg-violet-50 text-violet-700 dark:bg-violet-900/25 dark:text-violet-300'
}

function openBatch(batch: LedgerPettyCashBatch) {
  numberRequest += 1
  batchNumberLoading.value = false
  batchNumberError.value = ''
  activeBatchId.value = batch.id
  Object.assign(form, {
    batchDate: batch.batchDate,
    batchNumber: batch.batchNumber,
    sourceDocumentNumber: batch.sourceDocumentNumber,
    pettyCashAccountId: batch.pettyCashAccountId,
    currencyCode: batch.currencyCode,
    exchangeRate: voucherRateDisplay(batch.exchangeRate),
  })
  lines.value = batch.lines.map((line) => ({ ...line }))
  syncLineRecipientIds()
  journalMode.value = batch.journalMode
  recordStatus.value = batch.status
  formErrors.value = []
  successMessage.value = ''
  showPostConfirmation.value = false
}

function startNewBatch() {
  const batchDate = todayIso()
  const cashAccountId = defaultCashAccountId()
  const cashAccount = activeAccounts.value.find((account) => account.id === cashAccountId)
  const currencyCode = cashAccount?.currency.toUpperCase() || 'GHS'
  activeBatchId.value = ''
  Object.assign(form, {
    batchDate,
    batchNumber: '',
    sourceDocumentNumber: '',
    pettyCashAccountId: cashAccountId,
    currencyCode,
    exchangeRate: rateForCurrency(currencyCode),
  })
  lines.value = [makeLine(batchDate)]
  journalMode.value = 'non-consolidated'
  recordStatus.value = 'draft'
  formErrors.value = []
  successMessage.value = ''
  showPostConfirmation.value = false
  batchNumberError.value = ''
  if (pettyCash.accountingUnitId.value) void loadNextBatchNumber()
}

function addLine() {
  if (isReadOnly.value) return
  lines.value.push(makeLine())
}

function removeLine(index: number) {
  if (isReadOnly.value) return
  lines.value.splice(index, 1)
}

function onCashAccountChange() {
  const currencyCode = selectedCashAccount.value?.currency.toUpperCase()
  if (!currencyCode) return
  form.currencyCode = currencyCode
  form.exchangeRate = rateForCurrency(currencyCode)
}

function onCurrencyChange() {
  form.exchangeRate = rateForCurrency(form.currencyCode)
}

function validateBatch() {
  const errors: string[] = []
  if (!isRealIsoDate(form.batchDate)) errors.push('Enter a valid batch date.')
  if (form.batchNumber.trim().length > 40)
    errors.push('Batch number must be 40 characters or fewer.')
  else if (
    form.batchNumber.trim() &&
    batches.value.some(
      (batch) =>
        batch.id !== activeBatchId.value &&
        batch.batchNumber.toLowerCase() === form.batchNumber.trim().toLowerCase(),
    )
  )
    errors.push('Batch number is already in use; reload to get the next system number.')

  if (form.sourceDocumentNumber.trim().length > 80)
    errors.push('Source document number must be 80 characters or fewer.')
  if (!form.pettyCashAccountId || !pettyCashAccounts.value.some((account) => account.id === form.pettyCashAccountId))
    errors.push('Select an active Petty Cash G/L account.')
  if (!form.currencyCode || !currencyOptions.value.some((currency) => currency.code === form.currencyCode))
    errors.push('Select an active transaction currency.')
  const rate = parseLedgerRate(form.exchangeRate)
  if (rate === null || rate <= BigInt(0)) errors.push('Enter a valid positive exchange rate.')
  if (selectedCashAccount.value && selectedCashAccount.value.currency.toUpperCase() !== form.currencyCode) {
    errors.push(
      `The selected petty cash account is denominated in ${selectedCashAccount.value.currency}; choose that currency or select a matching account.`,
    )
  }
  if (!lines.value.length) errors.push('Add at least one petty cash expense transaction.')

  lines.value.forEach((line, index) => {
    const rowNumber = index + 1
    const amount = parseLedgerAmount(line.amount)
    const expenseAccount = expenseAccounts.value.find((account) => account.id === line.expenseAccountId)
    if (!isRealIsoDate(line.transactionDate)) errors.push(`Expense ${rowNumber}: enter a valid transaction date.`)
    if (!line.expenseAccountId || !expenseAccount) errors.push(`Expense ${rowNumber}: select an active expense G/L account.`)
    if (!line.description.trim() || line.description.trim().length > 200)
      errors.push(`Expense ${rowNumber}: enter a description of 200 characters or fewer.`)
    if (amount === null || amount <= BigInt(0))
      errors.push(`Expense ${rowNumber}: enter a positive amount with up to six decimal places.`)
    if (line.referenceNumber.trim().length > 80)
      errors.push(`Expense ${rowNumber}: reference number must be 80 characters or fewer.`)
    if (line.organizationUnitId) {
      const unit = organizationalUnits.value.find((u) => u.id === line.organizationUnitId)
        || ledgerOrganizationalUnits.find((u) => u.id === line.organizationUnitId)
      if (!unit) {
        errors.push(`Expense ${rowNumber}: select a valid organizational unit.`)
      } else if (!isCostCenterAllowed(unit, currentUserId.value)) {
        errors.push(`Expense ${rowNumber}: You do not have permission to post to organizational unit "${unit.name}".`)
      }
    }
    if (expenseAccount && expenseAccount.currency.toUpperCase() !== form.currencyCode) {
      errors.push(
        `Expense ${rowNumber}: ${expenseAccount.accountNumber} is denominated in ${expenseAccount.currency}; use a matching currency and account.`,
      )
    }
  })

  return errors
}

async function saveCurrentBatch(showFeedback = true) {
  const errors = validateBatch()
  formErrors.value = errors
  if (errors.length) return null

  let saved: LedgerPettyCashBatch | null = null
  try {
    saved = await pettyCash.saveBatch({
      id: activeBatchId.value || undefined,
      batchDate: form.batchDate,
      batchNumber: activeBatchId.value ? undefined : (form.batchNumber.trim() || undefined),
      sourceDocumentNumber: form.sourceDocumentNumber.trim(),
      pettyCashAccountId: form.pettyCashAccountId,
      currencyCode: form.currencyCode,
      exchangeRate: voucherRateDisplay(form.exchangeRate) || form.exchangeRate,
      journalMode: journalMode.value,
      lines: lines.value.map((line) => ({ ...line, amount: normalizeInputAmount(line.amount) })),
    })
  } catch (error: any) {
    formErrors.value = [
      pettyCash.error.value ||
        error?.data?.statusMessage ||
        error?.statusMessage ||
        'The petty cash batch could not be saved.',
    ]
    return null
  }
  if (!saved) {
    formErrors.value = ['Posted petty cash batches are locked. Start a new batch to make another entry.']
    return null
  }

  openBatch(saved)
  if (showFeedback) successMessage.value = `${saved.batchNumber} saved as a draft.`
  return saved
}

async function saveDraft() {
  await saveCurrentBatch()
}

function requestPost() {
  formErrors.value = validateBatch()
  if (formErrors.value.length) return
  showPostConfirmation.value = true
}

async function confirmPost() {
  const saved = await saveCurrentBatch(false)
  if (!saved) {
    showPostConfirmation.value = false
    return
  }

  // Posting hands the batch to the ledger service, which creates and posts its
  // journal in the same transaction and returns the journal it wrote.
  const posted = await pettyCash.postBatch(saved.id, saved.version).catch(() => null)
  if (!posted) {
    formErrors.value = [
      pettyCash.error.value ||
        'This draft could not be posted. Check the open accounting period, the petty cash account and the currency, then try again.',
    ]
    showPostConfirmation.value = false
    return
  }

  openBatch(posted)
  successMessage.value = `${posted.batchNumber} posted to the General Ledger as journal ${posted.journalNumber || posted.journalBatchId}.`
  showPostConfirmation.value = false
}

// Initialize from route query or new
const requestedId = computed(() => (route.query.id as string) || '')
watch(
  requestedId,
  async (id) => {
    if (id) {
      const match =
        batches.value.find((b) => b.id === id) || (await pettyCash.fetchBatch(id))
      if (match) {
        openBatch(match)
        return
      }
    }
    startNewBatch()
  },
  { immediate: true },
)
</script>

<template>
  <div class="space-y-6">
    <!-- Breadcrumb & Back Link -->
    <div class="flex items-center justify-between">
      <NuxtLink
        to="/ledger/petty-cash"
        class="inline-flex items-center gap-2 text-xs font-semibold text-slate-500 transition hover:text-brand-700 dark:text-slate-400 dark:hover:text-brand-300"
      >
        <ArrowLeft :size="15" /> Back to petty cash transactions
      </NuxtLink>
      <div class="flex items-center gap-2">
        <NuxtLink
          to="/ledger/petty-cash-recipients"
          class="inline-flex h-9 items-center gap-2 rounded-lg border border-slate-200 bg-white px-3 text-xs font-semibold text-slate-600 transition hover:bg-slate-50 dark:border-slate-700 dark:bg-[#15201e] dark:text-slate-300 dark:hover:bg-slate-800"
        >
          <Users :size="14" /> Manage recipients
        </NuxtLink>
        <button
          type="button"
          class="inline-flex h-9 items-center gap-1.5 rounded-lg border border-slate-200 bg-white px-3 text-xs font-semibold text-slate-600 transition hover:bg-slate-50 dark:border-slate-700 dark:bg-[#15201e] dark:text-slate-300 dark:hover:bg-slate-800"
          @click="startNewBatch"
        >
          <Plus :size="14" /> New batch
        </button>
      </div>
    </div>

    <!-- Header Section -->
    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">
          General Ledger <span class="mx-1 text-slate-300">/</span> Petty Cash
        </div>
        <div class="flex flex-wrap items-center gap-2.5">
          <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">
            {{ activeBatchId ? `Edit ${form.batchNumber || 'Batch'}` : 'New Petty Cash Batch' }}
          </h1>
          <span
            class="inline-flex items-center rounded-full px-2.5 py-1 text-[10px] font-semibold"
            :class="recordStatus === 'posted' ? statusClass('posted') : statusClass('draft')"
          >
            {{ statusText }}
          </span>
        </div>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">
          Record petty cash expense batches and review their proposed General Ledger entries before posting.
        </p>
      </div>
    </section>

    <!-- Feedback Banners -->
    <div
      v-if="successMessage"
      class="flex items-start justify-between gap-3 rounded-xl border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-800 dark:border-emerald-900/60 dark:bg-emerald-950/30 dark:text-emerald-200"
    >
      <span class="flex items-center gap-2"><Check :size="14" />{{ successMessage }}</span>
      <button type="button" class="rounded p-0.5 opacity-70 hover:opacity-100" aria-label="Dismiss message" @click="successMessage = ''">
        <X :size="14" />
      </button>
    </div>

    <div
      v-if="accountError"
      class="flex items-center justify-between gap-3 rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-xs text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200"
    >
      <span>The chart of accounts could not be loaded. Refresh it before saving or posting a petty cash batch.</span>
      <button type="button" class="font-semibold underline" @click="refreshAccounts()">Retry</button>
    </div>

    <div
      v-if="formErrors.length"
      class="rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 dark:border-rose-900/60 dark:bg-rose-950/30"
    >
      <div class="flex items-center gap-2 text-xs font-semibold text-rose-800 dark:text-rose-200">
        <AlertTriangle :size="14" /> Please correct the following
      </div>
      <ul class="mt-2 list-disc space-y-1 pl-5 text-[11px] text-rose-700 dark:text-rose-300">
        <li v-for="error in formErrors" :key="error">{{ error }}</li>
      </ul>
    </div>

    <!-- 1. Batch Details Card (Full Width) -->
    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-[0_1px_2px_rgba(15,23,42,0.03)] dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800">
        <div>
          <div class="flex items-center gap-2">
            <Banknote :size="16" class="text-brand-700 dark:text-brand-300" />
            <h2 class="text-sm font-semibold text-slate-900 dark:text-white">Batch details</h2>
          </div>
          <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">Header details and itemized petty cash receipts.</p>
        </div>
        <span v-if="activeBatchId" class="font-mono text-[11px] font-semibold text-slate-500 dark:text-slate-400">
          {{ form.batchNumber }}
        </span>
      </div>

      <div class="space-y-5 p-5">
        <!-- 6 form fields: batchOriginator is removed, exchangeRate is 4 dp -->
        <div class="grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
          <label class="block">
            <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">
              Batch date <span class="text-rose-500">*</span>
            </span>
            <input
              v-model="form.batchDate"
              type="date"
              :disabled="isReadOnly"
              class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none transition focus:border-brand-500 focus:ring-2 focus:ring-brand-100 disabled:bg-slate-50 disabled:text-slate-500 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30 dark:disabled:bg-slate-900/60"
            />
          </label>
          <label class="block">
            <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">
              Batch number
            </span>
            <input
              :value="form.batchNumber"
              type="text"
              readonly
              aria-label="Batch number"
              class="h-10 w-full rounded-lg border border-slate-200 bg-slate-50 px-3 font-mono text-xs text-slate-700 outline-none dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
              :placeholder="batchNumberLoading ? 'Loading system number…' : 'Assigned from system numbers'"
            />
            <span v-if="batchNumberError" class="mt-1 block text-[10px] text-rose-600 dark:text-rose-400">
              {{ batchNumberError }}
              <NuxtLink to="/ledger/shared-config/system-numbers" class="font-semibold underline">
                Open system numbers
              </NuxtLink>
            </span>
            <span v-else-if="!activeBatchId" class="mt-1 block text-[10px] text-slate-400">
              From system numbers (petty-cash-batch-id)
            </span>
          </label>
          <label class="block">
            <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">
              Source document no.
            </span>
            <input
              v-model="form.sourceDocumentNumber"
              type="text"
              maxlength="80"
              :disabled="isReadOnly"
              class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none transition focus:border-brand-500 focus:ring-2 focus:ring-brand-100 disabled:bg-slate-50 disabled:text-slate-500 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30 dark:disabled:bg-slate-900/60"
              placeholder="Receipt batch / source reference"
            />
          </label>
          <div class="min-w-0">
            <AccountControlPicker
              show-label
              portal
              kind="accounts"
              label="Petty Cash G/L *"
              :model-value="form.pettyCashAccountId"
              :options="pettyCashAccountChoices"
              :disabled="isReadOnly"
              :unavailable-text="form.pettyCashAccountId ? accountLabel(form.pettyCashAccountId) : undefined"
              @update:model-value="value => { form.pettyCashAccountId = value; onCashAccountChange() }"
            />
          </div>
          <label class="block">
            <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Currency</span>
            <select
              v-model="form.currencyCode"
              :disabled="isReadOnly"
              class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none transition focus:border-brand-500 focus:ring-2 focus:ring-brand-100 disabled:bg-slate-50 disabled:text-slate-500 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30 dark:disabled:bg-slate-900/60"
              @change="onCurrencyChange"
            >
              <option value="" disabled>Select currency</option>
              <option
                v-if="
                  form.currencyCode &&
                  !currencyOptions.some((currency) => currency.code === form.currencyCode)
                "
                :value="form.currencyCode"
              >
                {{ form.currencyCode }} — Unavailable
              </option>
              <option v-for="currency in currencyOptions" :key="currency.id" :value="currency.code">
                {{ currency.code }} — {{ currency.name }}
              </option>
            </select>
            <span v-if="currencyError" class="mt-1 block text-[10px] text-rose-600 dark:text-rose-400">
              Unable to load currencies.
              <button type="button" class="font-semibold underline" @click="() => refreshCurrencies()">Retry</button>
            </span>
          </label>
          <label class="block">
            <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">
              Exchange rate · 4 dp
            </span>
            <input
              :value="exchangeRateInput"
              type="text"
              inputmode="decimal"
              :disabled="isReadOnly"
              aria-label="Exchange rate"
              class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs tabular-nums outline-none transition focus:border-brand-500 focus:ring-2 focus:ring-brand-100 disabled:bg-slate-50 disabled:text-slate-500 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30 dark:disabled:bg-slate-900/60"
              placeholder="1.0000"
              @input="onManualRateChange"
              @blur="finishRateEntry"
            />
          </label>
        </div>

        <div
          v-if="selectedCashAccount && selectedCashAccount.currency.toUpperCase() !== form.currencyCode"
          class="flex items-start gap-2 rounded-lg border border-amber-200 bg-amber-50 px-3 py-2 text-[11px] text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200"
        >
          <AlertTriangle :size="14" class="mt-0.5 shrink-0" />
          <span>
            This G/L account uses {{ selectedCashAccount.currency }}. Change the batch currency or select an account in {{ form.currencyCode }}.
          </span>
        </div>

        <!-- Expense Transactions Table -->
        <section class="overflow-hidden rounded-xl border border-slate-200 dark:border-slate-800">
          <div class="flex flex-col justify-between gap-3 border-b border-slate-100 bg-slate-50/60 px-4 py-3 sm:flex-row sm:items-center dark:border-slate-800 dark:bg-slate-900/30">
            <div>
              <h3 class="text-xs font-semibold text-slate-800 dark:text-slate-200">Expense transactions</h3>
              <p class="mt-0.5 text-[10px] text-slate-500">Enter one row for each petty cash receipt or expense.</p>
            </div>
            <button
              type="button"
              :disabled="isReadOnly"
              class="inline-flex h-8 items-center justify-center gap-1.5 self-start rounded-lg border border-brand-200 bg-white px-3 text-[11px] font-semibold text-brand-700 transition hover:bg-brand-50 disabled:cursor-not-allowed disabled:opacity-50 sm:self-auto dark:border-brand-900/60 dark:bg-slate-900 dark:text-brand-300 dark:hover:bg-brand-950/30"
              @click="addLine"
            >
              <Plus :size="13" /> Add row
            </button>
          </div>
          <div class="overflow-x-auto">
            <table class="w-full min-w-[1160px] text-left">
              <thead class="bg-white text-[9px] font-semibold uppercase tracking-[0.09em] text-slate-400 dark:bg-[#15201e]">
                <tr>
                  <th class="w-[130px] px-3 py-2.5">Date</th>
                  <th class="w-[120px] px-3 py-2.5">Ref no.</th>
                  <th class="min-w-[220px] px-3 py-2.5">Expense G/L</th>
                  <th class="w-[180px] px-3 py-2.5">Description</th>
                  <th class="w-[120px] px-3 py-2.5 text-right">Amount</th>
                  <th class="min-w-[185px] px-3 py-2.5">Organizational unit</th>
                  <th class="w-[150px] px-3 py-2.5">Recipient</th>
                  <th class="w-12 px-2 py-2.5"></th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
                <tr
                  v-for="(line, index) in lines"
                  :key="line.id"
                  class="align-top hover:bg-slate-50/50 dark:hover:bg-slate-900/30"
                >
                  <td class="px-2 py-2">
                    <input
                      v-model="line.transactionDate"
                      type="date"
                      :disabled="isReadOnly"
                      class="h-9 w-full rounded-md border border-slate-200 bg-white px-2 text-[10px] outline-none focus:border-brand-500 disabled:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-900/60"
                      :aria-label="`Transaction date for expense ${index + 1}`"
                    />
                  </td>
                  <td class="px-2 py-2">
                    <input
                      v-model="line.referenceNumber"
                      type="text"
                      maxlength="80"
                      :disabled="isReadOnly"
                      class="h-9 w-full rounded-md border border-slate-200 bg-white px-2 text-[10px] outline-none focus:border-brand-500 disabled:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-900/60"
                      placeholder="Receipt ref"
                      :aria-label="`Reference number for expense ${index + 1}`"
                    />
                  </td>
                  <td class="px-2 py-2">
                    <AccountControlPicker
                      v-model="line.expenseAccountId"
                      kind="accounts"
                      :label="`Expense G/L for expense ${index + 1}`"
                      :options="expenseAccountChoices"
                      :disabled="isReadOnly"
                      :unavailable-text="line.expenseAccountId ? accountLabel(line.expenseAccountId) : undefined"
                      portal
                    />
                  </td>
                  <td class="px-2 py-2">
                    <input
                      v-model="line.description"
                      type="text"
                      maxlength="200"
                      :disabled="isReadOnly"
                      class="h-9 w-full rounded-md border border-slate-200 bg-white px-2 text-[10px] outline-none focus:border-brand-500 disabled:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-900/60"
                      placeholder="Expense description"
                      :aria-label="`Description for expense ${index + 1}`"
                    />
                  </td>
                  <td class="px-2 py-2">
                    <input
                      v-model="line.amount"
                      type="text"
                      inputmode="decimal"
                      :disabled="isReadOnly"
                      class="h-9 w-full rounded-md border border-slate-200 bg-white px-2 text-right text-[10px] tabular-nums outline-none focus:border-brand-500 disabled:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-900/60"
                      placeholder="0.00"
                      :aria-label="`Amount for expense ${index + 1}`"
                    />
                  </td>
                  <td class="px-2 py-2">
                    <AccountControlPicker
                      v-model="line.organizationUnitId"
                      kind="cost-centers"
                      :label="`Organizational unit for expense ${index + 1}`"
                      :options="organizationalUnitChoices"
                      :disabled="isReadOnly"
                      :unavailable-text="line.organizationUnitId ? organizationUnitName(line.organizationUnitId) : undefined"
                      empty-label="No unit"
                      portal
                    />
                  </td>
                  <td class="px-2 py-2">
                    <select
                      :value="line.recipientId || ''"
                      :disabled="isReadOnly"
                      class="h-9 w-full rounded-md border border-slate-200 bg-white px-2 text-[10px] outline-none focus:border-brand-500 disabled:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-900/60"
                      :aria-label="`Recipient for expense ${index + 1}`"
                      @change="onSelectRecipient(line, ($event.target as HTMLSelectElement).value)"
                    >
                      <option value="">Select recipient</option>
                      <option
                        v-if="line.recipientId && !recipientOptions.some((item) => item.id === line.recipientId)"
                        :value="line.recipientId"
                      >
                        {{ line.recipientName || 'Recipient unavailable' }}
                      </option>
                      <option
                        v-for="recipient in recipientOptions"
                        :key="recipient.id"
                        :value="recipient.id"
                      >
                        {{ recipient.recipient }}
                      </option>
                    </select>
                  </td>
                  <td class="px-2 py-2 text-center">
                    <button
                      type="button"
                      :disabled="isReadOnly"
                      class="rounded-md p-2 text-slate-400 transition hover:bg-rose-50 hover:text-rose-600 disabled:cursor-not-allowed disabled:opacity-40 dark:hover:bg-rose-950/30"
                      :aria-label="`Remove expense ${index + 1}`"
                      title="Remove row"
                      @click="removeLine(index)"
                    >
                      <Trash2 :size="13" />
                    </button>
                  </td>
                </tr>
                <tr v-if="!lines.length">
                  <td colspan="8" class="px-4 py-10 text-center text-xs text-slate-400">
                    No expense rows. Add a row to begin the batch.
                  </td>
                </tr>
              </tbody>
              <tfoot class="border-t border-slate-100 bg-slate-50/70 dark:border-slate-800 dark:bg-slate-900/40">
                <tr>
                  <td colspan="4" class="px-3 py-3 text-right text-[10px] font-semibold uppercase tracking-[0.08em] text-slate-500">
                    Batch total
                  </td>
                  <td class="px-3 py-3 text-right text-xs font-bold tabular-nums text-slate-900 dark:text-white">
                    {{ formatMoneyUnits(totalUnits) }}
                  </td>
                  <td colspan="3" class="px-3 py-3 text-[10px] text-slate-400">
                    {{ lines.length }} expense {{ lines.length === 1 ? 'line' : 'lines' }}
                  </td>
                </tr>
              </tfoot>
            </table>
          </div>
        </section>
      </div>
    </section>

    <!-- Summary KPI Cards (Referencing Voucher Implementation) -->
    <section class="grid gap-3 sm:grid-cols-3">
      <div class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Total batch amount · {{ form.currencyCode }}</p>
        <p class="mt-2 text-xl font-semibold tabular-nums text-slate-900 dark:text-white">
          {{ formatMoneyUnits(totalUnits) }}
        </p>
      </div>
      <div class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Expense line items</p>
        <p class="mt-2 text-xl font-semibold tabular-nums text-slate-900 dark:text-white">
          {{ lines.length }}
        </p>
      </div>
      <div class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Batch status</p>
        <p class="mt-2 text-xl font-semibold capitalize text-emerald-700 dark:text-emerald-300">
          {{ statusText }}
        </p>
      </div>
    </section>

    <!-- 2. Proposed Journal Entries Section (Moved below Batch Details Card, Referencing Voucher Implementation) -->
    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-[0_1px_2px_rgba(15,23,42,0.03)] dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800">
        <div>
          <div class="flex items-center gap-2">
            <Eye :size="15" class="text-brand-700 dark:text-brand-300" />
            <h2 class="text-sm font-semibold text-slate-900 dark:text-white">Proposed journal entry</h2>
          </div>
          <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">Preview generated from the expense rows above.</p>
        </div>
        <span
          v-if="proposedJournalBalanced"
          class="inline-flex shrink-0 items-center gap-1 rounded-full bg-emerald-50 px-2.5 py-1 text-[10px] font-semibold text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300"
        >
          <Check :size="12" /> Balanced
        </span>
        <span
          v-else
          class="inline-flex shrink-0 items-center gap-1 rounded-full bg-amber-50 px-2.5 py-1 text-[10px] font-semibold text-amber-700 dark:bg-amber-900/25 dark:text-amber-300"
        >
          <AlertTriangle :size="12" /> Incomplete
        </span>
      </div>

      <div class="space-y-4 p-5">
        <fieldset>
          <legend class="mb-2 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400">Debit presentation</legend>
          <div class="grid grid-cols-1 gap-2 sm:grid-cols-2">
            <label
              class="flex cursor-pointer items-start gap-2 rounded-lg border px-3 py-2.5 transition"
              :class="journalMode === 'consolidated' ? 'border-brand-500 bg-brand-50/70 dark:border-brand-700 dark:bg-brand-950/30' : 'border-slate-200 hover:border-slate-300 dark:border-slate-700 dark:hover:border-slate-600'"
            >
              <input
                v-model="journalMode"
                type="radio"
                name="petty-cash-journal-mode-new"
                value="consolidated"
                :disabled="isReadOnly"
                class="mt-0.5 accent-[#1e5d50] disabled:opacity-50"
              />
              <span>
                <span class="block text-[11px] font-semibold text-slate-800 dark:text-slate-200">Consolidated</span>
                <span class="mt-0.5 block text-[9px] leading-relaxed text-slate-500">Combine all expense debits into one transaction.</span>
              </span>
            </label>
            <label
              class="flex cursor-pointer items-start gap-2 rounded-lg border px-3 py-2.5 transition"
              :class="journalMode === 'non-consolidated' ? 'border-brand-500 bg-brand-50/70 dark:border-brand-700 dark:bg-brand-950/30' : 'border-slate-200 hover:border-slate-300 dark:border-slate-700 dark:hover:border-slate-600'"
            >
              <input
                v-model="journalMode"
                type="radio"
                name="petty-cash-journal-mode-new"
                value="non-consolidated"
                :disabled="isReadOnly"
                class="mt-0.5 accent-[#1e5d50] disabled:opacity-50"
              />
              <span>
                <span class="block text-[11px] font-semibold text-slate-800 dark:text-slate-200">Non-consolidated</span>
                <span class="mt-0.5 block text-[9px] leading-relaxed text-slate-500">Keep every expense line separate.</span>
              </span>
            </label>
          </div>
        </fieldset>

        <div class="grid grid-cols-2 gap-3">
          <div class="rounded-lg border border-slate-100 bg-slate-50/70 px-3 py-2.5 dark:border-slate-800 dark:bg-slate-900/40">
            <p class="text-[9px] font-semibold uppercase tracking-[0.08em] text-slate-400">Proposed debits</p>
            <p class="mt-1 text-sm font-semibold tabular-nums text-slate-900 dark:text-white">{{ formatMoneyUnits(proposedDebitUnits) }}</p>
          </div>
          <div class="rounded-lg border border-slate-100 bg-slate-50/70 px-3 py-2.5 dark:border-slate-800 dark:bg-slate-900/40">
            <p class="text-[9px] font-semibold uppercase tracking-[0.08em] text-slate-400">Proposed credits</p>
            <p class="mt-1 text-sm font-semibold tabular-nums text-slate-900 dark:text-white">{{ formatMoneyUnits(proposedCreditUnits) }}</p>
          </div>
        </div>

        <div
          v-if="incompleteLineCount"
          class="flex items-start gap-2 rounded-lg border border-amber-200 bg-amber-50 px-3 py-2 text-[10px] leading-relaxed text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200"
        >
          <AlertTriangle :size="13" class="mt-0.5 shrink-0" />
          <span>{{ incompleteLineCount }} expense {{ incompleteLineCount === 1 ? 'line is' : 'lines are' }} incomplete and excluded from the preview.</span>
        </div>

        <div class="overflow-x-auto rounded-lg border border-slate-100 dark:border-slate-800">
          <table class="w-full min-w-[680px] text-left">
            <thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.08em] text-slate-400 dark:bg-slate-900/50">
              <tr>
                <th class="px-4 py-3">Account / description</th>
                <th class="px-4 py-3 text-right">Debit · {{ form.currencyCode }}</th>
                <th class="px-4 py-3 text-right">Credit · {{ form.currencyCode }}</th>
              </tr>
            </thead>
            <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
              <tr v-for="journalLine in previewLines" :key="journalLine.key" class="align-top">
                <td class="px-4 py-3">
                  <span class="block text-xs font-semibold text-slate-800 dark:text-slate-200">
                    {{ journalLine.accountDisplay || accountLabel(journalLine.accountId) }}
                  </span>
                  <span class="mt-0.5 block truncate text-[11px] text-slate-500" :title="journalLine.description">
                    {{ journalLine.description }}
                  </span>
                  <span class="mt-0.5 block text-[10px] text-slate-400">
                    {{ formatDate(journalLine.transactionDate) }} · {{ journalLine.referenceNumber || 'No reference' }}
                    <template v-if="journalLine.organizationUnitName !== '—'"> · {{ journalLine.organizationUnitName }}</template>
                    <template v-if="journalLine.recipientName"> · {{ journalLine.recipientName }}</template>
                  </span>
                  <span
                    v-if="journalLine.groupedCount > 1"
                    class="mt-1 inline-flex rounded-full bg-brand-50 px-2 py-0.5 text-[9px] font-semibold text-brand-700 dark:bg-brand-900/30 dark:text-brand-300"
                  >
                    {{ journalLine.groupedCount }} entries combined
                  </span>
                </td>
                <td class="whitespace-nowrap px-4 py-3 text-right text-xs tabular-nums text-slate-700 dark:text-slate-300">
                  {{ journalLine.debitUnits > zeroAmount ? formatMoneyUnits(journalLine.debitUnits) : '—' }}
                </td>
                <td class="whitespace-nowrap px-4 py-3 text-right text-xs tabular-nums text-slate-700 dark:text-slate-300">
                  {{ journalLine.creditUnits > zeroAmount ? formatMoneyUnits(journalLine.creditUnits) : '—' }}
                </td>
              </tr>
              <tr v-if="!previewLines.length">
                <td colspan="3" class="px-4 py-8 text-center text-xs text-slate-400">
                  Enter a valid expense amount and account to build the proposed journal.
                </td>
              </tr>
            </tbody>
            <tfoot class="border-t border-slate-100 bg-slate-50/70 dark:border-slate-800 dark:bg-slate-900/40">
              <tr>
                <td class="px-4 py-3 text-xs font-semibold uppercase tracking-[0.08em] text-slate-500">Totals</td>
                <td class="whitespace-nowrap px-4 py-3 text-right text-xs font-bold tabular-nums text-slate-900 dark:text-white">
                  {{ formatMoneyUnits(proposedDebitUnits) }}
                </td>
                <td class="whitespace-nowrap px-4 py-3 text-right text-xs font-bold tabular-nums text-slate-900 dark:text-white">
                  {{ formatMoneyUnits(proposedCreditUnits) }}
                </td>
              </tr>
            </tfoot>
          </table>
        </div>

        <details
          v-if="journalMode === 'consolidated' && consolidatedAccountAllocations.length"
          class="overflow-hidden rounded-lg border border-slate-100 dark:border-slate-800"
        >
          <summary class="cursor-pointer px-3 py-2.5 text-xs font-semibold text-brand-700 hover:bg-brand-50/60 dark:text-brand-300 dark:hover:bg-brand-950/20">
            View underlying G/L allocation ({{ consolidatedAccountAllocations.length }} splits)
          </summary>
          <div class="overflow-x-auto border-t border-slate-100 dark:border-slate-800">
            <table class="w-full min-w-[420px] text-left">
              <thead class="bg-slate-50/70 text-[9px] font-semibold uppercase tracking-[0.08em] text-slate-400 dark:bg-slate-900/50">
                <tr>
                  <th class="px-3 py-2">Expense account / unit</th>
                  <th class="px-3 py-2 text-right">Rows</th>
                  <th class="px-3 py-2 text-right">Debit allocation</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
                <tr v-for="allocation in consolidatedAccountAllocations" :key="allocation.key">
                  <td class="px-3 py-2">
                    <span class="block text-xs font-semibold text-slate-700 dark:text-slate-300">{{ accountLabel(allocation.accountId) }}</span>
                    <span class="mt-0.5 block text-[10px] text-slate-400">{{ organizationUnitName(allocation.organizationUnitId) }}</span>
                  </td>
                  <td class="px-3 py-2 text-right text-xs tabular-nums text-slate-500">{{ allocation.transactionCount }}</td>
                  <td class="px-3 py-2 text-right text-xs tabular-nums text-slate-700 dark:text-slate-300">{{ formatMoneyUnits(allocation.amountUnits) }}</td>
                </tr>
              </tbody>
            </table>
          </div>
        </details>
      </div>
    </section>

    <!-- Bottom Action Buttons (Referencing Voucher Implementation) -->
    <div class="flex flex-col-reverse justify-end gap-2 border-t border-slate-100 pt-5 sm:flex-row dark:border-slate-800">
      <NuxtLink
        to="/ledger/petty-cash"
        class="inline-flex h-10 items-center justify-center rounded-lg border border-slate-200 px-5 text-xs font-semibold text-slate-600 transition hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
      >
        Cancel
      </NuxtLink>
      <button
        v-if="!isReadOnly"
        type="button"
        class="inline-flex h-10 items-center justify-center gap-2 rounded-lg border border-brand-200 bg-white px-5 text-xs font-semibold text-brand-700 transition hover:bg-brand-50 disabled:cursor-not-allowed disabled:opacity-50 dark:border-brand-900/60 dark:bg-slate-900 dark:text-brand-300 dark:hover:bg-brand-950/30"
        :disabled="!accounts.length"
        @click="saveDraft"
      >
        Save draft
      </button>
      <button
        v-if="!isReadOnly"
        type="button"
        class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-5 text-xs font-semibold text-white shadow-sm shadow-brand-900/15 transition hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-50"
        :disabled="!accounts.length"
        @click="requestPost"
      >
        <ShieldCheck :size="14" /> Post Petty Cash
      </button>
      <span
        v-else
        class="inline-flex h-10 items-center gap-2 rounded-lg bg-emerald-50 px-5 text-xs font-semibold text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300"
      >
        <Check :size="14" /> Posted
      </span>
    </div>

    <!-- Post Confirmation Modal -->
    <div
      v-if="showPostConfirmation"
      class="fixed inset-0 z-[80] flex items-center justify-center bg-slate-950/50 p-4 backdrop-blur-[2px]"
      role="presentation"
      @click.self="showPostConfirmation = false"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="petty-cash-post-title-new"
        class="w-full max-w-[460px] rounded-2xl border border-slate-200 bg-white p-6 shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start gap-3">
          <span class="mt-0.5 grid h-9 w-9 shrink-0 place-items-center rounded-lg bg-emerald-50 text-emerald-700 dark:bg-emerald-900/30 dark:text-emerald-300">
            <ShieldCheck :size="17" />
          </span>
          <div>
            <h2 id="petty-cash-post-title-new" class="text-base font-semibold text-slate-900 dark:text-white">
              Post this petty cash batch?
            </h2>
            <p class="mt-1.5 text-sm leading-relaxed text-slate-500">
              {{ form.batchNumber }} will be marked as posted in the preview workflow.
            </p>
          </div>
        </div>
        <p class="mt-4 rounded-lg border border-amber-200 bg-amber-50 px-3 py-2 text-[11px] leading-relaxed text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200">
          This action is local demo behavior. It does not create a live GL journal or update account balances.
        </p>
        <div class="mt-5 flex justify-end gap-2">
          <button
            type="button"
            class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
            @click="showPostConfirmation = false"
          >
            Cancel
          </button>
          <button
            type="button"
            class="inline-flex h-9 items-center gap-2 rounded-lg bg-emerald-600 px-3 text-xs font-semibold text-white hover:bg-emerald-700"
            @click="confirmPost"
          >
            <Check :size="14" /> Post batch
          </button>
        </div>
      </section>
    </div>
  </div>
</template>
