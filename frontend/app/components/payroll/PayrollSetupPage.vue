<script setup lang="ts">
import { ChevronDown, ChevronRight, Pencil, Trash2 } from '@lucide/vue'
import type { SetupColumn, SetupConfig, SetupField } from '../../features/payroll/setup-config'

const props = defineProps<{ config: SetupConfig }>()
const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()

// Payroll setups are per business: every call carries the business selected in
// the global dropdown, and switching the dropdown reloads the page.
function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const apiBase = `/api/payroll/${props.config.resource}`
const config = props.config
const singularTitle = computed(() => {
  const tail = config.title.split(' ').at(-1) || config.title
  if (tail.endsWith('ies')) return `${tail.slice(0, -3)}y`
  if (tail.endsWith('s')) return tail.slice(0, -1)
  return tail
})

const rows = ref<Record<string, any>[]>([])
const childRows = ref<Record<string, Array<Record<string, any>>>>({})
const options = reactive<{
  employeeCategories: Array<{ id: string; name: string }>
  accountDetails: Array<{ id: string; accountName: string; accountNumber: string }>
  allowanceTypes: Array<{ id: string; name: string }>
}>({
  employeeCategories: [],
  accountDetails: [],
  allowanceTypes: [],
})

const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')

const dialog = ref(false)
const editing = ref<Record<string, any> | null>(null)
const form = reactive<Record<string, any>>({})
const formError = ref('')

const deleteTarget = ref<Record<string, any> | null>(null)
const deleteError = ref('')

const expanded = ref<Set<string>>(new Set())

const childDialog = ref(false)
const childParentId = ref('')
const childEditing = ref<Record<string, any> | null>(null)
const childForm = reactive<Record<string, any>>({})
const childError = ref('')
const childDeleteTarget = ref<{ parentId: string; row: Record<string, any> } | null>(null)
const childDeleteError = ref('')

const historyOpen = ref(false)
const historyTitle = ref('')
const historyError = ref('')
const historySaveBusy = ref(false)

// Tax table history: saved snapshots of the live table, newest first. Selecting
// one previews its bands; restore and delete act on the selected snapshot.
const historyList = ref<Array<Record<string, any>>>([])
const historyId = ref('')
const historyLoadError = ref('')
const historyActionError = ref('')
const restoreOpen = ref(false)
const historyDeleteOpen = ref(false)

const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string }; message?: string })?.data
    ?.statusMessage ||
  (e as { message?: string })?.message ||
  'Request failed. Please retry.'

// Text inputs emit strings; convert numeric and month/year selects to the
// JSON numbers the payroll API expects.
function payload(fields: SetupField[], source: Record<string, any>) {
  const body: Record<string, any> = {}
  for (const field of fields) {
    let value = source[field.key]
    if (field.type === 'number') {
      if (value === null || value === undefined || value === '') {
        if (field.required) throw new Error(`${field.label} is required.`)
        continue
      }
      const parsed = Number(value)
      if (!Number.isFinite(parsed)) throw new Error(`${field.label} must be a number.`)
      value = parsed
    } else if (field.type === 'select') {
      if (typeof field.options?.[0]?.value === 'number' && value !== null && value !== '') {
        const parsed = Number(value)
        if (!Number.isFinite(parsed)) throw new Error(`${field.label} is required.`)
        value = parsed
      }
    } else if (field.type === 'text' && field.required) {
      if (!String(value ?? '').trim()) throw new Error(`${field.label} is required.`)
    }
    body[field.key] = value
  }
  return body
}

const monthName = (month: number) =>
  new Date(2000, Number(month) - 1, 1).toLocaleString('en-GB', { month: 'long' })

const accountName = (id?: string | null) =>
  options.accountDetails.find((a) => a.id === id)?.accountName || '—'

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
  return String(value)
}

// Display text for a table cell. Parent rows use config.columns; child rows
// pass config.child.columns so derived columns (account, month) resolve there too.
const cellText = (row: Record<string, any>, key: string, columns: SetupColumn[] = config.columns) => {
  if (key === 'expenseAccountName') return accountName(row.expenseAccountId)
  if (key === 'accountName') return accountName(row.accountId)
  if (key === 'monthName') return monthName(row.month)
  const column = columns.find((c) => c.key === key)
  return formatCell(row[key], column?.type)
}

function blankForm(fields: SetupField[] = config.fields) {
  const out: Record<string, any> = {}
  for (const field of fields) {
    if (field.type === 'boolean') out[field.key] = false
    else if (field.type === 'number') out[field.key] = null
    else if (field.type === 'select')
      out[field.key] = field.options?.length ? field.options[0].value : null
    else out[field.key] = ''
  }
  return out
}

// GL account selects use the same searchable picker as the ledger forms.
const isGlField = (field: SetupField) => field.type === 'select' && field.optionsKey === 'accountDetails'
const glPickerOptions = computed(() =>
  options.accountDetails.map((o) => ({
    id: o.id,
    label: [o.accountNumber, o.accountName].filter(Boolean).join(' — '),
    type: 'GL accounts',
  })),
)

function fieldOptions(field: SetupField): Array<{ value: string | number; label: string }> {
  if (field.options) return field.options
  if (field.optionsKey === 'employeeCategories')
    return options.employeeCategories.map((o) => ({ value: o.id, label: o.name }))
  if (field.optionsKey === 'accountDetails')
    return options.accountDetails.map((o) => ({ value: o.id, label: o.accountName }))
  if (field.optionsKey === 'allowanceTypes')
    return options.allowanceTypes.map((o) => ({ value: o.id, label: o.name }))
  return []
}

type SetupRecord = Record<string, any>

async function load() {
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view payroll setups.'
    rows.value = []
    return
  }
  const unit = businessId.value
  loading.value = true
  error.value = ''
  try {
    const data = (await scopedRequest(apiBase)) as SetupRecord
    if (unit !== businessId.value) return
    if (config.mode === 'compound') {
      rows.value = (data?.[config.listKey || ''] as SetupRecord[]) || []
      options.employeeCategories = (data?.employeeCategories || []) as Array<{ id: string; name: string }>
      options.accountDetails = (data?.accountDetails || []) as Array<{ id: string; accountName: string; accountNumber: string }>
      options.allowanceTypes = (data?.allowanceTypes || []) as Array<{ id: string; name: string }>
    } else if (config.mode === 'nested') {
      rows.value = (data as SetupRecord[]) || []
    } else if (config.mode === 'singleton') {
      Object.assign(form, blankForm(), (data || {}) as SetupRecord)
      loading.value = false
      return
    } else {
      rows.value = (data?.data || []) as SetupRecord[]
    }
    const children: Record<string, SetupRecord[]> = {}
    for (const row of rows.value) {
      children[row.id] = config.child
        ? ((row[config.child.listKey] as SetupRecord[]) || [])
        : []
    }
    childRows.value = children
    if (config.history) await loadHistory(unit)
  } catch (e) {
    if (unit === businessId.value) error.value = message(e)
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

function openEdit(row: Record<string, any>) {
  editing.value = row
  formError.value = ''
  Object.assign(form, blankForm(), row)
  dialog.value = true
}

async function save() {
  if (busy.value) return
  busy.value = true
  formError.value = ''
  try {
    const body = payload(config.fields, form)
    if (editing.value) await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
    else await scopedRequest(apiBase, { method: 'POST', body })
    notice.value = editing.value ? config.messages.updated : config.messages.created
    dialog.value = false
    editing.value = null
    await load()
  } catch (e) {
    formError.value = message(e)
  } finally {
    busy.value = false
  }
}

async function saveSingleton() {
  if (busy.value) return
  busy.value = true
  formError.value = ''
  try {
    const body = payload(config.fields, form)
    await scopedRequest(apiBase, { method: 'POST', body })
    notice.value = config.messages.created
    await load()
  } catch (e) {
    formError.value = message(e)
  } finally {
    busy.value = false
  }
}

function confirmDelete(row: Record<string, any>) {
  deleteTarget.value = row
  deleteError.value = ''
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

function toggleExpand(id: string) {
  const next = new Set(expanded.value)
  if (next.has(id)) next.delete(id)
  else next.add(id)
  expanded.value = next
}

// Legacy grids couple the fixed-amount flag to the percentage/maximum fields.
// Toggling the checkbox (user action only, not row load) zeroes every value and
// locks the fields that do not apply: fixed => % of basic / maximum locked,
// Amount editable; not fixed => Amount locked, % of basic / maximum editable.
function onFixedAmountToggle(checked: boolean) {
  if (!config.child) return
  childForm.fixedAmount = checked
  for (const field of config.child.fields) {
    if (field.key === 'amount' || field.disabledWhenFixed) childForm[field.key] = 0
  }
}

function isChildFieldDisabled(field: SetupField) {
  if (!config.child) return false
  if (field.disabledWhenFixed) return Boolean(childForm.fixedAmount)
  if (field.key === 'amount') return !childForm.fixedAmount
  return false
}

// Persist only the branch that applies, so a row cannot carry both a fixed
// amount and a percentage/maximum (legacy UI never allowed both).
function normaliseFixedAmount(body: Record<string, any>, fields: SetupField[]) {
  if (!('fixedAmount' in body)) return
  for (const field of fields) {
    if (field.key === 'amount' && !body.fixedAmount) body[field.key] = 0
    if (field.disabledWhenFixed && body.fixedAmount) body[field.key] = 0
  }
}

function openChildCreate(parentId: string, parent: Record<string, any>) {
  if (!config.child) return
  childParentId.value = parentId
  childEditing.value = null
  childError.value = ''
  const blank = blankForm(config.child.fields)
  if (config.child.inherit) {
    for (const [key, source] of Object.entries(config.child.inherit))
      blank[key] = parent[source]
  }
  Object.assign(childForm, blank)
  childDialog.value = true
}

function openChildEdit(parentId: string, row: Record<string, any>) {
  if (!config.child) return
  childParentId.value = parentId
  childEditing.value = row
  childError.value = ''
  const blank = blankForm(config.child.fields)
  if (config.child.inherit) {
    for (const [key, source] of Object.entries(config.child.inherit))
      blank[key] = row[source]
  }
  Object.assign(childForm, blank, row)
  childDialog.value = true
}

async function saveChild() {
  if (busy.value || !config.child) return
  busy.value = true
  childError.value = ''
  try {
    const body: Record<string, any> = {
      ...payload(config.child.fields, childForm),
      [config.child.parentKey]: childParentId.value,
    }
    normaliseFixedAmount(body, config.child.fields)
    for (const [key] of Object.entries(config.child.inherit || {}))
      body[key] = childForm[key] ?? null
    if (childEditing.value)
      await scopedRequest(`/api/payroll/${config.child.resource}/${childEditing.value.id}`, {
        method: 'PUT',
        body,
      })
    else await scopedRequest(`/api/payroll/${config.child.resource}`, { method: 'POST', body })
    notice.value = childEditing.value
      ? `${config.messages.updated}`
      : childLabel('created')
    childDialog.value = false
    childEditing.value = null
    await load()
  } catch (e) {
    childError.value = message(e)
  } finally {
    busy.value = false
  }
}

function childLabel(kind: 'created' | 'updated' | 'deleted') {
  const label = config.child?.parentKey === 'allowanceTypeId'
    ? 'Allowance rate'
    : config.child?.parentKey === 'deductionTypeId'
      ? 'Deduction rate'
      : config.child?.parentKey === 'overtimeTypeId'
        ? 'Overtime rate'
        : config.child?.parentKey === 'bikTypeId'
          ? 'Benefits in kind rate'
          : config.child?.parentKey === 'salaryGradeId'
            ? 'Salary notch'
            : 'Pay calendar detail'
  const suffix = kind === 'created' ? 'saved.' : kind === 'updated' ? 'updated.' : 'deleted.'
  return `${label} ${suffix}`
}

const childSingular = computed(() => childLabel('created').replace(' saved.', ''))

function confirmChildDelete(parentId: string, row: Record<string, any>) {
  if (!config.child) return
  childDeleteTarget.value = { parentId, row }
  childDeleteError.value = ''
}

async function removeChild() {
  if (busy.value || !childDeleteTarget.value || !config.child) return
  busy.value = true
  childDeleteError.value = ''
  try {
    await scopedRequest(
      `/api/payroll/${config.child.resource}/${childDeleteTarget.value.row.id}`,
      {
        method: 'DELETE',
        body: { version: childDeleteTarget.value.row.version },
      },
    )
    notice.value = childLabel('deleted')
    childDeleteTarget.value = null
    await load()
  } catch (e) {
    childDeleteError.value = message(e)
  } finally {
    busy.value = false
  }
}

async function saveHistory() {
  if (historySaveBusy.value) return
  historySaveBusy.value = true
  historyError.value = ''
  // The backend refuses empty snapshots (they could only restore into an
  // empty table), so catch it up front with the same message.
  if (!rows.value.length) {
    historySaveBusy.value = false
    historyError.value = 'The live tax table has no bands to snapshot. Add the bands first.'
    return
  }
  try {
    const saved = (await scopedRequest('/api/payroll/tax-table-history', {
      method: 'POST',
      body: { title: historyTitle.value },
    })) as SetupRecord
    notice.value = 'Tax history saved.'
    historyOpen.value = false
    historyTitle.value = ''
    await loadHistory(businessId.value)
    if (saved?.id) historyId.value = String(saved.id)
  } catch (e) {
    historyError.value = message(e)
  } finally {
    historySaveBusy.value = false
  }
}

const selectedHistory = computed(
  () => historyList.value.find((item) => item.id === historyId.value) || null,
)

async function loadHistory(unit: string) {
  historyLoadError.value = ''
  try {
    const data = (await scopedRequest('/api/payroll/tax-table-history')) as Array<Record<string, any>>
    if (unit !== businessId.value) return
    historyList.value = data || []
    if (!historyList.value.some((item) => item.id === historyId.value))
      historyId.value = historyList.value[0]?.id || ''
  } catch (e) {
    if (unit === businessId.value) historyLoadError.value = message(e)
  }
}

function confirmRestore() {
  if (!selectedHistory.value) return
  historyActionError.value = ''
  restoreOpen.value = true
}

// Restoring replaces the live tax table with the snapshot's bands.
async function restoreHistory() {
  if (busy.value || !selectedHistory.value) return
  busy.value = true
  historyActionError.value = ''
  try {
    await scopedRequest(
      `/api/payroll/tax-table-history/${selectedHistory.value.id}/restore`,
      {
        method: 'POST',
        body: { version: selectedHistory.value.version },
      },
    )
    restoreOpen.value = false
    notice.value = 'Tax table history restored.'
    await load()
  } catch (e) {
    historyActionError.value = message(e)
  } finally {
    busy.value = false
  }
}

function confirmHistoryDelete() {
  if (!selectedHistory.value) return
  historyActionError.value = ''
  historyDeleteOpen.value = true
}

async function deleteHistory() {
  if (busy.value || !selectedHistory.value) return
  busy.value = true
  historyActionError.value = ''
  try {
    await scopedRequest(`/api/payroll/tax-table-history/${selectedHistory.value.id}`, {
      method: 'DELETE',
      body: { version: selectedHistory.value.version },
    })
    historyDeleteOpen.value = false
    notice.value = 'Tax table history deleted.'
    historyId.value = ''
    await loadHistory(businessId.value)
  } catch (e) {
    historyActionError.value = message(e)
  } finally {
    busy.value = false
  }
}

const formatDate = (value?: string) => {
  if (!value) return '—'
  const date = new Date(value)
  return Number.isNaN(date.getTime())
    ? String(value)
    : date.toLocaleDateString('en-GB', {
        day: '2-digit',
        month: 'short',
        year: 'numeric',
      })
}

onMounted(load)
watch(businessId, () => {
  rows.value = []
  childRows.value = {}
  historyList.value = []
  historyId.value = ''
  void load()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-ink-faint">Payroll setup</p>
        <h1 class="mt-2 text-3xl font-semibold text-ink">{{ config.title }}</h1>
        <p class="mt-2 text-sm text-ink-faint">{{ config.description }}</p>
      </div>
      <div class="flex flex-wrap gap-2">
        <BaseButton
          v-if="config.mode !== 'singleton'"
          icon="plus"
          :disabled="busy || loading"
          @click="openCreate"
        >
          Add {{ singularTitle }}
        </BaseButton>
        <BaseButton
          v-if="config.history"
          variant="secondary"
          icon="arrow-path"
          :disabled="busy || loading"
          @click="historyOpen = true"
        >
          Save to history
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

    <!-- Singleton form (IRS signature, pay month) -->
    <section
      v-if="config.mode === 'singleton'"
      class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:max-w-xl"
    >
      <form class="space-y-4" @submit.prevent="saveSingleton">
        <FormField v-for="field in config.fields" :key="field.key" :label="field.label" :required="field.required">
          <SelectInput
            v-if="field.type === 'select'"
            v-model="form[field.key]"
            :options="fieldOptions(field)"
          />
          <TextInput
            v-else
            v-model="form[field.key]"
            :type="field.type === 'number' ? 'number' : 'text'"
            :min="field.min"
            :max="field.max"
            :step="field.step"
            :placeholder="field.placeholder"
          />
        </FormField>
        <p v-if="formError" role="alert" class="text-xs text-rose-600">{{ formError }}</p>
        <div class="flex justify-end">
          <BaseButton type="submit" :disabled="busy || loading">
            {{ busy ? 'Submitting…' : 'Submit' }}
          </BaseButton>
        </div>
      </form>
    </section>

    <!-- Table modes -->
    <section
      v-else
      class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm"
      :aria-busy="loading"
    >
      <div class="overflow-x-auto">
        <table class="w-full min-w-[640px] text-left text-xs">
          <caption class="sr-only">{{ config.title }}</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th v-if="config.child" class="w-10 px-3 py-3" />
              <th
                v-for="column in config.columns"
                :key="column.key"
                class="px-4 py-3"
                :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
              >
                {{ column.label }}
              </th>
              <th class="w-32 px-4 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td :colspan="config.columns.length + (config.child ? 2 : 1)" class="p-10 text-center text-ink-faint">
                Loading…
              </td>
            </tr>
            <template v-else>
              <template v-for="row in rows" :key="row.id">
                <tr>
                  <td v-if="config.child" class="px-3 py-3">
                    <button
                      type="button"
                      class="rounded-md p-1 text-ink-faint hover:bg-canvas hover:text-ink"
                      :aria-label="`Toggle ${config.child.listKey} for row`"
                      @click="toggleExpand(row.id)"
                    >
                      <ChevronDown v-if="expanded.has(row.id)" :size="15" />
                      <ChevronRight v-else :size="15" />
                    </button>
                  </td>
                  <td
                    v-for="column in config.columns"
                    :key="column.key"
                    class="px-4 py-4"
                    :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
                  >
                    {{ cellText(row, column.key) }}
                  </td>
                  <td class="px-4 py-4 text-right">
                    <BaseButton variant="ghost" size="sm" :disabled="busy" @click="openEdit(row)">
                      <Pencil :size="13" /> Edit
                    </BaseButton>
                    <BaseButton
                      variant="ghost"
                      size="sm"
                      class="!text-rose-600"
                      :disabled="busy"
                      @click="confirmDelete(row)"
                    >
                      <Trash2 :size="13" /> Delete
                    </BaseButton>
                  </td>
                </tr>
                <tr v-if="config.child && expanded.has(row.id)">
                  <td :colspan="config.columns.length + 2" class="bg-canvas/60 px-4 py-4">
                    <div class="mb-3 flex items-center justify-between">
                      <p class="text-xs font-semibold text-ink-soft">
                        {{ config.child.listKey === 'payCalendarDetails' ? 'Monthly details' : 'Rates' }}
                      </p>
                      <BaseButton size="sm" icon="plus" :disabled="busy" @click="openChildCreate(row.id, row)">
                        Add
                      </BaseButton>
                    </div>
                    <table class="w-full min-w-[560px] text-left text-xs">
                      <thead class="text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
                        <tr>
                          <th
                            v-for="column in config.child.columns"
                            :key="column.key"
                            class="px-3 py-2"
                            :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
                          >
                            {{ column.label }}
                          </th>
                          <th class="w-28 px-3 py-2 text-right">Actions</th>
                        </tr>
                      </thead>
                      <tbody class="divide-y divide-line">
                        <tr v-if="!childRows[row.id] || !childRows[row.id].length">
                          <td :colspan="config.child.columns.length + 1" class="px-3 py-4 text-center text-ink-faint">
                            No records yet.
                          </td>
                        </tr>
                        <tr v-for="child in childRows[row.id] || []" :key="child.id">
                          <td
                            v-for="column in config.child.columns"
                            :key="column.key"
                            class="px-3 py-3"
                            :class="column.align === 'right' ? 'text-right' : column.align === 'center' ? 'text-center' : ''"
                          >
                            {{ cellText(child, column.key, config.child.columns) }}
                          </td>
                          <td class="px-3 py-3 text-right">
                            <BaseButton variant="ghost" size="sm" :disabled="busy" @click="openChildEdit(row.id, child)">
                              Edit
                            </BaseButton>
                            <BaseButton
                              variant="ghost"
                              size="sm"
                              class="!text-rose-600"
                              :disabled="busy"
                              @click="confirmChildDelete(row.id, child)"
                            >
                              Delete
                            </BaseButton>
                          </td>
                        </tr>
                      </tbody>
                    </table>
                  </td>
                </tr>
              </template>
              <tr v-if="!rows.length">
                <td :colspan="config.columns.length + (config.child ? 2 : 1)" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">{{ error ? 'Unable to load records' : 'No records found' }}</p>
                  <p class="mt-2">{{ error ? 'Refresh to retry.' : 'Use the add button to create the first record.' }}</p>
                </td>
              </tr>
            </template>
          </tbody>
        </table>
      </div>
    </section>

    <!-- Create / edit modal -->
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
          :class="config.fields.length % 2 === 1 && field === config.fields[config.fields.length - 1] ? 'sm:col-span-2' : ''"
        >
          <AccountControlPicker
            v-if="isGlField(field)"
            :model-value="form[field.key] ?? ''"
            kind="accounts"
            :label="field.label"
            empty-label="Not configured"
            :options="glPickerOptions"
            @update:model-value="form[field.key] = $event"
          />
          <SelectInput
            v-else-if="field.type === 'select'"
            v-model="form[field.key]"
            :options="fieldOptions(field)"
          />
          <label
            v-else-if="field.type === 'boolean'"
            class="flex items-center gap-2 text-sm text-ink-soft"
          >
            <input v-model="form[field.key]" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ form[field.key] ? 'Yes' : 'No' }}
          </label>
          <TextInput
            v-else
            v-model="form[field.key]"
            :type="field.type === 'number' ? 'number' : 'text'"
            :min="field.min"
            :max="field.max"
            :step="field.step"
            :placeholder="field.placeholder"
          />
        </FormField>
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

    <!-- Child create / edit modal -->
    <ModalShell
      v-if="childDialog && config.child"
      :open="childDialog"
      :title="`${childEditing ? 'Edit' : 'New'} ${childSingular}`"
      width="max-w-2xl"
      @close="childDialog = false"
    >
      <form class="grid gap-4 sm:grid-cols-2" @submit.prevent="saveChild">
        <FormField
          v-for="field in config.child.fields"
          :key="field.key"
          :label="field.label"
          :required="field.required"
        >
          <AccountControlPicker
            v-if="isGlField(field)"
            :model-value="childForm[field.key] ?? ''"
            kind="accounts"
            :label="field.label"
            empty-label="Not configured"
            :options="glPickerOptions"
            @update:model-value="childForm[field.key] = $event"
          />
          <SelectInput
            v-else-if="field.type === 'select'"
            v-model="childForm[field.key]"
            :options="fieldOptions(field)"
          />
          <label
            v-else-if="field.type === 'boolean'"
            class="flex items-center gap-2 text-sm text-ink-soft"
          >
            <input
              v-if="field.key === 'fixedAmount'"
              :checked="Boolean(childForm[field.key])"
              type="checkbox"
              class="h-4 w-4 rounded border-line"
              @change="onFixedAmountToggle(($event.target as HTMLInputElement).checked)"
            />
            <input v-else v-model="childForm[field.key]" type="checkbox" class="h-4 w-4 rounded border-line" />
            {{ childForm[field.key] ? 'Yes' : 'No' }}
          </label>
          <TextInput
            v-else
            v-model="childForm[field.key]"
            :type="field.type === 'number' ? 'number' : 'text'"
            :min="field.min"
            :max="field.max"
            :step="field.step"
            :placeholder="field.placeholder"
            :disabled="isChildFieldDisabled(field)"
          />
        </FormField>
        <p v-if="childError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ childError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="childDialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="saveChild">
          {{ busy ? 'Saving…' : 'Save' }}
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Tax table history: saved snapshots of the live table -->
    <section
      v-if="config.history"
      aria-label="Tax table history"
      class="space-y-4 rounded-xl border border-line bg-surface p-5 shadow-sm"
    >
      <div class="flex flex-wrap items-end justify-between gap-4">
        <div>
          <h2 class="text-lg font-semibold text-ink">Tax table history</h2>
          <p class="mt-1 text-xs text-ink-faint">
            Saved snapshots of the tax table. Preview one, restore it as the live table or delete it.
          </p>
        </div>
        <div class="flex flex-wrap gap-2">
          <BaseButton
            variant="secondary"
            icon="arrow-path"
            :disabled="busy || loading || !selectedHistory"
            @click="confirmRestore"
          >
            Restore as live table
          </BaseButton>
          <BaseButton
            variant="danger"
            icon="trash"
            :disabled="busy || loading || !selectedHistory"
            @click="confirmHistoryDelete"
          >
            Delete snapshot
          </BaseButton>
        </div>
      </div>
      <FormField label="Snapshot" class="min-w-[260px] max-w-xl">
        <SelectInput
          :model-value="historyId"
          :options="historyList.map((item) => ({
            value: item.id,
            label: `${item.title} - ${formatDate(item.createdAt)}${item.lastRestoredAt ? ` (restored ${formatDate(item.lastRestoredAt)})` : ''}`,
          }))"
          placeholder="Select a snapshot"
          @update:model-value="historyId = String($event)"
        />
      </FormField>
      <p v-if="selectedHistory?.lastRestoredAt" class="text-xs text-ink-faint">
        This snapshot was last restored as the live table on {{ formatDate(selectedHistory.lastRestoredAt) }}.
      </p>
      <p v-if="historyLoadError" role="alert" class="text-xs text-rose-600">{{ historyLoadError }}</p>
      <p v-else-if="!historyList.length" class="text-xs text-ink-faint">
        No tax table history saved yet. Use Save to history to snapshot the live table.
      </p>
      <div v-if="selectedHistory" class="overflow-x-auto rounded-lg border border-line">
        <table class="w-full min-w-[480px] text-left text-xs">
          <caption class="sr-only">Bands in {{ selectedHistory.title }}</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th
                v-for="column in config.columns"
                :key="column.key"
                class="px-4 py-3"
                :class="column.align === 'right' ? 'text-right' : ''"
              >
                {{ column.label }}
              </th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="!(selectedHistory.taxTableList || []).length">
              <td :colspan="config.columns.length" class="px-4 py-4 text-center text-ink-faint">
                This snapshot has no tax bands.
              </td>
            </tr>
            <tr v-for="(band, index) in selectedHistory.taxTableList || []" :key="index">
              <td
                v-for="column in config.columns"
                :key="column.key"
                class="px-4 py-3"
                :class="column.align === 'right' ? 'text-right' : ''"
              >
                {{ cellText(band, column.key) }}
              </td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>

    <!-- Restore tax table history modal -->
    <ModalShell v-if="restoreOpen" :open="restoreOpen" title="Restore tax table" @close="restoreOpen = false">
      <p class="text-sm text-ink-soft">
        Replace the live tax table with “{{ selectedHistory?.title }}”? The current bands will be replaced by the
        {{ selectedHistory?.taxTableList?.length || 0 }} bands in this snapshot.
      </p>
      <p v-if="historyActionError" role="alert" class="mt-3 text-xs text-rose-600">{{ historyActionError }}</p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="restoreOpen = false">Cancel</BaseButton>
        <BaseButton :disabled="busy" @click="restoreHistory">
          {{ busy ? 'Restoring…' : 'Restore' }}
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Delete tax table history modal -->
    <ModalShell
      v-if="historyDeleteOpen"
      :open="historyDeleteOpen"
      title="Delete snapshot"
      @close="historyDeleteOpen = false"
    >
      <p class="text-sm text-ink-soft">
        Delete “{{ selectedHistory?.title }}”? This is a soft deletion. The live tax table is not changed.
      </p>
      <p v-if="historyActionError" role="alert" class="mt-3 text-xs text-rose-600">{{ historyActionError }}</p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="historyDeleteOpen = false">Cancel</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="deleteHistory">
          {{ busy ? 'Deleting…' : 'Delete' }}
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Delete modal -->
    <ModalShell v-if="deleteTarget" :open="!!deleteTarget" title="Delete record" @close="deleteTarget = null">
      <p class="text-sm text-ink-soft">
        Delete this record? The change is a soft deletion and can be reviewed by an administrator.
      </p>
      <p v-if="deleteError" role="alert" class="mt-3 text-xs text-rose-600">{{ deleteError }}</p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="deleteTarget = null">Cancel</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="remove">
          {{ busy ? 'Deleting…' : 'Delete' }}
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Child delete modal -->
    <ModalShell
      v-if="childDeleteTarget && config.child"
      :open="!!childDeleteTarget"
      title="Delete record"
      @close="childDeleteTarget = null"
    >
      <p class="text-sm text-ink-soft">Delete this record?</p>
      <p v-if="childDeleteError" role="alert" class="mt-3 text-xs text-rose-600">{{ childDeleteError }}</p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="childDeleteTarget = null">Cancel</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="removeChild">
          {{ busy ? 'Deleting…' : 'Delete' }}
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Save tax table history modal -->
    <ModalShell v-if="historyOpen" :open="historyOpen" title="Save Tax Table History" @close="historyOpen = false">
      <FormField label="Title" required>
        <TextInput v-model="historyTitle" placeholder="Title" />
      </FormField>
      <p v-if="historyError" role="alert" class="mt-3 text-xs text-rose-600">{{ historyError }}</p>
      <template #footer>
        <BaseButton variant="secondary" :disabled="historySaveBusy" @click="historyOpen = false">Close</BaseButton>
        <BaseButton type="button" :disabled="historySaveBusy" @click="saveHistory">
          {{ historySaveBusy ? 'Saving…' : 'Save changes' }}
        </BaseButton>
      </template>
    </ModalShell>
  </div>
</template>
