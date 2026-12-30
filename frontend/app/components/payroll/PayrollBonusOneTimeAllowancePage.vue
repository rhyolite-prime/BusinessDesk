<script setup lang="ts">
import { Pencil, Trash2 } from '@lucide/vue'
import { peopleMonthOptions } from '../../features/payroll/people-config'

// Bonus & One-time Allowance: one-off bonus earnings for a pay period.
// Lists every entry captured for the selected period, with the legacy
// "apply to all employees" bar (the same earning for every employee) and
// a modal for individual entries. The employee is chosen with the
// searchable picker used across the ledger forms (kind="employees"),
// fed from the employee biodata records. Each row is either a fixed
// amount or a percentage of basic, locked against each other exactly as
// the legacy grids did — the backend enforces the same rule.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/bonus-onetime-allowances'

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

const monthName = (value: unknown) =>
  peopleMonthOptions.find((o) => o.value === Number(value))?.label || '—'
const formatMoney = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
    : '—'
}
const formatNumber = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
    : '—'
}
const formatBool = (value: unknown) => (value ? 'Yes' : 'No')

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')
const filterMonth = ref<number | ''>('')
const filterYear = ref<number | ''>('')

const employees = ref<Array<{ id: string; label: string }>>([])
const employeesError = ref('')
const allowanceTypes = ref<Array<{ id: string; name: string }>>([])

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

function currentPeriod() {
  const now = new Date()
  return { month: now.getMonth() + 1, year: now.getFullYear() }
}

function blankEntry(): Row {
  return {
    allowanceTypeId: allowanceTypes.value[0]?.id || '',
    isFixedAmount: true,
    amount: null,
    percentage: null,
    isTaxable: false,
    isSSF: false,
    isPF: false,
    allowanceDays: null,
  }
}

function blankForm(): Row {
  const period = currentPeriod()
  return {
    employeeId: '',
    month: filterMonth.value || period.month,
    year: filterYear.value || period.year,
    ...blankEntry(),
  }
}

// "Apply to all employees" bar state (the legacy applyToAll behaviour).
const bulkForm = reactive<Row>(blankEntry())
const bulkError = ref('')

const dialog = ref(false)
const editing = ref<Row | null>(null)
const form = reactive<Row>(blankForm())
const formError = ref('')
const deleteTarget = ref<Row | null>(null)
const deleteError = ref('')

const visibleRows = computed(() => {
  const term = search.value.trim().toLowerCase()
  if (!term) return rows.value
  return rows.value.filter((row) =>
    Object.values(row).some((value) =>
      String(value ?? '').toLowerCase().includes(term),
    ),
  )
})

async function loadEmployees(unit: string) {
  const all: Array<{ id: string; label: string }> = []
  let page = 1
  // The employee options endpoint allows read access without biodata write
  // rights, which is exactly what this picker (and the bulk bar) needs.
  // Its page size is capped at 100 server-side, so page in batches of 100.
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

async function loadAllowanceTypes() {
  const data = (await scopedRequest('/api/payroll/allowance-types')) as Row
  const raw = (data?.allowanceTypes as Row[]) || (data?.data as Row[]) || []
  return raw.map((r) => ({ id: String(r.id), name: String(r.name || '') }))
}

async function loadPayMonth() {
  try {
    const data = (await scopedRequest('/api/payroll/pay-month')) as Row
    if (data && Number.isFinite(Number(data.month)) && Number(data.month) >= 1) {
      filterMonth.value = Number(data.month)
      filterYear.value = Number(data.year)
      return
    }
  } catch {
    // The pay month is optional context; fall back to today's period.
  }
  const period = currentPeriod()
  filterMonth.value = period.month
  filterYear.value = period.year
}

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view bonus allowances.'
    rows.value = []
    return
  }
  const unit = businessId.value
  loading.value = true
  error.value = ''
  try {
    const params = new URLSearchParams()
    if (filterMonth.value) params.set('month', String(filterMonth.value))
    if (filterYear.value) params.set('year', String(filterYear.value))
    const qs = params.toString()
    const data = (await scopedRequest(qs ? `${apiBase}?${qs}` : apiBase)) as Row
    if (unit !== businessId.value) return
    rows.value = Array.isArray(data?.data) ? data.data : []
  } catch (e) {
    if (unit === businessId.value) {
      rows.value = []
      error.value = message(e)
    }
  } finally {
    if (unit === businessId.value) loading.value = false
  }
}

const numberOrZero = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n) ? n : 0
}

// Shared earning validation/body for the bulk bar and the modal: a fixed
// row carries an amount (percentage locked at zero), a percentage row
// carries a % of basic (amount locked at zero).
function entryBody(source: Row, fail: (msg: string) => void): Row | null {
  if (!String(source.allowanceTypeId || '').trim()) {
    fail('Select an earning type.')
    return null
  }
  const fixed = Boolean(source.isFixedAmount)
  const amount = numberOrZero(source.amount)
  const percentage = numberOrZero(source.percentage)
  if (fixed && !(amount > 0)) {
    fail('Amount must be greater than zero.')
    return null
  }
  if (!fixed && !(percentage > 0)) {
    fail('Percentage must be greater than zero.')
    return null
  }
  const allowanceDays = numberOrZero(source.allowanceDays)
  if (!Number.isInteger(allowanceDays) || allowanceDays < 0) {
    fail('Allowance days must be a whole number, zero or more.')
    return null
  }
  return {
    allowanceTypeId: source.allowanceTypeId,
    isFixedAmount: fixed,
    amount: fixed ? amount : 0,
    percentage: fixed ? 0 : percentage,
    isTaxable: Boolean(source.isTaxable),
    isSSF: Boolean(source.isSSF),
    isPF: Boolean(source.isPF),
    allowanceDays,
  }
}

async function applyToAll() {
  if (busy.value || loading.value) return
  bulkError.value = ''
  if (!filterMonth.value || !filterYear.value) {
    bulkError.value = 'Select a month and year above the list first.'
    return
  }
  const base = entryBody(bulkForm, (msg) => (bulkError.value = msg))
  if (!base) return
  if (!employees.value.length) {
    bulkError.value = employeesError.value
      ? `Employees could not be loaded: ${employeesError.value}`
      : 'No employees found in employee biodata for this business.'
    return
  }
  busy.value = true
  try {
    for (const employee of employees.value) {
      await scopedRequest(apiBase, {
        method: 'POST',
        body: {
          ...base,
          employeeId: employee.id,
          month: Number(filterMonth.value),
          year: Number(filterYear.value),
        },
      })
    }
    notice.value = `Applied to ${employees.value.length} employee(s) for ${monthName(filterMonth.value)} ${filterYear.value}.`
    await load()
  } catch (e) {
    bulkError.value = message(e)
  } finally {
    busy.value = false
  }
}

function openCreate() {
  editing.value = null
  formError.value = ''
  Object.assign(form, blankForm())
  dialog.value = true
}

function openEdit(row: Row) {
  editing.value = row
  formError.value = ''
  Object.assign(form, blankForm(), {
    employeeId: row.employeeId || '',
    month: row.month ?? '',
    year: row.year ?? '',
    allowanceTypeId: row.allowanceTypeId || '',
    isFixedAmount: Boolean(row.isFixedAmount),
    amount: row.amount ?? null,
    percentage: row.percentage ?? null,
    isTaxable: Boolean(row.isTaxable),
    isSSF: Boolean(row.isSSF),
    isPF: Boolean(row.isPF),
    allowanceDays: row.allowanceDays ?? null,
  })
  dialog.value = true
}

async function save() {
  if (busy.value) return
  formError.value = ''
  const fail = (msg: string) => (formError.value = msg)
  if (!form.employeeId) {
    fail('Select an employee.')
    return
  }
  const month = Number(form.month)
  if (!Number.isInteger(month) || month < 1 || month > 12) {
    fail('Select a month.')
    return
  }
  const year = Number(form.year)
  if (!Number.isInteger(year) || year < 1900 || year > 2999) {
    fail('Enter a valid year.')
    return
  }
  const base = entryBody(form, fail)
  if (!base) return
  busy.value = true
  try {
    const body: Row = { ...base, employeeId: form.employeeId, month, year }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Bonus allowance updated.'
    } else {
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Bonus allowance saved.'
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
    notice.value = 'Bonus allowance deleted.'
    deleteTarget.value = null
    await load()
  } catch (e) {
    deleteError.value = message(e)
  } finally {
    busy.value = false
  }
}

async function loadOptions(unit: string) {
  employeesError.value = ''
  try {
    const [emps, types] = await Promise.all([loadEmployees(unit), loadAllowanceTypes()])
    if (unit !== businessId.value) return
    employees.value = emps
    allowanceTypes.value = types
    if (!bulkForm.allowanceTypeId) bulkForm.allowanceTypeId = types[0]?.id || ''
  } catch (e) {
    // Surfaced in the modal/bar too: the page banner alone is cleared by
    // the records load, which previously hid an empty employee dropdown.
    if (unit === businessId.value) {
      error.value = message(e)
      employeesError.value = message(e)
    }
  }
}

watch(businessId, () => {
  void loadOptions(businessId.value)
  void load()
})

onMounted(async () => {
  await ensureBusiness()
  if (!businessId.value) return
  await loadPayMonth()
  await loadOptions(businessId.value)
  await load()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">Bonus &amp; One-time Allowance</h1>
        <p class="mt-2 text-sm text-ink-faint">
          One-off bonus earnings for a pay period. Use the bar below to apply
          the same earning to every employee, or add it to individuals.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New bonus entry
      </BaseButton>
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

    <!-- Bulk apply bar (legacy applyToAll) -->
    <section class="rounded-xl border border-line bg-surface p-5 shadow-sm">
      <h2 class="text-sm font-semibold text-ink">Apply to all employees</h2>
      <p class="mt-1 text-xs text-ink-faint">
        Creates the same entry for every employee in the selected period, as
        in the legacy screen.
      </p>
      <div class="mt-4 grid gap-4 sm:grid-cols-3 lg:grid-cols-4">
        <FormField label="Earning type" required>
          <SelectInput
            v-model="bulkForm.allowanceTypeId"
            :options="allowanceTypes.map((t) => ({ value: t.id, label: t.name }))"
            placeholder="Select earning type…"
          />
        </FormField>
        <FormField label="Fixed amount">
          <label class="flex items-center gap-2 py-2 text-sm text-ink-soft">
            <input v-model="bulkForm.isFixedAmount" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ bulkForm.isFixedAmount ? 'Yes' : 'No' }}
          </label>
        </FormField>
        <FormField label="Amount">
          <TextInput
            v-model="bulkForm.amount"
            type="number"
            min="0"
            step="0.01"
            placeholder="0.00"
            :disabled="!bulkForm.isFixedAmount"
          />
        </FormField>
        <FormField label="% of basic">
          <TextInput
            v-model="bulkForm.percentage"
            type="number"
            min="0"
            step="0.01"
            placeholder="0.00"
            :disabled="bulkForm.isFixedAmount"
          />
        </FormField>
        <FormField label="Taxable">
          <label class="flex items-center gap-2 py-2 text-sm text-ink-soft">
            <input v-model="bulkForm.isTaxable" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ bulkForm.isTaxable ? 'Yes' : 'No' }}
          </label>
        </FormField>
        <FormField label="SSF">
          <label class="flex items-center gap-2 py-2 text-sm text-ink-soft">
            <input v-model="bulkForm.isSSF" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ bulkForm.isSSF ? 'Yes' : 'No' }}
          </label>
        </FormField>
        <FormField label="PF">
          <label class="flex items-center gap-2 py-2 text-sm text-ink-soft">
            <input v-model="bulkForm.isPF" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ bulkForm.isPF ? 'Yes' : 'No' }}
          </label>
        </FormField>
        <FormField label="Allowance days">
          <TextInput v-model="bulkForm.allowanceDays" type="number" min="0" step="1" placeholder="0" />
        </FormField>
      </div>
      <p v-if="bulkError" role="alert" class="mt-3 text-xs text-rose-600">{{ bulkError }}</p>
      <div class="mt-4 flex justify-end">
        <BaseButton
          :disabled="busy || loading || !filterMonth || !filterYear"
          @click="applyToAll"
        >
          {{ busy ? 'Applying…' : 'Apply to all' }}
        </BaseButton>
      </div>
    </section>

    <section
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
      :aria-busy="loading"
    >
      <div class="flex flex-wrap items-end gap-3 border-b border-line p-4 sm:px-5">
        <FormField label="Month">
          <div class="w-44">
            <SelectInput
              :model-value="filterMonth"
              :options="peopleMonthOptions"
              placeholder="All months"
              @update:model-value="filterMonth = $event === '' ? '' : Number($event); void load()"
            />
          </div>
        </FormField>
        <FormField label="Year">
          <div class="w-28" @change="void load()">
            <TextInput v-model="filterYear" type="number" :min="1900" :max="2999" step="1" placeholder="All years" />
          </div>
        </FormField>
        <FormField label="Search records">
          <div class="w-64 max-w-full">
            <TextInput v-model="search" type="search" placeholder="Search employee, earning or amount…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} bonus entr{{ rows.length === 1 ? 'y' : 'ies' }}
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[1120px] text-left text-xs">
          <caption class="sr-only">Bonus and one-time allowances</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Period</th>
              <th class="px-4 py-3">Earning type</th>
              <th class="px-4 py-3 text-center">Fixed amount</th>
              <th class="px-4 py-3 text-right">Amount</th>
              <th class="px-4 py-3 text-right">% of basic</th>
              <th class="px-4 py-3 text-center">Taxable</th>
              <th class="px-4 py-3 text-center">SSF</th>
              <th class="px-4 py-3 text-center">PF</th>
              <th class="px-4 py-3 text-right">Allowance days</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="12" role="status" class="p-10 text-center text-ink-faint">
                Loading bonus allowances…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ monthName(row.month) }} {{ row.year || '' }}</td>
                <td class="px-4 py-3">{{ row.allowanceTypeName || '—' }}</td>
                <td class="px-4 py-3 text-center">{{ formatBool(row.isFixedAmount) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.amount) }}</td>
                <td class="px-4 py-3 text-right">{{ formatNumber(row.percentage) }}</td>
                <td class="px-4 py-3 text-center">{{ formatBool(row.isTaxable) }}</td>
                <td class="px-4 py-3 text-center">{{ formatBool(row.isSSF) }}</td>
                <td class="px-4 py-3 text-center">{{ formatBool(row.isPF) }}</td>
                <td class="px-4 py-3 text-right">{{ row.allowanceDays ?? '—' }}</td>
                <td class="px-5 py-3 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`Edit bonus for ${row.employeeName || ''}`"
                    @click="openEdit(row)"
                  >
                    <Pencil :size="14" /> Edit
                  </BaseButton>
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    :aria-label="`Delete bonus for ${row.employeeName || ''}`"
                    @click="deleteTarget = row; deleteError = ''"
                  >
                    <Trash2 :size="14" /> Delete
                  </BaseButton>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="12" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load bonus allowances' : 'No bonus entries yet' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : rows.length
                          ? 'No records match your search.'
                          : 'Use “Apply to all” above, or “New bonus entry” for an individual employee.'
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
      :title="`${editing ? 'Edit' : 'New'} bonus entry`"
      subtitle="Search and select the employee, then capture the one-off earning."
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
        <FormField label="Month" required>
          <SelectInput
            :model-value="form.month"
            :options="peopleMonthOptions"
            placeholder="Select month…"
            @update:model-value="form.month = $event === '' ? '' : Number($event)"
          />
        </FormField>
        <FormField label="Year" required>
          <TextInput v-model="form.year" type="number" :min="1900" :max="2999" step="1" placeholder="2026" />
        </FormField>
        <FormField label="Earning type" required>
          <SelectInput
            v-model="form.allowanceTypeId"
            :options="allowanceTypes.map((t) => ({ value: t.id, label: t.name }))"
            placeholder="Select earning type…"
          />
        </FormField>
        <FormField label="Fixed amount">
          <label class="flex items-center gap-2 py-2 text-sm text-ink-soft">
            <input v-model="form.isFixedAmount" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ form.isFixedAmount ? 'Yes' : 'No' }}
          </label>
        </FormField>
        <FormField label="Amount">
          <TextInput
            v-model="form.amount"
            type="number"
            min="0"
            step="0.01"
            placeholder="0.00"
            :disabled="!form.isFixedAmount"
          />
        </FormField>
        <FormField label="% of basic">
          <TextInput
            v-model="form.percentage"
            type="number"
            min="0"
            step="0.01"
            placeholder="0.00"
            :disabled="form.isFixedAmount"
          />
        </FormField>
        <FormField label="Allowance days">
          <TextInput v-model="form.allowanceDays" type="number" min="0" step="1" placeholder="0" />
        </FormField>
        <div class="flex flex-wrap items-end gap-6 sm:col-span-2">
          <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft">
            <input v-model="form.isTaxable" type="checkbox" class="h-4 w-4 rounded border-line" />
            Taxable
          </label>
          <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft">
            <input v-model="form.isSSF" type="checkbox" class="h-4 w-4 rounded border-line" />
            SSF
          </label>
          <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft">
            <input v-model="form.isPF" type="checkbox" class="h-4 w-4 rounded border-line" />
            PF
          </label>
        </div>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save bonus' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete bonus entry"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the {{ deleteTarget.allowanceTypeName || 'bonus' }} for
        {{ deleteTarget.employeeName || 'this employee' }}
        ({{ monthName(deleteTarget.month) }} {{ deleteTarget.year || '' }})?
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
