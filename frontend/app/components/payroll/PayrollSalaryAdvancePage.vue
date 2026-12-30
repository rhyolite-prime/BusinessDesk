<script setup lang="ts">
import { Check, Pencil, Trash2, X } from '@lucide/vue'

// Employee Salary Advance screen (the former separate approvals page is merged in).
//
// The legacy app had two separate pages over the same record: a request form
// (create/edit an advance) and an approvals queue (checkbox-select pending
// advances, then approve or reject them in bulk). This page keeps both halves
// over one list: the record's `status` field carries it through its life —
// created as Pending by the request form, decided here (Approved/Rejected),
// and finally marked paid — so there is no second form to keep in sync.

type Row = Record<string, any>
type StatusTab = 'all' | 'Pending' | 'Approved' | 'Paid' | 'Rejected'

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll/employee-salary-advances'

function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const rows = ref<Row[]>([])
const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')
const tab = ref<StatusTab>('all')

const employees = ref<Array<{ id: string; label: string }>>([])
const employeesError = ref('')
const loanTypes = ref<Array<{ id: string; name: string }>>([])

// Searchable-picker options: every record from the employee biodata list
// for this business.
const employeePickerOptions = computed(() =>
  employees.value.map((e) => ({ id: e.id, label: e.label, type: 'Employees' })),
)

const dialog = ref(false)
const editing = ref<Row | null>(null)
const form = reactive<Row>({ employeeId: '', loanTypeId: '', loanDate: '', amount: null })
const formError = ref('')
const deleteTarget = ref<Row | null>(null)
const deleteError = ref('')

// Bulk decision bar for the pending queue (the legacy approvals behaviour).
const selectedIds = ref<Set<string>>(new Set())
const approvalType = ref<'approve' | 'reject'>('approve')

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

const isPaid = (row: Row) => Boolean(row.isPaid)
const matchesTab = (row: Row) => {
  if (tab.value === 'all') return true
  if (tab.value === 'Paid') return isPaid(row)
  if (tab.value === 'Approved') return row.status === 'Approved' && !isPaid(row)
  return row.status === tab.value
}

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
  Approved: rows.value.filter((r) => r.status === 'Approved' && !isPaid(r)).length,
  Paid: rows.value.filter((r) => isPaid(r)).length,
  Rejected: rows.value.filter((r) => r.status === 'Rejected').length,
}))

const tabs = computed(() => [
  { key: 'all' as const, label: 'All advances', count: counts.value.all },
  { key: 'Pending' as const, label: 'Pending approval', count: counts.value.Pending },
  { key: 'Approved' as const, label: 'Approved', count: counts.value.Approved },
  { key: 'Paid' as const, label: 'Paid', count: counts.value.Paid },
  { key: 'Rejected' as const, label: 'Rejected', count: counts.value.Rejected },
])

async function loadEmployees(unit: string) {
  const all: Array<{ id: string; label: string }> = []
  let page = 1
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

async function loadOptions(unit: string) {
  employeesError.value = ''
  try {
    const [emp, types] = await Promise.all([
      loadEmployees(unit),
      scopedRequest('/api/payroll/loan-types') as Promise<Row>,
    ])
    if (unit !== businessId.value) return
    employees.value = emp
    loanTypes.value = ((types?.data as Row[]) || []).map((r) => ({
      id: String(r.id),
      name: String(r.name || ''),
    }))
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
    error.value = 'Select a business to view salary advances.'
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

function blankForm() {
  return {
    employeeId: '',
    loanTypeId: '',
    loanDate: new Date().toISOString().slice(0, 10),
    amount: null as number | string | null,
  }
}

function openCreate() {
  editing.value = null
  formError.value = ''
  Object.assign(form, blankForm())
  dialog.value = true
}

function openEdit(row: Row) {
  if (row.status !== 'Pending') return
  editing.value = row
  formError.value = ''
  Object.assign(form, {
    employeeId: row.employeeId || '',
    loanTypeId: row.loanTypeId || '',
    loanDate: String(row.loanDate || '').slice(0, 10),
    amount: row.amount,
  })
  dialog.value = true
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
  const amount = Number(form.amount)
  if (!Number.isFinite(amount) || amount <= 0) {
    formError.value = 'Amount must be greater than zero.'
    return
  }
  if (!form.loanDate) {
    formError.value = 'Loan date is required.'
    return
  }
  busy.value = true
  try {
    const body: Row = {
      employeeId: form.employeeId,
      loanTypeId: form.loanTypeId,
      loanDate: form.loanDate,
      amount,
    }
    if (editing.value) {
      body.version = editing.value.version
      await scopedRequest(`${apiBase}/${editing.value.id}`, { method: 'PUT', body })
      notice.value = 'Salary advance updated.'
    } else {
      // A new advance enters the workflow as Pending; approval happens here,
      // on the same record, through its status field.
      body.status = 'Pending'
      body.isApproved = false
      body.isPaid = false
      await scopedRequest(apiBase, { method: 'POST', body })
      notice.value = 'Salary advance saved as Pending approval.'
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
async function changeStatus(row: Row, next: 'Approved' | 'Rejected' | 'Paid') {
  if (busy.value) return
  busy.value = true
  error.value = ''
  try {
    const body: Row =
      next === 'Paid'
        ? { isPaid: true, version: row.version }
        : {
            status: next,
            isApproved: next === 'Approved',
            version: row.version,
          }
    await scopedRequest(`${apiBase}/${row.id}`, { method: 'PUT', body })
    notice.value =
      next === 'Paid'
        ? 'Salary advance marked as paid.'
        : `Salary advance ${next.toLowerCase()}.`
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
    notice.value = `${updated} advance(s) ${approve ? 'approved' : 'rejected'}.`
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
    notice.value = 'Salary advance deleted.'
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
        <h1 class="mt-2 text-3xl font-semibold text-ink">Employee Salary Advance</h1>
      </div>
      <BaseButton icon="plus" :disabled="busy || loading" @click="openCreate">
        New salary advance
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
      v-if="tab === 'Pending'"
      class="rounded-xl border border-line bg-surface p-5 shadow-sm"
    >
      <div class="flex flex-wrap items-center gap-4">
        <span class="text-xs font-semibold text-ink-soft">Decision for selected advances:</span>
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
        <FormField label="Search advances">
          <div class="w-72 max-w-full">
            <TextInput v-model="search" type="search" placeholder="Search employee, type or amount…" />
          </div>
        </FormField>
        <span class="pb-2 text-xs text-ink-faint">
          {{ visibleRows.length }} of {{ rows.length }} advance(s)
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[820px] text-left text-xs">
          <caption class="sr-only">Employee salary advances</caption>
          <thead class="bg-canvas text-[10px] font-semibold uppercase tracking-wider text-ink-faint">
            <tr>
              <th v-if="tab === 'Pending'" class="w-10 px-3 py-3">
                <input
                  type="checkbox"
                  aria-label="Select all pending advances"
                  :checked="visibleRows.length > 0 && selectedIds.size === visibleRows.length"
                  @change="toggleSelectAll"
                />
              </th>
              <th class="px-4 py-3">Employee ID</th>
              <th class="px-4 py-3">Employee name</th>
              <th class="px-4 py-3">Loan type</th>
              <th class="px-4 py-3">Loan date</th>
              <th class="px-4 py-3 text-right">Amount</th>
              <th class="px-4 py-3">Status</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-line">
            <tr v-if="loading">
              <td colspan="8" role="status" class="p-10 text-center text-ink-faint">
                Loading salary advances…
              </td>
            </tr>
            <template v-else>
              <tr v-for="row in visibleRows" :key="row.id">
                <td v-if="tab === 'Pending'" class="px-3 py-3">
                  <input
                    type="checkbox"
                    :aria-label="`Select advance for ${row.employeeName || ''}`"
                    :checked="selectedIds.has(row.id)"
                    @change="toggleSelection(row)"
                  />
                </td>
                <td class="px-4 py-3">{{ row.employeeIdentifier || '—' }}</td>
                <td class="px-4 py-3 font-medium text-ink">{{ row.employeeName || '—' }}</td>
                <td class="px-4 py-3">{{ row.loanTypeName || '—' }}</td>
                <td class="px-4 py-3">{{ formatDate(row.loanDate) }}</td>
                <td class="px-4 py-3 text-right">{{ formatMoney(row.amount) }}</td>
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
                    v-else-if="isPaid(row)"
                    tone="green"
                    dot
                    size="sm"
                  >
                    Paid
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
                        :aria-label="`Edit salary advance for ${row.employeeName || ''}`"
                        @click="openEdit(row)"
                      >
                        <Pencil :size="14" /> Edit
                      </BaseButton>
                      <BaseButton
                        variant="ghost"
                        size="sm"
                        class="!text-rose-600"
                        :disabled="busy"
                        :aria-label="`Delete salary advance for ${row.employeeName || ''}`"
                        @click="deleteTarget = row; deleteError = ''"
                      >
                        <Trash2 :size="14" />
                      </BaseButton>
                    </template>
                    <BaseButton
                      v-else-if="row.status === 'Approved' && !isPaid(row)"
                      variant="ghost"
                      size="sm"
                      :disabled="busy"
                      @click="changeStatus(row, 'Paid')"
                    >
                      <Check :size="14" /> Mark paid
                    </BaseButton>
                    <BaseButton
                      v-else-if="row.status === 'Rejected'"
                      variant="ghost"
                      size="sm"
                      class="!text-rose-600"
                      :disabled="busy"
                      :aria-label="`Delete salary advance for ${row.employeeName || ''}`"
                      @click="deleteTarget = row; deleteError = ''"
                    >
                      <Trash2 :size="14" /> Delete
                    </BaseButton>
                  </div>
                </td>
              </tr>
              <tr v-if="!visibleRows.length">
                <td colspan="8" class="p-12 text-center text-ink-faint">
                  <p class="font-semibold">
                    {{ error ? 'Unable to load salary advances' : 'No salary advances here' }}
                  </p>
                  <p class="mt-2">
                    {{
                      error
                        ? 'Refresh to retry.'
                        : tab === 'Pending'
                          ? 'New advances appear here awaiting approval.'
                          : 'Try another status tab or create a new advance.'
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
      :title="`${editing ? 'Edit' : 'New'} salary advance`"
      subtitle="Saved advances start as Pending approval and are decided on this page."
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
        <FormField label="Loan date" required>
          <TextInput v-model="form.loanDate" type="date" />
        </FormField>
        <FormField label="Amount" required>
          <TextInput v-model="form.amount" type="number" min="0" step="0.01" placeholder="0.00" />
        </FormField>
        <p v-if="formError" role="alert" class="text-xs text-rose-600 sm:col-span-2">
          {{ formError }}
        </p>
      </form>
      <template #footer>
        <BaseButton variant="secondary" :disabled="busy" @click="dialog = false">Cancel</BaseButton>
        <BaseButton type="button" :disabled="busy" @click="save">
          {{ busy ? 'Saving…' : editing ? 'Save changes' : 'Save advance' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell
      v-if="deleteTarget"
      :open="Boolean(deleteTarget)"
      title="Delete salary advance"
      @close="deleteTarget = null"
    >
      <p class="text-sm text-ink-soft">
        Delete the salary advance for {{ deleteTarget.employeeName || 'this employee' }}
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
