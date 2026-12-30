<script setup lang="ts">
import { Check, Pencil, Trash2, X } from '@lucide/vue'

// Employee Loans screen (the former separate approvals page is merged in).
//
// The legacy app had two separate pages over the same record: a loan form
// (create/edit the loan terms) and an approvals queue (checkbox-select
// pending loans, then approve or reject them in bulk). This page keeps
// both halves over one list: the record's `status` field carries it
// through its life — created as Pending by the loan form, decided here
// (Approved/Rejected; approving builds the repayment schedule on the
// server) — so there is no second form to keep in sync. The employee is
// chosen with the searchable picker used across the ledger forms.

type Row = Record<string, any>
type StatusTab = 'all' | 'Pending' | 'Approved' | 'Rejected' | 'Completed'

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-loans'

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
const round2 = (n: number) => Math.round(n * 100) / 100

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')
const tab = ref<StatusTab>('all')

const employees = ref<Array<{ id: string; label: string }>>([])
const employeesError = ref('')
const loanTypes = ref<Array<{ id: string; name: string; chargeInterest: boolean }>>([])

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

const interestTypeOptions = [
  { value: 'No Interest', label: 'No interest' },
  { value: 'Simple Interest', label: 'Simple interest' },
  { value: 'Compound Interest', label: 'Compound interest' },
]

function blankForm(): Row {
  const today = new Date().toISOString().slice(0, 10)
  return {
    employeeId: '',
    loanTypeId: loanTypes.value[0]?.id || '',
    loanDate: today,
    deductionStarts: today,
    amount: null,
    duration: 1,
    nextDeduction: 1,
    annualInterestRate: 0,
    interestType: 'No Interest',
    chargeInterest: false,
  }
}

const dialog = ref(false)
const editing = ref<Row | null>(null)
const form = reactive<Row>(blankForm())
const formError = ref('')
const deleteTarget = ref<Row | null>(null)
const deleteError = ref('')

// Bulk decision bar for the pending queue (the legacy approvals behaviour).
const selectedIds = ref<Set<string>>(new Set())
const approvalType = ref<'approve' | 'reject'>('approve')

// Live loan calculation, as on the legacy loan form: changing the terms
// (or the loan type, which fixes whether interest is charged) reworks the
// interest charges, balance and monthly deduction shown for approval.
const derived = reactive({ interestCharges: 0, monthlyDeduction: 0, currentBalance: 0 })

function calculate() {
  const amount = numberOrZero(form.amount)
  const duration = Math.max(1, Math.trunc(numberOrZero(form.duration)) || 1)
  const rate =
    form.chargeInterest && form.interestType !== 'No Interest'
      ? numberOrZero(form.annualInterestRate)
      : 0
  let interest = 0
  if (amount > 0 && rate > 0) {
    if (form.interestType === 'Compound Interest') {
      const monthlyRate = rate / 100 / 12
      interest = amount * Math.pow(1 + monthlyRate, duration) - amount
    } else if (form.interestType === 'Simple Interest') {
      interest = amount * (rate / 100) * (duration / 12)
    }
  }
  derived.interestCharges = round2(interest)
  derived.currentBalance = round2(amount + interest)
  derived.monthlyDeduction = round2((amount + interest) / duration)
}

watch(
  () => [
    form.amount,
    form.duration,
    form.annualInterestRate,
    form.interestType,
    form.chargeInterest,
  ],
  () => calculate(),
)

watch(
  () => form.loanTypeId,
  (value) => {
    if (!value) return
    // Opening an existing loan hydrates the saved terms; only a genuine
    // loan-type change (or a new loan) resets the interest defaults.
    if (editing.value && String(value) === String(editing.value.loanTypeId)) return
    const loanType = loanTypes.value.find((o) => o.id === value)
    if (!loanType) return
    form.chargeInterest = loanType.chargeInterest
    form.interestType = loanType.chargeInterest ? 'Simple Interest' : 'No Interest'
    if (!loanType.chargeInterest) form.annualInterestRate = 0
    calculate()
  },
)

const matchesTab = (row: Row) => tab.value === 'all' || row.status === tab.value

const visibleRows = computed(() => {
  const term = search.value.trim().toLowerCase()
  return rows.value.filter(
    (row) =>
      matchesTab(row) &&
      (!term ||
        Object.values(row).some((v) =>
          String(v ?? '').toLowerCase().includes(term),
        )),
  )
})

const counts = computed(() => ({
  all: rows.value.length,
  Pending: rows.value.filter((r) => r.status === 'Pending').length,
  Approved: rows.value.filter((r) => r.status === 'Approved').length,
  Rejected: rows.value.filter((r) => r.status === 'Rejected').length,
  Completed: rows.value.filter((r) => r.status === 'Completed').length,
}))

const tabs = computed(() => [
  { key: 'all' as const, label: 'All loans', count: counts.value.all },
  { key: 'Pending' as const, label: 'Pending approval', count: counts.value.Pending },
  { key: 'Approved' as const, label: 'Approved', count: counts.value.Approved },
  { key: 'Rejected' as const, label: 'Rejected', count: counts.value.Rejected },
  { key: 'Completed' as const, label: 'Completed', count: counts.value.Completed },
])

async function loadEmployees(unit: string) {
  const all: Array<{ id: string; label: string }> = []
  let page = 1
  // The employee options endpoint allows read access without biodata write
  // rights, which is exactly what this picker needs. Its page size is
  // capped at 100 server-side, so page through in batches of 100.
  for (;;) {
    const data = (await request('/api/shared/employees/options', {
      query: { pageNo: page, pageSize: 100, query: '', accountingUnitId: unit },
    })) as { data?: Row[]; totalCount?: number }
    const batch = data?.data || []
    for (const row of batch)
      all.push({
        id: String(row.id),
        label: `${row.name || ''} · ${row.employeeIdentifier || ''}`.trim(),
      })
    if (!batch.length || all.length >= Number(data?.totalCount || all.length) || page >= 50)
      break
    page++
  }
  return all
}

async function loadLoanTypes() {
  const data = (await scopedRequest('/api/payroll/loan-types')) as Row
  const raw = (data?.data as Row[]) || (data?.loanTypes as Row[]) || []
  return raw.map((r) => ({
    id: String(r.id),
    name: String(r.name || ''),
    chargeInterest: Boolean(r.chargeInterest),
  }))
}

async function loadOptions(unit: string) {
  employeesError.value = ''
  try {
    const [emps, types] = await Promise.all([loadEmployees(unit), loadLoanTypes()])
    if (unit !== businessId.value) return
    employees.value = emps
    loanTypes.value = types
  } catch (e) {
    // Surfaced in the modal too: the page banner alone is cleared by the
    // records load, which previously hid an empty employee dropdown.
    if (unit === businessId.value) {
      error.value = message(e)
      employeesError.value = message(e)
    }
  }
}

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view employee loans.'
    rows.value = []
    return
  }
  const unit = businessId.value
  loading.value = true
  error.value = ''
  try {
    const data = (await scopedRequest(apiBase)) as Row
    if (unit !== businessId.value) return
    rows.value = Array.isArray(data?.data) ? data.data : []
    selectedIds.value = new Set()
  } catch (e) {
    if (unit === businessId.value) {
      rows.value = []
      error.value = message(e)
    }
  } finally {
    if (unit === businessId.value) loading.value = false
  }
}

function openCreate() {
  editing.value = null
  formError.value = ''
  Object.assign(form, blankForm())
  const firstType = loanTypes.value.find((o) => o.id === form.loanTypeId)
  if (firstType) {
    form.chargeInterest = firstType.chargeInterest
    form.interestType = firstType.chargeInterest ? 'Simple Interest' : 'No Interest'
  }
  calculate()
  dialog.value = true
}

function openEdit(row: Row) {
  if (row.status !== 'Pending') return
  editing.value = row
  formError.value = ''
  Object.assign(form, blankForm(), {
    employeeId: row.employeeId || '',
    loanTypeId: row.loanTypeId || '',
    loanDate: String(row.loanDate || '').slice(0, 10),
    deductionStarts: String(row.deductionStarts || '').slice(0, 10),
    amount: row.amount ?? null,
    duration: row.duration ?? 1,
    nextDeduction: row.nextDeduction ?? 1,
    annualInterestRate: row.annualInterestRate ?? 0,
    interestType: row.interestType || 'No Interest',
    chargeInterest: Boolean(row.chargeInterest),
  })
  calculate()
  dialog.value = true
}

const numberOrZero = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n) ? n : 0
}

async function save() {
  if (busy.value) return
  formError.value = ''
  if (!form.employeeId) {
    formError.value = 'Select an employee.'
    return
  }
  if (!String(form.loanTypeId || '').trim()) {
    formError.value = 'Select a loan type.'
    return
  }
  if (!form.loanDate) {
    formError.value = 'Loan date is required.'
    return
  }
  if (!form.deductionStarts) {
    formError.value = 'Deduction start date is required.'
    return
  }
  if (String(form.deductionStarts) < String(form.loanDate)) {
    formError.value = 'Deduction start date must be on or after the loan date.'
    return
  }
  const amount = Number(form.amount)
  if (!Number.isFinite(amount) || amount <= 0) {
    formError.value = 'Loan amount must be greater than zero.'
    return
  }
  const duration = Number(form.duration)
  if (!Number.isInteger(duration) || duration < 1) {
    formError.value = 'Duration must be at least 1 month.'
    return
  }
  const nextDeduction = numberOrZero(form.nextDeduction)
  if (!Number.isInteger(nextDeduction) || nextDeduction < 0) {
    formError.value = 'Next deduction must be a whole number, zero or more.'
    return
  }
  const chargeInterest = Boolean(form.chargeInterest)
  const interestType = chargeInterest ? String(form.interestType || 'No Interest') : 'No Interest'
  const rate = interestType === 'No Interest' ? 0 : numberOrZero(form.annualInterestRate)
  if (rate < 0) {
    formError.value = 'Annual interest rate must be zero or more.'
    return
  }
  calculate()
  busy.value = true
  try {
    const body: Row = {
      employeeId: form.employeeId,
      loanTypeId: form.loanTypeId,
      loanDate: form.loanDate,
      deductionStarts: form.deductionStarts,
      amount,
      duration,
      nextDeduction,
      annualInterestRate: rate,
      interestType,
      interestCharges: derived.interestCharges,
      monthlyDeduction: derived.monthlyDeduction,
      currentBalance: derived.currentBalance,
      chargeInterest,
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Employee loan updated.'
    } else {
      // A new loan enters the workflow as Pending; approval happens here,
      // on the same record, through its status field.
      body.status = 'Pending'
      body.isApproved = false
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Employee loan saved as Pending approval.'
    }
    const wasEditing = Boolean(editing.value)
    dialog.value = false
    editing.value = null
    if (!wasEditing) tab.value = 'Pending'
    await load()
  } catch (e) {
    formError.value = message(e)
  } finally {
    busy.value = false
  }
}

// The status transitions that replaced the separate approvals screen.
// Approving on the server builds the loan's repayment schedule.
async function changeStatus(row: Row, next: 'Approved' | 'Rejected') {
  if (busy.value) return
  busy.value = true
  error.value = ''
  try {
    await scopedRequest(`${apiBase}/${row.id}`, {
      method: 'PUT',
      body: {
        status: next,
        isApproved: next === 'Approved',
        version: row.version,
      },
    })
    notice.value =
      next === 'Approved'
        ? 'Loan approved. Its repayment schedule has been built.'
        : 'Loan rejected.'
    await load()
  } catch (e) {
    error.value = message(e)
  } finally {
    busy.value = false
  }
}

function toggleSelection(row: Row) {
  const next = new Set(selectedIds.value)
  if (next.has(row.id)) next.delete(row.id)
  else next.add(row.id)
  selectedIds.value = next
}
function toggleSelectAll() {
  selectedIds.value =
    selectedIds.value.size === visibleRows.value.length && visibleRows.value.length > 0
      ? new Set()
      : new Set(visibleRows.value.map((r) => r.id))
}

async function submitDecision() {
  if (busy.value || !selectedIds.value.size) return
  busy.value = true
  error.value = ''
  const approve = approvalType.value === 'approve'
  try {
    let updated = 0
    for (const row of rows.value) {
      if (!selectedIds.value.has(row.id) || row.status !== 'Pending') continue
      await scopedRequest(`${apiBase}/${row.id}`, {
        method: 'PUT',
        body: {
          status: approve ? 'Approved' : 'Rejected',
          isApproved: approve,
          version: row.version,
        },
      })
      updated++
    }
    notice.value = `${updated} loan(s) ${approve ? 'approved' : 'rejected'}.`
    selectedIds.value = new Set()
    await load()
  } catch (e) {
    error.value = message(e)
  } finally {
    busy.value = false
  }
}

async function remove() {
  if (busy.value || !deleteTarget.value) return
  busy.value = true
  deleteError.value = ''
  try {
    await scopedRequest(`${apiBase}/${deleteTarget.value.id}`, {
      method: 'DELETE',
      body: { version: deleteTarget.value.version },
    })
    notice.value = 'Employee loan deleted.'
    deleteTarget.value = null
    await load()
  } catch (e) {
    deleteError.value = message(e)
  } finally {
    busy.value = false
  }
}

watch(businessId, () => {
  void loadOptions(businessId.value)
  void load()
})

onMounted(async () => {
  await ensureBusiness()
  if (!businessId.value) return
  await loadOptions(businessId.value)
  await load()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee Loans</h1>
        <p class="mt-2 text-sm text-ink-faint">
          Staff loans and their approvals on one screen: a new loan starts
          as Pending, is approved or rejected here (approving builds its
          repayment schedule), and then runs to completion.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New loan
      </BaseButton>
    </header>

    <p
      role="status"
      class="rounded-lg border border-blue-200 bg-blue-50 p-3 text-xs text-blue-900 dark:border-blue-900/50 dark:bg-blue-950/30 dark:text-blue-200"
    >
      One record, one status: saving the loan form creates the loan as
      <span class="font-semibold">Pending</span>; the approval decision changes its
      <span class="font-semibold">status</span> to Approved or Rejected. There is no
      separate approvals form.
    </p>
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

    <section
      v-if="tab === 'Pending'"
      class="rounded-xl border border-line bg-surface p-5 shadow-sm"
    >
      <div class="flex flex-wrap items-center gap-4">
        <span class="text-xs font-semibold text-ink-soft">Decision for selected loans:</span>
        <label class="flex items-center gap-2 text-sm text-ink-soft">
          <input v-model="approvalType" type="radio" value="approve" class="h-4 w-4" />
          Approve
        </label>
        <label class="flex items-center gap-2 text-sm text-ink-soft">
          <input v-model="approvalType" type="radio" value="reject" class="h-4 w-4" />
          Reject
        </label>
        <BaseButton :disabled="busy || loading || !selectedIds.size" @click="submitDecision">
          {{ busy ? 'Submitting…' : `Submit (${selectedIds.size} selected)` }}
        </BaseButton>
      </div>
    </section>

    <section
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
      :aria-busy="loading"
    >
      <div class="border-b border-line px-4 pt-2 sm:px-5">
        <Tabs v-model="tab" :tabs="tabs" />
      </div>
      <div class="flex flex-wrap items-end gap-3 border-b border-line p-4 sm:px-5">
        <FormField label="Search loans">
          <div class="w-72 max-w-full">
            <TextInput v-model="search" type="search" placeholder="Search employee, type or amount…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} loan(s)
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[1180px] text-left text-xs">
          <caption class="sr-only">Employee loans</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th v-if="tab === 'Pending'" class="w-10 px-3 py-3">
                <input
                  type="checkbox"
                  aria-label="Select all pending loans"
                  :checked="visibleRows.length > 0 && selectedIds.size === visibleRows.length"
                  @change="toggleSelectAll"
                />
              </th>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Department</th>
              <th class="px-4 py-3">Loan type</th>
              <th class="px-4 py-3">Loan date</th>
              <th class="px-4 py-3">Deduction starts</th>
              <th class="px-4 py-3 text-right">Amount</th>
              <th class="px-4 py-3 text-right">Monthly deduction</th>
              <th class="px-4 py-3 text-right">Balance</th>
              <th class="px-4 py-3">Status</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="12" role="status" class="p-10 text-center text-ink-faint">
                Loading employee loans…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td v-if="tab === 'Pending'" class="px-3 py-3">
                  <input
                    type="checkbox"
                    :aria-label="`Select loan for ${row.employeeName || ''}`"
                    :checked="selectedIds.has(row.id)"
                    @change="toggleSelection(row)"
                  />
                </td>
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ row.employeeDepartmentName || '—' }}</td>
                <td class="px-4 py-3">{{ row.loanTypeName || '—' }}</td>
                <td class="px-4 py-3">{{ formatDate(row.loanDate) }}</td>
                <td class="px-4 py-3">{{ formatDate(row.deductionStarts) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.amount) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.monthlyDeduction) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.currentBalance) }}</td>
                <td class="px-4 py-3">
                  <Badge
                    v-if="row.status === 'Pending'"
                    tone="amber"
                    dot
                    size="sm"
                  >
                    Pending approval
                  </Badge>
                  <Badge
                    v-else-if="row.status === 'Approved'"
                    tone="green"
                    dot
                    size="sm"
                  >
                    Approved
                  </Badge>
                  <Badge
                    v-else-if="row.status === 'Completed'"
                    tone="blue"
                    dot
                    size="sm"
                  >
                    Completed
                  </Badge>
                  <Badge
                    v-else-if="row.status === 'Rejected'"
                    tone="red"
                    dot
                    size="sm"
                  >
                    Rejected
                  </Badge>
                  <span v-else>—</span>
                </td>
                <td class="px-5 py-3">
                  <div class="flex flex-wrap justify-end gap-1">
                    <template v-if="row.status === 'Pending'">
                      <BaseButton
                        variant="ghost"
                        size="sm"
                        :disabled="busy"
                        @click="changeStatus(row, 'Approved')"
                      >
                        <Check :size="14" /> Approve
                      </BaseButton>
                      <BaseButton
                        variant="ghost"
                        size="sm"
                        class="!text-rose-600"
                        :disabled="busy"
                        @click="changeStatus(row, 'Rejected')"
                      >
                        <X :size="14" /> Reject
                      </BaseButton>
                      <BaseButton
                        variant="ghost"
                        size="sm"
                        :disabled="busy"
                        :aria-label="`Edit loan for ${row.employeeName || ''}`"
                        @click="openEdit(row)"
                      >
                        <Pencil :size="14" /> Edit
                      </BaseButton>
                      <BaseButton
                        variant="ghost"
                        size="sm"
                        class="!text-rose-600"
                        :disabled="busy"
                        :aria-label="`Delete loan for ${row.employeeName || ''}`"
                        @click="deleteTarget = row; deleteError = ''"
                      >
                        <Trash2 :size="14" />
                      </BaseButton>
                    </template>
                    <BaseButton
                      v-else-if="row.status === 'Rejected'"
                      variant="ghost"
                      size="sm"
                      class="!text-rose-600"
                      :disabled="busy"
                      :aria-label="`Delete loan for ${row.employeeName || ''}`"
                      @click="deleteTarget = row; deleteError = ''"
                    >
                      <Trash2 :size="14" /> Delete
                    </BaseButton>
                  </div>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="12" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load loans' : 'No loans here' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : tab === 'Pending'
                          ? 'New loans appear here awaiting approval.'
                          : 'Try another status tab or create a new loan.'
                    }}
                  </p>
                </td>
              </tr>
            </template>
          </tbody>
        </table>
      </div>
    </section>

    <ModalShell
      v-if="dialog"
      :open="dialog"
      :title="`${editing ? 'Edit' : 'New'} loan`"
      subtitle="Saved loans start as Pending approval and are decided on this page."
      width="max-w-2xl"
      @close="dialog = false"
    >
      <form class="grid gap-4 sm:grid-cols-2" @submit.prevent="save">
        <FormField
          label="Employee"
          required
          class="sm:col-span-2"
          :hint="employeesError || employees.length ? undefined : 'No employees found in employee biodata for this business.'"
        >
          <AccountControlPicker
            kind="employees"
            :model-value="form.employeeId"
            :options="employeePickerOptions"
            @update:model-value="form.employeeId = $event"
          />
          <p v-if="employeesError" role="alert" class="mt-1 text-xs text-rose-600">
            Employees could not be loaded: {{ employeesError }}
          </p>
        </FormField>
        <FormField label="Loan type" required>
          <SelectInput
            v-model="form.loanTypeId"
            :options="loanTypes.map((o) => ({ value: o.id, label: o.name }))"
            placeholder="Select loan type…"
          />
        </FormField>
        <FormField label="Loan amount" required>
          <TextInput v-model="form.amount" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <FormField label="Loan date" required>
          <TextInput v-model="form.loanDate" type="date" />
        </FormField>
        <FormField label="Deduction starts" required>
          <TextInput v-model="form.deductionStarts" type="date" />
        </FormField>
        <FormField label="Duration (months)" required>
          <TextInput v-model="form.duration" type="number" min="1" step="1" placeholder="1" />
        </FormField>
        <FormField label="Next deduction">
          <TextInput v-model="form.nextDeduction" type="number" min="0" step="1" placeholder="1" />
        </FormField>
        <FormField label="Interest type">
          <SelectInput
            v-model="form.interestType"
            :options="interestTypeOptions"
            :disabled="!form.chargeInterest"
          />
        </FormField>
        <FormField label="Annual interest rate (%)">
          <TextInput
            v-model="form.annualInterestRate"
            type="number"
            min="0"
            step="0.01"
            placeholder="0.00"
            :disabled="!form.chargeInterest || form.interestType === 'No Interest'"
          />
        </FormField>
        <FormField label="Interest charges">
          <TextInput :model-value="formatMoney(derived.interestCharges)" disabled />
        </FormField>
        <FormField label="Monthly deduction">
          <TextInput :model-value="formatMoney(derived.monthlyDeduction)" disabled />
        </FormField>
        <FormField label="Current balance">
          <TextInput
            :model-value="formatMoney(editing ? editing.currentBalance : derived.currentBalance)"
            disabled
          />
        </FormField>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save loan' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete loan"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the loan for {{ deleteTarget.employeeName || 'this employee' }}
        ({{ formatMoney(deleteTarget.amount) }})?
      </p>
      <p v-if="deleteError" role="alert" class="mt-3 text-xs text-rose-600">
        {{ deleteError }}
      </p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="deleteTarget = null">
          Cancel
        </BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="remove">
          {{ busy ? 'Deleting…' : 'Delete' }}
        </BaseButton>
      </template>
    </ModalShell>
  </div>
</template>
