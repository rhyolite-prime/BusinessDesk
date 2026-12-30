<script setup lang="ts">
import { Pencil, Trash2 } from '@lucide/vue'

// Employee Deductions: lists every deduction given to employees, with
// create/edit in a modal. The employee is chosen with the searchable
// picker used across the ledger forms (kind="employees"), fed from the
// employee biodata records. An employee may have several deduction rows.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-deductions'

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

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')

const employees = ref<Array<{ id: string; label: string }>>([])
const employeesError = ref('')
const deductionTypes = ref<Array<{ id: string; name: string }>>([])

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

function blankForm(): Row {
  return {
    employeeId: '',
    deductionTypeId: deductionTypes.value[0]?.id || '',
    amount: null,
    employerAmount: null,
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

async function loadDeductionTypes() {
  const data = (await scopedRequest('/api/payroll/deduction-types')) as Row
  const raw = (data?.deductionTypes as Row[]) || (data?.data as Row[]) || []
  return raw.map((r) => ({ id: String(r.id), name: String(r.name || '') }))
}

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view employee deductions.'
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
    deductionTypeId: row.deductionTypeId || '',
    amount: row.amount ?? null,
    employerAmount: row.employerAmount ?? null,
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
  if (!String(form.deductionTypeId || '').trim()) {
    formError.value = 'Select a deduction type.'
    return
  }
  if (form.amount === null || form.amount === '') {
    formError.value = 'Amount is required.'
    return
  }
  const amount = Number(form.amount)
  if (!Number.isFinite(amount) || amount < 0) {
    formError.value = 'Amount must be zero or more.'
    return
  }
  const employerAmount = numberOrZero(form.employerAmount)
  if (employerAmount < 0) {
    formError.value = 'Employer amount must be zero or more.'
    return
  }
  busy.value = true
  try {
    const body: Row = {
      employeeId: form.employeeId,
      deductionTypeId: form.deductionTypeId,
      amount,
      employerAmount,
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Employee deduction updated.'
    } else {
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Employee deduction saved.'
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
    notice.value = 'Employee deduction deleted.'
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
    const [emps, types] = await Promise.all([loadEmployees(unit), loadDeductionTypes()])
    if (unit !== businessId.value) return
    employees.value = emps
    deductionTypes.value = types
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
  await loadOptions(businessId.value)
  await load()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee Deductions</h1>
        <p class="mt-2 text-sm text-ink-faint">
          Deductions given to employees, with the employer share where one
          applies.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New deduction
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
        <FormField label="Search records">
          <div class="w-72 max-w-full">
            <TextInput v-model="search" type="search" placeholder="Search employee, deduction or amount…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} deduction(s)
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[820px] text-left text-xs">
          <caption class="sr-only">Employee deductions</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Deduction type</th>
              <th class="px-4 py-3 text-right">Amount</th>
              <th class="px-4 py-3 text-right">Employer amount</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="6" role="status" class="p-10 text-center text-ink-faint">
                Loading employee deductions…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ row.deductionTypeName || '—' }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.amount) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.employerAmount) }}</td>
                <td class="px-5 py-3 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`Edit deduction for ${row.employeeName || ''}`"
                    @click="openEdit(row)"
                  >
                    <Pencil :size="14" /> Edit
                  </BaseButton>
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    :aria-label="`Delete deduction for ${row.employeeName || ''}`"
                    @click="deleteTarget = row; deleteError = ''"
                  >
                    <Trash2 :size="14" /> Delete
                  </BaseButton>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="6" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load deductions' : 'No deductions captured yet' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : rows.length
                          ? 'No records match your search.'
                          : 'Use “New deduction” to give an employee a deduction.'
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
      :title="`${editing ? 'Edit' : 'New'} deduction`"
      subtitle="Search and select the employee, then capture the deduction."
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
        <FormField label="Deduction type" required>
          <SelectInput
            v-model="form.deductionTypeId"
            :options="deductionTypes.map((t) => ({ value: t.id, label: t.name }))"
            placeholder="Select deduction type…"
          />
        </FormField>
        <FormField label="Amount" required>
          <TextInput v-model="form.amount" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <FormField label="Employer amount">
          <TextInput v-model="form.employerAmount" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save deduction' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete deduction"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the {{ deleteTarget.deductionTypeName || 'deduction' }} for
        {{ deleteTarget.employeeName || 'this employee' }}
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
