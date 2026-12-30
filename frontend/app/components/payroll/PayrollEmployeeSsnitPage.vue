<script setup lang="ts">
import { Pencil, Trash2 } from '@lucide/vue'

// Employee SSNIT: lists every employee who has been given SSNIT details,
// with create/edit in a modal. The employee is chosen with the searchable
// picker used across the ledger forms (kind="employees"), fed from the
// employee biodata records. Each employee has at most one live SSNIT
// record, so the picker lists every biodata employee and the duplicate
// is blocked at save time.

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-ssnit'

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

const formatPct = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? `${n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })}%`
    : '—'
}
// Employer / employee rate pair for a contribution group; groups the
// employee does not pay into read as such instead of showing stale rates.
const ratePair = (pay: unknown, employer: unknown, employee: unknown) =>
  pay ? `${formatPct(employer)} / ${formatPct(employee)}` : 'Not paid'

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')

const employees = ref<Array<{ id: string; label: string }>>([])
const employeesError = ref('')

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

function blankForm(): Row {
  return {
    employeeId: '',
    socialSecurityNo: '',
    paySocialSecurityFund: false,
    socialSecurityFundEmployerContribution: null,
    socialSecurityFundEmployeeContribution: null,
    payProvidentFund: false,
    providentFundEmployerContribution: null,
    providentFundEmployeeContribution: null,
    paySecondProvidentFund: false,
    secondProvidentFundEmployerContribution: null,
    secondProvidentFundEmployeeContribution: null,
    paySuperAnnuation: false,
    superAnnuationEmployerContribution: null,
    superAnnuationEmployeeContribution: null,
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

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view employee SSNIT.'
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
    socialSecurityNo: row.socialSecurityNo || '',
    paySocialSecurityFund: Boolean(row.paySocialSecurityFund),
    socialSecurityFundEmployerContribution:
      row.socialSecurityFundEmployerContribution ?? null,
    socialSecurityFundEmployeeContribution:
      row.socialSecurityFundEmployeeContribution ?? null,
    payProvidentFund: Boolean(row.payProvidentFund),
    providentFundEmployerContribution: row.providentFundEmployerContribution ?? null,
    providentFundEmployeeContribution: row.providentFundEmployeeContribution ?? null,
    paySecondProvidentFund: Boolean(row.paySecondProvidentFund),
    secondProvidentFundEmployerContribution:
      row.secondProvidentFundEmployerContribution ?? null,
    secondProvidentFundEmployeeContribution:
      row.secondProvidentFundEmployeeContribution ?? null,
    paySuperAnnuation: Boolean(row.paySuperAnnuation),
    superAnnuationEmployerContribution: row.superAnnuationEmployerContribution ?? null,
    superAnnuationEmployeeContribution: row.superAnnuationEmployeeContribution ?? null,
  })
  dialog.value = true
}

const numberOrZero = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n) ? n : 0
}
const contributionOrError = (value: unknown): number | null =>
  numberOrZero(value) < 0 ? null : numberOrZero(value)

async function save() {
  if (busy.value) return
  formError.value = ''
  if (!form.employeeId) {
    formError.value = 'Select an employee.'
    return
  }
  // One live SSNIT record per employee: block assigning the record to an
  // employee who already has a different record (the employee is editable
  // in edit mode, so this also covers reassignment).
  if (
    rows.value.some(
      (r) =>
        String(r.employeeId) === String(form.employeeId) &&
        String(r.id) !== String(editing.value?.id ?? ''),
    )
  ) {
    formError.value = editing.value
      ? 'That employee already has SSNIT details. Choose an employee without a record, or edit that record from the list.'
      : 'This employee already has SSNIT details. Edit the existing record from the list instead.'
    return
  }
  if (!String(form.socialSecurityNo || '').trim()) {
    formError.value = 'Social security number is required.'
    return
  }
  const body: Row = {
    employeeId: form.employeeId,
    socialSecurityNo: String(form.socialSecurityNo).trim(),
    paySocialSecurityFund: Boolean(form.paySocialSecurityFund),
    socialSecurityFundEmployerContribution: contributionOrError(
      form.socialSecurityFundEmployerContribution,
    ),
    socialSecurityFundEmployeeContribution: contributionOrError(
      form.socialSecurityFundEmployeeContribution,
    ),
    payProvidentFund: Boolean(form.payProvidentFund),
    providentFundEmployerContribution: contributionOrError(
      form.providentFundEmployerContribution,
    ),
    providentFundEmployeeContribution: contributionOrError(
      form.providentFundEmployeeContribution,
    ),
    paySecondProvidentFund: Boolean(form.paySecondProvidentFund),
    secondProvidentFundEmployerContribution: contributionOrError(
      form.secondProvidentFundEmployerContribution,
    ),
    secondProvidentFundEmployeeContribution: contributionOrError(
      form.secondProvidentFundEmployeeContribution,
    ),
    paySuperAnnuation: Boolean(form.paySuperAnnuation),
    superAnnuationEmployerContribution: contributionOrError(
      form.superAnnuationEmployerContribution,
    ),
    superAnnuationEmployeeContribution: contributionOrError(
      form.superAnnuationEmployeeContribution,
    ),
  }
  if (Object.values(body).includes(null)) {
    formError.value = 'Contributions must be zero or more.'
    return
  }
  busy.value = true
  try {
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Employee SSNIT updated.'
    } else {
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Employee SSNIT saved.'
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
    notice.value = 'Employee SSNIT deleted.'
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
    const emps = await loadEmployees(unit)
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
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee SSNIT</h1>
        <p class="mt-2 text-sm text-ink-faint">
          SSNIT numbers and contribution rates per employee.
        </p>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New SSNIT record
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
            <TextInput v-model="search" type="search" placeholder="Search employee or SSNIT number…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} SSNIT record(s)
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[1080px] text-left text-xs">
          <caption class="sr-only">Employee SSNIT</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Social security no</th>
              <th class="px-4 py-3 text-right">SSF (Er / Ee)</th>
              <th class="px-4 py-3 text-right">Provident fund (Er / Ee)</th>
              <th class="px-4 py-3 text-right">2nd PF (Er / Ee)</th>
              <th class="px-4 py-3 text-right">Superannuation (Er / Ee)</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="8" role="status" class="p-10 text-center text-ink-faint">
                Loading employee SSNIT…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ row.socialSecurityNo || '—' }}</td>
                <td class="px-4 py-3 text-right">
                  {{ ratePair(row.paySocialSecurityFund, row.socialSecurityFundEmployerContribution, row.socialSecurityFundEmployeeContribution) }}
                </td>
                <td class="px-4 py-3 text-right">
                  {{ ratePair(row.payProvidentFund, row.providentFundEmployerContribution, row.providentFundEmployeeContribution) }}
                </td>
                <td class="px-4 py-3 text-right">
                  {{ ratePair(row.paySecondProvidentFund, row.secondProvidentFundEmployerContribution, row.secondProvidentFundEmployeeContribution) }}
                </td>
                <td class="px-4 py-3 text-right">
                  {{ ratePair(row.paySuperAnnuation, row.superAnnuationEmployerContribution, row.superAnnuationEmployeeContribution) }}
                </td>
                <td class="px-5 py-3 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`Edit SSNIT for ${row.employeeName || ''}`"
                    @click="openEdit(row)"
                  >
                    <Pencil :size="14" /> Edit
                  </BaseButton>
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    :aria-label="`Delete SSNIT for ${row.employeeName || ''}`"
                    @click="deleteTarget = row; deleteError = ''"
                  >
                    <Trash2 :size="14" /> Delete
                  </BaseButton>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="8" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load SSNIT records' : 'No SSNIT records captured yet' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : rows.length
                          ? 'No records match your search.'
                          : 'Use “New SSNIT record” to capture an employee’s SSNIT details.'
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
      :title="`${editing ? 'Edit' : 'New'} SSNIT record`"
      subtitle="Search and select the employee, then capture the SSNIT number and contribution rates."
      width="max-w-2xl"
      @close="dialog = false"
    >
      <form class="grid gap-4" @submit.prevent="save">
        <FormField
          label="Employee"
          required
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
        <FormField label="Social security no" required>
          <TextInput v-model="form.socialSecurityNo" type="text" placeholder="SSNIT number" />
        </FormField>

        <section class="rounded-xl border border-line p-4">
          <div class="flex flex-wrap items-center justify-between gap-3">
            <h3 class="text-sm font-semibold text-ink">Social Security Fund</h3>
            <label class="flex items-center gap-2 text-sm text-ink-soft">
              <input v-model="form.paySocialSecurityFund" type="checkbox" class="h-4 w-4 rounded border-line" />
              Pay Social Security Fund?
            </label>
          </div>
          <div class="mt-4 grid gap-4 sm:grid-cols-2">
            <FormField label="Employer contribution (%)">
              <TextInput v-model="form.socialSecurityFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySocialSecurityFund" />
            </FormField>
            <FormField label="Employee contribution (%)">
              <TextInput v-model="form.socialSecurityFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySocialSecurityFund" />
            </FormField>
          </div>
        </section>

        <section class="rounded-xl border border-line p-4">
          <div class="flex flex-wrap items-center justify-between gap-3">
            <h3 class="text-sm font-semibold text-ink">Provident Fund</h3>
            <label class="flex items-center gap-2 text-sm text-ink-soft">
              <input v-model="form.payProvidentFund" type="checkbox" class="h-4 w-4 rounded border-line" />
              Pay Provident Fund?
            </label>
          </div>
          <div class="mt-4 grid gap-4 sm:grid-cols-2">
            <FormField label="Employer contribution (%)">
              <TextInput v-model="form.providentFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.payProvidentFund" />
            </FormField>
            <FormField label="Employee contribution (%)">
              <TextInput v-model="form.providentFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.payProvidentFund" />
            </FormField>
          </div>
        </section>

        <section class="rounded-xl border border-line p-4">
          <div class="flex flex-wrap items-center justify-between gap-3">
            <h3 class="text-sm font-semibold text-ink">Second Provident Fund</h3>
            <label class="flex items-center gap-2 text-sm text-ink-soft">
              <input v-model="form.paySecondProvidentFund" type="checkbox" class="h-4 w-4 rounded border-line" />
              Pay Second Provident Fund?
            </label>
          </div>
          <div class="mt-4 grid gap-4 sm:grid-cols-2">
            <FormField label="Employer contribution (%)">
              <TextInput v-model="form.secondProvidentFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySecondProvidentFund" />
            </FormField>
            <FormField label="Employee contribution (%)">
              <TextInput v-model="form.secondProvidentFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySecondProvidentFund" />
            </FormField>
          </div>
        </section>

        <section class="rounded-xl border border-line p-4">
          <div class="flex flex-wrap items-center justify-between gap-3">
            <h3 class="text-sm font-semibold text-ink">Superannuation</h3>
            <label class="flex items-center gap-2 text-sm text-ink-soft">
              <input v-model="form.paySuperAnnuation" type="checkbox" class="h-4 w-4 rounded border-line" />
              Pay Superannuation?
            </label>
          </div>
          <div class="mt-4 grid gap-4 sm:grid-cols-2">
            <FormField label="Employer contribution (%)">
              <TextInput v-model="form.superAnnuationEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySuperAnnuation" />
            </FormField>
            <FormField label="Employee contribution (%)">
              <TextInput v-model="form.superAnnuationEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" :disabled="!form.paySuperAnnuation" />
            </FormField>
          </div>
        </section>

        <p v-if="formError" role="alert" class="text-xs text-rose-600">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save SSNIT record' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete SSNIT record"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the SSNIT record for
        {{ deleteTarget.employeeName || 'this employee' }}
        ({{ deleteTarget.socialSecurityNo || 'no SSNIT number' }})?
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
