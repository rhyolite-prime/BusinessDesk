<script setup lang="ts">
import { ChevronDown, ChevronRight, Pencil, Trash2 } from '@lucide/vue'
import type { PeopleConfig, PeopleField } from '../../features/payroll/people-config'
import { peopleMonthOptions } from '../../features/payroll/people-config'

const props = defineProps<{ config: PeopleConfig }>()
const config = props.config
const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()

// Employee records are per business: every call carries the business selected
// in the global dropdown, and switching the dropdown reloads the page.
function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const apiBase = `/api/payroll/${config.resource}`
const singularTitle = computed(() => {
  const tail = config.title.split(' ').at(-1) || config.title
  if (tail.endsWith('ies')) return `${tail.slice(0, -3)}y`
  if (tail.endsWith('s')) return tail.slice(0, -1)
  return tail
})
const isLoans = computed(() => config.id === 'people-employee-loans')
const isPeriodMode = computed(() =>
  ['period-grid', 'bulk-period'].includes(config.mode),
)

type Row = Record<string, any>

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')

const employeeId = ref('')
const month = ref<number | ''>('')
const year = ref<number | ''>(new Date().getFullYear())
const payMonth = ref<{ month: number; year: number } | null>(null)

const options = reactive<Record<string, Array<{ id: string; name: string; chargeInterest?: boolean }>>>({
  employees: [],
  loanTypes: [],
  allowanceTypes: [],
  deductionTypes: [],
  bikTypes: [],
  overtimeTypes: [],
  reliefTypes: [],
})
const optionsLoaded = ref(false)

const dialog = ref(false)
const editing = ref<Row | null>(null)
const form = reactive<Row>({})
const formError = ref('')
const deleteTarget = ref<Row | null>(null)
const deleteError = ref('')

// Approvals queue state (legacy loan approvals screen).
const selectedIds = ref<Set<string>>(new Set())
const approvalType = ref<'approve' | 'reject'>('approve')
const expandedId = ref('')

// Bulk "apply to all" bar (bonus / one-time allowance and deduction).
const bulkForm = reactive<Row>({})
const bulkError = ref('')

const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string }; message?: string })?.data
    ?.statusMessage ||
  (e as { message?: string })?.message ||
  'Request failed. Please retry.'

const monthName = (value: unknown) =>
  peopleMonthOptions.find((o) => o.value === Number(value))?.label || '—'

const statusTone = (status: unknown): 'green' | 'amber' | 'red' | 'blue' | 'gray' => {
  const s = String(status ?? '').toLowerCase()
  if (s === 'approved' || s === 'paid') return 'green'
  if (s === 'pending') return 'amber'
  if (s === 'rejected') return 'red'
  if (s === 'completed') return 'blue'
  return 'gray'
}

const formatCell = (value: unknown, type?: string) => {
  if (value === null || value === undefined || value === '') return '—'
  if (type === 'boolean') return value ? 'Yes' : 'No'
  if (type === 'integer') {
    const n = Number(value)
    return Number.isFinite(n)
      ? n.toLocaleString('en-GH', { maximumFractionDigits: 0, useGrouping: false })
      : '—'
  }
  if (type === 'number') {
    const n = Number(value)
    return Number.isFinite(n)
      ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
      : '—'
  }
  if (type === 'date') {
    const parsed = new Date(`${String(value).slice(0, 10)}T00:00:00Z`)
    if (!Number.isNaN(parsed.getTime()))
      return new Intl.DateTimeFormat('en-GB', {
        day: '2-digit',
        month: 'short',
        year: 'numeric',
        timeZone: 'UTC',
      }).format(parsed)
  }
  return String(value)
}

function blankForm(fields: PeopleField[] = config.fields) {
  const out: Row = {}
  for (const field of fields) {
    if (field.type === 'boolean') out[field.key] = false
    else if (field.type === 'number') out[field.key] = null
    else if (field.type === 'select')
      out[field.key] = field.options?.length ? field.options[0].value : ''
    else if (field.type === 'date')
      out[field.key] = new Date().toISOString().slice(0, 10)
    else out[field.key] = ''
  }
  return out
}

function fieldOptions(field: PeopleField): Array<{ value: string | number; label: string }> {
  if (field.options) return field.options
  if (field.optionsKey === 'employees')
    return options.employees.map((o) => ({ value: o.id, label: o.name }))
  if (field.optionsKey)
    return (options[field.optionsKey] || []).map((o) => ({
      value: o.id,
      label: o.name,
    }))
  return []
}

function fieldLocked(field: PeopleField, source: Row) {
  if (field.lockedWhenFixed && source.isFixedAmount) return true
  if (field.lockedWhenPercentage && source.isFixedAmount === false) return true
  return false
}

// Text inputs emit strings; convert numeric fields to the JSON numbers the
// payroll API expects and enforce the fixed/percentage lock.
function payload(fields: PeopleField[], source: Row) {
  const body: Row = {}
  for (const field of fields) {
    let value = source[field.key]
    if (fieldLocked(field, source)) {
      body[field.key] = 0
      continue
    }
    if (field.type === 'number') {
      if (value === null || value === undefined || value === '') {
        if (field.required) throw new Error(`${field.label} is required.`)
        body[field.key] = 0
        continue
      }
      const parsed = Number(value)
      if (!Number.isFinite(parsed))
        throw new Error(`${field.label} must be a number.`)
      value = parsed
    } else if (field.type === 'select' && field.required) {
      if (!String(value ?? '').trim())
        throw new Error(`${field.label} is required.`)
    } else if ((field.type === 'text' || field.type === 'date') && field.required) {
      if (!String(value ?? '').trim())
        throw new Error(`${field.label} is required.`)
    }
    body[field.key] = value
  }
  if (fields.some((f) => f.key === 'isFixedAmount')) {
    const fixed = Boolean(source.isFixedAmount)
    if (fixed && !(Number(body.amount) > 0))
      throw new Error('Amount must be greater than zero.')
    if (!fixed && !(Number(body.percentage) > 0))
      throw new Error('Percentage must be greater than zero.')
    body.isFixedAmount = fixed
  }
  return body
}

async function loadPayMonth() {
  try {
    const data = (await scopedRequest('/api/payroll/pay-month')) as Row
    if (data && Number.isFinite(Number(data.month)) && Number(data.month) >= 1) {
      payMonth.value = { month: Number(data.month), year: Number(data.year) }
      if (isPeriodMode.value) {
        month.value = payMonth.value.month
        year.value = payMonth.value.year
      }
    }
  } catch {
    // The pay month is optional context; period screens fall back to today.
  }
}

async function loadAllEmployees(unit: string): Promise<Array<{ id: string; name: string }>> {
  const all: Array<{ id: string; name: string }> = []
  let page = 1
  // The employee options endpoint allows read access without biodata write
  // rights, which is exactly what these pickers need.
  for (;;) {
    const data = (await request('/api/shared/employees/options', {
      query: { pageNo: page, pageSize: 100, query: '', accountingUnitId: unit },
    })) as { data?: Row[]; totalCount?: number }
    const batch = data?.data || []
    for (const row of batch)
      all.push({
        id: String(row.id),
        name: `${row.name || ''} · ${row.employeeIdentifier || ''}`.trim(),
      })
    const total = Number(data?.totalCount || all.length)
    if (!batch.length || all.length >= total || page >= 50) break
    page++
  }
  return all
}

async function fetchSetupOptions(resource: string, listKey?: string) {
  const data = (await scopedRequest(`/api/payroll/${resource}`)) as Row
  const raw =
    (listKey ? data?.[listKey] : undefined) || data?.data || []
  return (Array.isArray(raw) ? raw : []).map((row: Row) => ({
    id: String(row.id),
    name: String(row.name || ''),
    chargeInterest: Boolean(row.chargeInterest),
  }))
}

async function loadOptions() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) return
  const unit = businessId.value
  const needed = new Set<string>()
  for (const field of config.fields) if (field.optionsKey) needed.add(field.optionsKey)
  for (const key of config.bulkFields || []) {
    const field = config.fields.find((f) => f.key === key)
    if (field?.optionsKey) needed.add(field.optionsKey)
  }
  if (config.mode === 'bulk-period' || config.initialize) needed.add('employees')
  try {
    const jobs: Array<[string, Promise<any>]> = []
    if (needed.has('employees')) jobs.push(['employees', loadAllEmployees(unit)])
    if (needed.has('loanTypes')) jobs.push(['loanTypes', fetchSetupOptions('loan-types')])
    if (needed.has('allowanceTypes'))
      jobs.push(['allowanceTypes', fetchSetupOptions('allowance-types', 'allowanceTypes')])
    if (needed.has('deductionTypes'))
      jobs.push(['deductionTypes', fetchSetupOptions('deduction-types', 'deductionTypes')])
    if (needed.has('bikTypes')) jobs.push(['bikTypes', fetchSetupOptions('bik-types', 'bikTypes')])
    if (needed.has('overtimeTypes'))
      jobs.push(['overtimeTypes', fetchSetupOptions('overtime-types', 'overtimeTypes')])
    if (needed.has('reliefTypes')) jobs.push(['reliefTypes', fetchSetupOptions('tax-reliefs')])
    const results = await Promise.all(jobs.map(([, promise]) => promise))
    if (unit !== businessId.value) return
    jobs.forEach(([key], index) => {
      options[key] = results[index]
    })
    optionsLoaded.value = true
  } catch (e) {
    if (unit === businessId.value) error.value = message(e)
  }
}

function listQuery(): string {
  const params = new URLSearchParams()
  if (config.mode === 'employee-grid' && employeeId.value)
    params.set('employeeId', employeeId.value)
  if (isPeriodMode.value) {
    if (month.value) params.set('month', String(month.value))
    if (year.value) params.set('year', String(year.value))
  }
  if (config.mode === 'approvals') params.set('status', 'Pending')
  const qs = params.toString()
  return qs ? `?${qs}` : ''
}

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view employee records.'
    rows.value = []
    return
  }
  if (config.mode === 'employee-grid' && !employeeId.value) {
    rows.value = []
    return
  }
  const unit = businessId.value
  loading.value = true
  error.value = ''
  try {
    const data = (await scopedRequest(`${apiBase}${listQuery()}`)) as Row
    if (unit !== businessId.value) return
    rows.value = Array.isArray(data?.data) ? data.data : []
    selectedIds.value = new Set()
    expandedId.value = ''
  } catch (e) {
    if (unit === businessId.value) {
      rows.value = []
      error.value = message(e)
    }
  } finally {
    if (unit === businessId.value) loading.value = false
  }
}

const visibleRows = computed(() => {
  const term = search.value.trim().toLowerCase()
  if (!term) return rows.value
  return rows.value.filter((row) =>
    Object.values(row).some((value) => String(value ?? '').toLowerCase().includes(term)),
  )
})

const employeeLabel = computed(
  () => options.employees.find((o) => o.id === employeeId.value)?.name || '',
)

// --- Loan interest calculation (ported from the legacy employee-loans form)
const round2 = (n: number) => Math.round(n * 100) / 100
function calculateLoanInterest() {
  if (!isLoans.value) return
  const amount = Number(form.amount || 0)
  const duration = Math.max(1, Number(form.duration || 1))
  const rate = Number(form.annualInterestRate || 0)
  if (!amount) return
  if (form.interestType === 'Simple Interest') {
    const interest = (amount * rate * (duration / 12)) / 100
    form.interestCharges = round2(interest)
    form.currentBalance = round2(interest + amount)
    form.monthlyDeduction = round2((interest + amount) / duration)
  } else if (form.interestType === 'Compound Interest') {
    const compound = amount * (1 + rate) ** (duration / 12)
    form.interestCharges = round2(compound - amount)
    form.currentBalance = round2(compound)
    form.monthlyDeduction = round2(compound / duration)
  } else {
    form.interestCharges = 0
    form.currentBalance = round2(amount)
    form.monthlyDeduction = round2(amount / duration)
  }
}
watch(
  () => [form.amount, form.duration, form.annualInterestRate, form.interestType],
  () => calculateLoanInterest(),
)
watch(
  () => form.loanTypeId,
  (value) => {
    if (!isLoans.value || !value) return
    const loanType = options.loanTypes.find((o) => o.id === value)
    if (!loanType) return
    form.chargeInterest = Boolean(loanType.chargeInterest)
    form.interestType = loanType.chargeInterest ? 'Simple Interest' : 'No Interest'
    form.annualInterestRate = loanType.chargeInterest
      ? Number(form.annualInterestRate) > 0
        ? Number(form.annualInterestRate)
        : 1
      : 0
    calculateLoanInterest()
  },
)

function openCreate() {
  editing.value = null
  formError.value = ''
  Object.assign(form, blankForm())
  if (isLoans.value) {
    form.loanDate = new Date().toISOString().slice(0, 10)
    form.deductionStarts = new Date().toISOString().slice(0, 10)
    form.duration = 1
    form.nextDeduction = 1
    form.interestType = 'No Interest'
    form.chargeInterest = false
  }
  dialog.value = true
}

function openEdit(row: Row) {
  editing.value = row
  formError.value = ''
  Object.assign(form, blankForm(), row)
  dialog.value = true
}

function contextBody(): Row {
  const extra: Row = {}
  if (config.mode === 'employee-grid') extra.employeeId = employeeId.value
  if (isPeriodMode.value) {
    extra.month = Number(month.value)
    extra.year = Number(year.value)
  }
  return extra
}

async function save() {
  if (busy.value) return
  busy.value = true
  formError.value = ''
  try {
    const body = payload(config.fields, form)
    Object.assign(body, contextBody())
    if (isLoans.value) {
      if (body.deductionStarts < body.loanDate)
        throw new Error('Deduction start date must be on or after the loan date.')
      if (payMonth.value && !editing.value) {
        const payMonthStart = `${payMonth.value.year}-${String(payMonth.value.month).padStart(2, '0')}`
        if (String(body.deductionStarts).slice(0, 7) < payMonthStart)
          throw new Error(
            'Deduction start date must be in or after the current pay month.',
          )
      }
      if (!editing.value) {
        body.status = 'Pending'
        body.isApproved = false
      }
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = config.messages.updated
    } else {
      if (config.mode === 'employee-grid' && !body.employeeId)
        throw new Error('Select an employee first.')
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = config.messages.created
    }
    dialog.value = false
    editing.value = null
    await load()
  } catch (e) {
    formError.value = message(e)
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
    notice.value = config.messages.deleted
    deleteTarget.value = null
    await load()
  } catch (e) {
    deleteError.value = message(e)
  } finally {
    busy.value = false
  }
}

// --- Days-worked initialization: one zero row per employee for the period.
async function initializeMonth() {
  if (busy.value || !month.value || !year.value) return
  busy.value = true
  error.value = ''
  try {
    const existing = new Set(rows.value.map((r) => String(r.employeeId)))
    let created = 0
    for (const employee of options.employees) {
      if (existing.has(employee.id)) continue
      await scopedRequest(apiBase, {
        method: 'POST',
        body: {
          employeeId: employee.id,
          days: 0,
          hours: 0,
          minutes: 0,
          month: Number(month.value),
          year: Number(year.value),
        },
      })
      created++
    }
    notice.value = created
      ? `Initialized ${monthName(month.value)} ${year.value} for ${created} employee(s).`
      : `${monthName(month.value)} ${year.value} is already initialized for every employee.`
    await load()
  } catch (e) {
    error.value = message(e)
  } finally {
    busy.value = false
  }
}

// --- Bulk apply (bonus / one-time screens, mirroring legacy applyToAll).
const bulkFields = computed(() =>
  (config.bulkFields || [])
    .map((key) => config.fields.find((f) => f.key === key))
    .filter((f): f is PeopleField => Boolean(f)),
)

async function applyToAll() {
  if (busy.value) return
  bulkError.value = ''
  busy.value = true
  try {
    const base = payload(bulkFields.value, bulkForm)
    let created = 0
    for (const employee of options.employees) {
      await scopedRequest(apiBase, {
        method: 'POST',
        body: {
          ...base,
          employeeId: employee.id,
          month: Number(month.value),
          year: Number(year.value),
        },
      })
      created++
    }
    notice.value = `Applied to ${created} employee(s) for ${monthName(month.value)} ${year.value}.`
    await load()
  } catch (e) {
    bulkError.value = message(e)
  } finally {
    busy.value = false
  }
}

// --- Loan approvals queue.
function toggleSelection(row: Row) {
  const next = new Set(selectedIds.value)
  if (next.has(row.id)) next.delete(row.id)
  else next.add(row.id)
  selectedIds.value = next
}
function toggleSelectAll() {
  selectedIds.value =
    selectedIds.value.size === visibleRows.value.length
      ? new Set()
      : new Set(visibleRows.value.map((r) => r.id))
}

function addMonths(date: string, offset: number): string {
  const base = new Date(`${date.slice(0, 10)}T00:00:00Z`)
  base.setUTCMonth(base.getUTCMonth() + offset)
  return base.toISOString().slice(0, 10)
}

// Indicative schedule preview shown before approval; the authoritative
// schedule is generated on approval with the same terms.
function previewSchedule(loan: Row) {
  const principal = Number(loan.amount || 0)
  const duration = Math.max(1, Number(loan.duration || 1))
  const interestCharges = Number(loan.interestCharges || 0)
  let totalOwed = Number(loan.currentBalance || 0)
  if (totalOwed <= 0) totalOwed = principal + interestCharges
  let monthly = Number(loan.monthlyDeduction || 0)
  if (monthly <= 0) monthly = totalOwed / duration
  const interestTotal = Math.max(0, totalOwed - principal)
  const monthlyRate = loan.chargeInterest
    ? Number(loan.annualInterestRate || 0) / 100 / 12
    : 0
  const compound =
    Boolean(loan.chargeInterest) &&
    loan.interestType === 'Compound Interest' &&
    monthlyRate > 0
  let remainingPrincipal = principal
  let remainingTotal = totalOwed
  const out: Row[] = []
  for (let period = 1; period <= duration; period++) {
    let interest: number
    if (compound) interest = remainingPrincipal * monthlyRate
    else if (period === duration)
      interest = Math.max(0, remainingTotal - remainingPrincipal)
    else interest = interestTotal / duration
    let principalPart: number
    let payment: number
    if (period === duration) {
      principalPart = remainingPrincipal
      payment = principalPart + interest
    } else {
      payment = monthly
      principalPart = Math.min(
        Math.max(0, payment - interest),
        remainingPrincipal,
      )
      payment = principalPart + interest
    }
    remainingPrincipal = Math.max(0, remainingPrincipal - principalPart)
    remainingTotal = Math.max(0, remainingTotal - payment)
    out.push({
      period,
      scheduleDate: addMonths(String(loan.deductionStarts || ''), period - 1),
      monthlyPayment: round2(payment),
      principalPayment: round2(principalPart),
      interestPayment: round2(interest),
      principalBalance: round2(remainingPrincipal),
      interestPlusPrincipalBalance: round2(remainingTotal),
    })
  }
  return out
}

async function submitApprovals() {
  if (busy.value || !selectedIds.value.size) return
  busy.value = true
  error.value = ''
  const approve = approvalType.value === 'approve'
  try {
    let updated = 0
    for (const row of rows.value) {
      if (!selectedIds.value.has(row.id)) continue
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

watch(businessId, () => {
  void loadOptions()
  void load()
})
watch(employeeId, () => {
  if (config.mode === 'employee-grid') void load()
})
watch([month, year], () => {
  if (isPeriodMode.value) void load()
})

onMounted(async () => {
  await ensureBusiness()
  await loadPayMonth()
  Object.assign(bulkForm, blankForm(bulkFields.value))
  await loadOptions()
  await load()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">{{ config.title }}</h1>
        <p class="mt-2 text-sm text-ink-faint">{{ config.description }}</p>
      </div>
      <div class="flex flex-wrap gap-2">
        <BaseButton
          v-if="config.mode !== 'approvals' && !(config.initialize && !config.fields.some((f) => f.key === 'employeeId'))"
          icon="plus"
          :disabled="busy || loading || (config.mode === 'employee-grid' && !employeeId)"
          @click="openCreate"
        >
          Add {{ singularTitle }}
        </BaseButton>
      </div>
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

    <!-- Bulk apply bar (bonus & one-time allowance / one-time deduction) -->
    <section
      v-if="config.mode === 'bulk-period'"
      class="rounded-xl border border-line bg-surface p-5 shadow-sm"
    >
      <h2 class="text-sm font-semibold text-ink">Apply to all employees</h2>
      <p class="mt-1 text-xs text-ink-faint">
        Creates the same entry for every employee in the selected period, as in
        the legacy screen.
      </p>
      <div class="mt-4 grid gap-4 sm:grid-cols-3 lg:grid-cols-4">
        <FormField
          v-for="field in bulkFields"
          :key="field.key"
          :label="field.label"
          :required="field.required"
        >
          <SelectInput
            v-if="field.type === 'select'"
            v-model="bulkForm[field.key]"
            :options="fieldOptions(field)"
            :placeholder="`Select ${field.label.toLowerCase()}…`"
          />
          <label
            v-else-if="field.type === 'boolean'"
            class="flex items-center gap-2 text-sm text-ink-soft"
          >
            <input
              v-model="bulkForm[field.key]"
              type="checkbox"
              class="h-4 w-4 rounded border-line"
            />
            {{ bulkForm[field.key] ? 'Yes' : 'No' }}
          </label>
          <TextInput
            v-else
            v-model="bulkForm[field.key]"
            type="number"
            :min="field.min"
            :max="field.max"
            :step="field.step"
            :disabled="fieldLocked(field, bulkForm)"
          />
        </FormField>
      </div>
      <p v-if="bulkError" role="alert" class="mt-3 text-xs text-rose-600">{{ bulkError }}</p>
      <div class="mt-4 flex justify-end">
        <BaseButton :disabled="busy || loading || !month || !year" @click="applyToAll">
          {{ busy ? 'Applying…' : 'Apply to all' }}
        </BaseButton>
      </div>
    </section>

    <!-- Approvals bar (legacy loan approvals) -->
    <section
      v-if="config.mode === 'approvals'"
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
        <BaseButton
          :disabled="busy || loading || !selectedIds.size"
          @click="submitApprovals"
        >
          {{ busy ? 'Submitting…' : `Submit (${selectedIds.size} selected)` }}
        </BaseButton>
      </div>
      <p class="mt-2 text-xs text-ink-faint">
        Expand a row to preview its repayment schedule. Approving generates the
        schedule used by deductions and amortization.
      </p>
    </section>

    <section
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
      :aria-busy="loading"
    >
      <div
        class="flex flex-wrap items-end gap-3 border-b border-line p-4 sm:px-5"
      >
        <FormField v-if="config.mode === 'employee-grid'" label="Employee" required>
          <div class="w-72 max-w-full">
            <SelectInput
              v-model="employeeId"
              :options="options.employees.map((o) => ({ value: o.id, label: o.name }))"
              placeholder="Select an employee…"
            />
          </div>
        </FormField>
        <template v-if="isPeriodMode">
          <FormField label="Month" required>
            <div class="w-44">
              <SelectInput
                :model-value="month"
                :options="peopleMonthOptions"
                placeholder="Select month…"
                @update:model-value="month = $event === '' ? '' : Number($event)"
              />
            </div>
          </FormField>
          <FormField label="Year" required>
            <div class="w-28">
              <TextInput
                v-model="year"
                type="number"
                :min="1900"
                :max="2999"
                step="1"
              />
            </div>
          </FormField>
          <BaseButton
            v-if="config.initialize"
            variant="secondary"
            icon="arrow-path"
            :disabled="busy || loading || !month || !year || !optionsLoaded"
            @click="initializeMonth"
          >
            Initialize {{ month ? monthName(month) : 'month' }}
          </BaseButton>
        </template>
        <FormField label="Search records">
          <div class="w-64 max-w-full">
            <TextInput v-model="search" type="search" placeholder="Search…" />
          </div>
        </FormField>
        <p v-if="config.mode === 'employee-grid' && employeeLabel" class="pb-2 text-xs text-ink-faint">
          Showing records for <span class="font-semibold text-ink">{{ employeeLabel }}</span>
        </p>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} record(s)
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[760px] text-left text-xs">
          <caption class="sr-only">{{ config.title }}</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th v-if="config.mode === 'approvals'" class="w-10 px-3 py-3">
                <input
                  type="checkbox"
                  aria-label="Select all pending loans"
                  :checked="visibleRows.length > 0 && selectedIds.size === visibleRows.length"
                  @change="toggleSelectAll"
                />
              </th>
              <th v-if="config.mode === 'approvals'" class="w-10 px-3 py-3" />
              <th
                v-for="column in config.columns"
                :key="column.key"
                class="px-4 py-3"
                :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
              >
                {{ column.label }}
              </th>
              <th v-if="config.mode !== 'approvals'" class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="12" role="status" class="p-10 text-center text-ink-faint">
                Loading {{ config.title.toLowerCase() }}…
              </td>
            </tr>
            <template v-else>
              <template v-for="row in visibleRows" :key="row.id">
                <tr>
                  <td v-if="config.mode === 'approvals'" class="px-3 py-3">
                    <input
                      type="checkbox"
                      :aria-label="`Select loan for ${row.employeeName || ''}`"
                      :checked="selectedIds.has(row.id)"
                      @change="toggleSelection(row)"
                    />
                  </td>
                  <td v-if="config.mode === 'approvals'" class="px-3 py-3">
                    <button
                      type="button"
                      class="text-ink-faint transition hover:text-primary"
                      :aria-label="expandedId === row.id ? 'Hide repayment schedule' : 'Preview repayment schedule'"
                      @click="expandedId = expandedId === row.id ? '' : row.id"
                    >
                      <ChevronDown v-if="expandedId === row.id" :size="15" />
                      <ChevronRight v-else :size="15" />
                    </button>
                  </td>
                  <td
                    v-for="column in config.columns"
                    :key="column.key"
                    class="px-4 py-3"
                    :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
                  >
                    <Badge
                      v-if="column.type === 'status'"
                      :tone="statusTone(row[column.key])"
                      dot
                      size="sm"
                    >
                      {{ row[column.key] || '—' }}
                    </Badge>
                    <span v-else-if="column.key === 'employeeName'" class="font-medium text-ink">
                      {{ formatCell(row[column.key], column.type) }}
                    </span>
                    <span v-else>{{ formatCell(row[column.key], column.type) }}</span>
                  </td>
                  <td v-if="config.mode !== 'approvals'" class="px-5 py-3 text-right">
                    <BaseButton
                      variant="ghost"
                      size="sm"
                      :disabled="busy"
                      :aria-label="`Edit ${singularTitle.toLowerCase()} for ${row.employeeName || ''}`"
                      @click="openEdit(row)"
                    >
                      <Pencil :size="14" /> Edit
                    </BaseButton>
                    <BaseButton
                      variant="ghost"
                      size="sm"
                      class="!text-rose-600"
                      :disabled="busy"
                      :aria-label="`Delete ${singularTitle.toLowerCase()} for ${row.employeeName || ''}`"
                      @click="deleteTarget = row; deleteError = ''"
                    >
                      <Trash2 :size="14" /> Delete
                    </BaseButton>
                  </td>
                </tr>
                <tr v-if="config.mode === 'approvals' && expandedId === row.id">
                  <td colspan="13" class="bg-canvas/60 px-5 py-4">
                    <p class="mb-2 text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
                      Indicative repayment schedule — generated on approval
                    </p>
                    <table class="w-full min-w-[640px] text-left text-xs">
                      <thead class="text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
                        <tr>
                          <th class="px-3 py-2">Period</th>
                          <th class="px-3 py-2">Schedule date</th>
                          <th class="px-3 py-2 text-right">Monthly payment</th>
                          <th class="px-3 py-2 text-right">Principal</th>
                          <th class="px-3 py-2 text-right">Interest</th>
                          <th class="px-3 py-2 text-right">Principal balance</th>
                          <th class="px-3 py-2 text-right">Interest + principal</th>
                        </tr>
                      </thead>
                      <tbody class="divide-y divide-line">
                        <tr v-for="entry in previewSchedule(row)" :key="entry.period">
                          <td class="px-3 py-2">{{ entry.period }}</td>
                          <td class="px-3 py-2">{{ formatCell(entry.scheduleDate, 'date') }}</td>
                          <td class="px-3 py-2 text-right">{{ formatCell(entry.monthlyPayment, 'number') }}</td>
                          <td class="px-3 py-2 text-right">{{ formatCell(entry.principalPayment, 'number') }}</td>
                          <td class="px-3 py-2 text-right">{{ formatCell(entry.interestPayment, 'number') }}</td>
                          <td class="px-3 py-2 text-right">{{ formatCell(entry.principalBalance, 'number') }}</td>
                          <td class="px-3 py-2 text-right">{{ formatCell(entry.interestPlusPrincipalBalance, 'number') }}</td>
                        </tr>
                      </tbody>
                    </table>
                  </td>
                </tr>
              </template>
              <tr v-if="!visibleRows.length">
                <td colspan="12" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load records' : 'No records found' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : config.mode === 'employee-grid' && !employeeId
                          ? 'Select an employee to maintain their records.'
                          : 'Try another period or search, or add a record.'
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
      :title="`${editing ? 'Edit' : 'New'} ${singularTitle}`"
      width="max-w-2xl"
      @close="dialog = false"
    >
      <form class="grid gap-4 sm:grid-cols-2" @submit.prevent="save">
        <FormField
          v-for="field in config.fields"
          :key="field.key"
          :label="field.label"
          :required="field.required"
          :hint="field.hint"
          :class="field.span ? 'sm:col-span-2' : ''"
        >
          <SelectInput
            v-if="field.type === 'select'"
            v-model="form[field.key]"
            :options="fieldOptions(field)"
            :placeholder="`Select ${field.label.toLowerCase()}…`"
          />
          <label
            v-else-if="field.type === 'boolean'"
            class="flex items-center gap-2 text-sm text-ink-soft"
          >
            <input
              v-model="form[field.key]"
              type="checkbox"
              class="h-4 w-4 rounded border-line"
              :disabled="field.readOnly"
            />
            {{ form[field.key] ? 'Yes' : 'No' }}
          </label>
          <TextInput
            v-else
            v-model="form[field.key]"
            :type="field.type === 'number' ? 'number' : field.type === 'date' ? 'date' : 'text'"
            :min="field.min"
            :max="field.max"
            :step="field.step"
            :placeholder="field.placeholder"
            :disabled="field.readOnly || fieldLocked(field, form)"
          />
        </FormField>
        <p v-if="isLoans && !editing" class="text-xs text-ink-faint sm:col-span-2">
          New loans are saved as <span class="font-semibold text-ink">Pending</span> and are
          approved or rejected on the Employee Loans page.
        </p>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : 'Save' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete record"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete this {{ singularTitle.toLowerCase() }} record
        <span v-if="deleteTarget.employeeName">
          for {{ deleteTarget.employeeName }}
        </span>?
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
