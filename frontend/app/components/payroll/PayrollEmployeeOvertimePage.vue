<script setup lang="ts">
import { Pencil, Trash2 } from '@lucide/vue'
import { peopleMonthOptions } from '../../features/payroll/people-config'

// Employee Overtime: lists every entry on the overtime sheet, filtered
// by pay period (month/year, defaulting to the current pay month), with
// create/edit in a modal. The employee is chosen with the searchable
// picker used across the ledger forms (kind="employees"), fed from the
// employee biodata records. An employee may have several overtime rows.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-overtime'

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
const overtimeTypes = ref<Array<{ id: string; name: string }>>([])

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

function currentPeriod() {
  const now = new Date()
  return { month: now.getMonth() + 1, year: now.getFullYear() }
}

function blankForm(): Row {
  const period = currentPeriod()
  return {
    employeeId: '',
    month: filterMonth.value || period.month,
    year: filterYear.value || period.year,
    overtimeTypeId: overtimeTypes.value[0]?.id || '',
    overtimeHours: null,
    overtimeMinutes: null,
    taxable: false,
    jobDescription: '',
  }
}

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

async function loadOvertimeTypes() {
  const data = (await scopedRequest('/api/payroll/overtime-types')) as Row
  const raw = (data?.overtimeTypes as Row[]) || (data?.data as Row[]) || []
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
    error.value = 'Select a business to view employee overtime.'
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
    overtimeTypeId: row.overtimeTypeId || '',
    overtimeHours: row.overtimeHours ?? null,
    overtimeMinutes: row.overtimeMinutes ?? null,
    taxable: Boolean(row.taxable),
    jobDescription: row.jobDescription || '',
  })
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
  const month = Number(form.month)
  if (!Number.isInteger(month) || month < 1 || month > 12) {
    formError.value = 'Select a month.'
    return
  }
  const year = Number(form.year)
  if (!Number.isInteger(year) || year < 1900 || year > 2999) {
    formError.value = 'Enter a valid year.'
    return
  }
  if (!String(form.overtimeTypeId || '').trim()) {
    formError.value = 'Select an overtime type.'
    return
  }
  const overtimeHours = numberOrZero(form.overtimeHours)
  if (overtimeHours < 0 || overtimeHours > 10000) {
    formError.value = 'Hours must be between 0 and 10000.'
    return
  }
  const overtimeMinutes = numberOrZero(form.overtimeMinutes)
  if (overtimeMinutes < 0 || overtimeMinutes > 60) {
    formError.value = 'Minutes must be between 0 and 60.'
    return
  }
  const jobDescription = String(form.jobDescription || '').trim()
  if (jobDescription.length > 350) {
    formError.value = 'Task performed must be 350 characters or fewer.'
    return
  }
  busy.value = true
  try {
    const body: Row = {
      employeeId: form.employeeId,
      month,
      year,
      overtimeTypeId: form.overtimeTypeId,
      overtimeHours,
      overtimeMinutes,
      taxable: Boolean(form.taxable),
      jobDescription,
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Overtime updated.'
    } else {
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Overtime saved.'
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
    notice.value = 'Overtime deleted.'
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
    const [emps, types] = await Promise.all([loadEmployees(unit), loadOvertimeTypes()])
    if (unit !== businessId.value) return
    employees.value = emps
    overtimeTypes.value = types
  } catch (e) {
    // Surfaced in the modal too: the page banner alone is cleared by the
    // records load, which previously hid an empty employee dropdown.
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
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee Overtime</h1>
        <p class="mt-2 text-sm text-ink-faint">
          Overtime timesheets for a pay period: type, hours, minutes and
          the task performed.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New overtime entry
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
            <TextInput v-model="search" type="search" placeholder="Search employee, type or task…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} overtime entr{{ rows.length === 1 ? 'y' : 'ies' }}
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[1020px] text-left text-xs">
          <caption class="sr-only">Employee overtime</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Period</th>
              <th class="px-4 py-3">Overtime type</th>
              <th class="px-4 py-3 text-right">Hours</th>
              <th class="px-4 py-3 text-right">Minutes</th>
              <th class="px-4 py-3 text-center">Taxable</th>
              <th class="px-4 py-3">Task performed</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="9" role="status" class="p-10 text-center text-ink-faint">
                Loading employee overtime…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ monthName(row.month) }} {{ row.year || '' }}</td>
                <td class="px-4 py-3">{{ row.overtimeTypeName || '—' }}</td>
                <td class="px-4 py-3 text-right">{{ formatNumber(row.overtimeHours) }}</td>
                <td class="px-4 py-3 text-right">{{ formatNumber(row.overtimeMinutes) }}</td>
                <td class="px-4 py-3 text-center">{{ formatBool(row.taxable) }}</td>
                <td class="px-4 py-3">{{ row.jobDescription || '—' }}</td>
                <td class="px-5 py-3 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`Edit overtime for ${row.employeeName || ''}`"
                    @click="openEdit(row)"
                  >
                    <Pencil :size="14" /> Edit
                  </BaseButton>
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    :aria-label="`Delete overtime for ${row.employeeName || ''}`"
                    @click="deleteTarget = row; deleteError = ''"
                  >
                    <Trash2 :size="14" /> Delete
                  </BaseButton>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="9" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load overtime' : 'No overtime entries yet' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : rows.length
                          ? 'No records match your search.'
                          : 'Use “New overtime entry” to add an employee to the overtime sheet.'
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
      :title="`${editing ? 'Edit' : 'New'} overtime entry`"
      subtitle="Search and select the employee, then capture the overtime."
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
        <FormField label="Overtime type" required>
          <SelectInput
            v-model="form.overtimeTypeId"
            :options="overtimeTypes.map((t) => ({ value: t.id, label: t.name }))"
            placeholder="Select overtime type…"
          />
        </FormField>
        <div class="grid grid-cols-2 gap-4">
          <FormField label="Hours">
            <TextInput v-model="form.overtimeHours" type="number" min="0" step="0.01" placeholder="0.00" />
          </FormField>
          <FormField label="Minutes">
            <TextInput v-model="form.overtimeMinutes" type="number" min="0" max="60" step="0.01" placeholder="0.00" />
          </FormField>
        </div>
        <FormField label="Task performed" class="sm:col-span-2">
          <TextInput v-model="form.jobDescription" type="text" placeholder="Task performed" maxlength="350" />
        </FormField>
        <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft sm:col-span-2">
          <input v-model="form.taxable" type="checkbox" class="h-4 w-4 rounded border-line" />
          Taxable
        </label>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save overtime' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete overtime entry"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the overtime entry for
        {{ deleteTarget.employeeName || 'this employee' }}
        ({{ monthName(deleteTarget.month) }} {{ deleteTarget.year || '' }},
        {{ formatNumber(deleteTarget.overtimeHours) }}h)?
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
