<script setup lang="ts">
import { ArrowLeft, Calculator, Check, ChevronDown, Plus, Save, Trash2 } from '@lucide/vue'
import { isCostCenterAllowed } from '../../../../features/ledger/cost-center-permissions'
import { isBusinessAllowed } from '../../../../features/ledger/unit-permissions'
import { voucherRateDisplay, voucherRateInput } from '../../../../features/ledger/voucher-rate-input'
import { employeeLineFlags } from '../../../../features/ledger/employee-line-flags'
import { useVoucherLookups } from '../../../../features/ledger/useVoucherLookups'
import { voucherBankGlOptions } from '../../../../features/ledger/voucher-bank-options'
import {
  calculateVoucher,
  defaultVoucherTaxes,
  taxKeys,
  taxLabels,
  voucherRound,
} from '../../../../features/ledger/voucher-tax'
import {
  normalizeWithholdingTaxType,
  otherWithholdingTaxType,
  withholdingTaxTypeCustomValue,
  withholdingTaxTypeOptions,
  withholdingTaxTypeRate,
  withholdingTaxTypeSelection as selectionForWithholdingTaxType,
} from '../../../../features/ledger/voucher-withholding-tax-type'
import { voucherDescription } from '../../../../features/ledger/voucher-description'
import {
  convertLedgerAmount,
  formatLedgerAmount,
  parseLedgerAmount,
  parseLedgerRate,
} from '../../../../features/ledger/money'
import type {
  CreateLedgerVoucherInput,
  LedgerVoucher,
  LedgerVoucherLineInput,
  LedgerVoucherRetentionInput,
  LedgerVoucherType,
} from '../../../../features/ledger/voucher-data'
import {
  isLedgerVoucherType,
  voucherTypeInfo,
} from '../../../../features/ledger/voucher-data'
import { useLedgerVoucherApi } from '../../../../features/ledger/useLedgerVoucherApi'

definePageMeta({ layout: 'admin-ledger' })

interface VoucherDraftLine extends LedgerVoucherLineInput {
  key: string
  isImprest: boolean
}

interface VoucherDraftRetention extends LedgerVoucherRetentionInput {
  key: string
}

function formatVoucherAmount(value: string | number, currency: string) {
  return currency ? formatCurrency(value, currency) : '—'
}

function localDateString(date = new Date()) {
  const year = date.getFullYear()
  const month = String(date.getMonth() + 1).padStart(2, '0')
  const day = String(date.getDate()).padStart(2, '0')
  return `${year}-${month}-${day}`
}

function makeLine(organizationUnitId = ''): VoucherDraftLine {
  return {
    key: `line-${crypto.randomUUID()}`,
    invoiceNumber: '',
    referenceNumber: '',
    accountId: '',
    description: '',
    organizationUnitId,
    localAmount: '',
    foreignAmount: '',
    isWithhold: false,
    isImprest: false,
  }
}

function makeRetention(): VoucherDraftRetention {
  return {
    key: `retention-${crypto.randomUUID()}`,
    accountId: '',
    description: 'Retention',
    value: '',
    isPercentage: true,
  }
}

const route = useRoute()
const routeType = typeof route.params.type === 'string' ? route.params.type : ''
if (!isLedgerVoucherType(routeType))
  throw createError({
    statusCode: 404,
    statusMessage: 'Voucher type not found.',
  })
const type = computed<LedgerVoucherType>(() =>
  isLedgerVoucherType(route.params.type) ? route.params.type : routeType,
)
const typeInfo = computed(() => voucherTypeInfo(type.value))
const editingId = computed(() =>
  typeof route.query.id === 'string' ? route.query.id : '',
)
const today = localDateString()
const request = useRequestFetch()
const {
  unitId,
  units,
  currencies: ledgerCurrencyOptions,
  suppliers,
  employees,
  customers,
  costCenters: ledgerOrganizationalUnits,
  accounts: chartAccounts,
  banks,
  baseCurrency,
  loading: accountsPending,
  error: accountError,
  load: refreshAccounts,
} = useVoucherLookups(() => type.value === 'employee-payment', () => type.value === 'customer-receipt')
const voucherApi = useLedgerVoucherApi()
const saving = ref(false)
const saveError = ref('')
const showSaveMenu = ref(false)
const saveMenu = ref<HTMLElement | null>(null)
const saveButton = ref<HTMLButtonElement | null>(null)
const previewVoucher = shallowRef<LedgerVoucher | null>(null)
const savedVoucher = shallowRef<LedgerVoucher | null>(null)
async function openSaveMenu() {
  showSaveMenu.value = true
  await nextTick()
  saveMenu.value?.querySelector<HTMLButtonElement>('[role="menuitem"]')?.focus()
}
function saveMenuKeydown(event: KeyboardEvent) {
  if (event.key === 'Escape') {
    event.preventDefault(); event.stopPropagation(); showSaveMenu.value = false; saveButton.value?.focus(); return
  }
  if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return
  event.preventDefault()
  if (!showSaveMenu.value) { void openSaveMenu(); return }
  const options = [...(saveMenu.value?.querySelectorAll<HTMLButtonElement>('[role="menuitem"]') || [])]
  if (!options.length) return
  const index = options.indexOf(document.activeElement as HTMLButtonElement)
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? options.length - 1 : event.key === 'ArrowDown' ? (index + 1) % options.length : (index <= 0 ? options.length - 1 : index - 1)
  options[next]?.focus()
}
function closeSaveMenu(event: PointerEvent) {
  if (!saveMenu.value?.contains(event.target as Node)) showSaveMenu.value = false
}
onMounted(() => document.addEventListener('pointerdown', closeSaveMenu))
onBeforeUnmount(() => document.removeEventListener('pointerdown', closeSaveMenu))
function voucherRegisterLocation() { return { path: '/ledger/vouchers', query: { type: type.value } } }
async function closeVoucherPreview() {
  previewVoucher.value = null
  try { await navigateTo(voucherRegisterLocation()) }
  catch { saveError.value = 'The voucher was saved, but the register could not be opened. Use the link below to return to vouchers.' }
}
const existingVoucher = shallowRef<LedgerVoucher | null>(null)
const voucherPending = ref(false)
const voucherLoadError = ref<unknown>(null)
let voucherGeneration = 0

async function loadVoucher() {
  const id = editingId.value
  const generation = ++voucherGeneration
  voucherLoadError.value = null
  if (!id || !unitId.value) {
    existingVoucher.value = null
    voucherPending.value = false
    return
  }
  const scope = unitId.value
  voucherPending.value = true
  try {
    const voucher = await voucherApi.get(id, scope)
    if (
      generation !== voucherGeneration ||
      id !== editingId.value ||
      scope !== unitId.value
    )
      return
    existingVoucher.value = voucher
  } catch (error) {
    if (generation === voucherGeneration) voucherLoadError.value = error
  } finally {
    if (generation === voucherGeneration) voucherPending.value = false
  }
}

// Load a deep-linked draft only after the shared business is known. The mounted
// retry covers SSR/hydration, when the persisted selection may arrive later.
await loadVoucher()
onMounted(() => {
  if (
    editingId.value &&
    unitId.value &&
    !existingVoucher.value &&
    !voucherPending.value
  )
    void loadVoucher()
})
watch([editingId, unitId], () => void loadVoucher())
const voucherLoadErrorMessage = computed(() => {
  const error = voucherLoadError.value as {
    data?: { statusMessage?: string }
    statusMessage?: string
    message?: string
  } | null
  return (
    error?.data?.statusMessage ||
    error?.statusMessage ||
    error?.message ||
    'The requested voucher draft could not be loaded.'
  )
})

const form = reactive<Omit<CreateLedgerVoucherInput, 'lines' | 'retentions'>>({
  type: type.value,
  payeeId: '',
  entryDate: today,
  paymentDate: today,
  receiptDate: today,
  bankAccountId: '',
  bankAccountName: '',
  bankGlAccountId: '',
  bankGlAccountName: '',
  mode: 'Cash',
  currencyCode: '',
  exchangeRate: '1.0000000000',
  multiCurrency: false,
  chequeNumber: '',
  taxType: '',
  withholdingTaxType: '',
  description: '',
})
// Keep presentation separate from the exact rate used for calculations and saves.
const exchangeRateInput = ref('')
watch(() => form.exchangeRate, value => { exchangeRateInput.value = voucherRateDisplay(value) }, { immediate: true, flush: 'sync' })
function finishRateEntry() {
  if (form.exchangeRate.endsWith('.')) form.exchangeRate = form.exchangeRate.slice(0, -1)
  exchangeRateInput.value = voucherRateDisplay(form.exchangeRate)
}
const lines = ref<VoucherDraftLine[]>([makeLine()])
const retentions = ref<VoucherDraftRetention[]>([])
const supportsRetentions = computed(() => type.value === 'supplier-payment')
// Hidden legacy retentions must never affect employee totals, previews or payloads.
const applicableRetentions = computed(() => supportsRetentions.value ? retentions.value : [])
const taxes = reactive(defaultVoucherTaxes())
// The select is presentation state; the API persists one canonical string in
// form.withholdingTaxType. Custom "Other" text uses that same field.
const withholdingTaxTypeChoice = ref('')
const withholdingTaxTypeOther = ref('')
const requestId = ref(crypto.randomUUID())
const periodId = ref('')
const periods = ref<
  Array<{
    id: string
    period: number
    periodStartDate: string
    periodEndDate: string
    status: string
  }>
>([])
const periodError = ref('')
let periodGeneration = 0
watch(
  unitId,
  async (unit) => {
    const generation = ++periodGeneration
    periods.value = []
    periodError.value = ''
    if (!unit) return
    try {
      const data = await request<{
        periods: Array<{
          id: string
          period: number
          beginDate: string
          endDate: string
        }>
      }>('/api/ledger/journals/options', { query: { accountingUnitId: unit } })
      if (generation !== periodGeneration) return
      periods.value = data.periods.map((p) => ({
        ...p,
        periodStartDate: p.beginDate,
        periodEndDate: p.endDate,
        status: 'open',
      }))
      if (!periods.value.some((p) => p.id === periodId.value))
        periodId.value =
          periods.value.find(
            (p) =>
              p.status === 'open' &&
              form.entryDate >= p.periodStartDate &&
              form.entryDate <= p.periodEndDate,
          )?.id || ''
    } catch {
      if (generation === periodGeneration)
        periodError.value =
          'Posting periods could not be loaded. Refresh before saving.'
    }
  },
  { immediate: true },
)
const calculation = computed(() => {
  try {
    return {
      value: calculateVoucher({
        taxes: isReceipt.value ? defaultVoucherTaxes() : taxes,
        lines: isReceipt.value ? lines.value.map(l => ({ ...l, isWithhold: false })) : lines.value,
        retentions: applicableRetentions.value,
        multiCurrency: form.multiCurrency,
        exchangeRate: form.exchangeRate,
      }),
      error: '',
    }
  } catch (error) {
    return {
      value: null,
      error:
        error instanceof Error ? error.message : 'Invalid voucher amounts.',
    }
  }
})
// A partial preview is informational only; strict calculation still controls saving
// and the proposed journal. Retentions do not change the tax extraction.
const taxPreview = computed(() => {
  if (type.value !== 'supplier-payment') return { value: calculation.value.value, partial: false }
  const enteredLines = lines.value.filter(line =>
    (form.multiCurrency ? line.foreignAmount : line.localAmount).trim() !== '',
  )
  if (!enteredLines.length) return { value: null, partial: false }
  try {
    return {
      value: calculateVoucher({ taxes, lines: enteredLines, retentions: [], multiCurrency: form.multiCurrency, exchangeRate: form.exchangeRate }),
      partial: enteredLines.length !== lines.value.length,
    }
  } catch {
    return { value: null, partial: false }
  }
})

// Only explicit checkbox changes adjust supplier taxes, never draft hydration.
const editedTaxRates = new Set<(typeof taxKeys)[number]>()
function suggestedIncomeWithholdingRate() {
  return withholdingTaxTypeRate(form.withholdingTaxType) || '5'
}
function onLineWithholdChange(checked: boolean, lineKey: string) {
  if (type.value !== 'supplier-payment') return
  if (!checked) {
    // Rates are voucher-wide; retain them while another withheld line remains.
    // Excluding this line explicitly avoids depending on event listener order.
    if (!lines.value.some(line => line.key !== lineKey && line.isWithhold)) {
      for (const key of taxKeys) {
        taxes[key].enabled = false
        taxes[key].rate = '0'
      }
      editedTaxRates.clear()
    }
    return
  }
  const defaults = { nhil: '2.5', getfund: '2.5', vat: '15', incomeWithholding: '5', vatWithholding: '7' } as const
  for (const key of Object.keys(defaults) as Array<keyof typeof defaults>) {
    const tax = taxes[key]
    if (!tax.enabled && !editedTaxRates.has(key) && (!tax.rate.trim() || /^0(?:\.0+)?$/.test(tax.rate.trim()))) {
      tax.rate = key === 'incomeWithholding'
        ? suggestedIncomeWithholdingRate()
        : defaults[key]
    }
    tax.enabled = true
  }
}
function setTaxEnabled(key: (typeof taxKeys)[number], enabled: boolean) {
  taxes[key].enabled = enabled
  if (!enabled && type.value === 'supplier-payment') {
    taxes[key].rate = '0'
    editedTaxRates.delete(key)
  }
  if (enabled && taxes[key].rate === '0') {
    if (key === 'incomeWithholding') taxes[key].rate = suggestedIncomeWithholdingRate()
    else if (key === 'vatWithholding') taxes[key].rate = '7'
    else if (type.value === 'employee-payment') {
      const suggested = { nhil: '2.5', getfund: '2.5', vat: '15', cst: '5', covid: '1' }
      taxes[key].rate = suggested[key]
    }
  }
  // Switching between mutually exclusive components is also an uncheck.
  if (enabled && key === 'cst' && taxes.covid.enabled) setTaxEnabled('covid', false)
  if (enabled && key === 'covid' && taxes.cst.enabled) setTaxEnabled('cst', false)
}

function restoreWithholdingTaxType(value: unknown) {
  const normalized = normalizeWithholdingTaxType(value)
  form.withholdingTaxType = normalized
  withholdingTaxTypeChoice.value = selectionForWithholdingTaxType(normalized)
  withholdingTaxTypeOther.value = withholdingTaxTypeCustomValue(normalized)
}

function resetWithholdingTaxType() {
  form.withholdingTaxType = ''
  withholdingTaxTypeChoice.value = ''
  withholdingTaxTypeOther.value = ''
}

function onWithholdingTaxTypeChange() {
  const option = withholdingTaxTypeOptions.find(
    (item) => item.value === withholdingTaxTypeChoice.value,
  )
  if (!option) {
    form.withholdingTaxType = ''
    return
  }
  if (option.value === otherWithholdingTaxType) {
    form.withholdingTaxType = withholdingTaxTypeOther.value
    return
  }
  form.withholdingTaxType = option.value
  // A known classification supplies its rate, while the existing rate input
  // remains available for a deliberate manual adjustment.
  taxes.incomeWithholding.rate = withholdingTaxTypeRate(option.value)
}

function onWithholdingTaxTypeOtherInput() {
  form.withholdingTaxType = withholdingTaxTypeOther.value
}

const activeAccounts = computed(() =>
  chartAccounts.value
    .filter(
      (a) =>
        !a.currencyId ||
        a.currencyId ===
          ledgerCurrencyOptions.value.find((c) => c.code === baseCurrency.value)
            ?.id,
    )
    .map((a) => ({ ...a, name: a.accountName })),
)
const bankOptions = computed(() =>
  voucherBankGlOptions(activeAccounts.value, banks.value, unitId.value),
)
const matchingBanks = computed(() =>
  banks.value.filter((b) => b.isActive && (!b.accountingUnitId || b.accountingUnitId === unitId.value) && b.accountId === form.bankGlAccountId),
)
const lineAccounts = computed(() =>
  activeAccounts.value.filter((a) => a.id !== form.bankGlAccountId),
)
const payees = computed(() =>
  type.value === 'supplier-payment'
    ? suppliers.value
        .filter((s) => !s.accountingUnitId || s.accountingUnitId === unitId.value)
        .map((s) => ({ id: s.id, name: s.name, code: s.accountNumber }))
    : type.value === 'employee-payment'
      ? employees.value.map(e => ({ id: e.id, name: e.name, code: e.employeeIdentifier }))
      : customers.value.filter(c => !c.accountingUnitId || c.accountingUnitId === unitId.value).map(c => ({ id: c.id, name: c.name, code: c.accountNumber })),
)
// Reuse the journal entry picker; lookup pagination, scope and posting IDs are unchanged.
const payeePicker = computed(() => type.value === 'employee-payment'
  ? { kind: 'employees' as const, group: 'Employees' }
  : type.value === 'customer-receipt'
    ? { kind: 'customers' as const, group: 'Customers' }
    : { kind: 'suppliers' as const, group: 'Suppliers' })
const payeeChoices = computed(() => payees.value.map(payee => ({
  id: payee.id, label: `${payee.name} · ${payee.code}`, type: payeePicker.value.group,
})))
const bankGlChoices = computed(() => bankOptions.value.map(account => ({
  id: account.id, label: `${account.accountNumber} — ${account.name}`, type: 'GL accounts',
})))
const withholdingGlChoices = computed(() => activeAccounts.value.map(account => ({
  id: account.id, label: `${account.accountNumber} — ${account.name}`, type: 'GL accounts',
})))
const allocationGlChoices = computed(() => lineAccounts.value.map(account => ({
  id: account.id, label: `${account.accountNumber} — ${account.name}`, type: 'GL accounts',
})))
const currentUserId = computed(() => voucherUser.value?.id || voucherUser.value?.userId || voucherUser.value?.accountId || '')
const allowedOrganizationalUnits = computed(() => {
  return ledgerOrganizationalUnits.value.filter((center: any) =>
    isCostCenterAllowed(center, currentUserId.value)
  )
})
const organizationChoices = computed(() => allowedOrganizationalUnits.value.map(center => ({
  id: center.id, label: center.path, type: 'Organizational units',
})))
const editing = computed(() => Boolean(editingId.value))
const voucherScopeError = computed(() => {
  const voucher = existingVoucher.value
  if (!editing.value || !voucher || !unitId.value) return ''
  if (!voucher.accountingUnitId)
    return 'This voucher has no readable accounting-unit scope. Reload it from its voucher register before editing.'
  return voucher.accountingUnitId === unitId.value
    ? ''
    : 'This voucher belongs to a different accounting unit. Select that business in the global switcher to edit it.'
})
const voucherPickersDisabled = computed(() => accountsPending.value || saving.value || voucherPending.value || !!accountError.value || !!voucherLoadError.value || !!voucherScopeError.value || (editing.value && existingVoucher.value?.status !== 'Draft'))
const isReceipt = computed(() => type.value === 'customer-receipt')
const ratePending = ref(false),
  rateMessage = ref('')
let quoteGeneration = 0,
  hydrating = false
function bankName(id: string) {
  const bank = banks.value.find((b) => b.id === id)
  return bank ? `${bank.bankName} · ${bank.accountNumber}` : ''
}
function onBankAccountChange() {
  const account = bankOptions.value.find(
    (a) => a.id === form.bankGlAccountId,
  )
  form.bankGlAccountName = account
    ? `${account.accountNumber} — ${account.name}`
    : ''
  const linked = matchingBanks.value
  const bank =
    linked.length === 1
      ? linked[0]
      : linked.find((b) => b.id === form.bankAccountId)
  form.bankAccountId = bank?.id || ''
  form.bankAccountName = bank ? bankName(bank.id) : ''
}
async function refreshRate() {
  const current = ++quoteGeneration,
    from = form.currencyCode,
    to = baseCurrency.value
  rateMessage.value = ''
  ratePending.value = false
  if (!from || !to) {
    form.exchangeRate = ''
    return
  }
  if (from === to) {
    form.exchangeRate = '1.0000000000'
    return
  }
  form.exchangeRate = ''
  ratePending.value = true
  try {
    const q = await request<{ rate: string; date: string; source: string }>(
      '/api/ledger/vouchers/exchange-rate',
      { query: { from, to } },
    )
    if (
      current !== quoteGeneration ||
      from !== form.currencyCode ||
      to !== baseCurrency.value
    )
      return
    const quoteRate = parseLedgerRate(q.rate)
    if (quoteRate === null || quoteRate <= 0n) throw new Error('Invalid quote')
    if (!form.exchangeRate) {
      form.exchangeRate = q.rate
      //rateMessage.value = `Indicative daily rate · ${q.date} · ${q.source}. Verify for the payment date.`
    }
  } catch {
    if (current === quoteGeneration)
      rateMessage.value =
        'Rate unavailable. Enter a verified exchange rate manually; no fallback rate has been assumed.'
  } finally {
    if (current === quoteGeneration) ratePending.value = false
  }
}
function onManualRateChange(event: Event) {
  const input = event.target as HTMLInputElement
  const value = voucherRateInput(input.value)
  if (value === null) { input.value = exchangeRateInput.value; return }
  form.exchangeRate = value
  exchangeRateInput.value = value
  input.value = value
  quoteGeneration++
  ratePending.value = false
  rateMessage.value = 'Manual exchange rate. Verify for the payment date.'
}
function onPayeeChange() {
  if (type.value === 'customer-receipt') {
    const customer = customers.value.find(c => c.id === form.payeeId && (!c.accountingUnitId || c.accountingUnitId === unitId.value))
    if (customer) {
      for (const line of lines.value) line.accountId = customer.receivableAccountId
      if (ledgerCurrencyOptions.value.some(c => c.code === customer.currencyCode)) {
        form.currencyCode = customer.currencyCode
        onCurrencyChange()
      }
    }
    return
  }
  if (type.value !== 'supplier-payment') return
  const supplier = suppliers.value.find(
    (s) =>
      s.id === form.payeeId &&
      (!s.accountingUnitId || s.accountingUnitId === unitId.value),
  )
  if (!supplier) return
  if (
    lines.value.length === 1 &&
    !lines.value[0]!.accountId &&
    activeAccounts.value.some((a) => a.id === supplier.creditAccountId)
  )
    lines.value[0]!.accountId = supplier.creditAccountId
  if (
    ledgerCurrencyOptions.value.some((c) => c.code === supplier.currencyCode)
  ) {
    form.currencyCode = supplier.currencyCode
    onCurrencyChange()
  }
}
watch([chartAccounts, banks, accountsPending], () => {
  // Catalogs are cleared while loading. Do not discard a draft's linked bank
  // before all links arrive, especially when several share the selected GL.
  if (accountsPending.value || accountError.value) return
  if (form.bankGlAccountId) onBankAccountChange()
  const supplier = suppliers.value.find(
    (s) =>
      s.id === form.payeeId &&
      (!s.accountingUnitId || s.accountingUnitId === unitId.value),
  )
  if (
    type.value === 'supplier-payment' &&
    supplier &&
    lines.value.length === 1 &&
    !lines.value[0]!.accountId &&
    activeAccounts.value.some((a) => a.id === supplier.creditAccountId)
  )
    lines.value[0]!.accountId = supplier.creditAccountId
})
function onCurrencyChange() {
  form.multiCurrency = form.currencyCode !== baseCurrency.value
  if (!form.multiCurrency)
    for (const line of lines.value) line.foreignAmount = ''
  void refreshRate()
}
function onMultiCurrencyChange() {
  if (!form.multiCurrency) {
    form.currencyCode = baseCurrency.value
    onCurrencyChange()
  } else if (form.currencyCode === baseCurrency.value) {
    form.currencyCode = ''
    form.exchangeRate = ''
    rateMessage.value = 'Choose a foreign currency.'
  }
}
watch(baseCurrency, (code) => {
  if (!editing.value && code) {
    form.currencyCode = code
    onCurrencyChange()
  }
})
function onUnitChange() {
  quoteGeneration++
  form.payeeId = ''
  form.bankAccountId = ''
  form.bankAccountName = ''
  form.bankGlAccountId = ''
  form.bankGlAccountName = ''
  form.currencyCode = baseCurrency.value
  form.exchangeRate = '1.0000000000'
  lines.value = [makeLine()]
  retentions.value = []
  taxes.incomeWithholding.accountId = null
  taxes.vatWithholding.accountId = null
  resetWithholdingTaxType()
  rateMessage.value = ''
  ratePending.value = false
}
watch(
  unitId,
  (value, previous) => {
    if (value === previous || hydrating) return
    const voucher = existingVoucher.value
    // Returning to the draft's own business restores its form. Switching to a
    // different business clears dependent selections and blocks cross-unit saves.
    // Also handle the initial empty-to-restored transition: a deep-linked draft
    // must not remain editable under a different global business.
    if (editing.value && voucher) {
      if (voucher.accountingUnitId === value) hydrate(voucher)
      else onUnitChange()
    } else if (previous) onUnitChange()
  },
  { flush: 'sync' },
)
const { user: voucherUser } = useBusinessDeskAuth()
watch(
  () => `${voucherUser.value?.accountId}:${voucherUser.value?.username}`,
  () => {
    onUnitChange()
    Object.assign(taxes, defaultVoucherTaxes())
    resetWithholdingTaxType()
    form.description = ''
    existingVoucher.value = null
    saveError.value = ''
  },
)
onUnmounted(() => {
  quoteGeneration++
})

function addLine() {
  const line = makeLine()
  if (isReceipt.value) {
    line.accountId = customers.value.find(c => c.id === form.payeeId && (!c.accountingUnitId || c.accountingUnitId === unitId.value))?.receivableAccountId || ''
    line.organizationUnitId = lines.value[0]?.organizationUnitId || ''
  }
  lines.value.push(line)
}

function removeLine(index: number) {
  if (lines.value.length > 1) lines.value.splice(index, 1)
}

function addRetention() {
  retentions.value.push(makeRetention())
}

function removeRetention(index: number) {
  retentions.value.splice(index, 1)
}

function localAmountUnits(line: VoucherDraftLine): bigint | null {
  if (!form.multiCurrency) {
    const n = parseLedgerAmount(line.localAmount)
    return n === null ? null : voucherRound(n) * 10000n
  }
  const foreignUnits = parseLedgerAmount(line.foreignAmount)
  const rateUnits = parseLedgerRate(form.exchangeRate)
  if (foreignUnits === null || rateUnits === null) return null
  return voucherRound(convertLedgerAmount(foreignUnits, rateUnits)) * 10000n
}

function localAmountText(line: VoucherDraftLine): string {
  const units = localAmountUnits(line)
  return units === null ? '' : formatLedgerAmount(units)
}

const grossUnits = computed(() =>
  lines.value.reduce(
    (sum, line) => sum + (localAmountUnits(line) ?? BigInt(0)),
    BigInt(0),
  ),
)
const grossAmount = computed(() => formatLedgerAmount(grossUnits.value))

function retentionAmountUnits(retention: VoucherDraftRetention): bigint | null {
  const valueUnits = parseLedgerAmount(retention.value)
  if (valueUnits === null) return null
  if (!retention.isPercentage) return voucherRound(valueUnits) * 10000n
  // The tax-only calculation is net of statutory withholding and excludes all
  // retentions, so multiple percentages share one stable, non-compounding basis.
  const basis = taxPreview.value.value?.net
  const basisUnits = basis == null ? null : parseLedgerAmount(basis)
  return basisUnits === null ? null : voucherRound(basisUnits * valueUnits, 1000000000000n) * 10000n
}

function retentionAmountText(retention: VoucherDraftRetention): string {
  const units = retentionAmountUnits(retention)
  return units === null ? '' : formatLedgerAmount(units)
}

const retentionTotalUnits = computed(() =>
  applicableRetentions.value.reduce(
    (sum, retention) => sum + (retentionAmountUnits(retention) ?? BigInt(0)),
    BigInt(0),
  ),
)
const retentionTotal = computed(() =>
  formatLedgerAmount(retentionTotalUnits.value),
)
const netAmount = computed(() => calculation.value.value?.net ?? '0.000000')

const descriptionSuggestion = computed(() =>
  voucherDescription({
    type: typeInfo.value.shortLabel,
    payee: payees.value.find((p) => p.id === form.payeeId)?.name,
    mode: form.mode,
    date: isReceipt.value ? form.receiptDate : form.paymentDate,
    currency: form.currencyCode,
    amount: form.multiCurrency
      ? formatLedgerAmount(
          lines.value.reduce(
            (sum, l) => sum + (parseLedgerAmount(l.foreignAmount, true) ?? 0n),
            0n,
          ),
        )
      : grossAmount.value,
    invoices: lines.value.map((l) => l.invoiceNumber),
    references: lines.value.map((l) => l.referenceNumber),
  }),
)
let lastGenerated = ''
watch(
  descriptionSuggestion,
  (value) => {
    if (
      !editing.value &&
      (!form.description || form.description === lastGenerated)
    ) {
      form.description = value
      lastGenerated = value
    }
  },
  { immediate: true },
)
function useSuggestedDescription() {
  form.description = descriptionSuggestion.value
  lastGenerated = form.description
}

const journalPreview = computed(() => {
  const rows: Array<{
    account: string
    description: string
    debit: string
    credit: string
  }> = []
  if (isReceipt.value) {
    rows.push({
      account: form.bankGlAccountName,
      description: 'Receipt to bank / cash',
      debit: grossAmount.value,
      credit: '0.000000',
    })
    const account = activeAccounts.value.find(a => a.id === lines.value[0]?.accountId)
    rows.push({
      account: account ? `${account.accountNumber} — ${account.name}` : 'Select customer receivable account',
      description: 'Customer receivable settlement',
      debit: '0.000000',
      credit: grossAmount.value,
    })
  } else {
    for (const line of lines.value) {
      const account = activeAccounts.value.find(
        (item) => item.id === line.accountId,
      )
      rows.push({
        account: account
          ? `${account.accountNumber} — ${account.name}`
          : 'Select an expense / offset account',
        description:
          line.description || line.referenceNumber || 'Payment allocation',
        debit: localAmountText(line) || '0.000000',
        credit: '0.000000',
      })
    }
    rows.push({
      account: form.bankGlAccountName,
      description: 'Net payment from bank / cash',
      debit: '0.000000',
      credit: netAmount.value,
    })
    for (const key of ['incomeWithholding', 'vatWithholding'] as const) {
      const amount = calculation.value.value?.[key] || '0.000000'
      if (amount === '0.000000') continue
      const account = activeAccounts.value.find(
        (a) => a.id === taxes[key].accountId,
      )
      rows.push({
        account: account
          ? `${account.accountNumber} — ${account.name}`
          : `Select ${taxLabels[key]} credit account`,
        description: `${taxLabels[key]} · ${taxes[key].rate}%`,
        debit: '0.000000',
        credit: amount,
      })
    }
    for (const retention of applicableRetentions.value) {
      const account = activeAccounts.value.find(
        (item) => item.id === retention.accountId,
      )
      rows.push({
        account: account
          ? `${account.accountNumber} — ${account.name}`
          : 'Select a retention liability account',
        description: retention.description || 'Retention',
        debit: '0.000000',
        credit: retentionAmountText(retention) || '0.000000',
      })
    }
  }
  return rows
})

const debitPreviewUnits = computed(() =>
  journalPreview.value.reduce(
    (sum, line) => sum + (parseLedgerAmount(line.debit, true) ?? BigInt(0)),
    BigInt(0),
  ),
)
const creditPreviewUnits = computed(() =>
  journalPreview.value.reduce(
    (sum, line) => sum + (parseLedgerAmount(line.credit, true) ?? BigInt(0)),
    BigInt(0),
  ),
)
const journalBalanced = computed(
  () =>
    debitPreviewUnits.value === creditPreviewUnits.value &&
    grossUnits.value > BigInt(0),
)

function isValidDate(value: string) {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) return false
  const date = new Date(`${value}T00:00:00Z`)
  return (
    !Number.isNaN(date.getTime()) && date.toISOString().slice(0, 10) === value
  )
}

const validationErrors = computed(() => {
  const errors: string[] = []
  if (!unitId.value) errors.push('Select an active accounting unit in the global switcher.')
  if (voucherScopeError.value) errors.push(voucherScopeError.value)
  const activeUnit = units.value.find((u) => u.id === unitId.value)
  if (unitId.value && (!activeUnit || !isBusinessAllowed(activeUnit, currentUserId.value)))
    errors.push('You do not have permission to post to this business.')
  if (!['supplier-payment', 'employee-payment', 'customer-receipt'].includes(type.value))
    errors.push(
      'Unsupported voucher type.',
    )
  if (isReceipt.value && lines.value.some(l => l.accountId !== customers.value.find(c => c.id === form.payeeId && (!c.accountingUnitId || c.accountingUnitId === unitId.value))?.receivableAccountId))
    errors.push("All receipt rows must use the customer's receivable G/L.")
  if (isReceipt.value && lines.value.some(l => l.organizationUnitId !== lines.value[0]?.organizationUnitId))
    errors.push('Receipt rows must share an organizational unit because the receipt posts one bank debit and one receivable credit.')
  if (calculation.value.error) errors.push(calculation.value.error)
  if (periodError.value) errors.push(periodError.value)
  if (
    !periods.value.some(
      (p) =>
        p.id === periodId.value &&
        p.status === 'open' &&
        form.entryDate >= p.periodStartDate &&
        form.entryDate <= p.periodEndDate,
    )
  )
    errors.push('Select an open posting period containing the entry date.')
  for (const key of ['incomeWithholding', 'vatWithholding'] as const)
    if (
      !isReceipt.value && taxes[key].enabled &&
      !activeAccounts.value.some((a) => a.id === taxes[key].accountId)
    )
      errors.push(`Select a ${taxLabels[key]} credit account.`)
  if (
    !isReceipt.value &&
    withholdingTaxTypeChoice.value === otherWithholdingTaxType &&
    !withholdingTaxTypeOther.value.trim()
  )
    errors.push('Specify the withholding tax type when Other (Specify) is selected.')
  if (!payees.value.some((p) => p.id === form.payeeId))
    errors.push(`Choose a ${typeInfo.value.payeeLabel.toLowerCase()}.`)
  if (!isValidDate(form.entryDate)) errors.push('Enter a valid entry date.')
  if (
    !isValidDate(
      isReceipt.value ? (form.receiptDate ?? '') : (form.paymentDate ?? ''),
    )
  )
    errors.push(
      `Enter a valid ${isReceipt.value ? 'receipt' : 'payment'} date.`,
    )
  if (!bankOptions.value.some((a) => a.id === form.bankGlAccountId))
    errors.push('Choose an active G/L account with an active linked bank account in this accounting unit.')
  if (!matchingBanks.value.some((b) => b.id === form.bankAccountId))
    errors.push(
      'Choose an active linked bank/cash record, or configure one in Bank Accounts before saving.',
    )
  if (!form.mode) errors.push('Choose a payment or receipt method.')
  if (form.mode === 'Cheque' && !form.chequeNumber.trim())
    errors.push('Enter the cheque number.')
  if (
    !form.description.trim() ||
    new TextEncoder().encode(form.description).length > 200
  )
    errors.push(
      'Voucher description is required and must be at most 200 bytes.',
    )
  if (
    !ledgerCurrencyOptions.value.some(
      (currency) => currency.code === form.currencyCode,
    )
  )
    errors.push('Choose a supported currency.')
  const rate = parseLedgerRate(form.exchangeRate)
  if (rate === null || rate <= BigInt(0))
    errors.push(
      'Exchange rate must be a positive decimal with at most 10 decimal places.',
    )
  if (form.currencyCode !== baseCurrency.value && !form.multiCurrency)
    errors.push('Enable multi-currency for foreign-currency vouchers.')
  if (
    form.currencyCode === baseCurrency.value &&
    rate !== null &&
    rate !== BigInt(10000000000)
  )
    errors.push(`${baseCurrency.value} vouchers use an exchange rate of 1.`)
  if (lines.value.length === 0) errors.push('Add at least one voucher line.')
  lines.value.forEach((line, index) => {
    if (!lineAccounts.value.some((a) => a.id === line.accountId))
      errors.push(`Line ${index + 1}: choose a G/L account.`)
    const amount = localAmountUnits(line)
    if (amount === null || amount <= BigInt(0))
      errors.push(
        `Line ${index + 1}: enter a positive ${form.multiCurrency ? 'foreign' : 'local'} amount.`,
      )
    if (
      line.invoiceNumber.length > 80 ||
      line.referenceNumber.length > 40 ||
      line.description.length > 300
    )
      errors.push(
        `Line ${index + 1}: invoice, reference, or description is too long.`,
      )
    if (line.organizationUnitId) {
      const unit = ledgerOrganizationalUnits.value.find(
        (u: any) => u.id === line.organizationUnitId,
      )
      if (!unit) {
        errors.push(`Line ${index + 1}: select a valid organizational unit.`)
      } else if (!isCostCenterAllowed(unit, currentUserId.value)) {
        errors.push(`Line ${index + 1}: You do not have permission to post to organizational unit "${unit.name}".`)
      }
    }
  })
  if (supportsRetentions.value) {
    applicableRetentions.value.forEach((retention, index) => {
      if (!activeAccounts.value.some((a) => a.id === retention.accountId))
        errors.push(`Retention ${index + 1}: choose a credit G/L account.`)
      if (!retention.description.trim())
        errors.push(`Retention ${index + 1}: enter a description.`)
      const value = parseLedgerAmount(retention.value)
      if (value === null || value <= BigInt(0))
        errors.push(
          `Retention ${index + 1}: enter a positive amount or percentage.`,
        )
      if (retention.isPercentage && value !== null && value > BigInt(100000000))
        errors.push(`Retention ${index + 1}: percentage cannot exceed 100%.`)
      const calculated = retentionAmountUnits(retention)
      if (calculated === null || calculated <= BigInt(0))
        errors.push(
          `Retention ${index + 1}: calculated amount must be greater than zero.`,
        )
    })
    if (retentionTotalUnits.value > grossUnits.value)
      errors.push('Total retentions cannot exceed the voucher amount.')
  }
  if (grossUnits.value <= BigInt(0))
    errors.push('Voucher total must be greater than zero.')
  if (!journalBalanced.value)
    errors.push(
      'The proposed journal entry must balance before this voucher can be saved.',
    )
  return [...new Set(errors)]
})
const canSave = computed(
  () =>
    validationErrors.value.length === 0 &&
    !saving.value &&
    !savedVoucher.value &&
    !accountsPending.value &&
    !voucherPending.value &&
    !ratePending.value &&
    !voucherLoadError.value &&
    !accountError.value &&
    (!editing.value || existingVoucher.value?.status === 'Draft'),
)

function hydrate(voucher: LedgerVoucher) {
  if (voucher.type !== type.value) {
    saveError.value = 'This draft belongs to a different voucher workflow.'
    return
  }
  // A deep link never changes the workspace selection. If the restored global
  // business differs from the draft, clear dependent values and leave the draft
  // read-only until the user explicitly selects its business.
  if (editing.value && unitId.value && voucher.accountingUnitId !== unitId.value) {
    onUnitChange()
    return
  }
  hydrating = true
  // Editing never changes the workspace selection. A deep link to another
  // business is flagged by voucherScopeError instead of silently changing scope.
  hydrating = false
  form.type = voucher.type
  form.payeeId = voucher.payeeId
  form.entryDate = voucher.entryDate
  form.paymentDate = voucher.paymentDate ?? voucher.entryDate
  form.receiptDate = voucher.receiptDate ?? voucher.entryDate
  form.bankAccountId = voucher.bankAccountId
  form.bankAccountName = voucher.bankAccountName
  form.bankGlAccountId = voucher.bankGlAccountId
  form.bankGlAccountName = voucher.bankGlAccountName
  form.mode = voucher.mode
  form.currencyCode = voucher.currencyCode
  form.exchangeRate = voucher.exchangeRate
  form.multiCurrency = voucher.multiCurrency
  form.taxType = voucher.taxType || ''
  // Never infer this separate classification from legacy free-text taxType.
  // In particular, Professional services remains untouched in taxType.
  restoreWithholdingTaxType(voucher.withholdingTaxType)
  form.chequeNumber = voucher.chequeNumber
  form.description = voucher.description
  Object.assign(taxes, voucher.type === 'customer-receipt' ? defaultVoucherTaxes() : voucher.taxes || defaultVoucherTaxes())
  periodId.value = voucher.periodId || ''
  lines.value = voucher.lines.map((line) => ({
    key: line.id || crypto.randomUUID(),
    invoiceNumber: line.invoiceNumber,
    referenceNumber: line.referenceNumber,
    accountId: line.accountId,
    description: line.description,
    organizationUnitId: line.organizationUnitId || '',
    localAmount: line.localAmount,
    foreignAmount: line.foreignAmount === '0.000000' ? '' : line.foreignAmount,
    ...(voucher.type === 'employee-payment'
      ? employeeLineFlags(line)
      : { isWithhold: voucher.type === 'customer-receipt' ? false : line.isWithhold, isImprest: false }),
  }))
  retentions.value = (voucher.type === 'supplier-payment' ? voucher.retentions : []).map((retention) => ({
    key: retention.id || crypto.randomUUID(),
    accountId: retention.accountId,
    description: retention.description,
    value: retention.value,
    isPercentage: retention.isPercentage,
  }))
}

watch(
  existingVoucher,
  (voucher) => {
    if (voucher) hydrate(voucher)
  },
  { immediate: true },
)
watch(type, (newType) => {
  if (!editing.value) {
    form.type = newType
    form.payeeId = ''
    if (newType === 'employee-payment') {
      retentions.value = []
      Object.assign(taxes, defaultVoucherTaxes())
    }
    resetWithholdingTaxType()
  }
})

function buildInput(scope = unitId.value): CreateLedgerVoucherInput {
  return {
    type: type.value,
    ...(editing.value
      ? { version: existingVoucher.value?.version }
      : { requestId: requestId.value }),
    periodId: periodId.value,
    ...(editing.value && existingVoucher.value?.sourceVoucherId
      ? { sourceVoucherId: existingVoucher.value.sourceVoucherId }
      : {}),
    ...(type.value === 'employee-payment'
      ? { taxType: form.taxType || '' }
      : editing.value && existingVoucher.value?.taxType
        ? { taxType: existingVoucher.value.taxType }
        : {}),
    ...(!isReceipt.value
      ? { withholdingTaxType: (form.withholdingTaxType || '').trim() }
      : {}),
    taxes: isReceipt.value ? defaultVoucherTaxes() : structuredClone(toRaw(taxes)),
    accountingUnitId: scope,
    payeeId: form.payeeId,
    entryDate: form.entryDate,
    ...(isReceipt.value
      ? { receiptDate: form.receiptDate }
      : { paymentDate: form.paymentDate }),
    bankAccountId: form.bankAccountId,
    bankAccountName: bankName(form.bankAccountId) || form.bankAccountName,
    bankGlAccountId: form.bankGlAccountId,
    bankGlAccountName: form.bankGlAccountName,
    mode: form.mode,
    currencyCode: form.currencyCode,
    exchangeRate: form.exchangeRate,
    multiCurrency: form.multiCurrency,
    chequeNumber: form.chequeNumber.trim(),
    description: form.description.trim(),
    lines: lines.value.map((line) => ({
      invoiceNumber: line.invoiceNumber.trim(),
      referenceNumber: line.referenceNumber.trim(),
      accountId: line.accountId,
      description: line.description.trim(),
      organizationUnitId: line.organizationUnitId || '',
      localAmount: form.multiCurrency
        ? localAmountText(line) || '0'
        : line.localAmount || '0',
      foreignAmount: form.multiCurrency ? line.foreignAmount || '0' : '0',
      isWithhold: isReceipt.value ? false : line.isWithhold,
      ...(type.value === 'employee-payment' ? { isImprest: line.isImprest } : {}),
    })),
    retentions: !supportsRetentions.value
      ? []
      : retentions.value.map((retention) => ({
          accountId: retention.accountId,
          description: retention.description.trim(),
          value: retention.value,
          isPercentage: retention.isPercentage,
        })),
  }
}

async function saveDraft(preview: boolean) {
  saveError.value = ''
  showSaveMenu.value = false
  if (!canSave.value || saving.value || previewVoucher.value) return
  const scope = unitId.value
  if (!scope || voucherScopeError.value) return
  const input = buildInput(scope)
  saving.value = true
  try {
    const saved = editing.value
      ? await voucherApi.update(editingId.value, input)
      : await voucherApi.create(input)
    savedVoucher.value = saved
    if (preview) previewVoucher.value = saved
    else await navigateTo(voucherRegisterLocation())
  } catch (e: unknown) {
    const fetchError = e as {
      statusMessage?: string
      data?: { statusMessage?: string }
    }
    saveError.value = savedVoucher.value ? 'The voucher was saved, but the register could not be opened. Use the link below to return to vouchers.' :
      fetchError.data?.statusMessage ||
      fetchError.statusMessage ||
      'The voucher draft could not be saved.'
  } finally {
    saving.value = false
  }
}

const showDeleteConfirmation = ref(false)
const deleting = ref(false)
const deleteError = ref('')

async function deleteDraft() {
  if (!editing.value || !existingVoucher.value || existingVoucher.value.version === undefined || deleting.value || !unitId.value || voucherScopeError.value) return
  const scope = unitId.value
  deleting.value = true
  deleteError.value = ''
  try {
    await voucherApi.remove(editingId.value, existingVoucher.value.version, scope)
    showDeleteConfirmation.value = false
    await navigateTo(voucherRegisterLocation())
  } catch (e: unknown) {
    const fetchError = e as {
      statusMessage?: string
      data?: { statusMessage?: string }
    }
    deleteError.value =
      fetchError.data?.statusMessage ||
      fetchError.statusMessage ||
      'The voucher draft could not be deleted.'
  } finally {
    deleting.value = false
  }
}
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <NuxtLink to="/ledger/vouchers" class="inline-flex items-center gap-2 text-xs font-semibold text-slate-500 transition hover:text-brand-700 dark:text-slate-400 dark:hover:text-brand-300"><ArrowLeft :size="15" /> Back to vouchers</NuxtLink>

    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">General Ledger <span class="mx-1 text-slate-300">/</span> Vouchers <span class="mx-1 text-slate-300">/</span> {{ editing ? 'Edit draft' : 'New' }}</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">{{ editing ? `Edit ${typeInfo.shortLabel.toLowerCase()}` : typeInfo.label }}</h1>
        <p class="mt-1.5 text-sm text-slate-500 dark:text-slate-400">{{ typeInfo.description }}</p>
      </div>
    </section>

    <div v-if="accountError" class="flex items-center justify-between rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200"><span>Voucher configuration could not be loaded: {{ accountError }}</span><button type="button" class="font-semibold underline" @click="refreshAccounts()">Retry</button></div>
    <div v-if="voucherLoadError" class="rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ voucherLoadErrorMessage }}</div>
    <div v-if="voucherScopeError" class="rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-xs text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200">{{ voucherScopeError }}</div>
    <div v-if="editing && existingVoucher && existingVoucher.status !== 'Draft'" class="rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-xs text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200">Only draft vouchers can be edited. This voucher is {{ existingVoucher.status.toLowerCase() }}.</div>

    <fieldset :disabled="!!voucherScopeError || !!voucherLoadError || !unitId" class="min-w-0 space-y-6">
    <section class="rounded-xl border border-slate-200/80 bg-white p-5 dark:border-slate-800 dark:bg-[#15201e] sm:p-6">
      <div class="flex flex-col justify-between gap-2 sm:flex-row sm:items-start"><div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Voucher header</h2><p class="mt-1 text-[11px] text-slate-500">Voucher and batch numbers are assigned when the draft is first saved.</p></div><span class="inline-flex w-fit rounded-full bg-slate-100 px-2.5 py-1 text-[10px] font-medium text-slate-500 dark:bg-slate-800 dark:text-slate-300">{{ typeInfo.prefix }} · General Ledger</span></div>
      <p v-if="accountsPending" role="status" class="mt-3 text-xs text-slate-500">Loading live voucher configuration…</p>
      <p v-else-if="!accountError && !bankOptions.length" role="status" class="mt-3 text-xs text-amber-700 dark:text-amber-300">No active bank-linked G/L accounts are available in this accounting unit. Configure a link in <NuxtLink to="/ledger/bank-accounts" class="font-semibold underline">Bank Accounts</NuxtLink> before saving.</p>
      <div class="mt-4 grid gap-4 sm:grid-cols-2 lg:grid-cols-4">
        <AccountControlPicker show-label :kind="payeePicker.kind" :label="`${typeInfo.payeeLabel} *`" :model-value="form.payeeId" :options="payeeChoices" :disabled="voucherPickersDisabled" @update:model-value="value => { form.payeeId = value; onPayeeChange() }" />
        <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Entry date <span class="text-rose-500">*</span></span><input v-model="form.entryDate" type="date" required class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></label>
        <AccountControlPicker show-label kind="accounts" label="Bank / cash G/L *" :model-value="form.bankGlAccountId" :options="bankGlChoices" :disabled="voucherPickersDisabled" @update:model-value="value => { form.bankGlAccountId = value; onBankAccountChange() }" />
        <label v-if="matchingBanks.length>1" class="block text-xs font-semibold">Linked bank account<select v-model="form.bankAccountId" aria-label="Linked bank account" required class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 dark:border-slate-700" @change="form.bankAccountName=bankName(form.bankAccountId)"><option value="">Select linked bank account</option><option v-for="bank in matchingBanks" :key="bank.id" :value="bank.id">{{bank.bankName}} · {{bank.accountNumber}}</option></select></label>
        <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Transaction currency <span class="text-rose-500">*</span></span><select v-model="form.currencyCode" aria-label="Transaction currency" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" @change="onCurrencyChange"><option value="" disabled>Select currency</option><option v-for="currency in ledgerCurrencyOptions" :key="currency.code" :value="currency.code">{{ currency.code }} · {{ currency.name }}</option></select></label>
        <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">{{ isReceipt ? 'Receipt date' : 'Payment date' }} <span class="text-rose-500">*</span></span><input v-if="isReceipt" v-model="form.receiptDate" type="date" required class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /><input v-else v-model="form.paymentDate" type="date" required class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></label>
        <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Mode of {{ isReceipt ? 'receipt' : 'payment' }} <span class="text-rose-500">*</span></span><select v-model="form.mode" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"><option value="Cash">Cash</option><option value="Cheque">Cheque</option><option value="Bank transfer">Bank transfer</option><option value="Mobile money">Mobile money</option></select></label>
        <label v-if="form.mode === 'Cheque'" class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Cheque number <span class="text-rose-500">*</span></span><input v-model="form.chequeNumber" maxlength="80" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Enter cheque number" /></label>
        <label class="block lg:col-span-2"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Voucher description</span><input v-model="form.description" aria-label="Voucher description" maxlength="300" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Purpose or summary of this transaction" /><button type="button" class="mt-2 text-xs font-semibold text-brand-700" @click="useSuggestedDescription">Use suggested description</button></label>
      </div>
      <div class="mt-4 flex flex-col gap-4 rounded-lg border border-slate-100 bg-slate-50/70 p-4 sm:flex-row sm:items-end sm:justify-between dark:border-slate-800 dark:bg-slate-900/40">
        <label class="flex items-start gap-2.5"><input v-model="form.multiCurrency" type="checkbox" class="mt-0.5 rounded border-slate-300 text-brand-700 focus:ring-brand-500" @change="onMultiCurrencyChange" /><span><span class="block text-xs font-semibold text-slate-700 dark:text-slate-200">Multi-currency voucher</span><span class="mt-1 block text-[10px] text-slate-500">Foreign amounts are converted to {{ baseCurrency }} using the entered rate.</span></span></label>
        <label class="block w-full sm:max-w-[260px]"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Exchange rate · {{ form.currencyCode }} to {{ baseCurrency }}</span><input :value="exchangeRateInput" @input="onManualRateChange" @blur="finishRateEntry" aria-label="Exchange rate" type="text" inputmode="decimal" :disabled="!form.multiCurrency" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-right text-xs tabular-nums outline-none focus:border-brand-500 disabled:bg-slate-100 disabled:text-slate-400 dark:border-slate-700 dark:bg-slate-900 dark:disabled:bg-slate-800" placeholder="1.0000" /></label>
      </div>
       
    </section>

    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800"><div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Voucher lines</h2><p class="mt-1 text-[11px] text-slate-500">{{ isReceipt ? 'Receipt rows share one customer receivable G/L and organization. Totals post as one bank debit and one receivable credit.' : 'Each line posts a debit to the selected G/L account.' }}</p></div><button type="button" class="inline-flex h-9 items-center justify-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="addLine"><Plus :size="14" /> Add line</button></div>
      <div class="overflow-x-auto"><table class="w-full min-w-[1380px] text-left"><thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50"><tr><th class="w-12 px-5 py-3">#</th><th class="w-[135px] px-3 py-3">Invoice no.</th><th class="w-[135px] px-3 py-3">Reference no.</th><th class="min-w-[220px] px-3 py-3">{{ typeInfo.accountDirection === 'debit' ? 'Debit' : 'Credit' }} G/L</th><th class="min-w-[190px] px-3 py-3">Description</th><th class="w-[145px] px-3 py-3 text-right">Local · {{ baseCurrency }}</th><th class="w-[145px] px-3 py-3 text-right">Foreign · {{ form.currencyCode }}</th><th class="min-w-[185px] px-3 py-3">Organizational unit</th><th v-if="type === 'employee-payment'" class="w-[100px] px-3 py-3 text-center">Imprest ?</th><th v-if="!isReceipt" class="w-[100px] px-3 py-3 text-center">Withhold?</th><th class="w-12 px-3 py-3" /></tr></thead><tbody class="divide-y divide-slate-100 dark:divide-slate-800"><tr v-for="(line, index) in lines" :key="line.key"><td class="px-5 py-3 text-xs font-medium text-slate-400">{{ String(index + 1).padStart(2, '0') }}</td><td class="px-3 py-2.5"><input v-model="line.invoiceNumber" maxlength="80" class="h-9 w-full rounded-md border border-slate-200 px-2 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Invoice" /></td><td class="px-3 py-2.5"><input v-model="line.referenceNumber" maxlength="40" class="h-9 w-full rounded-md border border-slate-200 px-2 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Reference" /></td><td class="px-3 py-2.5"><AccountControlPicker v-model="line.accountId" kind="accounts" :label="`${isReceipt ? 'Credit' : 'Debit'} GL line ${index + 1}`" :options="allocationGlChoices" :disabled="voucherPickersDisabled" portal /></td><td class="px-3 py-2.5"><input v-model="line.description" maxlength="300" class="h-9 w-full rounded-md border border-slate-200 px-2.5 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Line details" /></td><td class="px-3 py-2.5"><input v-if="!form.multiCurrency" v-model="line.localAmount" inputmode="decimal" class="h-9 w-full rounded-md border border-slate-200 px-2.5 text-right text-xs tabular-nums outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="0.00" /><input v-else :value="localAmountText(line)" readonly class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2.5 text-right text-xs tabular-nums text-slate-600 dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-300" placeholder="Converted" /></td><td class="px-3 py-2.5"><input v-if="form.multiCurrency" v-model="line.foreignAmount" inputmode="decimal" class="h-9 w-full rounded-md border border-slate-200 px-2.5 text-right text-xs tabular-nums outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="0.00" /><span v-else class="block text-right text-xs text-slate-300">—</span></td><td class="px-3 py-2.5"><AccountControlPicker v-model="line.organizationUnitId" kind="cost-centers" :label="`Organizational unit line ${index + 1}`" :options="organizationChoices" :disabled="voucherPickersDisabled" empty-label="No unit" portal /></td><td v-if="type === 'employee-payment'" class="px-3 py-2.5 text-center"><input v-model="line.isImprest" type="checkbox" class="rounded border-slate-300 text-brand-700 focus:ring-brand-500" :aria-label="`Imprest applies to line ${index + 1}`" /></td><td v-if="!isReceipt" class="px-3 py-2.5 text-center"><input v-model="line.isWithhold" @change="onLineWithholdChange(($event.target as HTMLInputElement).checked, line.key)" type="checkbox" class="rounded border-slate-300 text-brand-700 focus:ring-brand-500" :aria-label="`Withholding applies to line ${index + 1}`" /></td><td class="px-3 py-2.5"><button type="button" :disabled="lines.length <= 1" class="rounded-md p-2 text-slate-300 hover:bg-rose-50 hover:text-rose-600 disabled:cursor-not-allowed disabled:opacity-30 dark:hover:bg-rose-950/30" aria-label="Remove voucher line" @click="removeLine(index)"><Trash2 :size="14" /></button></td></tr><tr class="bg-slate-50/70 dark:bg-slate-900/50"><td colspan="5" class="px-5 py-3 text-right text-[10px] font-semibold uppercase tracking-wide text-slate-500">Voucher total</td><td class="px-3 py-3 text-right text-xs font-semibold tabular-nums text-slate-800 dark:text-slate-200">{{ formatVoucherAmount(grossAmount, baseCurrency) }}</td><td class="px-3 py-3 text-right text-xs text-slate-500">{{ form.multiCurrency ? formatVoucherAmount(formatLedgerAmount(lines.reduce((sum, line) => sum + (parseLedgerAmount(line.foreignAmount, true) ?? BigInt(0)), BigInt(0))), form.currencyCode) : '—' }}</td><td :colspan="isReceipt ? 2 : type === 'employee-payment' ? 4 : 3" /></tr></tbody></table></div>
    </section>

    <section class="rounded-xl border border-slate-200/80 bg-white p-5 dark:border-slate-800 dark:bg-[#15201e]">
      <label class="block text-xs font-medium">Posting period<select v-model="periodId" aria-label="Posting period" class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-xs dark:border-slate-700"><option value="">Select open period</option><option v-for="period in periods" :key="period.id" :value="period.id" :disabled="period.status !== 'open'">{{ period.period }} · {{ period.periodStartDate }} – {{ period.periodEndDate }} · {{ period.status }}</option></select></label>
    </section>

    <section v-if="type === 'supplier-payment' || type === 'employee-payment'" class="space-y-4 rounded-xl border border-slate-200/80 bg-white p-5 dark:border-slate-800 dark:bg-[#15201e]">
      <div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Taxes &amp; withholding</h2> </div>
      <div class="grid gap-3 md:grid-cols-2">
        <div v-for="key in taxKeys" :key="key" class="space-y-2 rounded-lg border border-slate-100 p-3 dark:border-slate-700">
          <label class="flex items-center gap-2 text-xs font-medium"><input type="checkbox" :checked="taxes[key].enabled" :aria-label="`Enable ${taxLabels[key]}`" @change="setTaxEnabled(key, ($event.target as HTMLInputElement).checked)" />{{ taxLabels[key] }}</label>
          <label class="flex items-center gap-2 text-xs text-slate-500">Rate %<input v-model="taxes[key].rate" @input="editedTaxRates.add(key)" :disabled="!taxes[key].enabled" :aria-label="`${taxLabels[key]} rate`" inputmode="decimal" class="h-9 w-32 rounded-md border border-slate-200 bg-transparent px-2 text-right text-xs dark:border-slate-700" /></label>
          <template v-if="key === 'incomeWithholding'">
            <label class="block text-xs font-medium">Withholding tax type<select v-model="withholdingTaxTypeChoice" aria-label="Withholding tax type" class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-xs dark:border-slate-700" @change="onWithholdingTaxTypeChange"><option value="">Select withholding tax type</option><option v-for="option in withholdingTaxTypeOptions" :key="option.value" :value="option.value">{{ option.label }}</option></select></label>
            <label v-if="withholdingTaxTypeChoice === otherWithholdingTaxType" class="block text-xs font-medium">Specify withholding tax type<input v-model="withholdingTaxTypeOther" aria-label="Specify withholding tax type" maxlength="40" class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-xs dark:border-slate-700" placeholder="Tax type / classification" @input="onWithholdingTaxTypeOtherInput" /></label>
          </template>
          <AccountControlPicker v-if="(key === 'incomeWithholding' || key === 'vatWithholding') && type === 'supplier-payment'" kind="accounts" :label="`${taxLabels[key]} credit account`" :model-value="taxes[key].accountId || ''" :options="withholdingGlChoices" :disabled="!taxes[key].enabled || voucherPickersDisabled" @update:model-value="value => { taxes[key].accountId = value || null }" />
          <select v-else-if="key === 'incomeWithholding' || key === 'vatWithholding'" v-model="taxes[key].accountId" :disabled="!taxes[key].enabled" :aria-label="`${taxLabels[key]} credit account`" class="h-9 w-full rounded-md border border-slate-200 bg-transparent px-2 text-xs dark:border-slate-700"><option :value="null">Select credit G/L</option><option v-for="account in activeAccounts" :key="account.id" :value="account.id">{{ account.accountNumber }} — {{ account.name }}</option></select>
        </div>
      </div>
      <p v-if="taxPreview.value && taxPreview.partial" class="text-xs text-slate-500">Partial tax preview: blank rows are excluded.</p>
      <div v-if="taxPreview.value" class="grid grid-cols-2 gap-3 text-xs sm:grid-cols-4">
        <div><span class="block text-slate-500">Taxable base · {{ baseCurrency }}</span><strong>{{ formatVoucherAmount(taxPreview.value.base, baseCurrency) }}</strong></div>
        <div v-for="key in taxKeys" :key="key"><span class="block text-slate-500">{{ taxLabels[key] }}</span><strong>{{ formatVoucherAmount(taxPreview.value[key], baseCurrency) }}</strong></div>
      </div>
      <p v-if="periodError" class="text-xs text-rose-600">{{ periodError }}</p>
    </section>

    <section v-if="supportsRetentions" class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800"><div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Retentions</h2> </div><button type="button" class="inline-flex h-9 items-center justify-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="addRetention"><Plus :size="14" /> Add retention</button></div>
      <div v-if="retentions.length" class="overflow-x-auto"><table class="w-full min-w-[800px] text-left"><thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50"><tr><th class="min-w-[220px] px-5 py-3">Credit G/L</th><th class="min-w-[200px] px-3 py-3">Description</th><th class="w-[130px] px-3 py-3">Calculation</th><th class="w-[140px] px-3 py-3 text-right">Rate / amount</th><th class="w-[160px] px-3 py-3 text-right">Calculated · {{ baseCurrency }}</th><th class="w-12 px-3 py-3" /></tr></thead><tbody class="divide-y divide-slate-100 dark:divide-slate-800"><tr v-for="(retention, index) in retentions" :key="retention.key"><td class="px-5 py-2.5"><select :aria-label="`Retention credit GL ${index+1}`" v-model="retention.accountId" class="h-9 w-full rounded-md border border-slate-200 bg-white px-2.5 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"><option value="" disabled>Select credit account</option><option v-for="account in activeAccounts" :key="account.id" :value="account.id">{{ account.accountNumber }} — {{ account.name }}</option></select></td><td class="px-3 py-2.5"><input v-model="retention.description" maxlength="160" class="h-9 w-full rounded-md border border-slate-200 px-2.5 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Withholding tax" /></td><td class="px-3 py-2.5"><select v-model="retention.isPercentage" class="h-9 w-full rounded-md border border-slate-200 bg-white px-2.5 text-xs outline-none dark:border-slate-700 dark:bg-slate-900"><option :value="true">Percentage</option><option :value="false">Fixed amount</option></select></td><td class="px-3 py-2.5"><div class="relative"><input :aria-label="`Retention rate or amount ${index+1}`" v-model="retention.value" inputmode="decimal" class="h-9 w-full rounded-md border border-slate-200 px-2.5 pr-8 text-right text-xs tabular-nums outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="0.00" /><span class="pointer-events-none absolute right-2.5 top-1/2 -translate-y-1/2 text-[10px] text-slate-400">{{ retention.isPercentage ? '%' : baseCurrency }}</span></div></td><td class="px-3 py-2.5 text-right text-xs font-semibold tabular-nums text-slate-700 dark:text-slate-300">{{ retentionAmountText(retention) ? formatVoucherAmount(retentionAmountText(retention), baseCurrency) : '—' }}</td><td class="px-3 py-2.5"><button type="button" class="rounded-md p-2 text-slate-300 hover:bg-rose-50 hover:text-rose-600 dark:hover:bg-rose-950/30" aria-label="Remove retention" @click="removeRetention(index)"><Trash2 :size="14" /></button></td></tr></tbody></table></div>
      <div v-else class="px-5 py-6 text-center text-xs text-slate-400">No additional retentions added.</div>
    </section>

    <section class="grid gap-3" :class="supportsRetentions ? 'sm:grid-cols-3' : 'sm:grid-cols-2'">
      <div class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[11px] font-medium text-slate-500">Total amount · {{ baseCurrency }}</p><p class="mt-2 text-xl font-semibold tabular-nums text-slate-900 dark:text-white">{{ formatVoucherAmount(grossAmount, baseCurrency) }}</p></div>
      <div v-if="supportsRetentions" class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[11px] font-medium text-slate-500">Retentions · {{ baseCurrency }}</p><p class="mt-2 text-xl font-semibold tabular-nums text-amber-700 dark:text-amber-300">{{ formatVoucherAmount(retentionTotal, baseCurrency) }}</p></div>
      <div class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[11px] font-medium text-slate-500">Net {{ isReceipt ? 'received' : 'paid' }} · {{ baseCurrency }}</p><p class="mt-2 text-xl font-semibold tabular-nums text-emerald-700 dark:text-emerald-300">{{ formatVoucherAmount(netAmount, baseCurrency) }}</p></div>
    </section>

    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-2 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800"><div><h2 class="flex items-center gap-2 text-sm font-semibold text-slate-900 dark:text-white"><Calculator :size="15" /> Proposed journal entry</h2></div><span class="inline-flex w-fit items-center gap-1.5 rounded-full px-2.5 py-1 text-[10px] font-semibold" :class="journalBalanced ? 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300' : 'bg-amber-50 text-amber-700 dark:bg-amber-900/25 dark:text-amber-300'"><Check v-if="journalBalanced" :size="12" />{{ journalBalanced ? 'Balanced' : 'Needs valid amounts' }}</span></div>
      <div class="overflow-x-auto"><table class="w-full min-w-[680px] text-left text-xs"><thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50"><tr><th class="px-5 py-3">Account</th><th class="px-3 py-3">Description</th><th class="px-3 py-3 text-right">Debit · {{ baseCurrency }}</th><th class="px-3 py-3 text-right">Credit · {{ baseCurrency }}</th></tr></thead><tbody class="divide-y divide-slate-100 dark:divide-slate-800"><tr v-for="(line, index) in journalPreview" :key="`preview-${index}`"><td class="px-5 py-3 text-slate-700 dark:text-slate-300">{{ line.account }}</td><td class="px-3 py-3 text-slate-500">{{ line.description }}</td><td class="px-3 py-3 text-right tabular-nums">{{ line.debit === '0.000000' ? '—' : formatVoucherAmount(line.debit, baseCurrency) }}</td><td class="px-3 py-3 text-right tabular-nums">{{ line.credit === '0.000000' ? '—' : formatVoucherAmount(line.credit, baseCurrency) }}</td></tr></tbody><tfoot class="bg-slate-50/70 font-semibold dark:bg-slate-900/50"><tr><td colspan="2" class="px-5 py-3 text-right text-slate-500">Totals</td><td class="px-3 py-3 text-right tabular-nums text-slate-800 dark:text-slate-200">{{ formatVoucherAmount(formatLedgerAmount(debitPreviewUnits), baseCurrency) }}</td><td class="px-3 py-3 text-right tabular-nums text-slate-800 dark:text-slate-200">{{ formatVoucherAmount(formatLedgerAmount(creditPreviewUnits), baseCurrency) }}</td></tr></tfoot></table></div>
    </section>

    <div v-if="validationErrors.length" class="rounded-xl border border-amber-200 bg-amber-50/70 px-4 py-3 dark:border-amber-900/50 dark:bg-amber-950/20"><p class="text-xs font-semibold text-amber-900 dark:text-amber-200">Complete the required voucher details:</p><ul class="mt-2 list-inside list-disc space-y-1 text-[11px] text-amber-800 dark:text-amber-300"><li v-for="message in validationErrors" :key="message">{{ message }}</li></ul></div>
    <p v-if="saveError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ saveError }} <NuxtLink v-if="savedVoucher" :to="voucherRegisterLocation()" class="font-semibold underline">Back to vouchers</NuxtLink></p>
    <div class="flex flex-col-reverse justify-between gap-2 sm:flex-row sm:items-center">
      <div>
        <button
          v-if="editing && existingVoucher?.status === 'Draft'"
          type="button"
          :disabled="deleting || saving || !unitId || !!voucherScopeError"
          class="inline-flex h-10 items-center justify-center gap-2 rounded-lg border border-rose-200 bg-white px-4 text-xs font-semibold text-rose-600 hover:bg-rose-50 disabled:cursor-not-allowed disabled:opacity-50 dark:border-rose-900/60 dark:bg-slate-900 dark:text-rose-400 dark:hover:bg-rose-950/30"
          @click="showDeleteConfirmation = true"
        >
          <Trash2 :size="14" />
          {{ deleting ? 'Deleting…' : 'Delete draft' }}
        </button>
      </div>
      <div class="flex flex-col-reverse gap-2 sm:flex-row">
        <NuxtLink :to="voucherRegisterLocation()" class="inline-flex h-10 items-center justify-center rounded-lg border border-slate-200 px-5 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800">Cancel</NuxtLink>
        <div ref="saveMenu" class="relative" @keydown="saveMenuKeydown">
          <button ref="saveButton" type="button" :disabled="!canSave" :aria-expanded="showSaveMenu" aria-haspopup="menu" class="inline-flex h-10 w-full items-center justify-center gap-2 rounded-lg bg-brand-700 px-5 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-50" @click="showSaveMenu ? showSaveMenu = false : openSaveMenu()"><Save :size="14" />{{ saving ? 'Saving…' : editing ? 'Update' : 'Save' }}<ChevronDown :size="14" /></button>
          <div v-if="showSaveMenu" role="menu" aria-label="Save voucher" class="absolute bottom-full right-0 z-30 mb-2 w-52 overflow-hidden rounded-lg border border-slate-200 bg-white py-1 shadow-xl dark:border-slate-700 dark:bg-slate-900">
            <button role="menuitem" type="button" class="block w-full px-4 py-3 text-left text-sm hover:bg-slate-50 dark:hover:bg-slate-800" @click="saveDraft(false)">Save</button>
            <button role="menuitem" type="button" class="block w-full px-4 py-3 text-left text-sm hover:bg-slate-50 dark:hover:bg-slate-800" @click="saveDraft(true)">Save and Preview</button>
          </div>
        </div>
      </div>
    </div>
    <div v-if="showDeleteConfirmation" class="fixed inset-0 z-50 flex items-center justify-center bg-slate-950/50 p-4" @click.self="!deleting && (showDeleteConfirmation = false)">
      <section class="w-full max-w-md rounded-2xl border border-slate-200 bg-white p-5 shadow-2xl dark:border-slate-800 dark:bg-[#15201e] sm:p-6">
        <div class="flex items-start gap-3">
          <span class="mt-0.5 flex h-9 w-9 shrink-0 items-center justify-center rounded-lg bg-rose-50 text-rose-600 dark:bg-rose-950/40 dark:text-rose-400">
            <Trash2 :size="17" />
          </span>
          <div>
            <h2 class="text-sm font-semibold text-slate-900 dark:text-white">Delete voucher draft</h2>
            <p class="mt-1.5 text-xs leading-5 text-slate-500">
              Are you sure you want to delete draft voucher <strong class="text-slate-700 dark:text-slate-300">{{ existingVoucher?.voucherNumber || 'this draft' }}</strong>? This action cannot be undone.
            </p>
          </div>
        </div>
        <p v-if="deleteError" class="mt-4 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ deleteError }}</p>
        <div class="mt-5 flex justify-end gap-2">
          <button type="button" :disabled="deleting" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 disabled:opacity-50 dark:border-slate-700 dark:text-slate-300" @click="showDeleteConfirmation = false">Cancel</button>
          <button type="button" :disabled="deleting" class="inline-flex h-9 items-center gap-2 rounded-lg bg-rose-600 px-3.5 text-xs font-semibold text-white hover:bg-rose-700 disabled:opacity-50" @click="deleteDraft">
            <span v-if="deleting" class="h-3 w-3 animate-spin rounded-full border-2 border-white/40 border-t-white" />
            {{ deleting ? 'Deleting…' : 'Delete draft' }}
          </button>
        </div>
      </section>
    </div>
    </fieldset>
    <VoucherPreviewModal v-if="previewVoucher" :voucher="previewVoucher" @close="closeVoucherPreview" />
  </div>
</template>
