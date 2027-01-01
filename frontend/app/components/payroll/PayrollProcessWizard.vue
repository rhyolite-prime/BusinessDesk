<script setup lang="ts">
import {
  AlertTriangle,
  ArrowRight,
  BadgeCheck,
  Banknote,
  CalendarDays,
  Check,
  ChevronRight,
  ClipboardList,
  FileCheck2,
  Landmark,
  Loader2,
  Lock,
  Play,
  RefreshCw,
  Scale,
  Send,
  Users,
  Wallet,
} from '@lucide/vue'
import {
  checklistProgress,
  formatDateTime,
  formatMoney,
  runStatusLabel,
  runStatusTone,
  stepState,
  type ChecklistStep,
  type PayrollChecklist,
  type PayrollRun,
  type PayrollRunDetail,
  type PostingPreview,
} from '../../features/payroll/processing'

const request = useRequestFetch()
const toast = useToast()
const { businessId, ensureBusiness } = useActiveBusiness()

const now = new Date()
const year = ref(now.getUTCFullYear())
const month = ref(now.getUTCMonth() + 1)

const yearOptions = computed(() =>
  [now.getUTCFullYear() - 2, now.getUTCFullYear() - 1, now.getUTCFullYear(), now.getUTCFullYear() + 1].map(
    value => ({ value: String(value), label: String(value) }),
  ),
)
const monthOptions = [
  'January', 'February', 'March', 'April', 'May', 'June',
  'July', 'August', 'September', 'October', 'November', 'December',
].map((label, index) => ({ value: String(index + 1), label }))
const periodText = computed(() => `${monthOptions[Number(month.value) - 1]?.label} ${year.value}`)

function withBusiness(url: string): string {
  const separator = url.includes('?') ? '&' : '?'
  return `${url}${separator}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scoped<T>(url: string, options?: Record<string, any>): Promise<T> {
  return (request as any)(withBusiness(url), options)
}

const checklist = ref<PayrollChecklist | null>(null)
const runs = ref<PayrollRun[]>([])
const loadingChecks = ref(false)
const loadingRuns = ref(false)
const loadError = ref('')
const busy = ref('')
const actionError = ref('')
const actionNotice = ref('')

const activeRun = ref<PayrollRunDetail | null>(null)
const posting = ref<PostingPreview | null>(null)
const postingError = ref('')
const postingDate = ref('')
const postedResult = ref<Record<string, any> | null>(null)

const stepIndex = ref(0)
const confirmProcess = ref(false)
const processNotes = ref('')
const confirmPost = ref(false)
const payoutBusy = ref(false)
const payoutNotice = ref('')
const showAllEmployees = ref(false)

const accountsOpen = ref(false)
const accountCatalog = ref<Array<{ id: string; accountNumber: string; accountName: string }>>([])
const accountsLoading = ref(false)
const accountsError = ref('')
const accountsBusy = ref(false)
const accountsDraft = reactive<Record<string, string>>({})

const stepIcons: Record<string, any> = {
  period: CalendarDays,
  workforce: Users,
  statutory: Scale,
  entries: ClipboardList,
  funding: Wallet,
  review: FileCheck2,
}

const progress = computed(() => checklistProgress(checklist.value))
const steps = computed<ChecklistStep[]>(() => checklist.value?.steps ?? [])
const currentStep = computed<ChecklistStep | null>(() => steps.value[stepIndex.value] ?? null)
const canProcess = computed(() => Boolean(checklist.value?.canProcess) && !activeRun.value)
const currencyCode = computed(() => checklist.value?.float.currencyCode || 'GHS')

function statusTone(status: string) {
  return status === 'pass' ? 'green' : status === 'warning' ? 'amber' : 'red'
}
function statusIcon(status: string) {
  return status === 'pass' ? Check : status === 'warning' ? AlertTriangle : Lock
}
function stepBadge(step: ChecklistStep) {
  const state = stepState(step)
  return state === 'ready' ? 'green' : state === 'attention' ? 'amber' : 'red'
}
function stepLabel(step: ChecklistStep) {
  const state = stepState(step)
  return state === 'ready' ? 'Ready' : state === 'attention' ? 'Review' : 'Blocked'
}
function canOpenStep(index: number) {
  const frontier = progress.value.firstBlockedIndex
  if (frontier === -1) return true
  return index <= frontier
}
function goToStep(index: number) {
  if (!canOpenStep(index)) {
    toast.error('Complete the blocking checks first', 'Resolve the earlier step before moving on.')
    return
  }
  stepIndex.value = Math.max(0, Math.min(index, steps.value.length - 1))
}
function nextStep() {
  if (stepIndex.value < steps.value.length - 1) stepIndex.value += 1
}

async function loadChecklist() {
  if (!businessId.value) return
  loadingChecks.value = true
  loadError.value = ''
  try {
    checklist.value = await scoped<PayrollChecklist>('/api/payroll-processing/checklist', {
      query: { accountingUnitId: businessId.value, month: month.value, year: year.value },
      timeout: 20000,
      retry: 0,
    })
    const frontier = progress.value.firstBlockedIndex
    if (frontier !== -1) stepIndex.value = Math.min(stepIndex.value, frontier)
  } catch (error: any) {
    loadError.value = error?.data?.statusMessage || 'Could not load the payroll checklist.'
    checklist.value = null
  } finally {
    loadingChecks.value = false
  }
}

async function loadRuns() {
  if (!businessId.value) return
  loadingRuns.value = true
  try {
    const result = await scoped<{ data?: PayrollRun[] }>('/api/payroll-processing/runs', {
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
    runs.value = result?.data ?? []
  } catch {
    runs.value = []
  } finally {
    loadingRuns.value = false
  }
}

async function refreshAll() {
  posting.value = null
  postedResult.value = null
  await Promise.all([loadChecklist(), loadRuns()])
}

watch([month, year], () => {
  activeRun.value = null
  posting.value = null
  postedResult.value = null
  stepIndex.value = 0
  refreshAll()
})
watch(businessId, () => {
  activeRun.value = null
  refreshAll()
})

async function processPayroll() {
  if (!canProcess.value) return
  busy.value = 'process'
  actionError.value = ''
  actionNotice.value = ''
  try {
    // The run-create response nests the run under `run`; the id lives at
    // result.run.id, not at the top level.
    const result = await scoped<{ run?: PayrollRun }>('/api/payroll-processing/runs', {
      method: 'POST',
      body: { month: month.value, year: year.value, notes: processNotes.value.trim() },
      query: { accountingUnitId: businessId.value },
      timeout: 120000,
      retry: 0,
    })
    await loadRun(result.run?.id ?? '')
    await Promise.all([loadRuns(), loadChecklist()])
    const attempt = activeRun.value?.run.attempt ?? 1
    actionNotice.value =
      attempt > 1
        ? `Attempt ${attempt} calculated. The previous ${periodText.value} results were soft-deleted and replaced.`
        : `${periodText.value} payroll calculated for ${activeRun.value?.run.employeeCount ?? 0} employees.`
    toast.success('Payroll calculated', actionNotice.value)
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'Payroll processing failed.'
    toast.error('Payroll not processed', actionError.value)
  } finally {
    busy.value = ''
    confirmProcess.value = false
  }
}

async function loadRun(id: string) {
  if (!id) return
  busy.value = busy.value || 'load'
  try {
    activeRun.value = await scoped<PayrollRunDetail>(
      `/api/payroll-processing/runs/${encodeURIComponent(id)}`,
      { query: { accountingUnitId: businessId.value }, timeout: 30000, retry: 0 },
    )
    posting.value = null
    postedResult.value = null
    showAllEmployees.value = false
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'Could not load the payroll run.'
  } finally {
    busy.value = ''
  }
}

async function openRun(run: PayrollRun) {
  await loadRun(run.id)
  window.scrollTo({ top: 0, behavior: 'smooth' })
}

async function previewPosting() {
  if (!activeRun.value) return
  busy.value = 'preview'
  postingError.value = ''
  try {
    posting.value = await scoped<PostingPreview>(
      `/api/payroll-processing/runs/${encodeURIComponent(activeRun.value.run.id)}/posting`,
      {
        query: {
          accountingUnitId: businessId.value,
          postingDate: postingDate.value || undefined,
        },
        timeout: 30000,
        retry: 0,
      },
    )
    if (!postingDate.value && posting.value?.postingDate) postingDate.value = posting.value.postingDate
    if (!posting.value?.canPost) {
      postingError.value = posting.value?.message || 'Map the posting accounts before posting.'
    }
  } catch (error: any) {
    posting.value = null
    postingError.value = error?.data?.statusMessage || 'Could not build the journal preview.'
  } finally {
    busy.value = ''
  }
}

async function postRun() {
  if (!activeRun.value) return
  busy.value = 'post'
  postingError.value = ''
  try {
    postedResult.value = await scoped<Record<string, any>>(
      `/api/payroll-processing/runs/${encodeURIComponent(activeRun.value.run.id)}/post`,
      {
        method: 'POST',
        body: { postingDate: posting.value?.postingDate || postingDate.value || '' },
        query: { accountingUnitId: businessId.value },
        timeout: 60000,
        retry: 0,
      },
    )
    confirmPost.value = false
    posting.value = null
    await loadRun(activeRun.value.run.id)
    await loadRuns()
    toast.success('Payroll posted', postedResult.value?.message || 'The journal entry is in the ledger.')
  } catch (error: any) {
    postingError.value = error?.data?.statusMessage || 'Posting failed.'
    toast.error('Payroll not posted', postingError.value)
  } finally {
    busy.value = ''
  }
}

async function payoutRun() {
  if (!activeRun.value) return
  payoutBusy.value = true
  payoutNotice.value = ''
  try {
    const result = await scoped<Record<string, any>>('/api/payroll-float/payout', {
      method: 'POST',
      body: { processRunId: activeRun.value.run.id },
      query: { accountingUnitId: businessId.value },
      timeout: 90000,
      retry: 0,
    })
    payoutNotice.value = result?.message || 'Salaries paid from the float account.'
    toast.success('Salaries paid', payoutNotice.value)
    await loadRun(activeRun.value.run.id)
    await loadRuns()
  } catch (error: any) {
    payoutNotice.value = error?.data?.statusMessage || 'The float payout failed.'
    toast.error('Payout failed', payoutNotice.value)
  } finally {
    payoutBusy.value = false
  }
}

async function openAccounts() {
  accountsOpen.value = true
  accountsError.value = ''
  accountsLoading.value = true
  try {
    const [mapping, catalog] = await Promise.all([
      scoped<any>('/api/payroll-processing/posting-accounts', {
        query: { accountingUnitId: businessId.value },
        timeout: 20000,
        retry: 0,
      }),
      loadAccountCatalog(),
    ])
    accountCatalog.value = catalog
    for (const key of Object.keys(accountsDraft)) delete accountsDraft[key]
    // The API returns the mapping as [{ key, label, accountId, mapped }].
    const rows = Array.isArray(mapping?.accounts) ? mapping.accounts : []
    for (const row of rows) accountsDraft[row.key] = row.accountId || ''
  } catch (error: any) {
    accountsError.value = error?.data?.statusMessage || 'Could not load the posting accounts.'
  } finally {
    accountsLoading.value = false
  }
}

async function loadAccountCatalog() {
  const collected: Array<{ id: string; accountNumber: string; accountName: string }> = []
  for (let pageNo = 1; pageNo <= 25; pageNo++) {
    const page = await scoped<{ data?: Array<{ id: string; accountNumber: string; accountName: string; status?: string }>; totalPages?: number }>(
      '/api/ledger/accounts',
      { query: { accountingUnitId: businessId.value, pageNo, pageSize: 200 }, timeout: 15000, retry: 0 },
    )
    const data = page?.data ?? []
    for (const row of data) {
      if (row.status && row.status !== 'active') continue
      collected.push({ id: row.id, accountNumber: row.accountNumber, accountName: row.accountName })
    }
    if (!data.length || pageNo >= Number(page?.totalPages || 1)) break
  }
  return collected.sort((a, b) => a.accountNumber.localeCompare(b.accountNumber))
}

async function saveAccounts() {
  accountsBusy.value = true
  accountsError.value = ''
  try {
    await scoped('/api/payroll-processing/posting-accounts', {
      method: 'PUT',
      body: { accounts: { ...accountsDraft } },
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
    accountsOpen.value = false
    toast.success('Posting accounts saved', 'Journal previews will use this mapping.')
    await loadChecklist()
  } catch (error: any) {
    accountsError.value = error?.data?.statusMessage || 'Could not save the posting accounts.'
  } finally {
    accountsBusy.value = false
  }
}

const accountOptions = computed(() =>
  accountCatalog.value.map(row => ({
    value: row.id,
    label: `${row.accountNumber} · ${row.accountName}`,
  })),
)
// Mirrors kAccountSpecs in PayrollProcessingService.cc.
const postingAccountFields = [
  { key: 'salaryExpense', label: 'Salary expense' },
  { key: 'allowanceExpense', label: 'Allowances & overtime expense' },
  { key: 'employerContributionExpense', label: 'Employer contribution expense' },
  { key: 'payePayable', label: 'PAYE payable' },
  { key: 'ssnitPayable', label: 'SSNIT payable' },
  { key: 'pensionPayable', label: 'Pension payable' },
  { key: 'deductionsPayable', label: 'Other deductions payable' },
  { key: 'loansReceivable', label: 'Staff loans receivable' },
  { key: 'advancesReceivable', label: 'Salary advances receivable' },
  { key: 'netPayPayable', label: 'Net pay payable' },
  { key: 'floatClearing', label: 'Float clearing account' },
]
const accountFields = computed(() => {
  const required = [...(posting.value?.requiredAccounts ?? [])]
  if (required.length) return required.map(item => ({ key: item.key, label: item.label }))
  return postingAccountFields
})

const employees = computed(() => activeRun.value?.employees ?? [])
const visibleEmployees = computed(() =>
  showAllEmployees.value ? employees.value : employees.value.slice(0, 25),
)

onMounted(async () => {
  await ensureBusiness()
  if (businessId.value) await refreshAll()
})
</script>

<template>
  <div class="space-y-6">
    <PageHeader
      title="Process Payroll"
      subtitle="Work through every dependency, calculate the month and post it to the ledger."
      icon="check-circle"
    >
      <BaseButton to="/payroll" variant="secondary" size="sm">
        <ArrowRight :size="14" class="rotate-180" /> Dashboard
      </BaseButton>
      <BaseButton variant="secondary" size="sm" :disabled="loadingChecks" @click="refreshAll">
        <RefreshCw :size="14" :class="loadingChecks ? 'animate-spin' : ''" /> Refresh checks
      </BaseButton>
      <BaseButton variant="secondary" size="sm" @click="openAccounts">
        <Landmark :size="14" /> Posting accounts
      </BaseButton>
    </PageHeader>

    <section class="rounded-xl border border-line bg-surface p-4 shadow-sm sm:p-5">
      <div class="flex flex-wrap items-end gap-4">
        <FormField label="Payroll month" required>
          <SelectInput v-model="month" :options="monthOptions" placeholder="Month" />
        </FormField>
        <FormField label="Year" required>
          <SelectInput v-model="year" :options="yearOptions" placeholder="Year" />
        </FormField>
        <div class="min-w-[220px] flex-1">
          <div class="flex items-center justify-between text-xs font-semibold text-ink-soft">
            <span>Checklist readiness</span>
            <span>{{ progress.resolved }} / {{ progress.total }} checks</span>
          </div>
          <div class="mt-2 h-2 overflow-hidden rounded-full bg-canvas">
            <div
              class="h-full rounded-full transition-all"
              :class="progress.blocked ? 'bg-amber-500' : 'bg-emerald-500'"
              :style="{ width: `${progress.percent}%` }"
            />
          </div>
          <p class="mt-1.5 text-[11px] text-ink-faint">
            <span v-if="progress.blocked">{{ progress.blockers.length }} blocking · </span>
            <span v-if="progress.warnings.length">{{ progress.warnings.length }} to review · </span>
            <span>{{ periodText }} · {{ checklist?.totals.employees ?? 0 }} employees</span>
          </p>
        </div>
        <div class="flex items-center gap-2 pb-1">
          <Badge :tone="checklist?.canProcess ? 'green' : 'red'" dot size="sm">
            {{ checklist?.canProcess ? 'Ready to process' : 'Blocked' }}
          </Badge>
        </div>
      </div>
    </section>

    <p v-if="loadError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">
      {{ loadError }}
    </p>

    <div v-if="checklist" class="grid grid-cols-1 gap-6 xl:grid-cols-[300px_minmax(0,1fr)]">
      <nav aria-label="Payroll processing steps" class="space-y-2">
        <template v-for="(step, index) in steps" :key="step.key">
          <button
            type="button"
            class="w-full rounded-xl border bg-surface px-4 py-3 text-left transition"
            :class="index === stepIndex ? 'border-primary/50 shadow-sm ring-1 ring-primary/15' : 'border-line hover:bg-canvas/70'"
            :aria-current="index === stepIndex ? 'step' : undefined"
            @click="goToStep(index)"
          >
            <div class="flex items-start gap-3">
              <span
                class="mt-0.5 grid h-8 w-8 shrink-0 place-items-center rounded-lg"
                :class="stepState(step) === 'blocked' ? 'bg-rose-50 text-rose-600' : stepState(step) === 'attention' ? 'bg-amber-50 text-amber-600' : 'bg-emerald-50 text-emerald-700'"
              >
                <component :is="stepIcons[step.key] || ClipboardList" :size="16" />
              </span>
              <div class="min-w-0 flex-1">
                <div class="flex items-center justify-between gap-2">
                  <p class="truncate text-sm font-semibold text-ink">{{ index + 1 }}. {{ step.title }}</p>
                  <Badge :tone="stepBadge(step)" size="sm">{{ stepLabel(step) }}</Badge>
                </div>
                <p class="mt-1 line-clamp-2 text-[11px] leading-4 text-ink-faint">{{ step.description }}</p>
              </div>
            </div>
          </button>
        </template>
      </nav>

      <div class="space-y-5">
        <section v-if="currentStep" class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
          <div class="flex flex-wrap items-start justify-between gap-3">
            <div>
              <h2 class="text-base font-semibold text-ink">{{ currentStep.title }}</h2>
              <p class="mt-1 text-xs leading-5 text-ink-faint">{{ currentStep.description }}</p>
            </div>
            <Badge :tone="stepBadge(currentStep)" dot size="sm">{{ stepLabel(currentStep) }}</Badge>
          </div>

          <ul class="mt-5 space-y-2">
            <li
              v-for="check in currentStep.checks"
              :key="check.key"
              class="flex flex-wrap items-start gap-3 rounded-lg border px-3 py-2.5"
              :class="check.status === 'blocked' ? 'border-rose-200 bg-rose-50/60' : check.status === 'warning' ? 'border-amber-200 bg-amber-50/60' : 'border-line bg-canvas/40'"
            >
              <span
                class="mt-0.5 grid h-6 w-6 shrink-0 place-items-center rounded-full"
                :class="check.status === 'pass' ? 'bg-emerald-100 text-emerald-700' : check.status === 'warning' ? 'bg-amber-100 text-amber-700' : 'bg-rose-100 text-rose-700'"
              >
                <component :is="statusIcon(check.status)" :size="13" />
              </span>
              <div class="min-w-0 flex-1">
                <p class="text-xs font-semibold text-ink">{{ check.label }}</p>
                <p v-if="check.detail" class="mt-0.5 text-[11px] leading-5 text-ink-soft">{{ check.detail }}</p>
              </div>
              <NuxtLink
                v-if="check.actionPath && check.status !== 'pass'"
                :to="check.actionPath"
                class="inline-flex items-center gap-1 text-[11px] font-semibold text-primary hover:underline"
              >
                {{ check.actionLabel || 'Fix this' }} <ChevronRight :size="12" />
              </NuxtLink>
              <Badge :tone="statusTone(check.status)" size="sm">{{ check.status === 'pass' ? 'OK' : check.status === 'warning' ? 'Review' : 'Blocking' }}</Badge>
            </li>
          </ul>

          <div v-if="currentStep.key === 'review'" class="mt-5 space-y-4">
            <div class="grid grid-cols-1 gap-3 sm:grid-cols-3">
              <div class="rounded-lg border border-line px-3 py-2.5">
                <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Employees</p>
                <p class="mt-1 text-lg font-bold text-ink">{{ checklist.totals.employees }}</p>
              </div>
              <div class="rounded-lg border border-line px-3 py-2.5">
                <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Projected gross</p>
                <p class="mt-1 text-lg font-bold text-ink">{{ formatMoney(checklist.projection.gross, currencyCode) }}</p>
              </div>
              <div class="rounded-lg border border-line px-3 py-2.5">
                <p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Projected net pay</p>
                <p class="mt-1 text-lg font-bold text-ink">{{ formatMoney(checklist.projection.net, currencyCode) }}</p>
              </div>
            </div>
            <div v-if="checklist.previousRun" class="rounded-lg border border-amber-200 bg-amber-50/70 px-3 py-2.5 text-[11px] leading-5 text-amber-900">
              <span class="font-semibold">Re-processing notice:</span>
              {{ periodText }} already has attempt {{ (checklist.previousRun as any).attempt }} in status
              <span class="font-medium">{{ (checklist.previousRun as any).status }}</span>.
              Processing again soft-deletes every {{ periodText }} result and recalculates the month from the current
              employee data. Posted journal entries are never reversed automatically.
            </div>
            <FormField label="Run notes (optional)">
              <TextareaInput v-model="processNotes" :rows="2" placeholder="e.g. October payroll including arrears for the finance team" />
            </FormField>
            <div class="flex flex-wrap items-center gap-3">
              <BaseButton :disabled="!canProcess" @click="confirmProcess = true">
                <Play :size="15" /> Process {{ periodText }} payroll
              </BaseButton>
              <BaseButton v-if="!canProcess && !checklist.canProcess" variant="secondary" :to="progress.blockers[0]?.actionPath || undefined">
                Resolve blocking checks
              </BaseButton>
              <span class="text-[11px] text-ink-faint">
                {{ checklist.canProcess ? 'All dependencies satisfied.' : 'Processing stays blocked until every red check is resolved.' }}
              </span>
            </div>
          </div>

          <div v-if="currentStep.key !== 'review'" class="mt-5 flex items-center justify-between gap-3 border-t border-line pt-4">
            <BaseButton v-if="stepIndex > 0" variant="ghost" size="sm" @click="stepIndex -= 1">
              <ArrowRight :size="13" class="rotate-180" /> Back
            </BaseButton>
            <span v-else />
            <BaseButton size="sm" :disabled="stepState(currentStep) === 'blocked'" @click="nextStep">
              Continue <ArrowRight :size="13" />
            </BaseButton>
          </div>
        </section>

        <p v-if="actionError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ actionError }}</p>
        <p v-if="actionNotice" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-900">{{ actionNotice }}</p>

        <section v-if="activeRun" class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
          <div class="flex flex-wrap items-start justify-between gap-3">
            <div>
              <div class="flex items-center gap-2">
                <h2 class="text-base font-semibold text-ink">{{ activeRun.run.period }} · Attempt {{ activeRun.run.attempt }}</h2>
                <Badge :tone="runStatusTone(activeRun.run.status)" dot size="sm">{{ runStatusLabel(activeRun.run.status) }}</Badge>
              </div>
              <p class="mt-1 text-[11px] text-ink-faint">
                Calculated {{ formatDateTime(activeRun.run.completedAt) }} · {{ activeRun.run.employeeCount }} employees
                <span v-if="activeRun.run.journalNumber"> · journal {{ activeRun.run.journalNumber }}</span>
              </p>
            </div>
            <div class="flex flex-wrap gap-2">
              <BaseButton
                v-if="!activeRun.run.journalBatchId && activeRun.run.status !== 'failed'"
                size="sm"
                @click="previewPosting"
                :loading="busy === 'preview'"
              >
                <Send :size="14" /> Preview journal
              </BaseButton>
              <BaseButton
                v-if="activeRun.run.status === 'posted'"
                size="sm"
                variant="success"
                :loading="payoutBusy"
                @click="payoutRun"
              >
                <Banknote :size="14" /> Pay salaries from float
              </BaseButton>
            </div>
          </div>

          <div class="mt-4 grid grid-cols-2 gap-3 lg:grid-cols-4">
            <div class="rounded-lg border border-line px-3 py-2"><p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Gross</p><p class="mt-1 text-sm font-bold text-ink">{{ formatMoney(activeRun.run.grossTotal, currencyCode) }}</p></div>
            <div class="rounded-lg border border-line px-3 py-2"><p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">PAYE</p><p class="mt-1 text-sm font-bold text-ink">{{ formatMoney(activeRun.run.taxTotal, currencyCode) }}</p></div>
            <div class="rounded-lg border border-line px-3 py-2"><p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Deductions</p><p class="mt-1 text-sm font-bold text-ink">{{ formatMoney(activeRun.run.deductionsTotal, currencyCode) }}</p></div>
            <div class="rounded-lg border border-line px-3 py-2"><p class="text-[10px] font-semibold uppercase tracking-wide text-ink-faint">Net pay</p><p class="mt-1 text-sm font-bold text-ink">{{ formatMoney(activeRun.run.netTotal, currencyCode) }}</p></div>
          </div>

          <p v-if="payoutNotice" class="mt-4 rounded-lg border border-blue-200 bg-blue-50 px-3 py-2 text-[11px] text-blue-900">{{ payoutNotice }}</p>
          <p v-if="postedResult" class="mt-4 rounded-lg border border-emerald-200 bg-emerald-50 px-3 py-2 text-[11px] text-emerald-900">
            Posted to journal {{ postedResult.journalNumber }} on {{ postedResult.postingDate }} · debits
            {{ formatMoney(postedResult.debitTotal, currencyCode) }} = credits {{ formatMoney(postedResult.creditTotal, currencyCode) }}.
          </p>

          <div class="mt-5 overflow-x-auto">
            <table class="min-w-full text-left text-xs">
              <thead class="border-b border-line text-[10px] uppercase tracking-wide text-ink-faint">
                <tr>
                  <th class="px-2 py-2">Employee</th>
                  <th class="px-2 py-2 text-right">Gross</th>
                  <th class="px-2 py-2 text-right">PAYE</th>
                  <th class="px-2 py-2 text-right">SSNIT</th>
                  <th class="px-2 py-2 text-right">Deductions</th>
                  <th class="px-2 py-2 text-right">Net pay</th>
                  <th class="px-2 py-2">Payment</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="line in visibleEmployees" :key="line.id" class="border-b border-line/70">
                  <td class="px-2 py-2">
                    <p class="font-medium text-ink">{{ line.employeeName }}</p>
                    <p class="text-[10px] text-ink-faint">{{ line.employeeIdentifier || line.employeeId }}</p>
                  </td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(line.grossPay, currencyCode) }}</td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(line.incomeTax, currencyCode) }}</td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(line.ssnitEmployee, currencyCode) }}</td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(line.totalDeductions, currencyCode) }}</td>
                  <td class="px-2 py-2 text-right font-semibold">{{ formatMoney(line.netPay, currencyCode) }}</td>
                  <td class="px-2 py-2">
                    <Badge :tone="line.paymentStatus === 'paid' ? 'green' : 'gray'" size="sm">{{ line.paymentStatus || 'pending' }}</Badge>
                  </td>
                </tr>
                <tr v-if="!visibleEmployees.length">
                  <td colspan="7" class="px-2 py-6 text-center text-[11px] text-ink-faint">No employee results in this run.</td>
                </tr>
              </tbody>
            </table>
          </div>
          <button
            v-if="employees.length > 25"
            type="button"
            class="mt-3 text-[11px] font-semibold text-primary hover:underline"
            @click="showAllEmployees = !showAllEmployees"
          >
            {{ showAllEmployees ? 'Show first 25' : `Show all ${employees.length} employees` }}
          </button>
        </section>

        <section class="rounded-xl border border-line bg-surface p-5 shadow-sm">
          <div class="flex items-center justify-between">
            <h2 class="text-sm font-semibold text-ink">Recent runs</h2>
            <span class="text-[11px] text-ink-faint">Re-running a month replaces its live results.</span>
          </div>
          <div v-if="loadingRuns" class="flex items-center gap-2 py-6 text-xs text-ink-faint">
            <Loader2 :size="14" class="animate-spin" /> Loading runs…
          </div>
          <div v-else-if="!runs.length" class="py-6 text-xs text-ink-faint">No payroll has been processed for this business yet.</div>
          <div v-else class="mt-3 overflow-x-auto">
            <table class="min-w-full text-left text-xs">
              <thead class="border-b border-line text-[10px] uppercase tracking-wide text-ink-faint">
                <tr>
                  <th class="px-2 py-2">Period</th>
                  <th class="px-2 py-2">Attempt</th>
                  <th class="px-2 py-2">Status</th>
                  <th class="px-2 py-2 text-right">Gross</th>
                  <th class="px-2 py-2 text-right">Net</th>
                  <th class="px-2 py-2">Journal</th>
                  <th class="px-2 py-2 text-right">Actions</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="run in runs" :key="run.id" class="border-b border-line/70">
                  <td class="px-2 py-2 font-medium text-ink">{{ run.period }}</td>
                  <td class="px-2 py-2">{{ run.attempt }}</td>
                  <td class="px-2 py-2"><Badge :tone="runStatusTone(run.status)" dot size="sm">{{ runStatusLabel(run.status) }}</Badge></td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(run.grossTotal, currencyCode) }}</td>
                  <td class="px-2 py-2 text-right">{{ formatMoney(run.netTotal, currencyCode) }}</td>
                  <td class="px-2 py-2">{{ run.journalNumber || '—' }}</td>
                  <td class="px-2 py-2 text-right">
                    <button type="button" class="rounded-md px-2 py-1 text-[11px] font-semibold text-primary hover:bg-canvas" @click="openRun(run)">Open</button>
                  </td>
                </tr>
              </tbody>
            </table>
          </div>
        </section>
      </div>
    </div>

    <div v-else-if="loadingChecks" class="flex items-center gap-2 rounded-xl border border-line bg-surface px-4 py-8 text-sm text-ink-faint">
      <Loader2 :size="16" class="animate-spin" /> Evaluating payroll dependencies…
    </div>

    <!-- Processing confirmation -->
    <ModalShell :open="confirmProcess" title="Process payroll" :subtitle="periodText" @close="confirmProcess = false">
      <div class="space-y-4 text-xs leading-5 text-ink-soft">
        <p>
          Payroll will be calculated for <span class="font-semibold text-ink">{{ checklist?.totals.employees ?? 0 }} employees</span>
          paying <span class="font-semibold text-ink">{{ formatMoney(checklist?.projection.net ?? 0, currencyCode) }}</span> net.
          Every live {{ periodText }} result is soft-deleted first and recalculated from the current employee data.
        </p>
        <ul class="space-y-2">
          <li class="flex gap-2"><Check :size="14" class="mt-0.5 shrink-0 text-emerald-600" />Statutory rates, SSNIT and PF rules are applied automatically.</li>
          <li class="flex gap-2"><Check :size="14" class="mt-0.5 shrink-0 text-emerald-600" />Loans, advances and other deductions are capped so net pay never goes negative.</li>
          <li class="flex gap-2"><AlertTriangle :size="14" class="mt-0.5 shrink-0 text-amber-600" />Nothing reaches the General Ledger until you post the journal.</li>
        </ul>
      </div>
      <template #footer>
        <BaseButton variant="ghost" size="sm" @click="confirmProcess = false">Cancel</BaseButton>
        <BaseButton size="sm" :loading="busy === 'process'" @click="processPayroll">
          <Play :size="14" /> Process payroll
        </BaseButton>
      </template>
    </ModalShell>

    <!-- Journal confirmation -->
    <ModalShell
      :open="Boolean(posting) || Boolean(postingError)"
      title="Journal preview"
      subtitle="Review the double entry before it reaches the ledger"
      width="max-w-4xl"
      @close="posting = null; postingError = ''"
    >
      <div v-if="posting" class="space-y-4">
        <div class="flex flex-wrap items-center justify-between gap-3">
          <div>
            <p class="text-xs font-semibold text-ink">{{ posting.run.period }} · attempt {{ posting.run.attempt }}</p>
            <p class="text-[11px] text-ink-faint">Posting date {{ posting.postingDate }}</p>
          </div>
          <Badge :tone="posting.balanced ? 'green' : 'red'" dot size="sm">
            {{ posting.balanced ? 'Balanced' : 'Out of balance' }}
          </Badge>
        </div>
        <div class="max-h-80 overflow-y-auto rounded-lg border border-line">
          <table class="min-w-full text-left text-xs">
            <thead class="sticky top-0 bg-canvas text-[10px] uppercase tracking-wide text-ink-faint">
              <tr>
                <th class="px-3 py-2">Account</th>
                <th class="px-3 py-2">Description</th>
                <th class="px-3 py-2 text-right">Debit</th>
                <th class="px-3 py-2 text-right">Credit</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="line in posting.lines" :key="line.key" class="border-t border-line">
                <td class="px-3 py-2">
                  <p class="font-medium text-ink">{{ line.accountName || 'Not mapped' }}</p>
                  <p class="text-[10px] text-ink-faint">{{ line.accountNumber || line.label }}</p>
                </td>
                <td class="px-3 py-2 text-ink-soft">{{ line.description }}</td>
                <td class="px-3 py-2 text-right">{{ line.debit ? formatMoney(line.debit, currencyCode) : '—' }}</td>
                <td class="px-3 py-2 text-right">{{ line.credit ? formatMoney(line.credit, currencyCode) : '—' }}</td>
              </tr>
            </tbody>
            <tfoot class="bg-canvas/70 text-xs font-semibold">
              <tr>
                <td class="px-3 py-2" colspan="2">Totals</td>
                <td class="px-3 py-2 text-right">{{ formatMoney(posting.debitTotal, currencyCode) }}</td>
                <td class="px-3 py-2 text-right">{{ formatMoney(posting.creditTotal, currencyCode) }}</td>
              </tr>
            </tfoot>
          </table>
        </div>
        <p v-if="posting.message" class="rounded-lg border border-amber-200 bg-amber-50 px-3 py-2 text-[11px] text-amber-900">{{ posting.message }}</p>
        <div v-if="posting.missingAccounts.length" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">
          Missing mapping: {{ posting.missingAccounts.join(', ') }}.
          <button type="button" class="ml-1 font-semibold underline" @click="openAccounts">Map accounts</button>
        </div>
        <ul v-if="posting.requiredAccounts.filter(a => !a.mapped).length" class="text-[11px] text-ink-faint">
          <li v-for="account in posting.requiredAccounts.filter(a => !a.mapped)" :key="account.key">· {{ account.label }} is not mapped</li>
        </ul>
      </div>
      <p v-if="postingError" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">{{ postingError }}</p>
      <template #footer>
        <BaseButton variant="ghost" size="sm" @click="posting = null; postingError = ''">Close</BaseButton>
        <BaseButton variant="secondary" size="sm" :loading="busy === 'preview'" @click="previewPosting">
          <RefreshCw :size="13" /> Recalculate
        </BaseButton>
        <BaseButton v-if="posting?.canPost" variant="success" size="sm" :loading="busy === 'post'" @click="confirmPost = true">
          <BadgeCheck :size="14" /> Post to ledger
        </BaseButton>
      </template>
    </ModalShell>

    <ModalShell :open="confirmPost" title="Post payroll journal" subtitle="This creates a posted, immutable journal batch" @close="confirmPost = false">
      <p class="text-xs leading-5 text-ink-soft">
        Post {{ formatMoney(posting?.debitTotal ?? 0, currencyCode) }} with {{ posting?.lines.length ?? 0 }} lines on
        {{ posting?.postingDate }}? Posted entries cannot be edited; reverse them in the ledger instead.
      </p>
      <template #footer>
        <BaseButton variant="ghost" size="sm" @click="confirmPost = false">Cancel</BaseButton>
        <BaseButton variant="success" size="sm" :loading="busy === 'post'" @click="postRun">Post journal</BaseButton>
      </template>
    </ModalShell>

    <!-- Posting accounts -->
    <ModalShell :open="accountsOpen" title="Payroll posting accounts" subtitle="One active, manually postable GL account per line" width="max-w-3xl" @close="accountsOpen = false">
      <div v-if="accountsLoading" class="flex items-center gap-2 py-6 text-xs text-ink-faint">
        <Loader2 :size="14" class="animate-spin" /> Loading accounts…
      </div>
      <div v-else class="grid max-h-[60vh] grid-cols-1 gap-3 overflow-y-auto sm:grid-cols-2">
        <FormField v-for="field in accountFields" :key="field.key" :label="field.label">
          <SelectInput v-model="accountsDraft[field.key]" :options="accountOptions" placeholder="Not mapped" />
        </FormField>
      </div>
      <p v-if="accountsError" class="mt-3 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">{{ accountsError }}</p>
      <template #footer>
        <NuxtLink to="/payroll/process/posting-accounts" class="mr-auto text-xs font-semibold text-primary hover:underline" @click="accountsOpen = false">Open the full posting accounts page</NuxtLink>
        <BaseButton variant="ghost" size="sm" @click="accountsOpen = false">Cancel</BaseButton>
        <BaseButton size="sm" :loading="accountsBusy" :disabled="accountsLoading" @click="saveAccounts">Save mapping</BaseButton>
      </template>
    </ModalShell>
  </div>
</template>
