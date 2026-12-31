<script setup lang="ts">
import { Pencil, Trash2 } from '@lucide/vue'

// Employee Salary Info: lists every employee whose salary details have been
// created, with create/edit in a modal. The employee is chosen with the
// searchable picker used across the ledger forms (kind="employees"), fed
// from the employee biodata records. The API keeps one live record per
// employee, so saving a duplicate is rejected with a clear message here.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-salary-info'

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
const banks = ref<Array<{ id: string; name: string }>>([])
const branches = ref<Array<{ id: string; name: string }>>([])
const currencies = ref<Array<{ id: string; code: string; name: string }>>([])

// The modal form carries the whole salary-info record. Category / grade /
// notch classification is not edited here: it follows the employee biodata
// at save time, as in the legacy form.
function blankForm(): Row {
  return {
    employeeId: '',
    salaryType: 'Salaried',
    payType: 'Cheque',
    bankId: '',
    bankBranchId: '',
    accountNumber: '',
    previousSalary: null,
    monthlySalary: null,
    currentHourlyRate: null,
    dailyHours: 8,
    vacationDaysPaid: null,
    currencyId:
      currencies.value.find((c) => c.code === 'GHS')?.id ||
      currencies.value[0]?.id ||
      '',
    paysGraduatedTax: true,
    paysWithHoldingTax: false,
    withHoldingTaxRate: null,
  }
}

const dialog = ref(false)
const editing = ref<Row | null>(null)
const form = reactive<Row>(blankForm())
const formError = ref('')
const deleteTarget = ref<Row | null>(null)
const deleteError = ref('')

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)
const employeesError = ref('')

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

async function loadCatalogues(unit: string) {
  const [bankData, currencyData] = await Promise.all([
    request('/api/shared/banks', {
      query: { pageNo: 1, pageSize: 200, query: '', accountingUnitId: unit },
    }) as Promise<Row>,
    request('/api/shared/currencies', {
      query: { pageNo: 1, pageSize: 200 },
    }) as Promise<Row>,
  ])
  banks.value = ((bankData?.data as Row[]) || []).map((r) => ({
    id: String(r.id),
    name: String(r.name || ''),
  }))
  currencies.value = ((currencyData?.data as Row[]) || []).map((r) => ({
    id: String(r.id),
    code: String(r.code || ''),
    name: String(r.name || ''),
  }))
}

async function loadBranches(bankId: string) {
  branches.value = []
  if (!bankId) return
  try {
    const data = (await request(`/api/shared/banks/${bankId}/branches`, {
      query: { pageNo: 1, pageSize: 200, query: '', accountingUnitId: businessId.value },
    })) as Row
    branches.value = ((data?.data as Row[]) || []).map((r) => ({
      id: String(r.id),
      name: String(r.name || ''),
    }))
  } catch {
    branches.value = []
  }
}

function onBankChange(value: unknown) {
  form.bankId = value as string
  form.bankBranchId = ''
  void loadBranches(String(value || ''))
}

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view employee salary info.'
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
  branches.value = []
  dialog.value = true
}

function openEdit(row: Row) {
  editing.value = row
  formError.value = ''
  Object.assign(form, blankForm(), {
    employeeId: row.employeeId || '',
    salaryType: row.salaryType || 'Salaried',
    payType: row.payType || 'Cheque',
    bankId: row.bankId || '',
    bankBranchId: row.bankBranchId || '',
    accountNumber: row.accountNumber || '',
    previousSalary: row.previousSalary ?? null,
    monthlySalary: row.monthlySalary ?? null,
    currentHourlyRate: row.currentHourlyRate ?? null,
    dailyHours: row.dailyHours ?? 8,
    vacationDaysPaid: row.vacationDaysPaid ?? null,
    currencyId: row.currencyId || '',
    paysGraduatedTax: Boolean(row.paysGraduatedTax),
    paysWithHoldingTax: Boolean(row.paysWithHoldingTax),
    withHoldingTaxRate: row.withHoldingTaxRate ?? null,
  })
  branches.value = []
  void loadBranches(String(row.bankId || ''))
  dialog.value = true
}

const numberOrZero = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n) ? n : 0
}
const uuidOrNull = (value: unknown) => {
  const text = String(value ?? '').trim()
  return text ? text : null
}

async function save() {
  if (busy.value) return
  formError.value = ''
  if (!form.employeeId) {
    formError.value = 'Select an employee.'
    return
  }
  // One live salary-info record per employee: block assigning the record
  // to an employee who already has a different record (the employee is
  // editable in edit mode, so this also covers reassignment).
  if (
    rows.value.some(
      (r) =>
        String(r.employeeId) === String(form.employeeId) &&
        String(r.id) !== String(editing.value?.id ?? ''),
    )
  ) {
    formError.value = editing.value
      ? 'That employee already has salary info. Choose an employee without a record, or edit that record from the list.'
      : 'This employee already has salary info. Edit the existing record from the list instead.'
    return
  }
  if (!Number(form.monthlySalary)) {
    formError.value = 'Monthly salary is required.'
    return
  }
  if (!String(form.accountNumber || '').trim()) {
    formError.value = 'Account number is required.'
    return
  }
  if (!form.currencyId) {
    formError.value = 'Pay currency is required.'
    return
  }
  busy.value = true
  try {
    // Classification follows the employee biodata, as in the legacy form.
    // When the employee is unchanged on edit it falls back to the values
    // already on the record; for a newly assigned employee start empty.
    const sameEmployee =
      Boolean(editing.value) &&
      String(editing.value?.employeeId) === String(form.employeeId)
    let categoryId: unknown = sameEmployee
      ? editing.value?.employeeCategoryId ?? null
      : null
    let gradeId: unknown = sameEmployee
      ? editing.value?.employeeSalaryGradeId ?? null
      : null
    let notchId: unknown = sameEmployee
      ? editing.value?.employeeSalaryNotchId ?? null
      : null
    try {
      const employee = (await request(`/api/shared/employees/${form.employeeId}`, {
        query: { accountingUnitId: businessId.value },
      })) as Row
      categoryId = employee.categoryId ?? categoryId
      gradeId = employee.salaryGradeId ?? gradeId
      notchId = employee.salaryNotchId ?? notchId
    } catch {
      // Keep any existing classification if the lookup is unavailable.
    }
    const body: Row = {
      employeeId: form.employeeId,
      employeeCategoryId: uuidOrNull(categoryId),
      employeeSalaryGradeId: uuidOrNull(gradeId),
      employeeSalaryNotchId: uuidOrNull(notchId),
      salaryType: form.salaryType,
      payType: form.payType,
      bankId: uuidOrNull(form.bankId),
      bankBranchId: uuidOrNull(form.bankBranchId),
      currencyId: uuidOrNull(form.currencyId),
      accountNumber: String(form.accountNumber || '').trim(),
      previousSalary: numberOrZero(form.previousSalary),
      monthlySalary: Number(form.monthlySalary),
      currentHourlyRate: numberOrZero(form.currentHourlyRate),
      dailyHours: numberOrZero(form.dailyHours),
      vacationDaysPaid: numberOrZero(form.vacationDaysPaid),
      paysGraduatedTax: Boolean(form.paysGraduatedTax),
      paysWithHoldingTax: Boolean(form.paysWithHoldingTax),
      withHoldingTaxRate: numberOrZero(form.withHoldingTaxRate),
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Employee salary info updated.'
    } else {
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Employee salary info saved.'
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
    notice.value = 'Employee salary info deleted.'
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
    const [emps] = await Promise.all([loadEmployees(unit), loadCatalogues(unit)])
    if (unit !== businessId.value) return
    employees.value = emps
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
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee Salary Info</h1>
        <p class="mt-2 text-sm text-ink-faint">
          Salary details captured for each employee: salary type, pay type,
          bank account and currency.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New salary info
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
            <TextInput v-model="search" type="search" placeholder="Search employee, bank or account…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} employee(s) with salary info
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[980px] text-left text-xs">
          <caption class="sr-only">Employee salary info records</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Category</th>
              <th class="px-4 py-3">Grade / notch</th>
              <th class="px-4 py-3">Salary type</th>
              <th class="px-4 py-3">Pay type</th>
              <th class="px-4 py-3 text-right">Monthly salary</th>
              <th class="px-4 py-3">Currency</th>
              <th class="px-4 py-3">Bank · branch</th>
              <th class="px-4 py-3">Account number</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="11" role="status" class="p-10 text-center text-ink-faint">
                Loading employee salary info…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ row.employeeCategoryName || '—' }}</td>
                <td class="px-4 py-3">
                  {{ [row.salaryGradeName, row.salaryNotchName].filter(Boolean).join(' / ') || '—' }}
                </td>
                <td class="px-4 py-3">{{ row.salaryType || '—' }}</td>
                <td class="px-4 py-3">{{ row.payType || '—' }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.monthlySalary) }}</td>
                <td class="px-4 py-3">
                  {{ row.currencyCode || row.currencyName || '—' }}
                </td>
                <td class="px-4 py-3">
                  {{ [row.bankName, row.bankBranchName].filter(Boolean).join(' · ') || '—' }}
                </td>
                <td class="px-4 py-3">{{ row.accountNumber || '—' }}</td>
                <td class="px-5 py-3 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`Edit salary info for ${row.employeeName || ''}`"
                    @click="openEdit(row)"
                  >
                    <Pencil :size="14" /> Edit
                  </BaseButton>
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    :aria-label="`Delete salary info for ${row.employeeName || ''}`"
                    @click="deleteTarget = row; deleteError = ''"
                  >
                    <Trash2 :size="14" /> Delete
                  </BaseButton>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="11" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load salary info' : 'No salary info captured yet' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : rows.length
                          ? 'No records match your search.'
                          : 'Use “New salary info” to capture an employee’s salary details.'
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
      :title="`${editing ? 'Edit' : 'New'} salary info`"
      :subtitle="editing ? 'Salary details for the selected employee.' : 'Search and select the employee, then capture their salary details.'"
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
        <FormField label="Salary type" required>
          <SelectInput
            v-model="form.salaryType"
            :options="[
              { value: 'Salaried', label: 'Salaried' },
              { value: 'Hourly', label: 'Hourly' },
            ]"
          />
        </FormField>
        <FormField label="Pay type" required>
          <SelectInput
            v-model="form.payType"
            :options="[
              { value: 'Cheque', label: 'Cheque' },
              { value: 'Cash', label: 'Cash' },
              { value: 'Direct Deposit', label: 'Direct Deposit' },
              { value: 'Mobile Wallet', label: 'Mobile Wallet' },
            ]"
          />
        </FormField>
        <FormField label="Monthly salary" required>
          <TextInput v-model="form.monthlySalary" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <FormField label="Pay currency" required>
          <SelectInput
            v-model="form.currencyId"
            :options="currencies.map((c) => ({ value: c.id, label: `${c.name} (${c.code})` }))"
            placeholder="Select currency…"
          />
        </FormField>
        <FormField label="Previous salary">
          <TextInput v-model="form.previousSalary" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <FormField label="Current hourly rate">
          <TextInput v-model="form.currentHourlyRate" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <FormField label="Daily hours" :hint="form.salaryType !== 'Hourly' ? 'Applies to hourly-paid staff.' : undefined">
          <TextInput
            v-model="form.dailyHours"
            type="number"
            min="0"
            step="0.01"
            :disabled="form.salaryType !== 'Hourly'"
          />
        </FormField>
        <FormField label="Vacation days paid">
          <TextInput v-model="form.vacationDaysPaid" type="number" min="0" step="0.01" placeholder="0" />
        </FormField>
        <FormField label="Bank">
          <SelectInput
            :model-value="form.bankId"
            :options="banks.map((b) => ({ value: b.id, label: b.name }))"
            placeholder="Select bank…"
            @update:model-value="onBankChange"
          />
        </FormField>
        <FormField label="Bank branch">
          <SelectInput
            v-model="form.bankBranchId"
            :options="branches.map((b) => ({ value: b.id, label: b.name }))"
            placeholder="Select branch…"
            :disabled="!form.bankId"
          />
        </FormField>
        <FormField label="Account number" required>
          <TextInput v-model="form.accountNumber" type="text" placeholder="Account No" />
        </FormField>
        <div class="flex flex-wrap items-end gap-6 sm:col-span-2">
          <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft">
            <input v-model="form.paysGraduatedTax" type="checkbox" class="h-4 w-4 rounded border-line" />
            Pays graduated tax?
          </label>
          <label class="flex items-center gap-2 pb-2 text-sm text-ink-soft">
            <input v-model="form.paysWithHoldingTax" type="checkbox" class="h-4 w-4 rounded border-line" />
            Pays withholding tax?
          </label>
          <FormField v-if="form.paysWithHoldingTax" label="Withholding tax rate">
            <div class="w-44">
              <TextInput v-model="form.withHoldingTaxRate" type="number" min="0" step="0.01" placeholder="0" />
            </div>
          </FormField>
        </div>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save salary info' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete salary info"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the salary info for {{ deleteTarget.employeeName || 'this employee' }}?
        The employee will no longer appear in this list.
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
