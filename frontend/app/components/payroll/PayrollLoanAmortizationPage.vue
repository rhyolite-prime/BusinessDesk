<script setup lang="ts">
import { Save } from '@lucide/vue'

// Loan amortization: pick an approved loan, review its repayment schedule and
// outstanding balance, then record a payment against it. The payment is
// posted atomically by the payroll service: it writes the amortization
// history snapshot, reduces the loan balance (completing the loan when it
// clears) and marks covered schedule instalments paid.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()

function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string }; message?: string })?.data
    ?.statusMessage ||
  (e as { message?: string })?.message ||
  'Request failed. Please retry.'

const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const loans = ref<Row[]>([])
const selectedLoanId = ref('')
const schedule = ref<Row[]>([])
const history = ref<Row[]>([])
const glAccounts = ref<Array<{ id: string; label: string }>>([])

const form = reactive<Row>({ amountPaid: null, bankGlAccountId: '' })
const formError = ref('')

// Searchable-picker options for the Bank GL account field.
const glAccountPickerOptions = computed(() =>
  glAccounts.value.map((a) => ({ id: a.id, label: a.label, type: 'Accounts' })),
)

const selectedLoan = computed(
  () => loans.value.find((l) => l.id === selectedLoanId.value) || null,
)

const loanLabel = (loan: Row) =>
  `${loan.employeeName || 'Employee'} · ${loan.loanTypeName || 'Loan'} · Amount ${formatMoney(loan.amount)} · Balance ${formatMoney(loan.currentBalance)}`

const formatMoney = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
    : '—'
}
const formatDate = (value: unknown) => {
  if (!value) return '—'
  const parsed = new Date(`${String(value).slice(0, 10)}T00:00:00Z`)
  return Number.isNaN(parsed.getTime())
    ? String(value)
    : new Intl.DateTimeFormat('en-GB', {
        day: '2-digit',
        month: 'short',
        year: 'numeric',
        timeZone: 'UTC',
      }).format(parsed)
}

const scheduleTotals = computed(() => ({
  paid: schedule.value.filter((r) => r.isPaid).length,
  unpaid: schedule.value.filter((r) => !r.isPaid).length,
  paidAmount: schedule.value
    .filter((r) => r.isPaid)
    .reduce((sum, r) => sum + Number(r.monthlyPayment || 0), 0),
  outstanding: schedule.value
    .filter((r) => !r.isPaid)
    .reduce((sum, r) => sum + Number(r.monthlyPayment || 0), 0),
}))

async function loadLoans() {
  const data = (await scopedRequest('/api/payroll/employee-loans?status=Approved')) as Row
  loans.value = (Array.isArray(data?.data) ? data.data : []).filter(
    (loan: Row) => Number(loan.currentBalance || 0) > 0,
  )
  if (
    selectedLoanId.value &&
    !loans.value.some((l) => l.id === selectedLoanId.value)
  )
    selectedLoanId.value = ''
}

async function loadGlAccounts() {
  try {
    const data = (await scopedRequest('/api/payroll/allowance-types')) as Row
    const accounts = (data?.accountDetails as Row[]) || []
    glAccounts.value = accounts.map((a) => ({
      id: String(a.id),
      label: [a.accountNumber, a.accountName].filter(Boolean).join(' — '),
    }))
  } catch {
    glAccounts.value = []
  }
}

async function loadLoanDetail() {
  schedule.value = []
  history.value = []
  if (!selectedLoanId.value) return
  const unit = businessId.value
  loading.value = true
  try {
    const [schedules, historyData] = await Promise.all([
      scopedRequest(
        `/api/payroll/loan-repayment-schedules?employeeLoanId=${encodeURIComponent(selectedLoanId.value)}`,
      ) as Promise<Row>,
      scopedRequest(
        `/api/payroll/loan-amortization-history?employeeLoanId=${encodeURIComponent(selectedLoanId.value)}`,
      ) as Promise<Row>,
    ])
    if (unit !== businessId.value) return
    schedule.value = Array.isArray(schedules?.data) ? schedules.data : []
    history.value = Array.isArray(historyData?.data) ? historyData.data : []
  } catch (e) {
    if (unit === businessId.value) error.value = message(e)
  } finally {
    if (unit === businessId.value) loading.value = false
  }
}

async function loadAll() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view loan amortization.'
    return
  }
  loading.value = true
  error.value = ''
  try {
    await loadLoans()
    await loadLoanDetail()
  } catch (e) {
    error.value = message(e)
  } finally {
    loading.value = false
  }
}

async function amortize() {
  if (busy.value || !selectedLoan.value) return
  formError.value = ''
  const amountPaid = Number(form.amountPaid)
  if (!Number.isFinite(amountPaid) || amountPaid <= 0) {
    formError.value = 'Amount paid must be greater than zero.'
    return
  }
  if (amountPaid > Number(selectedLoan.value.currentBalance || 0) + 0.005) {
    formError.value = 'Amount paid cannot exceed the outstanding balance.'
    return
  }
  busy.value = true
  try {
    await scopedRequest('/api/payroll/loan-amortization-history', {
      method: 'POST',
      body: {
        employeeLoanId: selectedLoanId.value,
        amountPaid,
        bankGlAccountId: form.bankGlAccountId || null,
      },
    })
    notice.value = 'Loan amortization processed successfully.'
    form.amountPaid = null
    form.bankGlAccountId = ''
    await loadAll()
  } catch (e) {
    formError.value = message(e)
  } finally {
    busy.value = false
  }
}

watch(selectedLoanId, () => {
  form.amountPaid = null
  form.bankGlAccountId = ''
  formError.value = ''
  void loadLoanDetail()
})
watch(businessId, () => {
  void loadAll()
})

onMounted(async () => {
  await ensureBusiness()
  await loadGlAccounts()
  await loadAll()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header>
      <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
      <h1 class="mt-2 text-3xl font-semibold text-ink">Loan Amortization</h1>
      <p class="mt-2 text-sm text-ink-faint">
        Record payments against approved staff loans and watch the balance and
        repayment schedule move.
      </p>
    </header>

    <p
      v-if="notice"
      role="status"
      class="rounded-lg border border-emerald-200 bg-emerald-50 p-3 text-xs text-emerald-800 dark:bg-emerald-950/30 dark:text-emerald-200"
    >
      {{ notice }}
    </p>
    <p
      v-if="error"
      role="alert"
      class="rounded-lg border border-rose-200 bg-rose-50 p-3 text-xs text-rose-700 dark:bg-rose-950/30 dark:text-rose-300"
    >
      {{ error }}
    </p>

    <section class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
      <FormField label="Approved loan" required>
        <div class="max-w-2xl">
          <SelectInput
            v-model="selectedLoanId"
            :options="loans.map((l) => ({ value: l.id, label: loanLabel(l) }))"
            placeholder="Select a loan…"
          />
        </div>
        <p v-if="!loading && !loans.length" class="mt-2 text-xs text-ink-faint">
          No approved loans with an outstanding balance. Approve a loan under
          Employee Loans first.
        </p>
      </FormField>

      <template v-if="selectedLoan">
        <div class="mt-6 grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
          <div class="rounded-lg border border-line p-3">
            <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Employee</p>
            <p class="mt-1 text-sm font-semibold text-ink">
              {{ selectedLoan.employeeName }} · {{ selectedLoan.employeeIdentifier }}
            </p>
            <p class="text-xs text-ink-faint">{{ selectedLoan.employeeDepartmentName || '' }}</p>
          </div>
          <div class="rounded-lg border border-line p-3">
            <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Loan</p>
            <p class="mt-1 text-sm font-semibold text-ink">{{ selectedLoan.loanTypeName }}</p>
            <p class="text-xs text-ink-faint">
              {{ formatDate(selectedLoan.loanDate) }} → deductions from
              {{ formatDate(selectedLoan.deductionStarts) }}
            </p>
          </div>
          <div class="rounded-lg border border-line p-3">
            <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Terms</p>
            <p class="mt-1 text-sm font-semibold text-ink">
              {{ selectedLoan.duration }} months · {{ formatMoney(selectedLoan.monthlyDeduction) }}/month
            </p>
            <p class="text-xs text-ink-faint">
              {{ selectedLoan.interestType }}
              <span v-if="selectedLoan.chargeInterest">
                · {{ formatMoney(selectedLoan.annualInterestRate) }}% p.a.
              </span>
            </p>
          </div>
          <div class="rounded-lg border border-line p-3">
            <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Outstanding balance</p>
            <p class="mt-1 text-sm font-semibold text-ink">{{ formatMoney(selectedLoan.currentBalance) }}</p>
            <p class="text-xs text-ink-faint">
              of {{ formatMoney(selectedLoan.amount) }} borrowed
              <span v-if="Number(selectedLoan.interestCharges) > 0">
                (+ {{ formatMoney(selectedLoan.interestCharges) }} interest)
              </span>
            </p>
          </div>
        </div>

        <form class="mt-6 border-t border-line pt-5" @submit.prevent="amortize">
          <h2 class="text-sm font-semibold text-ink">Record a payment</h2>
          <div class="mt-3 grid gap-4 sm:grid-cols-2">
            <FormField label="Amount paid" required>
              <TextInput v-model="form.amountPaid" type="number" min="0" step="0.01" placeholder="0.00" />
            </FormField>
            <FormField label="Bank GL account" hint="Account the payment is received into.">
              <AccountControlPicker
                kind="accounts"
                :model-value="form.bankGlAccountId"
                :options="glAccountPickerOptions"
                empty-label="No GL account"
                @update:model-value="form.bankGlAccountId = $event"
              />
            </FormField>
          </div>
          <p v-if="formError" role="alert" class="mt-3 text-xs text-rose-600">{{ formError }}</p>
          <div class="mt-4 flex justify-end">
            <BaseButton type="submit" :disabled="busy || loading">
              <Save :size="15" /> {{ busy ? 'Processing…' : 'Amortize loan' }}
            </BaseButton>
          </div>
        </form>
      </template>
    </section>

    <section
      v-if="selectedLoan"
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
    >
      <div class="flex flex-wrap items-center justify-between gap-3 border-b border-line px-4 py-4 sm:px-5">
        <div>
          <h2 class="text-sm font-semibold text-ink">Repayment schedule</h2>
          <p class="mt-1 text-[11px] text-ink-faint">
            {{ scheduleTotals.paid }} paid · {{ scheduleTotals.unpaid }} outstanding ·
            {{ formatMoney(scheduleTotals.paidAmount) }} received ·
            {{ formatMoney(scheduleTotals.outstanding) }} still scheduled
          </p>
        </div>
        <Badge tone="green" dot size="sm">Approved</Badge>
      </div>
      <div class="overflow-x-auto">
        <table class="w-full min-w-[760px] text-left text-xs">
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Period</th>
              <th class="px-4 py-3">Schedule date</th>
              <th class="px-4 py-3 text-right">Monthly payment</th>
              <th class="px-4 py-3 text-right">Principal</th>
              <th class="px-4 py-3 text-right">Interest</th>
              <th class="px-4 py-3 text-right">Principal balance</th>
              <th class="px-4 py-3 text-right">Interest + principal</th>
              <th class="px-4 py-3">Status</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="8" role="status" class="p-8 text-center text-ink-faint">Loading schedule…</td>
            </tr>
            <template v-else>
              <tr v-for="row in schedule" :key="row.id">
                <td class="px-4 py-3">{{ row.period }}</td>
                <td class="px-4 py-3">{{ formatDate(row.scheduleDate) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.monthlyPayment) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.principalPayment) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.interestPayment) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.principalBalance) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.interestPlusPrincipalBalance) }}</td>
                <td class="px-4 py-3">
                  <Badge v-if="row.isPaid" tone="green" dot size="sm">Paid</Badge>
                  <Badge v-else tone="amber" dot size="sm">Due</Badge>
                </td>
              </tr>
              <tr v-if="!schedule.length">
                <td colspan="8" class="p-10 text-center text-ink-faint">
                  No repayment schedule found for this loan.
                </td>
              </tr>
            </template>
          </tbody>
        </table>
      </div>
    </section>

    <section
      v-if="selectedLoan && history.length"
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
    >
      <div class="border-b border-line px-4 py-4 sm:px-5">
        <h2 class="text-sm font-semibold text-ink">Payment history</h2>
      </div>
      <div class="overflow-x-auto">
        <table class="w-full min-w-[640px] text-left text-xs">
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Recorded</th>
              <th class="px-4 py-3 text-right">Amount paid</th>
              <th class="px-4 py-3 text-right">Balance after</th>
              <th class="px-4 py-3">Loan status</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-for="entry in history" :key="entry.id">
              <td class="px-4 py-3">{{ formatDate(entry.createdAt) }}</td>
              <td class="px-4 py-3 text-right">{{ formatMoney(entry.amountPaid) }}</td>
              <td class="px-4 py-3 text-right">{{ formatMoney(entry.currentBalance) }}</td>
              <td class="px-4 py-3">{{ entry.status || '—' }}</td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>
  </div>
</template>
