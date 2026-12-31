<script setup lang="ts">
import {
  ArrowRight,
  Calculator,
  Check,
  History,
  RefreshCw,
  Send,
  Users,
} from '@lucide/vue'
import type { PayrollPageDefinition } from '../../features/payroll/catalog'
import {
  incrementLabel,
  previewSalaryIncrement,
  round2,
  salaryIncreaseModeForPage,
} from '../../features/payroll/salary-increments'

// Live salary increment screens (Increase Across Board, Increase By Category,
// Increase By Grade & Notch), modelled on templates/SalaryIncrease/*.cshtml
// and templates/salary-increase/*.js. Candidates are read from live employee
// salary info; "Set Increment" previews the effect on selected rows and "Post"
// commits the batch atomically through the payroll API (migration 066).

type Row = Record<string, any>

const props = defineProps<{ page: PayrollPageDefinition }>()

const mode = computed(() => salaryIncreaseModeForPage(props.page.id))
const modeLabel = computed(() => incrementLabel(mode.value))

const request = useRequestFetch()
const toast = useToast()
const { businessId, ensureBusiness } = useActiveBusiness()

const tab = ref<'prepare' | 'history'>('prepare')
const loading = ref(false)
const posting = ref(false)
const error = ref('')
const notice = ref('')
const salaryType = ref('Salaried')
const categoryId = ref('')
const salaryGradeId = ref('')
const salaryNotchId = ref('')
const isFixedAmount = ref(true)
const amount = ref('')
const percentage = ref('')

const categories = ref<Array<{ id: string; name: string }>>([])
const grades = ref<Array<{ id: string; name: string; salaryNotches: Array<{ id: string; notch: string; salary: number }> }>>([])
const candidates = ref<Row[]>([])
const selectedIds = ref<string[]>([])
const previewById = ref<Record<string, { previousSalary: number; incrementAmount: number; monthlySalary: number }>>({})
const batches = ref<Row[]>([])
const history = ref<Row[]>([])
const batchFilter = ref('')
const confirmOpen = ref(false)

const currency = 'GHS'
const formatMoney = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
    : '0.00'
}
const notchOptions = computed(() => {
  const grade = grades.value.find((g) => g.id === salaryGradeId.value)
  return (grade?.salaryNotches || []).map((notch) => ({
    value: notch.id,
    label: notch.notch,
  }))
})

const scopeReady = computed(() => {
  if (mode.value === 'by-category') return Boolean(categoryId.value)
  if (mode.value === 'by-grade-notch')
    return Boolean(salaryGradeId.value && salaryNotchId.value)
  return true
})

const selectedCount = computed(() => selectedIds.value.length)
const allSelected = computed(
  () => candidates.value.length > 0 && selectedIds.value.length === candidates.value.length,
)

const previewedRows = computed(() =>
  selectedIds.value
    .map((id) => candidates.value.find((row) => row.id === id))
    .filter((row): row is Row => Boolean(row && previewById.value[row.id])),
)

const totalIncrement = computed(() =>
  round2(previewedRows.value.reduce((sum, row) => sum + Number(previewById.value[row.id]?.incrementAmount || 0), 0)),
)
const totalCurrentSalary = computed(() =>
  round2(previewedRows.value.reduce((sum, row) => sum + Number(previewById.value[row.id]?.monthlySalary || 0), 0)),
)
const totalPreviousSalary = computed(() =>
  round2(previewedRows.value.reduce((sum, row) => sum + Number(previewById.value[row.id]?.previousSalary || 0), 0)),
)

const candidateColumns = computed(() => {
  const cols: Array<{ key: string; label: string; align?: 'right' | 'center' }> = [
    { key: 'selected', label: '', align: 'center' },
    { key: 'employeeIdentifier', label: 'Employee ID' },
    { key: 'employeeName', label: 'Employee Name' },
  ]
  if (mode.value === 'by-category')
    cols.push({ key: 'employeeCategoryName', label: 'Category' })
  if (mode.value === 'by-grade-notch') {
    cols.push({ key: 'salaryGradeName', label: 'Grade' })
    cols.push({ key: 'salaryNotchName', label: 'Notch' })
  }
  cols.push(
    { key: 'incrementAmount', label: 'Increment Amount', align: 'right' },
    { key: 'monthlySalary', label: 'Current Salary', align: 'right' },
    { key: 'previousSalary', label: 'Previous Salary', align: 'right' },
  )
  return cols
})

const historyColumns = [
  { key: 'employeeIdentifier', label: 'Employee ID' },
  { key: 'employeeName', label: 'Employee Name' },
  { key: 'mode', label: 'Mode' },
  { key: 'salaryType', label: 'Salary Type' },
  { key: 'previousSalary', label: 'Previous Salary', align: 'right' as const },
  { key: 'incrementAmount', label: 'Increment Amount', align: 'right' as const },
  { key: 'currentSalary', label: 'Current Salary', align: 'right' as const },
  { key: 'createdAt', label: 'Posted At' },
]

const batchColumns = [
  { key: 'mode', label: 'Mode' },
  { key: 'salaryType', label: 'Salary Type' },
  { key: 'basis', label: 'Basis' },
  { key: 'employeeCount', label: 'Employees', align: 'right' as const },
  { key: 'totalIncrement', label: 'Total Increment', align: 'right' as const },
  { key: 'createdAt', label: 'Posted At' },
]

const visibleHistory = computed(() =>
  batchFilter.value
    ? history.value.filter((row) => row.batchId === batchFilter.value)
    : history.value,
)

function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}
function errorMessage(e: unknown): string {
  const data = (e as { data?: { statusMessage?: string; message?: string } })?.data
  return data?.statusMessage || data?.message || (e as { message?: string })?.message || 'Request failed. Please retry.'
}
function asList(data: unknown): Row[] {
  if (Array.isArray(data)) return data as Row[]
  return ((data as { data?: Row[] } | null)?.data || []) as Row[]
}
function formatDate(value: unknown): string {
  if (!value) return '—'
  const date = new Date(String(value))
  return Number.isNaN(date.getTime())
    ? String(value)
    : date.toLocaleString('en-GH', { dateStyle: 'medium', timeStyle: 'short' })
}
function modeText(value: unknown): string {
  if (value === 'by-category') return 'By Category'
  if (value === 'by-grade-notch') return 'By Grade & Notch'
  return 'Across Board'
}
function basisText(row: Row): string {
  return row.isFixedAmount
    ? `Fixed ${formatMoney(row.amount)}`
    : `${row.percentage}% of Basic`
}

function clearPreview() {
  selectedIds.value = []
  previewById.value = {}
  notice.value = ''
}

async function loadCatalogues(unit: string) {
  const [categoryRes, gradeRes] = await Promise.all([
    scopedRequest('/api/payroll/employee-categories').catch(() => ({ data: [] })),
    scopedRequest('/api/payroll/salary-grades').catch(() => []),
  ])
  categories.value = asList(categoryRes).map((row) => ({
    id: String(row.id),
    name: String(row.name || ''),
  }))
  grades.value = asList(gradeRes).map((row) => ({
    id: String(row.id),
    name: String(row.name || ''),
    salaryNotches: (row.salaryNotches || []).map((notch: Row) => ({
      id: String(notch.id),
      notch: String(notch.notch || ''),
      salary: Number(notch.salary || 0),
    })),
  }))
}

async function loadCandidates() {
  if (!businessId.value || !scopeReady.value) {
    candidates.value = []
    clearPreview()
    return
  }
  const query: Record<string, string> = {
    mode: mode.value,
    salaryType: salaryType.value,
  }
  if (mode.value === 'by-category') query.categoryId = categoryId.value
  if (mode.value === 'by-grade-notch') {
    query.salaryGradeId = salaryGradeId.value
    query.salaryNotchId = salaryNotchId.value
  }
  const sep = withBusiness('/api/payroll/salary-increment-candidates').includes('?') ? '&' : '?'
  const params = new URLSearchParams(query)
  const response = await scopedRequest(
    `/api/payroll/salary-increment-candidates?${params.toString()}`,
  ) as { data?: Row[] }
  candidates.value = asList(response).map((row) => ({
    ...row,
    incrementAmount: 0,
    previousSalary: Number(row.previousSalary ?? 0),
    monthlySalary: Number(row.monthlySalary ?? 0),
  }))
  clearPreview()
}

async function loadHistory() {
  const [batchRes, historyRes] = await Promise.all([
    scopedRequest('/api/payroll/salary-increment-batches').catch(() => ({ data: [] })),
    scopedRequest('/api/payroll/salary-increment-history').catch(() => ({ data: [] })),
  ])
  batches.value = asList(batchRes)
  history.value = asList(historyRes)
  if (batchFilter.value && !batches.value.some((b) => b.id === batchFilter.value))
    batchFilter.value = ''
}

async function reloadAll() {
  error.value = ''
  if (!businessId.value) await ensureBusiness()
  if (!businessId.value) {
    error.value = 'Select a business to view salary increments.'
    candidates.value = []
    batches.value = []
    history.value = []
    return
  }
  loading.value = true
  try {
    await loadCatalogues(businessId.value)
    await Promise.all([loadCandidates(), loadHistory()])
  } catch (e) {
    error.value = errorMessage(e)
  } finally {
    loading.value = false
  }
}

function toggleRow(id: string, checked: boolean) {
  const next = new Set(selectedIds.value)
  if (checked) next.add(id)
  else {
    next.delete(id)
    const preview = { ...previewById.value }
    delete preview[id]
    previewById.value = preview
  }
  selectedIds.value = [...next]
}

function toggleAll(checked: boolean) {
  selectedIds.value = checked ? candidates.value.map((row) => String(row.id)) : []
  previewById.value = {}
  notice.value = ''
}

function setIncrement() {
  notice.value = ''
  if (!selectedIds.value.length) {
    toast.info('Select an employee', 'Tick at least one employee before setting an increment.')
    return
  }
  const value = Number(isFixedAmount.value ? amount.value : percentage.value)
  if (!Number.isFinite(value) || value <= 0 || (!isFixedAmount.value && value > 1000)) {
    toast.error('Enter a valid increase', isFixedAmount.value
      ? 'Enter a fixed amount greater than zero.'
      : 'Enter a percentage greater than zero and no more than 1000.')
    return
  }
  const preview: Record<string, { previousSalary: number; incrementAmount: number; monthlySalary: number }> = {}
  for (const row of candidates.value) {
    if (!selectedIds.value.includes(String(row.id))) continue
    preview[String(row.id)] = previewSalaryIncrement(Number(row.monthlySalary || 0), {
      isFixedAmount: isFixedAmount.value,
      amount: value,
      percentage: value,
    })
  }
  previewById.value = preview
  notice.value = `${selectedIds.value.length} employee${selectedIds.value.length === 1 ? '' : 's'} previewed · total increment ${formatMoney(totalIncrement.value)} ${currency}. Review before posting.`
}

async function postIncrement() {
  confirmOpen.value = false
  if (!previewedRows.value.length) {
    toast.info('Set the increment first', 'Preview the increment before posting.')
    return
  }
  posting.value = true
  error.value = ''
  try {
    const body = {
      mode: mode.value,
      salaryType: salaryType.value,
      isFixedAmount: isFixedAmount.value,
      amount: isFixedAmount.value ? Number(amount.value) : 0,
      percentage: isFixedAmount.value ? 0 : Number(percentage.value),
      categoryId: mode.value === 'by-category' ? categoryId.value : '',
      salaryGradeId: mode.value === 'by-grade-notch' ? salaryGradeId.value : '',
      salaryNotchId: mode.value === 'by-grade-notch' ? salaryNotchId.value : '',
      salaryData: previewedRows.value.map((row) => {
        const preview = previewById.value[String(row.id)]
        return {
          id: row.id,
          employeeId: row.employeeId,
          previousSalary: preview.previousSalary,
          incrementAmount: preview.incrementAmount,
          monthlySalary: preview.monthlySalary,
        }
      }),
    }
    const result = await scopedRequest('/api/payroll/salary-increments', {
      method: 'POST',
      body,
    }) as { processedCount?: number; totalIncrement?: number }
    toast.success(
      'Salary increment posted',
      `${result?.processedCount ?? body.salaryData.length} employee salary records updated.`,
    )
    await reloadAll()
    tab.value = 'history'
  } catch (e) {
    error.value = errorMessage(e)
    toast.error('Unable to post salary increment', error.value)
  } finally {
    posting.value = false
  }
}

watch(salaryType, () => { void loadCandidates().catch((e) => { error.value = errorMessage(e) }) })
watch(categoryId, () => { void loadCandidates().catch((e) => { error.value = errorMessage(e) }) })
watch(salaryGradeId, () => {
  salaryNotchId.value = ''
  void loadCandidates().catch((e) => { error.value = errorMessage(e) })
})
watch(salaryNotchId, () => { void loadCandidates().catch((e) => { error.value = errorMessage(e) }) })
watch(businessId, () => {
  categories.value = []
  grades.value = []
  void reloadAll()
})
onMounted(() => { void reloadAll() })
</script>

<template>
  <div class="space-y-6">
    <PageHeader :title="page.title" :subtitle="page.description" :icon="page.icon">
      <BaseButton to="/payroll" variant="secondary" size="sm">
        <ArrowRight :size="14" class="rotate-180" /> Dashboard
      </BaseButton>
      <BaseButton variant="secondary" size="sm" :loading="loading" @click="reloadAll">
        <RefreshCw :size="14" /> Refresh
      </BaseButton>
    </PageHeader>

    <div v-if="error" class="rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">
      {{ error }}
    </div>

    <div class="flex gap-1 border-b border-line">
      <button type="button" class="flex items-center gap-2 border-b-2 px-4 py-2.5 text-xs font-semibold transition" :class="tab === 'prepare' ? 'border-primary text-primary' : 'border-transparent text-ink-faint hover:text-ink'" @click="tab = 'prepare'">
        <Calculator :size="14" /> Prepare increase
      </button>
      <button type="button" class="flex items-center gap-2 border-b-2 px-4 py-2.5 text-xs font-semibold transition" :class="tab === 'history' ? 'border-primary text-primary' : 'border-transparent text-ink-faint hover:text-ink'" @click="tab = 'history'">
        <History :size="14" /> Increment history <span class="rounded-full bg-canvas px-2 py-0.5 text-[10px]">{{ history.length }}</span>
      </button>
    </div>

    <template v-if="tab === 'prepare'">
      <section class="rounded-xl border border-line bg-surface p-5 shadow-sm">
        <div class="flex flex-wrap items-start justify-between gap-3">
          <div>
            <p class="text-[10px] font-bold uppercase tracking-[0.12em] text-primary">Salary changes · {{ modeLabel }}</p>
            <h2 class="mt-1 text-base font-semibold text-ink">Set the increment</h2>
            <p class="mt-1 text-xs leading-5 text-ink-faint">Choose the employees, set a fixed amount or % of basic, preview the new salaries, then post to update live employee salary info.</p>
          </div>
          <Badge tone="blue" size="sm">{{ salaryType }}</Badge>
        </div>

        <div class="mt-5 grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
          <FormField label="Salary Type" required>
            <SelectInput v-model="salaryType" :options="[{ value: 'Salaried', label: 'Salaried' }, { value: 'Hourly', label: 'Hourly' }]" />
          </FormField>

          <FormField v-if="mode === 'by-category'" label="Employee Category" required>
            <SelectInput v-model="categoryId" placeholder="Select Category" :options="categories.map((c) => ({ value: c.id, label: c.name }))" />
          </FormField>

          <FormField v-if="mode === 'by-grade-notch'" label="Salary Grade" required>
            <SelectInput v-model="salaryGradeId" placeholder="Select Salary Grade" :options="grades.map((g) => ({ value: g.id, label: g.name }))" />
          </FormField>

          <FormField v-if="mode === 'by-grade-notch'" label="Salary Notch" required>
            <SelectInput v-model="salaryNotchId" placeholder="Select Salary Notch" :disabled="!salaryGradeId" :options="notchOptions" />
          </FormField>

          <div class="sm:col-span-2">
            <span class="block text-xs font-semibold leading-[18px] text-ink-soft">Increment basis <span class="text-red-500">*</span></span>
            <div class="mt-1.5 flex flex-wrap items-center gap-4 rounded-lg border border-line bg-canvas/40 px-3 py-2">
              <label class="flex cursor-pointer items-center gap-2 text-xs font-medium text-ink">
                <input v-model="isFixedAmount" type="radio" :value="true" name="increment-basis" @change="previewById = {}; notice = ''"> Fixed Amount?
              </label>
              <label class="flex cursor-pointer items-center gap-2 text-xs font-medium text-ink">
                <input v-model="isFixedAmount" type="radio" :value="false" name="increment-basis" @change="previewById = {}; notice = ''"> % of Basic?
              </label>
            </div>
          </div>

          <FormField v-if="isFixedAmount" label="Amount" required :hint="`Monthly increase in ${currency}`">
            <TextInput v-model="amount" type="number" min="0.01" step="0.01" placeholder="0.00" @input="previewById = {}; notice = ''" />
          </FormField>
          <FormField v-else label="Percentage" required hint="Percentage of current monthly salary">
            <TextInput v-model="percentage" type="number" min="0.01" max="1000" step="0.01" placeholder="0" @input="previewById = {}; notice = ''" />
          </FormField>
        </div>

        <div class="mt-5 flex flex-wrap items-center gap-2">
          <BaseButton :disabled="!selectedCount" @click="setIncrement"><Calculator :size="15" /> Set Increment</BaseButton>
          <BaseButton variant="success" :loading="posting" :disabled="!previewedRows.length" @click="confirmOpen = true"><Send :size="15" /> Post</BaseButton>
          <span v-if="notice" class="text-xs font-medium text-emerald-700 dark:text-emerald-300">{{ notice }}</span>
        </div>
      </section>

      <section class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm">
        <header class="flex flex-wrap items-center justify-between gap-3 border-b border-line px-4 py-4 sm:px-5">
          <div>
            <h2 class="text-sm font-semibold text-ink">Employees in scope</h2>
            <p class="mt-1 text-[11px] text-ink-faint">
              {{ candidates.length }} employee{{ candidates.length === 1 ? '' : 's' }} with live salary info
              <span v-if="!scopeReady"> · choose {{ mode === 'by-category' ? 'a category' : 'a grade and notch' }} to load employees</span>
            </p>
          </div>
          <div class="flex items-center gap-3 text-xs">
            <label class="flex cursor-pointer items-center gap-1.5 text-ink-soft">
              <input type="checkbox" :checked="allSelected" :disabled="!candidates.length" @change="toggleAll(($event.target as HTMLInputElement).checked)"> Select all
            </label>
            <span class="text-ink-faint">{{ selectedCount }} selected</span>
          </div>
        </header>

        <DataTable :columns="candidateColumns" :rows="candidates" :loading="loading" row-key="id" :empty="scopeReady ? 'No employee salary records match this scope.' : 'Choose the filters above to load employees.'">
          <template #cell="{ col, row, value }">
            <input v-if="col.key === 'selected'" type="checkbox" :aria-label="`Select ${row.employeeName || row.employeeIdentifier}`" :checked="selectedIds.includes(String(row.id))" @change="toggleRow(String(row.id), ($event.target as HTMLInputElement).checked)">
            <span v-else-if="col.key === 'incrementAmount' || col.key === 'monthlySalary' || col.key === 'previousSalary'" :class="col.key === 'incrementAmount' && previewById[row.id] ? 'font-semibold text-emerald-700 dark:text-emerald-300' : ''">
              {{ formatMoney(previewById[row.id]?.[col.key] ?? value) }}
            </span>
            <span v-else-if="col.key === 'employeeName'" class="font-medium text-ink">{{ value || '—' }}</span>
            <span v-else>{{ value || '—' }}</span>
          </template>
        </DataTable>

        <div v-if="previewedRows.length" class="flex flex-wrap items-center justify-between gap-3 border-t border-line bg-canvas/45 px-4 py-3 text-[11px] sm:px-5">
          <span class="flex items-center gap-2 font-semibold text-ink"><Users :size="14" class="text-primary" /> {{ previewedRows.length }} employees staged for posting</span>
          <span class="flex flex-wrap gap-x-5 gap-y-1 text-ink-soft">
            <span>Previous {{ formatMoney(totalPreviousSalary) }}</span>
            <span>Increment {{ formatMoney(totalIncrement) }}</span>
            <span class="font-semibold text-ink">New {{ formatMoney(totalCurrentSalary) }}</span>
          </span>
        </div>
      </section>
    </template>

    <template v-else>
      <section class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm">
        <header class="border-b border-line px-4 py-4 sm:px-5">
          <h2 class="text-sm font-semibold text-ink">Posted increment batches</h2>
          <p class="mt-1 text-[11px] text-ink-faint">Each post is recorded atomically with its parameters and affected employees.</p>
        </header>
        <DataTable :columns="batchColumns" :rows="batches" :loading="loading" row-key="id" empty="No salary increments have been posted yet.">
          <template #cell="{ col, row, value }">
            <button v-if="col.key === 'mode'" type="button" class="font-semibold text-primary hover:underline" @click="batchFilter = batchFilter === row.id ? '' : row.id">{{ modeText(value) }}</button>
            <span v-else-if="col.key === 'basis'">{{ basisText(row) }}</span>
            <span v-else-if="col.key === 'createdAt'">{{ formatDate(value) }}</span>
            <span v-else-if="col.key === 'totalIncrement'">{{ formatMoney(value) }}</span>
            <span v-else>{{ value ?? '—' }}</span>
          </template>
        </DataTable>
      </section>

      <section class="overflow-hidden rounded-xl border border-line bg-surface shadow-sm">
        <header class="flex flex-wrap items-center justify-between gap-3 border-b border-line px-4 py-4 sm:px-5">
          <div>
            <h2 class="text-sm font-semibold text-ink">Salary increment history</h2>
            <p class="mt-1 text-[11px] text-ink-faint">{{ visibleHistory.length }} entries · employee names are preserved as posted</p>
          </div>
          <FormField v-if="batches.length" label="Filter by batch">
            <SelectInput v-model="batchFilter" placeholder="All batches" :options="batches.map((b) => ({ value: b.id, label: `${modeText(b.mode)} · ${formatDate(b.createdAt)}` }))" />
          </FormField>
        </header>
        <DataTable :columns="historyColumns" :rows="visibleHistory" :loading="loading" row-key="id" empty="No increment history is available.">
          <template #cell="{ col, value }">
            <span v-if="col.key === 'mode'">{{ modeText(value) }}</span>
            <span v-else-if="col.key === 'createdAt'">{{ formatDate(value) }}</span>
            <span v-else-if="col.key === 'previousSalary' || col.key === 'incrementAmount' || col.key === 'currentSalary'">{{ formatMoney(value) }}</span>
            <span v-else-if="col.key === 'employeeName'" class="font-medium text-ink">{{ value || '—' }}</span>
            <span v-else>{{ value ?? '—' }}</span>
          </template>
        </DataTable>
      </section>
    </template>

    <ConfirmDialog
      :open="confirmOpen"
      title="Post salary increment?"
      :message="`This will update ${previewedRows.length} employee salary records by a total of ${formatMoney(totalIncrement)} ${currency} and write an audit history batch. This cannot be undone.`"
      confirm-label="Post increment"
      :loading="posting"
      @cancel="confirmOpen = false"
      @confirm="postIncrement"
    />
  </div>
</template>
