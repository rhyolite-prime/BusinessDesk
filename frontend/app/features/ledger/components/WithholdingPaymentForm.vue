<script setup lang="ts">
import { ArrowLeft, Check, Save, ShieldCheck } from '@lucide/vue'
import { useActiveBusiness } from '../../../composables/useActiveBusiness'
import { useVoucherLookups } from '../useVoucherLookups'
import { voucherBankGlOptions } from '../voucher-bank-options'
import { formatLedgerAmount, parseLedgerAmount } from '../money'
import { useLedgerVoucherApi } from '../useLedgerVoucherApi'
import type {
  CreateLedgerVoucherInput,
  LedgerVoucher,
} from '../voucher-data'
import {
  withholdingPaymentInput,
  withholdingPaymentJournal,
  withholdingPaymentLine,
  withholdingPaymentLineDefaults,
  withholdingPaymentSource,
  type WithholdingPaymentHeader,
  type WithholdingPaymentSource,
} from '../voucher-withholding-payment'
import {
  withholdingIsPaid,
  withholdingPaymentRoute,
  withholdingPaymentVoucher,
  voucherHasWithholding,
  voucherIsCancelled,
  voucherWithholdingAmount,
  voucherWithholdingRate,
  withholdingDescription,
  withholdingLabel,
  withholdingPaymentTitle,
  withholdingViewSlug,
  type VoucherWithholdingComponent,
} from '../voucher-withholding'

const props = defineProps<{
  component: VoucherWithholdingComponent
}>()

const route = useRoute()
const request = useRequestFetch()
const voucherApi = useLedgerVoucherApi()
const { ensureBusiness } = useActiveBusiness()

const resolvedComponent: VoucherWithholdingComponent = props.component
// Opened from a register row the source is known; opened from the menu the user
// first chooses which withholding voucher to remit.
const sourceId = computed(() =>
  typeof route.query.withholding === 'string' ? route.query.withholding : '',
)

useHead({ title: withholdingPaymentTitle(resolvedComponent) })

const {
  unitId,
  currencies: ledgerCurrencyOptions,
  suppliers,
  accounts: chartAccounts,
  banks,
  baseCurrency,
  loading: accountsPending,
  error: accountError,
  load: refreshAccounts,
} = useVoucherLookups()

// All voucher lists on this page, including the withholding candidate chooser,
// are scoped to the same global business as the rest of the voucher workspace.
async function listSupplierVouchers() {
  if (!unitId.value) await ensureBusiness()
  const scope = unitId.value
  if (!scope)
    return {
      items: [] as LedgerVoucher[],
      total: 0,
      accountingUnitId: '',
    }
  const response = await voucherApi.list({
    type: 'supplier-payment',
    accountingUnitId: scope,
  })
  // Ignore a late response from a business selected before this request.
  return {
    ...response,
    accountingUnitId: scope,
    items: response.items.filter((voucher) => voucher.accountingUnitId === scope),
  }
}

function localDateString(date = new Date()) {
  const year = date.getFullYear()
  const month = String(date.getMonth() + 1).padStart(2, '0')
  const day = String(date.getDate()).padStart(2, '0')
  return `${year}-${month}-${day}`
}

const form = reactive<
  WithholdingPaymentHeader & {
    description: string
    descriptionEdited: boolean
    invoiceNumber: string
    referenceNumber: string
  }
>({
  payeeId: '',
  invoiceNumber: '',
  referenceNumber: '',
  bankGlAccountId: '',
  bankGlAccountName: '',
  bankAccountId: '',
  bankAccountName: '',
  mode: 'Bank transfer',
  chequeNumber: '',
  entryDate: localDateString(),
  paymentDate: localDateString(),
  description: '',
  descriptionEdited: false,
})

const sourceVoucher = shallowRef<LedgerVoucher | null>(null)
const sourcePending = ref(true)
const sourceError = ref('')
// Each asynchronous loader owns a generation so a response for an earlier
// business or source voucher can never overwrite the current global scope.
let sourceGeneration = 0
let paymentGeneration = 0
const voucherScopeError = computed(() => {
  const voucher = sourceVoucher.value
  if (!voucher || !unitId.value) return ''
  if (!voucher.accountingUnitId)
    return 'This voucher has no readable accounting-unit scope. Reload it from its withholding register before remitting.'
  return voucher.accountingUnitId === unitId.value
    ? ''
    : 'This voucher belongs to a different accounting unit. Select that business in the global switcher to remit its withholding.'
})
const source = computed<WithholdingPaymentSource | null>(() => {
  const voucher = sourceVoucher.value
  if (!voucher) return null
  const amount = voucherWithholdingAmount(voucher, resolvedComponent)
  return withholdingPaymentSource(voucher, resolvedComponent, amount)
})

/* Supplier picker — the same searchable account control and supplier catalog as
 * the main supplier payment voucher, prefilled with the source voucher's payee. */
const payeeChoices = computed(() =>
  suppliers.value
    .filter(
      (supplier) =>
        !supplier.accountingUnitId || supplier.accountingUnitId === unitId.value,
    )
    .map((supplier) => ({
      id: supplier.id,
      label: `${supplier.name} · ${supplier.accountNumber}`,
      type: 'Suppliers',
    })),
)
const selectedPayeeName = computed(() => {
  const id = form.payeeId || source.value?.voucher.payeeId
  return (
    suppliers.value.find(
      (supplier) =>
        supplier.id === id &&
        (!supplier.accountingUnitId || supplier.accountingUnitId === unitId.value),
    )?.name ||
    source.value?.voucher.payeeName ||
    ''
  )
})
function onPayeeChange(id: string) {
  form.payeeId = id
  if (!form.descriptionEdited) form.description = paymentDescription()
}

function paymentDescription() {
  const voucher = sourceVoucher.value
  if (!voucher) return ''
  const rate = source.value?.rate.trim()
  const label = withholdingLabel(resolvedComponent)
  const payee = selectedPayeeName.value || voucher.payeeName
  return `${rate ? `${rate}% ` : ''}${label} payment · ${payee} · ${voucher.voucherNumber}`.slice(
    0,
    200,
  )
}

// The payee follows the source voucher until the user searches for another
// supplier here; a resumed payment voucher keeps the supplier it was saved with.
watch(
  () => sourceVoucher.value?.payeeId,
  (id) => {
    if (id && !form.payeeId) form.payeeId = id
  },
  { immediate: true },
)

watch(
  source,
  () => {
    if (!form.descriptionEdited) form.description = paymentDescription()
  },
  { immediate: true },
)

// A payment voucher already raised for this withholding is resumed (updated)
// rather than duplicated; one is only raised when none exists yet.
const paymentCandidates = shallowRef<LedgerVoucher[]>([])
const pendingPayment = computed(() => {
  const current = source.value
  if (!current) return null
  return withholdingPaymentVoucher(current.voucher, paymentCandidates.value, resolvedComponent)
})
// A posted payment finishes the remittance: the entry page only reports it.
const settledPayment = computed(() =>
  pendingPayment.value?.status === 'Posted' ? pendingPayment.value : null,
)
const alreadyPaid = computed(() => {
  if (settledPayment.value) return true
  const voucher = sourceVoucher.value
  return voucher ? withholdingIsPaid(voucher, resolvedComponent, paymentCandidates.value) : false
})
const inWorkflowPayment = computed(() =>
  pendingPayment.value &&
  (pendingPayment.value.status === 'Pending approval' ||
    pendingPayment.value.status === 'Approved')
    ? pendingPayment.value
    : null,
)
async function loadExistingPayment() {
  const generation = ++paymentGeneration
  paymentCandidates.value = []
  try {
    const response = await listSupplierVouchers()
    if (
      generation !== paymentGeneration ||
      response.accountingUnitId !== unitId.value
    )
      return
    paymentCandidates.value = response.items
    const existing = pendingPayment.value
    if (!existing) return
    form.entryDate = existing.entryDate
    form.paymentDate = existing.paymentDate ?? existing.entryDate
    form.bankGlAccountId = existing.bankGlAccountId
    form.bankGlAccountName = existing.bankGlAccountName
    form.bankAccountId = existing.bankAccountId
    form.bankAccountName = existing.bankAccountName
    form.mode = existing.mode
    form.chequeNumber = existing.chequeNumber
    form.payeeId = existing.payeeId
    form.invoiceNumber = existing.lines[0]?.invoiceNumber ?? form.invoiceNumber
    form.referenceNumber = existing.lines[0]?.referenceNumber ?? form.referenceNumber
    if (existing.description) {
      form.description = existing.description
      form.descriptionEdited = true
    }
  } catch {
    // The page still works without the list; saving then creates the voucher.
  }
}

async function loadSource() {
  if (!sourceId.value) return
  const generation = ++sourceGeneration
  const requestedSource = sourceId.value
  sourcePending.value = true
  sourceError.value = ''
  try {
    if (!unitId.value) await ensureBusiness()
    const scope = unitId.value
    if (generation !== sourceGeneration || requestedSource !== sourceId.value)
      return
    if (!scope)
      throw new Error('Select an active accounting unit in the global switcher.')
    const voucher = await voucherApi.get(requestedSource, scope)
    if (
      generation !== sourceGeneration ||
      requestedSource !== sourceId.value ||
      scope !== unitId.value
    )
      return
    if (voucher.type !== 'supplier-payment') {
      sourceError.value =
        'Only supplier payment vouchers carry a statutory withholding to remit. Receipts and employee payments are excluded.'
      return
    }
    if (voucher.status !== 'Approved' && voucher.status !== 'Posted') {
      sourceError.value = `This voucher is ${voucher.status.toLowerCase()}. Only an approved or posted, unpaid voucher can be paid.`
      return
    }
    sourceVoucher.value = voucher
    if (voucherScopeError.value) return
    form.entryDate = localDateString()
    form.paymentDate = voucher.paymentDate ?? voucher.entryDate
    form.bankGlAccountId = voucher.bankGlAccountId
    form.bankGlAccountName = voucher.bankGlAccountName
    form.bankAccountId = voucher.bankAccountId
    form.bankAccountName = voucher.bankAccountName
    form.mode = voucher.mode
    form.payeeId = voucher.payeeId
    Object.assign(form, withholdingPaymentLineDefaults(source.value!))
    // Resolve the withholding GL, the bank catalog and any payment voucher that
    // already exists for this withholding before the page renders.
    await refreshAccounts()
    if (
      generation !== sourceGeneration ||
      requestedSource !== sourceId.value ||
      scope !== unitId.value ||
      sourceVoucher.value?.id !== voucher.id
    )
      return
    await loadExistingPayment()
  } catch (e: unknown) {
    if (generation !== sourceGeneration || requestedSource !== sourceId.value)
      return
    const fetchError = e as {
      statusMessage?: string
      data?: { statusMessage?: string }
    }
    sourceError.value =
      fetchError.data?.statusMessage ||
      fetchError.statusMessage ||
      'The withholding voucher could not be loaded.'
  } finally {
    if (generation === sourceGeneration) sourcePending.value = false
  }
}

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
const bankGlChoices = computed(() =>
  bankOptions.value.map((account) => ({
    id: account.id,
    label: `${account.accountNumber} — ${account.name}`,
    type: 'GL accounts',
  })),
)
const matchingBanks = computed(() =>
  banks.value.filter(
    (b) =>
      b.isActive &&
      (!b.accountingUnitId || b.accountingUnitId === unitId.value) &&
      b.accountId === form.bankGlAccountId,
  ),
)

function bankName(id: string) {
  const bank = banks.value.find((b) => b.id === id)
  return bank ? `${bank.bankName} · ${bank.accountNumber}` : ''
}

function onBankAccountChange() {
  const account = bankOptions.value.find((a) => a.id === form.bankGlAccountId)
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

watch([chartAccounts, banks, accountsPending], () => {
  if (accountsPending.value || accountError.value) return
  if (form.bankGlAccountId) onBankAccountChange()
})

// The statutory withholding GL is fixed by the source voucher; it is shown and
// validated but never re-selected here, so the payment always clears exactly the
// account the withholding was credited to.
const withholdingAccount = computed(() => {
  const id = source.value?.accountId
  if (!id) return null
  return activeAccounts.value.find((account) => account.id === id) ?? null
})
const withholdingAccountLabel = computed(() => {
  const account = withholdingAccount.value
  if (account) return `${account.accountNumber} — ${account.name}`
  const saved = source.value?.voucher.taxes?.[
    resolvedComponent === 'income' ? 'incomeWithholding' : 'vatWithholding'
  ] as { accountNumber?: string; accountName?: string } | undefined
  return [saved?.accountNumber, saved?.accountName].filter(Boolean).join(' — ')
})

// The source voucher's base currency is authoritative once it has loaded; the
// copied bank-account or currency catalogs may still be in flight.
const documentCurrency = computed(
  () => sourceVoucher.value?.baseCurrencyCode || baseCurrency.value || 'GHS',
)

const amountUnits = computed(
  () => parseLedgerAmount(source.value?.amount ?? '', true) ?? BigInt(0),
)
const amountText = computed(() => formatLedgerAmount(amountUnits.value))
const withholdingRateLabel = computed(() =>
  resolvedComponent === 'vat' ? 'VAT Withhold rate' : 'Withholding rate',
)
const withholdingAmountLabel = computed(() =>
  resolvedComponent === 'vat' ? 'VAT Withhold amount' : 'Withholding amount',
)
const withholdingRateText = computed(() => {
  const rate = source.value?.rate.trim() ?? ''
  return rate ? `${rate}%` : '—'
})
const sourceTaxableBase = computed(
  () => sourceVoucher.value?.taxSummary?.base ?? sourceVoucher.value?.totalAmount ?? '0.000000',
)
const sourceTotalAmount = computed(
  () => sourceVoucher.value?.taxSummary?.gross ?? sourceVoucher.value?.totalAmount ?? '0.000000',
)

const line = computed(() =>
  source.value
    ? withholdingPaymentLine(source.value, {
        invoiceNumber: form.invoiceNumber,
        referenceNumber: form.referenceNumber,
        payeeName: selectedPayeeName.value,
      })
    : null,
)
const journalPreview = computed(() => {
  const current = source.value
  if (!current) return null
  const journal = withholdingPaymentJournal(
    current,
    form.bankGlAccountName,
    line.value?.description ?? '',
  )
  if (!journal) return null
  return journal.map((row, index) =>
    index === 0 ? { ...row, account: withholdingAccountLabel.value || 'Withholding GL' } : row,
  )
})

function isValidDate(value: string) {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) return false
  const date = new Date(`${value}T00:00:00Z`)
  return (
    !Number.isNaN(date.getTime()) && date.toISOString().slice(0, 10) === value
  )
}

const validationErrors = computed(() => {
  if (sourceError.value) return []
  const errors: string[] = []
  if (!unitId.value) errors.push('Select an active accounting unit in the global switcher.')
  if (voucherScopeError.value) errors.push(voucherScopeError.value)
  if (!source.value) return ['The withholding voucher could not be loaded.']
  if (amountUnits.value <= BigInt(0))
    errors.push('The source voucher carries no withholding amount to pay.')
  if (!source.value.accountId)
    errors.push(
      "The source voucher has no withholding GL. Correct it before paying its withholding.",
    )
  else if (!withholdingAccount.value)
    errors.push(
      "The source voucher's withholding GL is not an active, manually postable account in this unit.",
    )
  if (!payeeChoices.value.some((choice) => choice.id === form.payeeId))
    errors.push('Choose a supplier / payee.')
  if (form.invoiceNumber.trim().length > 80)
    errors.push('Invoice number must be at most 80 characters.')
  if (form.referenceNumber.trim().length > 40)
    errors.push('Reference number must be at most 40 characters.')
  if (!bankOptions.value.some((a) => a.id === form.bankGlAccountId))
    errors.push('Choose an active bank G/L account linked to a bank in this accounting unit.')
  if (!matchingBanks.value.some((b) => b.id === form.bankAccountId))
    errors.push(
      'Choose an active linked bank/cash record, or configure one in Bank Accounts before saving.',
    )
  if (!isValidDate(form.entryDate)) errors.push('Enter a valid voucher entry date.')
  if (!isValidDate(form.paymentDate)) errors.push('Enter a valid payment date.')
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
  if (periodError.value) errors.push(periodError.value)
  if (!form.mode) errors.push('Choose a payment method.')
  if (form.mode === 'Cheque' && !form.chequeNumber.trim())
    errors.push('Enter the cheque number.')
  if (
    !form.description.trim() ||
    new TextEncoder().encode(form.description).length > 200
  )
    errors.push('Voucher description is required and must be at most 200 bytes.')
  if (!ledgerCurrencyOptions.value.some((c) => c.code === baseCurrency.value))
    errors.push('Choose a supported currency.')
  return [...new Set(errors)]
})

const saving = ref(false)
const saveError = ref('')
const savedVoucher = shallowRef<LedgerVoucher | null>(null)
const canSave = computed(
  () =>
    !alreadyPaid.value &&
    !inWorkflowPayment.value &&
    !sourceError.value &&
    !voucherScopeError.value &&
    !!unitId.value &&
    validationErrors.value.length === 0 &&
    !saving.value &&
    !savedVoucher.value &&
    !accountsPending.value &&
    !sourcePending.value,
)

function buildInput(scope = unitId.value): CreateLedgerVoucherInput {
  return withholdingPaymentInput(source.value!, form, {
    requestId: requestId.value,
    periodId: periodId.value,
    accountingUnitId: scope,
    currencyCode: baseCurrency.value,
    description: form.description,
    payeeName: selectedPayeeName.value,
  })
}

async function savePayment(submit = false) {
  saveError.value = ''
  if (!canSave.value || saving.value) return
  const scope = unitId.value
  if (!scope || voucherScopeError.value) return
  saving.value = true
  try {
    // Resuming a payment that already exists updates that draft rather than
    // raising a second payment voucher for the same withholding.
    const existing = pendingPayment.value
    const input = buildInput(scope)
    let voucher = existing
      ? await voucherApi.update(existing.id, {
          ...input,
          version: existing.version,
        })
      : await voucherApi.create(input)
    if (submit) {
      try {
        voucher = await voucherApi.submit(voucher.id, voucher.version ?? 1, scope)
      } catch (submitError) {
        paymentCandidates.value = [
          voucher,
          ...paymentCandidates.value.filter((item) => item.id !== voucher.id),
        ]
        throw submitError
      }
    }
    savedVoucher.value = voucher
    await navigateTo({
      path: '/ledger/vouchers',
      query: { type: 'supplier-payment' },
    })
  } catch (e: unknown) {
    const fetchError = e as {
      statusMessage?: string
      data?: { statusMessage?: string }
    }
    saveError.value = savedVoucher.value
      ? 'The withholding payment voucher was saved, but the supplier vouchers register could not be opened. Use the link below.'
      : fetchError.data?.statusMessage ||
        fetchError.statusMessage ||
        'The withholding payment voucher could not be saved.'
  } finally {
    saving.value = false
  }
}

const registerRoute = `/ledger/vouchers/${withholdingViewSlug({
  component: resolvedComponent,
  paid: false,
})}`

// Vouchers offered when the page is opened without a source voucher.
const candidates = shallowRef<LedgerVoucher[]>([])
const candidatesPending = ref(false)
const candidatesError = ref('')
let candidateGeneration = 0

async function loadCandidates() {
  const generation = ++candidateGeneration
  candidatesPending.value = true
  candidatesError.value = ''
  try {
    const response = await listSupplierVouchers()
    if (
      generation !== candidateGeneration ||
      response.accountingUnitId !== unitId.value
    )
      return
    const items = response.items
    candidates.value = items.filter(
      (voucher) =>
        voucher.type === 'supplier-payment' &&
        !voucherIsCancelled(voucher) &&
        (voucher.status === 'Approved' || voucher.status === 'Posted') &&
        voucherHasWithholding(voucher, resolvedComponent) &&
        !withholdingIsPaid(voucher, resolvedComponent, items),
    )
  } catch (e: unknown) {
    if (generation !== candidateGeneration) return
    const fetchError = e as {
      statusMessage?: string
      data?: { statusMessage?: string }
    }
    candidatesError.value =
      fetchError.data?.statusMessage ||
      fetchError.statusMessage ||
      'Vouchers could not be loaded.'
  } finally {
    if (generation === candidateGeneration) candidatesPending.value = false
  }
}

// The first load is awaited so the server-rendered page already shows the
// pre-filled voucher; later query changes (the chooser, the register) reload it.
if (sourceId.value) await loadSource()
else await loadCandidates()
watch(sourceId, async (id, previous) => {
  if (id === previous) return
  sourceGeneration++
  paymentGeneration++
  sourceVoucher.value = null
  sourceError.value = ''
  if (id) await loadSource()
  else sourcePending.value = false
})
watch(unitId, async (value, previous) => {
  if (value === previous) return
  sourceGeneration++
  paymentGeneration++
  candidateGeneration++
  paymentCandidates.value = []
  candidates.value = []
  candidatesError.value = ''
  sourceVoucher.value = null
  sourceError.value = ''
  if (!value) {
    sourcePending.value = false
    candidatesPending.value = false
    return
  }
  if (sourceId.value) await loadSource()
  else await loadCandidates()
})

function withholdingAmountOf(voucher: LedgerVoucher) {
  return voucherWithholdingAmount(voucher, resolvedComponent)
}

function withholdingRateOf(voucher: LedgerVoucher) {
  const rate = voucherWithholdingRate(voucher, resolvedComponent)
  return rate ? `${rate}%` : ''
}
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <NuxtLink :to="registerRoute" class="inline-flex items-center gap-2 text-xs font-semibold text-slate-500 transition hover:text-brand-700 dark:text-slate-400 dark:hover:text-brand-300"><ArrowLeft :size="15" /> Back to {{ `Unpaid ${withholdingLabel(resolvedComponent)}` }}</NuxtLink>

    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">General Ledger <span class="mx-1 text-slate-300">/</span> Vouchers <span class="mx-1 text-slate-300">/</span> Withholding payment</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">{{ withholdingPaymentTitle(resolvedComponent) }}</h1>
        <p class="mt-1.5 text-sm text-slate-500 dark:text-slate-400">Remits the {{ withholdingDescription(resolvedComponent) }} withheld on {{ sourceVoucher?.voucherNumber || 'the selected voucher' }}. It saves as a regular supplier payment voucher, with a proposed journal entry.</p>
      </div>
      <span v-if="sourceVoucher" class="inline-flex w-fit items-center gap-1.5 rounded-full bg-slate-100 px-2.5 py-1 text-[10px] font-semibold text-slate-600 dark:bg-slate-800 dark:text-slate-300"><ShieldCheck :size="12" /> Source {{ sourceVoucher.voucherNumber }} · {{ sourceVoucher.status }}</span>
    </section>

    <div v-if="accountError" class="flex items-center justify-between rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200"><span>Voucher configuration could not be loaded: {{ accountError }}</span><button type="button" class="font-semibold underline" @click="refreshAccounts()">Retry</button></div>
    <div v-if="sourceError" class="rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ sourceError }} <NuxtLink :to="registerRoute" class="font-semibold underline">Back to the unpaid register</NuxtLink></div>
    <div v-if="voucherScopeError" class="rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-xs text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200">{{ voucherScopeError }}</div>

    <section v-if="!sourceId" class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
      <div class="border-b border-slate-100 px-5 py-4 dark:border-slate-800"><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Choose the voucher to remit</h2><p class="mt-1 text-[11px] text-slate-500">Only supplier payment vouchers that actually withheld {{ withholdingDescription(resolvedComponent) }} and are approved or posted can be paid. The payment voucher is prefilled from the one you pick.</p></div>
      <p v-if="candidatesPending" role="status" class="px-5 py-6 text-xs text-slate-500">Loading vouchers…</p>
      <p v-else-if="candidatesError" role="alert" class="px-5 py-6 text-xs text-rose-600">{{ candidatesError }} <button type="button" class="font-semibold underline" @click="loadCandidates()">Retry</button></p>
      <p v-else-if="!candidates.length" class="px-5 py-6 text-xs text-slate-500">No approved or posted voucher currently withholds unpaid {{ withholdingDescription(resolvedComponent) }}. Open <NuxtLink :to="registerRoute" class="font-semibold underline">the unpaid register</NuxtLink> to review the queue.</p>
      <ul v-else class="divide-y divide-slate-100 dark:divide-slate-800">
        <li v-for="candidate in candidates" :key="candidate.id" class="flex flex-col justify-between gap-3 px-5 py-4 sm:flex-row sm:items-center">
          <div>
            <span class="block font-mono text-[11px] font-semibold text-brand-700 dark:text-brand-300">{{ candidate.voucherNumber }}</span>
            <span class="mt-1 block text-xs font-semibold text-slate-800 dark:text-slate-200">{{ candidate.payeeName }} · {{ candidate.status }}</span>
            <span class="mt-0.5 block text-[10px] text-slate-400">{{ candidate.paymentDate || candidate.entryDate }} · {{ candidate.description || 'No description' }}</span>
          </div>
          <div class="flex items-center gap-4">
            <span class="text-right"><span class="block text-[10px] uppercase tracking-wide text-slate-400">{{ withholdingLabel(resolvedComponent) }}<template v-if="withholdingRateOf(candidate)"> · {{ withholdingRateOf(candidate) }}</template></span><span class="block text-sm font-semibold tabular-nums text-slate-800 dark:text-slate-200">{{ formatCurrency(withholdingAmountOf(candidate), candidate.baseCurrencyCode || candidate.currencyCode || 'GHS') }}</span></span>
            <NuxtLink :to="withholdingPaymentRoute(resolvedComponent, candidate.id)" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3.5 text-xs font-semibold text-white hover:bg-brand-800">Pay</NuxtLink>
          </div>
        </li>
      </ul>
    </section>

    <p v-if="sourcePending" role="status" class="text-xs text-slate-500">Loading the withholding voucher…</p>

    <template v-if="sourceVoucher && source && !voucherScopeError">
      <div v-if="alreadyPaid" class="rounded-xl border border-emerald-200 bg-emerald-50 px-4 py-3 text-[11px] text-emerald-800 dark:border-emerald-900/60 dark:bg-emerald-950/30 dark:text-emerald-200">
        <template v-if="settledPayment">Payment voucher <strong>{{ settledPayment.voucherNumber }}</strong> was posted for this withholding, so the withholding is already remitted. This voucher no longer appears in the unpaid register and does not need another payment voucher.</template>
        <template v-else>This withholding has already been marked paid, so it no longer appears in the unpaid register and does not need another payment voucher.</template>
      </div>
      <div v-else-if="inWorkflowPayment" class="flex flex-col justify-between gap-2 rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-[11px] text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200 sm:flex-row sm:items-center"><span>Payment voucher <strong>{{ inWorkflowPayment.voucherNumber }}</strong> already exists for this withholding ({{ inWorkflowPayment.status }}). Approve and post it from Supplier Vouchers to complete the remittance.</span><NuxtLink to="/ledger/vouchers?type=supplier-payment" class="font-semibold underline">Open Supplier Vouchers</NuxtLink></div>
      <div v-else-if="pendingPayment" class="rounded-xl border border-amber-200 bg-amber-50 px-4 py-3 text-[11px] text-amber-800 dark:border-amber-900/60 dark:bg-amber-950/30 dark:text-amber-200">Payment voucher <strong>{{ pendingPayment.voucherNumber }}</strong> already exists for this withholding ({{ pendingPayment.status }}) and is loaded below. Saving updates that draft; submit and post it to complete the remittance.</div>
      <section class="rounded-xl border border-slate-200/80 bg-white p-5 dark:border-slate-800 dark:bg-[#15201e] sm:p-6">
        <div class="flex flex-col justify-between gap-2 sm:flex-row sm:items-start"><div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Header</h2><p class="mt-1 text-[11px] text-slate-500">The batch number is assigned when the payment voucher is first saved.</p></div><span class="inline-flex w-fit rounded-full bg-slate-100 px-2.5 py-1 text-[10px] font-medium text-slate-500 dark:bg-slate-800 dark:text-slate-300">SPV · General Ledger</span></div>
        <p v-if="accountsPending" role="status" class="mt-3 text-xs text-slate-500">Loading live voucher configuration…</p>
        <p v-else-if="!accountError && !bankOptions.length" role="status" class="mt-3 text-xs text-amber-700 dark:text-amber-300">No active bank-linked G/L accounts are available in this accounting unit. Configure a link in <NuxtLink to="/ledger/bank-accounts" class="font-semibold underline">Bank Accounts</NuxtLink> before saving.</p>
        <div class="mt-4 grid gap-4 sm:grid-cols-2 lg:grid-cols-4">
          <div class="block">
            <AccountControlPicker show-label kind="suppliers" label="Supplier / payee *" :model-value="form.payeeId || ''" :options="payeeChoices" :disabled="accountsPending || saving" @update:model-value="onPayeeChange" />
            <span class="mt-1 block text-[10px] text-slate-400">Prefilled from {{ sourceVoucher.voucherNumber }}; search to pay a different supplier.</span>
          </div>
          <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Voucher entry date <span class="text-rose-500">*</span></span><input v-model="form.entryDate" type="date" required aria-label="Voucher entry date" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></label>
          <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Payment date <span class="text-rose-500">*</span></span><input v-model="form.paymentDate" type="date" required aria-label="Payment date" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></label>
          <AccountControlPicker show-label kind="accounts" label="Bank / cash G/L *" :model-value="form.bankGlAccountId" :options="bankGlChoices" :disabled="accountsPending || saving" @update:model-value="value => { form.bankGlAccountId = value; onBankAccountChange() }" />
          <label v-if="matchingBanks.length > 1" class="block text-xs font-semibold">Linked bank account<select v-model="form.bankAccountId" aria-label="Linked bank account" required class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 dark:border-slate-700" @change="form.bankAccountName = bankName(form.bankAccountId)"><option value="">Select linked bank account</option><option v-for="bank in matchingBanks" :key="bank.id" :value="bank.id">{{ bank.bankName }} · {{ bank.accountNumber }}</option></select></label>
          <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Mode of payment <span class="text-rose-500">*</span></span><select v-model="form.mode" aria-label="Mode of payment" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"><option value="Cash">Cash</option><option value="Cheque">Cheque</option><option value="Bank transfer">Bank transfer</option><option value="Mobile money">Mobile money</option></select></label>
          <label v-if="form.mode === 'Cheque'" class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Cheque number <span class="text-rose-500">*</span></span><input v-model="form.chequeNumber" aria-label="Cheque number" maxlength="40" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Enter cheque number" /></label>
          <label class="block"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Transaction currency</span><input :value="`${baseCurrency || sourceVoucher.baseCurrencyCode || sourceVoucher.currencyCode} · rate 1`" readonly aria-label="Transaction currency" class="h-10 w-full rounded-lg border border-slate-100 bg-slate-50 px-3 text-xs text-slate-600 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-300" /></label>
          <label class="block lg:col-span-2"><span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Voucher description <span class="text-rose-500">*</span></span><input v-model="form.description" aria-label="Voucher description" maxlength="200" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" placeholder="Purpose or summary of this transaction" @input="form.descriptionEdited = true" /><button v-if="form.descriptionEdited" type="button" class="mt-2 text-xs font-semibold text-brand-700 dark:text-brand-300" @click="form.descriptionEdited = false; form.description = paymentDescription()">Use suggested description</button></label>
        </div>
      </section>

      <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
        <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800"><div><h2 class="text-sm font-semibold text-slate-900 dark:text-white">Detail</h2><p class="mt-1 text-[11px] text-slate-500">One transaction line — the {{ withholdingDescription(resolvedComponent) }} being remitted, on the withholding GL saved with the source voucher. Invoice and reference numbers are yours to set; the bank G/L chosen above forms the other leg of the journal.</p></div><NuxtLink :to="registerRoute" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">{{ `Unpaid ${withholdingLabel(resolvedComponent)}` }}</NuxtLink></div>
        <div class="grid gap-3 border-b border-slate-100 bg-slate-50/50 px-5 py-4 text-xs dark:border-slate-800 dark:bg-slate-900/30 sm:grid-cols-2 lg:grid-cols-5">
          <div><span class="block text-[10px] font-semibold uppercase tracking-wide text-slate-400">Source voucher</span><span class="mt-1 block font-mono font-semibold text-slate-800 dark:text-slate-200">{{ sourceVoucher.voucherNumber }}</span></div>
          <div><span class="block text-[10px] font-semibold uppercase tracking-wide text-slate-400">{{ withholdingRateLabel }}</span><span class="mt-1 block font-semibold tabular-nums text-slate-800 dark:text-slate-200">{{ withholdingRateText }}</span></div>
          <div><span class="block text-[10px] font-semibold uppercase tracking-wide text-slate-400">{{ withholdingAmountLabel }}</span><span class="mt-1 block font-semibold tabular-nums text-emerald-700 dark:text-emerald-300">{{ formatCurrency(amountText, documentCurrency) }}</span></div>
          <div><span class="block text-[10px] font-semibold uppercase tracking-wide text-slate-400">Taxable base · {{ documentCurrency }}</span><span class="mt-1 block font-semibold tabular-nums text-slate-700 dark:text-slate-300">{{ formatCurrency(sourceTaxableBase, documentCurrency) }}</span></div>
          <div><span class="block text-[10px] font-semibold uppercase tracking-wide text-slate-400">Source voucher total · {{ documentCurrency }}</span><span class="mt-1 block font-semibold tabular-nums text-slate-700 dark:text-slate-300">{{ formatCurrency(sourceTotalAmount, documentCurrency) }}</span></div>
        </div>
        <div class="overflow-x-auto">
          <table class="w-full min-w-[1060px] text-left">
            <thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50">
              <tr>
                <th class="w-12 px-5 py-3">#</th>
                <th class="w-[120px] px-3 py-3">Invoice no.</th>
                <th class="w-[150px] px-3 py-3">Ref. no.</th>
                <th class="min-w-[240px] px-3 py-3">{{ withholdingLabel(resolvedComponent) }} GL</th>
                <th class="min-w-[230px] px-3 py-3">Description</th>
                <th class="w-[120px] px-3 py-3 text-right">{{ withholdingRateLabel }}</th>
                <th class="w-[150px] px-3 py-3 text-right">Amount · {{ documentCurrency }}</th>
                <th class="min-w-[170px] px-3 py-3">Cost center</th>
                <th class="w-[120px] px-3 py-3">Currency</th>
              </tr>
            </thead>
            <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
              <tr>
                <td class="px-5 py-3 text-xs font-medium text-slate-400">01</td>
                <td class="px-3 py-2.5"><input v-model="form.invoiceNumber" aria-label="Invoice number" maxlength="80" placeholder="Invoice" class="h-9 w-full rounded-md border border-slate-200 px-2 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></td>
                <td class="px-3 py-2.5"><input v-model="form.referenceNumber" aria-label="Reference number" maxlength="40" placeholder="Reference" class="h-9 w-full rounded-md border border-slate-200 px-2 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900" /></td>
                <td class="px-3 py-2.5"><input :value="withholdingAccountLabel || 'Withholding GL unavailable'" readonly aria-label="Withholding GL" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2 text-xs text-slate-600 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-300" /></td>
                <td class="px-3 py-2.5"><input :value="line?.description || ''" readonly aria-label="Line description" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2.5 text-xs text-slate-600 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-300" /></td>
                <td class="px-3 py-2.5"><input :value="withholdingRateText" readonly :aria-label="withholdingRateLabel" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2.5 text-right text-xs font-semibold tabular-nums text-slate-700 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-200" /></td>
                <td class="px-3 py-2.5"><input :value="amountText" readonly aria-label="Amount" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2.5 text-right text-xs font-semibold tabular-nums text-slate-700 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-200" /></td>
                <td class="px-3 py-2.5"><input :value="sourceVoucher.lines[0]?.organizationUnitName || '—'" readonly aria-label="Cost center" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2 text-xs text-slate-500 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-400" /></td>
                <td class="px-3 py-2.5"><input :value="documentCurrency" readonly aria-label="Currency" class="h-9 w-full rounded-md border border-slate-100 bg-slate-50 px-2 text-xs text-slate-500 outline-none dark:border-slate-800 dark:bg-slate-900/70 dark:text-slate-400" /></td>
              </tr>
              <tr class="bg-slate-50/70 dark:bg-slate-900/50">
                <td colspan="6" class="px-5 py-3 text-right text-[10px] font-semibold uppercase tracking-wide text-slate-500">Total</td>
                <td class="px-3 py-3 text-right text-xs font-semibold tabular-nums text-slate-800 dark:text-slate-200">{{ formatCurrency(amountText, documentCurrency) }}</td>
                <td colspan="2" />
              </tr>
            </tbody>
          </table>
        </div>
      </section>

      <section class="rounded-xl border border-slate-200/80 bg-white p-5 dark:border-slate-800 dark:bg-[#15201e]">
        <label class="block text-xs font-medium">Posting period<select v-model="periodId" aria-label="Posting period" class="mt-2 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-xs dark:border-slate-700"><option value="">Select open period</option><option v-for="period in periods" :key="period.id" :value="period.id" :disabled="period.status !== 'open'">{{ period.period }} · {{ period.periodStartDate }} – {{ period.periodEndDate }} · {{ period.status }}</option></select></label>
      </section>

      <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white dark:border-slate-800 dark:bg-[#15201e]">
        <div class="flex flex-col justify-between gap-2 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800"><div><h2 class="flex items-center gap-2 text-sm font-semibold text-slate-900 dark:text-white"><Check :size="15" /> Proposed journal entry</h2><p class="mt-1 text-[11px] text-slate-500">Debit the withholding GL, credit the selected bank G/L, then post it from the voucher register.</p></div><span class="inline-flex w-fit items-center gap-1.5 rounded-full px-2.5 py-1 text-[10px] font-semibold" :class="journalPreview ? 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300' : 'bg-amber-50 text-amber-700 dark:bg-amber-900/25 dark:text-amber-300'"><Check v-if="journalPreview" :size="12" />{{ journalPreview ? 'Balanced' : 'Choose a bank G/L' }}</span></div>
        <div class="overflow-x-auto"><table class="w-full min-w-[680px] text-left text-xs"><thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50"><tr><th class="px-5 py-3">Account</th><th class="px-3 py-3">Description</th><th class="px-3 py-3 text-right">Debit · {{ documentCurrency }}</th><th class="px-3 py-3 text-right">Credit · {{ documentCurrency }}</th></tr></thead><tbody class="divide-y divide-slate-100 dark:divide-slate-800"><tr v-for="(row, index) in journalPreview || []" :key="`preview-${index}`"><td class="px-5 py-3 text-slate-700 dark:text-slate-300">{{ row.account }}</td><td class="px-3 py-3 text-slate-500">{{ row.description }}</td><td class="px-3 py-3 text-right tabular-nums">{{ row.debit === '0.000000' ? '—' : formatCurrency(row.debit, documentCurrency) }}</td><td class="px-3 py-3 text-right tabular-nums">{{ row.credit === '0.000000' ? '—' : formatCurrency(row.credit, documentCurrency) }}</td></tr></tbody><tfoot class="bg-slate-50/70 font-semibold dark:bg-slate-900/50"><tr><td colspan="2" class="px-5 py-3 text-right text-slate-500">Totals</td><td class="px-3 py-3 text-right tabular-nums text-slate-800 dark:text-slate-200">{{ formatCurrency(amountText, documentCurrency) }}</td><td class="px-3 py-3 text-right tabular-nums text-slate-800 dark:text-slate-200">{{ formatCurrency(amountText, documentCurrency) }}</td></tr></tfoot></table></div>
      </section>

      <div v-if="validationErrors.length" class="rounded-xl border border-amber-200 bg-amber-50/70 px-4 py-3 dark:border-amber-900/50 dark:bg-amber-950/20"><p class="text-xs font-semibold text-amber-900 dark:text-amber-200">Complete the required payment details:</p><ul class="mt-2 list-inside list-disc space-y-1 text-[11px] text-amber-800 dark:text-amber-300"><li v-for="message in validationErrors" :key="message">{{ message }}</li></ul></div>
      <p v-if="saveError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ saveError }}</p>
      <div v-if="savedVoucher" class="flex flex-col justify-between gap-2 rounded-xl border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-800 dark:border-emerald-900/60 dark:bg-emerald-950/30 dark:text-emerald-200 sm:flex-row sm:items-center"><span>Withholding payment voucher {{ savedVoucher.voucherNumber }} saved ({{ savedVoucher.status }}). Approve and post it under Supplier Vouchers to complete the remittance; the source voucher then moves to the paid register.</span><NuxtLink to="/ledger/vouchers?type=supplier-payment" class="font-semibold underline">Open Supplier Vouchers</NuxtLink></div>

      <div class="flex flex-col-reverse justify-end gap-2 sm:flex-row">
        <NuxtLink :to="registerRoute" class="inline-flex h-10 items-center justify-center rounded-lg border border-slate-200 px-5 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800">Cancel</NuxtLink>
        <button v-if="!alreadyPaid && !inWorkflowPayment" type="button" :disabled="!canSave" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg border border-slate-200 px-5 text-xs font-semibold text-slate-700 hover:bg-slate-50 disabled:cursor-not-allowed disabled:opacity-50 dark:border-slate-700 dark:text-slate-200 dark:hover:bg-slate-800" @click="savePayment(false)"><Save :size="14" />{{ saving ? 'Saving…' : pendingPayment ? 'Update payment voucher' : 'Save payment voucher' }}</button>
        <button v-if="!alreadyPaid && !inWorkflowPayment" type="button" :disabled="!canSave" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-5 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-50" @click="savePayment(true)"><Check :size="14" />{{ saving ? 'Submitting…' : pendingPayment ? 'Update & submit' : 'Save & submit' }}</button>
      </div>
    </template>
  </div>
</template>
