<script setup lang="ts">
import {
  blankEmployee,
  employeeFields,
  employeeName,
  employeeOptionLists,
  employeePayload,
  type EmployeeField,
  type EmployeeOptionsKey,
  type EmployeeOption,
  type EmployeeRecord,
  type EmployeeSummary,
  type EmployeeValue,
} from '../features/employees/fields'

const request = useRequestFetch(),
  { user } = useBusinessDeskAuth()
const canWrite = ref(false)
const endpoint: string = '/api/shared/employees'
const rows = ref<EmployeeSummary[]>([]),
  page = ref(1),
  total = ref(0),
  search = ref(''),
  loading = ref(false),
  busy = ref(false),
  error = ref(''),
  formError = ref(''),
  notice = ref('')
const dialog = ref(false),
  readOnly = ref(false),
  editing = ref<EmployeeRecord | null>(null),
  deletion = ref<EmployeeSummary | null>(null)
const form = reactive(blankEmployee()),
  arrayText = reactive<Record<string, string>>({})
const step = ref(0),
  optionsLoading = ref(false),
  optionError = ref('')
const steps = [
  {
    title: 'Employment',
    description: 'Identity, role and current employee status.',
    groups: ['Employment'],
  },
  {
    title: 'Personal & contact',
    description: 'Personal details and the employee’s contact information.',
    groups: ['Personal', 'Contact'],
  },
  {
    title: 'Classifications & benefits',
    description: 'Required payroll setup classifications and health benefits.',
    groups: ['Classifications', 'Health & benefits'],
  },
] as const

interface SetupRow {
  id: string
  name?: string
  notch?: string
  salaryNotches?: SetupRow[]
}
type OptionMap = Record<EmployeeOptionsKey, EmployeeOption[]>
const emptyOptions = (): OptionMap => ({
  titles: [],
  genders: [],
  maritalStatuses: [],
  religions: [],
  nationalities: [],
  departments: [],
  categories: [],
  statuses: [],
  salaryGrades: [],
  salaryNotches: [],
  ranks: [],
})
const options = reactive<OptionMap>(emptyOptions()),
  salaryGrades = ref<SetupRow[]>([])
for (const [key, values] of Object.entries(employeeOptionLists)) {
  options[key as keyof typeof employeeOptionLists] = values.map((value) => ({
    value,
    label: value,
  }))
}

const currentFields = computed<readonly EmployeeField[]>(() =>
  employeeFields.filter((field) =>
    (steps[step.value].groups as readonly string[]).includes(field.group),
  ),
)
const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string; message?: string } })?.data
    ?.statusMessage ||
  (e as { data?: { message?: string } })?.data?.message ||
  'Request failed. Please retry.'
const identity = () => `${user.value?.accountId}:${user.value?.username}`
const { businessId, ensureBusiness } = useActiveBusiness()
const unitQuery = () => ({ accountingUnitId: businessId.value })
let generation = 0,
  lifecycle = 0,
  optionsGeneration = 0,
  formGeneration = 0

function rowsOf(value: unknown): SetupRow[] {
  if (Array.isArray(value)) return value as SetupRow[]
  if (value && typeof value === 'object') {
    const data = (value as { data?: unknown }).data
    if (Array.isArray(data)) return data as SetupRow[]
  }
  return []
}
function optionRows(rows: SetupRow[]): EmployeeOption[] {
  return rows.map((row) => ({ value: row.id, label: row.name || row.id }))
}
function refreshNotches() {
  const grade = salaryGrades.value.find(
    (row) => row.id === String(form.salaryGradeId || ''),
  )
  options.salaryNotches = (grade?.salaryNotches || []).map((notch) => ({
    value: notch.id,
    label: `${grade?.name || 'Salary grade'} — ${notch.notch || notch.id}`,
  }))
  // Do not erase an existing record's notch while its grade options are still
  // loading. Once the selected grade is known, filter the notch to that grade.
  if (
    grade &&
    form.salaryNotchId &&
    !options.salaryNotches.some((option) => option.value === form.salaryNotchId)
  )
    form.salaryNotchId = ''
}
function optionsFor(field: EmployeeField): EmployeeOption[] {
  const key = 'optionsKey' in field ? field.optionsKey : undefined
  if (!key) return []
  const optional = field.required
    ? []
    : [
        {
          value: '',
          label: field.nullable ? 'Not assigned' : 'Not specified',
        },
      ]
  return [...optional, ...options[key]]
}
function updateSelect(field: EmployeeField, value: unknown) {
  form[field.key] = value as EmployeeValue
  if (field.key === 'salaryGradeId') {
    form.salaryNotchId = ''
    refreshNotches()
  }
}
function resetForm(record?: EmployeeRecord | null) {
  Object.assign(form, blankEmployee())
  for (const field of employeeFields) {
    if (record) form[field.key] = (record[field.key] ?? '') as EmployeeValue
    if (field.kind === 'array')
      arrayText[field.key] = Array.isArray(form[field.key])
        ? (form[field.key] as string[]).join('\n')
        : ''
  }
  refreshNotches()
}

async function loadOptions() {
  const current = ++optionsGeneration,
    unit = businessId.value
  if (!unit) {
    optionError.value = 'Select a business to load employee setup options.'
    return
  }
  optionsLoading.value = true
  optionError.value = ''
  try {
    const [departments, categories, statuses, ranks, grades] =
      await Promise.all([
        request<unknown>('/api/shared/departments', { query: unitQuery() }),
        request<unknown>('/api/payroll/employee-categories', {
          query: unitQuery(),
        }),
        request<unknown>('/api/payroll/employee-statuses', {
          query: unitQuery(),
        }),
        request<unknown>('/api/payroll/employee-ranks', { query: unitQuery() }),
        request<unknown>('/api/payroll/salary-grades', { query: unitQuery() }),
      ])
    if (current !== optionsGeneration || unit !== businessId.value) return
    options.departments = optionRows(rowsOf(departments))
    options.categories = optionRows(rowsOf(categories))
    options.statuses = optionRows(rowsOf(statuses))
    options.ranks = optionRows(rowsOf(ranks))
    salaryGrades.value = rowsOf(grades)
    options.salaryGrades = optionRows(salaryGrades.value)
    refreshNotches()
  } catch (e) {
    if (current === optionsGeneration) {
      options.departments = []
      options.categories = []
      options.statuses = []
      options.ranks = []
      options.salaryGrades = []
      options.salaryNotches = []
      salaryGrades.value = []
      optionError.value = message(e)
    }
  } finally {
    if (current === optionsGeneration) optionsLoading.value = false
  }
}
async function previewEmployeeId(current: number) {
  const preview = await request<{ employeeIdentifier: string }>(
    '/api/shared/employees/next-number',
    { query: unitQuery() },
  )
  if (
    current === formGeneration &&
    dialog.value &&
    !editing.value &&
    !readOnly.value
  )
    form.employeeIdentifier = preview.employeeIdentifier
}
async function initializeCreate(current: number) {
  optionsLoading.value = true
  try {
    // Preview and catalog loading are independent: a missing setup catalog must
    // not prevent the configured Employee ID preview from being shown.
    await Promise.all([loadOptions(), previewEmployeeId(current)])
  } catch (e) {
    if (current === formGeneration) formError.value = message(e)
  } finally {
    if (current === formGeneration) optionsLoading.value = false
  }
}
async function load(next = page.value) {
  const current = ++generation,
    who = identity()
  page.value = next
  loading.value = true
  error.value = ''
  try {
    const data = await request<{
      data: EmployeeSummary[]
      totalCount: number
      capabilities: { canWrite: boolean }
    }>(endpoint, {
      query: {
        pageNo: next,
        pageSize: 20,
        query: search.value,
        ...unitQuery(),
      },
    })
    if (current !== generation || who !== identity()) return
    rows.value = data.data
    total.value = data.totalCount
    canWrite.value = data.capabilities.canWrite
    if (!rows.value.length && page.value > 1 && total.value) {
      await load(Math.ceil(total.value / 20))
      return
    }
  } catch (e) {
    if (current === generation && who === identity()) {
      canWrite.value = false
      rows.value = []
      total.value = 0
      error.value = message(e)
    }
  } finally {
    if (current === generation && who === identity()) loading.value = false
  }
}
async function open(row?: EmployeeSummary, view = false) {
  if (busy.value) return
  const life = lifecycle,
    who = identity(),
    current = ++formGeneration
  busy.value = true
  formError.value = ''
  error.value = ''
  try {
    const record = row
      ? await request<EmployeeRecord>(`${endpoint}/${row.id}`, {
          query: unitQuery(),
        })
      : null
    if (life !== lifecycle || who !== identity() || current !== formGeneration)
      return
    editing.value = record
    readOnly.value = view
    resetForm(record)
    step.value = 0
    dialog.value = true
    if (record) void loadOptions()
    else void initializeCreate(current)
  } catch (e) {
    if (life === lifecycle && who === identity() && current === formGeneration)
      error.value = message(e)
  } finally {
    if (life === lifecycle && who === identity() && current === formGeneration)
      busy.value = false
  }
}
function fieldMissing(field: EmployeeField): boolean {
  const value = form[field.key]
  if (
    field.key === 'employeeIdentifier' &&
    !editing.value &&
    !String(value || '').trim()
  )
    return false // The create service allocates a blank value atomically.
  if (field.kind === 'array')
    return !Array.isArray(value) || value.length === 0
  return value === null || value === undefined || !String(value).trim()
}
function validateStep(index: number): boolean {
  const fields = employeeFields.filter((field) =>
    (steps[index].groups as readonly string[]).includes(field.group),
  )
  const missing = fields.find((field) => field.required && fieldMissing(field))
  formError.value = missing
    ? `${missing.label} is required.`
    : ''
  return !missing
}
function next() {
  if (readOnly.value || validateStep(step.value)) {
    formError.value = ''
    if (step.value < steps.length - 1) step.value++
  }
}
async function save() {
  if (busy.value || readOnly.value) return
  for (let index = 0; index < steps.length; index++) {
    if (!validateStep(index)) {
      step.value = index
      return
    }
  }
  const life = lifecycle,
    who = identity(),
    current = formGeneration
  busy.value = true
  formError.value = ''
  try {
    const saved = await request<EmployeeRecord>(
      editing.value ? `${endpoint}/${editing.value.id}` : endpoint,
      {
        method: editing.value ? 'PUT' : 'POST',
        body: {
          ...employeePayload(form, arrayText, editing.value?.version),
          // The visible create value is only a non-consuming preview. A blank
          // ID makes the service allocate it atomically in the create transaction.
          ...(editing.value ? {} : { employeeIdentifier: '' }),
          accountingUnitId: businessId.value,
        },
        query: unitQuery(),
      },
    )
    if (life !== lifecycle || who !== identity() || current !== formGeneration)
      return
    dialog.value = false
    editing.value = null
    resetForm()
    notice.value = `Employee ${saved.employeeIdentifier || ''} saved.`
    await load()
  } catch (e) {
    if (life === lifecycle && who === identity() && current === formGeneration)
      formError.value = message(e)
  } finally {
    if (life === lifecycle && who === identity() && current === formGeneration)
      busy.value = false
  }
}
async function remove() {
  if (busy.value || !deletion.value) return
  const life = lifecycle,
    who = identity()
  busy.value = true
  formError.value = ''
  try {
    await request(`${endpoint}/${deletion.value.id}`, {
      method: 'DELETE',
      body: {
        version: deletion.value.version,
        accountingUnitId: businessId.value,
      },
      query: unitQuery(),
    })
    if (life !== lifecycle || who !== identity()) return
    deletion.value = null
    notice.value = 'Employee deleted.'
    await load()
  } catch (e) {
    if (life === lifecycle && who === identity()) formError.value = message(e)
  } finally {
    if (life === lifecycle && who === identity()) busy.value = false
  }
}
function clearPrivateData() {
  lifecycle++
  generation++
  optionsGeneration++
  formGeneration++
  rows.value = []
  canWrite.value = false
  total.value = 0
  page.value = 1
  search.value = ''
  editing.value = null
  deletion.value = null
  dialog.value = false
  resetForm()
  Object.assign(options, emptyOptions())
  for (const [key, values] of Object.entries(employeeOptionLists)) {
    options[key as keyof typeof employeeOptionLists] = values.map((value) => ({
      value,
      label: value,
    }))
  }
  salaryGrades.value = []
  error.value = ''
  formError.value = ''
  optionError.value = ''
  notice.value = ''
  loading.value = false
  optionsLoading.value = false
  busy.value = false
  step.value = 0
}
watch(identity, () => {
  clearPrivateData()
  if (user.value) void load(1)
})
onMounted(async () => {
  await ensureBusiness()
  await load()
  void loadOptions()
})
watch(businessId, () => {
  optionsGeneration++
  Object.assign(options, emptyOptions())
  salaryGrades.value = []
  void load()
  void loadOptions()
})
onBeforeUnmount(clearPrivateData)
function confirmDelete(row: EmployeeSummary) {
  if (!busy.value) {
    deletion.value = row
    formError.value = ''
  }
}
function closeDelete() {
  if (!busy.value) {
    deletion.value = null
    formError.value = ''
  }
}
function close() {
  if (!busy.value) {
    formGeneration++
    optionsGeneration++
    optionsLoading.value = false
    dialog.value = false
    editing.value = null
    resetForm()
    formError.value = ''
    optionError.value = ''
    step.value = 0
  }
}
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Shared resources / People</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee biodata</h1>
        <p class="mt-2 text-sm text-ink-faint">
          Manage employee records for payroll and future employee payment
          vouchers.
        </p>
      </div>
      <BaseButton
        v-if="canWrite"
        icon="plus"
        :disabled="busy || loading || dialog || !!deletion"
        @click="open()"
        >New employee</BaseButton
      >
    </header>
    <p class="text-xs text-ink-faint">
      Personal and health data is restricted to tenant administrators or users
      with employee biodata permissions.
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
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
      :aria-busy="loading"
    >
      <div
        class="flex flex-wrap items-center justify-between gap-3 border-b border-line p-4 sm:px-5"
      >
        <form class="flex w-full gap-2 sm:max-w-lg" @submit.prevent="load(1)">
          <TextInput
            v-model="search"
            type="search"
            maxlength="200"
            aria-label="Search employees"
            placeholder="Search identifier, name or department…"
            :disabled="busy"
          /><BaseButton
            type="submit"
            variant="secondary"
            size="sm"
            :disabled="loading || busy"
            >Search</BaseButton
          >
        </form>
        <BaseButton
          variant="ghost"
          size="sm"
          :disabled="loading || busy"
          @click="load()"
          >Refresh</BaseButton
        >
      </div>
      <div class="overflow-x-auto">
        <table class="w-full min-w-[700px] text-left text-xs">
          <caption class="sr-only">Employee biodata directory</caption>
          <thead
            class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint"
          >
            <tr>
              <th class="px-5 py-3">Employee</th>
              <th class="px-4 py-3">Department</th>
              <th class="px-4 py-3">Category</th>
              <th class="px-4 py-3">Employee status</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="5" role="status" class="p-10 text-center text-ink-faint">
                Loading employees…
              </td>
            </tr>
            <template v-else
              ><tr v-for="row in rows" :key="row.id">
                <td class="px-5 py-4">
                  <p class="font-semibold text-ink">{{ employeeName(row) }}</p>
                  <p class="mt-1 text-ink-faint">{{ row.employeeIdentifier }}</p>
                </td>
                <td class="px-4 py-4">{{ row.departmentName || '—' }}</td>
                <td class="px-4 py-4">{{ row.categoryName || '—' }}</td>
                <td class="px-4 py-4">
                  {{ row.statusName || 'Not assigned' }}
                </td>
                <td class="px-5 py-4 text-right">
                  <BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    :aria-label="`View ${employeeName(row)}`"
                    @click="open(row, true)"
                    >View</BaseButton
                  ><BaseButton
                    variant="ghost"
                    size="sm"
                    :disabled="busy"
                    v-if="canWrite"
                    :aria-label="`Edit ${employeeName(row)}`"
                    @click="open(row)"
                    >Edit</BaseButton
                  ><BaseButton
                    variant="ghost"
                    size="sm"
                    class="!text-rose-600"
                    :disabled="busy"
                    v-if="canWrite"
                    :aria-label="`Delete ${employeeName(row)}`"
                    @click="confirmDelete(row)"
                    >Delete</BaseButton
                  >
                </td>
              </tr>
              <tr v-if="!rows.length">
                <td colspan="5" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load employees' : 'No employees found' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : 'Try another search or create an employee.'
                    }}
                  </p>
                </td>
              </tr></template
            >
          </tbody>
        </table>
      </div>
      <fieldset :disabled="busy || loading">
        <Pagination
          :page="page"
          :size="20"
          :total="total"
          @update:page="load"
        />
      </fieldset>
    </section>

    <SupplierModal
      v-if="dialog"
      :title="`${readOnly ? 'View' : editing ? 'Edit' : 'New'} employee`"
      :busy="busy"
      wide
      @close="close"
    >
      <ol class="mb-6 grid gap-2 sm:grid-cols-3" aria-label="Employee form steps">
        <li
          v-for="(item, index) in steps"
          :key="item.title"
          class="rounded-lg border px-3 py-2 text-xs"
          :class="
            index === step
              ? 'border-primary bg-primary/5 font-semibold text-ink'
              : 'border-line text-ink-faint'
          "
          :aria-current="index === step ? 'step' : undefined"
        >
          <span class="mr-2">{{ index + 1 }}.</span>{{ item.title }}
        </li>
      </ol>
      <p class="mb-5 text-xs text-ink-faint">
        {{ steps[step].description }}
      </p>
      <form @submit.prevent="step === steps.length - 1 ? save() : next()">
        <fieldset :disabled="busy || readOnly || optionsLoading" class="space-y-6">
          <section>
            <div class="grid gap-4 sm:grid-cols-2">
              <FormField
                v-for="field in currentFields"
                :key="field.key"
                :label="field.label"
                :required="field.required"
                :hint="
                  field.key === 'employeeIdentifier'
                    ? editing
                      ? 'Employee ID is read-only. Use System numbers to manage its format.'
                      : 'Preview from System numbers → Employee ID. It is allocated only when the employee is saved.'
                    : field.kind === 'array'
                      ? 'One item per line; up to 50 items, 200 characters each.'
                      : field.kind === 'decimal'
                        ? 'Enter an exact non-negative decimal.'
                        : field.key === 'salaryNotchId'
                          ? 'Choose a salary grade first; notches are filtered to that grade.'
                          : undefined
                "
              >
                <TextareaInput
                  v-if="field.kind === 'array'"
                  v-model="arrayText[field.key]!"
                  :aria-label="field.label"
                  :rows="3"
                  maxlength="10049"
                />
                <SelectInput
                  v-else-if="field.kind === 'select'"
                  :model-value="form[field.key] as string | null"
                  :options="optionsFor(field)"
                  :placeholder="`Select ${field.label.toLowerCase()}…`"
                  :aria-label="field.label"
                  :required="field.required"
                  @update:model-value="updateSelect(field, $event)"
                />
                <TextInput
                  v-else
                  v-model="form[field.key] as string | number | null"
                  :aria-label="field.label"
                  :required="field.required"
                  :maxlength="field.max || undefined"
                  :disabled="field.key === 'employeeIdentifier'"
                  :type="
                    field.kind === 'date'
                      ? 'date'
                      : field.kind === 'int'
                        ? 'number'
                        : field.key === 'personalEmail' ||
                            field.key === 'companyEmail'
                          ? 'email'
                          : 'text'
                  "
                  :min="field.kind === 'int' ? 0 : undefined"
                  :max="field.kind === 'int' ? 366 : undefined"
                  :step="field.kind === 'int' ? 1 : undefined"
                  :inputmode="field.kind === 'decimal' ? 'decimal' : undefined"
                />
              </FormField>
            </div>
          </section>
        </fieldset>
        <p v-if="optionsLoading" role="status" class="mt-4 text-xs text-ink-faint">
          Loading setup options and Employee ID preview…
        </p>
        <p
          v-if="optionError"
          role="alert"
          class="mt-4 rounded-lg bg-amber-50 p-3 text-xs text-amber-800 dark:bg-amber-950/30 dark:text-amber-200"
        >
          {{ optionError }} You can configure the required setup records and retry.
        </p>
        <p v-if="editing" class="mt-5 text-[11px] text-ink-faint">
          Version {{ editing.version }} · Created {{ editing.createdAt }}<span
            v-if="editing.lastModifiedAt"
            > · Updated {{ editing.lastModifiedAt }}</span
          >
        </p>
        <p
          v-if="formError"
          role="alert"
          class="mt-4 rounded-lg bg-rose-50 p-3 text-xs text-rose-700 dark:bg-rose-950/30 dark:text-rose-300"
        >
          {{ formError }}
        </p>
        <footer class="mt-6 flex flex-wrap justify-end gap-2 border-t border-line pt-4">
          <BaseButton
            v-if="step > 0"
            type="button"
            variant="secondary"
            :disabled="busy"
            @click="step--"
            >Back</BaseButton
          >
          <BaseButton
            v-if="step < steps.length - 1"
            type="button"
            :disabled="busy || optionsLoading"
            @click="next"
            >Continue</BaseButton
          >
          <BaseButton
            v-if="!readOnly && step === steps.length - 1"
            type="submit"
            :disabled="busy || optionsLoading"
            >{{ busy ? 'Saving…' : 'Save employee' }}</BaseButton
          >
          <BaseButton
            v-if="readOnly"
            type="button"
            variant="secondary"
            :disabled="busy"
            @click="close"
            >Close</BaseButton
          >
          <BaseButton
            v-if="!readOnly"
            type="button"
            variant="secondary"
            :disabled="busy"
            @click="close"
            >Cancel</BaseButton
          >
        </footer>
      </form>
    </SupplierModal>
    <SupplierModal
      v-if="deletion"
      title="Delete employee"
      :busy="busy"
      @close="closeDelete"
    >
      <p class="text-sm text-ink-soft">
        Delete {{ employeeName(deletion) }} ({{ deletion.employeeIdentifier }})?
        This is a soft deletion; their identifier stays reserved. A live voucher
        or imprest prevents deletion.
      </p>
      <p v-if="formError" role="alert" class="mt-4 text-xs text-rose-700">
        {{ formError }}
      </p>
      <footer class="mt-6 flex justify-end gap-2">
        <BaseButton variant="secondary" :disabled="busy" @click="closeDelete"
          >Cancel</BaseButton
        ><BaseButton variant="danger" :disabled="busy" @click="remove">{{
          busy ? 'Deleting…' : 'Delete employee'
        }}</BaseButton>
      </footer>
    </SupplierModal>
  </div>
</template>
