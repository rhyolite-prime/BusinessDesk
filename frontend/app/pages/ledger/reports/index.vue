<script setup lang="ts">
import type { AccountDetail } from '../../../features/ledger/account-detail-types'
import { formatReportDate } from '../../../features/reports/report-timestamp'
import { useJournals } from '../../../features/ledger/useJournals'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'General Ledger reports' })

/**
 * Report page layout (UI only for now):
 *   1. Report Type     — Trial Balance | Prior Period | Fx Revaluations
 *   2. Report Options  — sub-types of the selected type
 *   3. Report Params   — parameters of the selected type
 * Generation is intentionally not connected yet; functionality follows.
 * The last closed period for the selected OU is shown at the top.
 */
type ReportType = 'trial-balance' | 'prior-period' | 'fx-revaluations'
type TrialBalanceSubtype = 'I' | 'II' | 'III'
type FxSubtype = 'I' | 'II'
type TrialBalanceAccountScope = 'all' | 'without-transactions' | 'with-transactions'
type AccountingPeriod = {
  id: string
  period: number
  beginDate: string
  endDate: string
  status: 'open' | 'closed' | 'locked'
  version: number
  lastClosedAt: string | null
  closeReason: string | null
}

const REPORT_TYPES: { id: ReportType; label: string; description: string }[] = [
  { id: 'trial-balance', label: 'Trial Balance', description: 'Trial balance for a start and end date.' },
  { id: 'prior-period', label: 'Prior Period', description: 'Trial balance for a prior accounting period.' },
  { id: 'fx-revaluations', label: 'Fx Revaluations', description: 'Foreign-exchange revaluation for a start and end date.' },
]
const TRIAL_BALANCE_SUBTYPES: TrialBalanceSubtype[] = ['I', 'II', 'III']
const FX_SUBTYPES: FxSubtype[] = ['I', 'II']

const route = useRoute()
const request = useRequestFetch()
const api = useJournals()
const { unitId } = api

function reportTypeFromRoute(): ReportType {
  const value = String(route.query.type || '')
  return REPORT_TYPES.some((type) => type.id === value) ? (value as ReportType) : 'trial-balance'
}
const reportType = ref<ReportType>(reportTypeFromRoute())
watch(
  () => route.query.type,
  () => {
    reportType.value = reportTypeFromRoute()
  },
)
watch(reportType, (value) => {
  if (String(route.query.type || '') !== value)
    void navigateTo({ path: '/ledger/reports', query: { ...route.query, type: value } }, { replace: true })
})

const trialBalanceSubtype = ref<TrialBalanceSubtype>('I')
const fxSubtype = ref<FxSubtype>('I')
const activeSubtype = computed<string | null>(() =>
  reportType.value === 'trial-balance'
    ? trialBalanceSubtype.value
    : reportType.value === 'fx-revaluations'
      ? fxSubtype.value
      : null,
)
const activeTypeLabel = computed(
  () => REPORT_TYPES.find((option) => option.id === reportType.value)!.label,
)
const activeReportLabel = computed(() =>
  activeSubtype.value ? `${activeTypeLabel.value} ${activeSubtype.value}` : activeTypeLabel.value,
)
const optionsSubtitle = computed(() =>
  reportType.value === 'prior-period'
    ? 'Prior Period has no sub-types'
    : `${activeTypeLabel.value} sub-type`,
)

// Dates default to the current month, as on the previous report page.
const today = new Date().toISOString().slice(0, 10)
const startDate = ref(`${today.slice(0, 7)}-01`)
const endDate = ref(today)

// --- OU (accounting unit) -------------------------------------------------
const units = ref<Awaited<ReturnType<typeof api.units>>>([])
const unitsLoading = ref(false)
const error = ref('')
const selectedUnit = computed(() => units.value.find((unit) => unit.id === unitId.value) || null)
const selectedUnitLabel = computed(() =>
  selectedUnit.value ? `${selectedUnit.value.code} · ${selectedUnit.value.name}` : 'No OU selected',
)

// --- Account no. directory -------------------------------------------------
const accountId = ref('')
const directoryAccounts = ref<AccountDetail[]>([])
const directoryLoading = ref(false)
const directoryError = ref('')
let directoryGeneration = 0
const accountChoices = computed(() =>
  directoryAccounts.value.map((account) => ({
    id: account.id,
    label: `${account.accountNumber} · ${account.accountName}`,
    type: 'GL accounts',
  })),
)
async function allPages<T>(resource: string, unit: string, current: number, valid: () => boolean): Promise<T[]> {
  const rows: T[] = []
  for (let pageNo = 1; ; pageNo++) {
    if (!valid()) return []
    if (pageNo > 500) throw new Error('This exceeds 100,000 records. Contact your administrator.')
    const result = await request<{ data: T[]; totalPages: number }>(`/api/ledger/${resource}`, {
      query: { accountingUnitId: unit, pageNo, pageSize: 200 },
    })
    if (!valid()) return []
    rows.push(...result.data)
    if (!result.data.length || pageNo >= result.totalPages) return rows
  }
}
async function loadDirectories() {
  const current = ++directoryGeneration
  const unit = unitId.value
  directoryAccounts.value = []
  directoryError.value = ''
  directoryLoading.value = !!unit
  if (!unit) return
  try {
    directoryAccounts.value = await allPages<AccountDetail>(
      'accounts',
      unit,
      current,
      () => current === directoryGeneration,
    )
  } catch (e: any) {
    if (current === directoryGeneration)
      directoryError.value = e?.data?.statusMessage || 'Unable to load account options.'
  } finally {
    if (current === directoryGeneration) directoryLoading.value = false
  }
}

// --- Accounting periods (last-closed banner + Prior Period dropdown) ------
const periods = ref<AccountingPeriod[]>([])
const periodsLoading = ref(false)
const periodsError = ref('')
const selectedPeriodId = ref('')
let periodGeneration = 0
async function loadPeriods() {
  const current = ++periodGeneration
  const unit = unitId.value
  periods.value = []
  periodsError.value = ''
  periodsLoading.value = !!unit
  if (!unit) return
  // The periods API is year-scoped (defaulting to the current year), so load
  // the current and previous two years to find the last closed period and
  // to populate the Prior Period dropdown.
  const year = new Date().getFullYear()
  const years = [year, year - 1, year - 2]
  try {
    const results = await Promise.allSettled(
      years.map((y) =>
        api.request<{ items: AccountingPeriod[] }>('/api/ledger/accounting-periods', {
          query: { accountingUnitId: unit, year: y },
        }),
      ),
    )
    if (current !== periodGeneration) return
    const merged = new Map<string, AccountingPeriod>()
    for (const result of results)
      if (result.status === 'fulfilled')
        for (const period of result.value.items) merged.set(period.id, period)
    if (results.every((result) => result.status === 'rejected')) {
      const first = results[0] as PromiseRejectedResult
      throw first.reason
    }
    periods.value = [...merged.values()].sort(
      (a, b) => b.period - a.period || b.endDate.localeCompare(a.endDate),
    )
  } catch (e: any) {
    if (current === periodGeneration)
      periodsError.value = e?.data?.statusMessage || 'Unable to load accounting periods.'
  } finally {
    if (current === periodGeneration) periodsLoading.value = false
  }
}
const lastClosedPeriod = computed(
  () => periods.value.find((period) => period.status === 'closed' || period.status === 'locked') || null,
)
function periodTitle(period: AccountingPeriod): string {
  const year = Math.floor(period.period / 100)
  const month = period.period % 100
  if (month < 1 || month > 12) return String(period.period)
  const monthName = new Intl.DateTimeFormat('en-GB', { month: 'short', timeZone: 'UTC' }).format(
    new Date(Date.UTC(year, month - 1, 1)),
  )
  return `${monthName} ${year}`
}
function periodOptionLabel(period: AccountingPeriod): string {
  return `${period.period} · ${periodTitle(period)} (${formatReportDate(period.beginDate, 'UTC')} – ${formatReportDate(period.endDate, 'UTC')})`
}

// Set by the Generate stub below; cleared whenever a selection changes.
const notice = ref('')
watch(unitId, () => {
  accountId.value = ''
  selectedPeriodId.value = ''
  notice.value = ''
  void loadDirectories()
  void loadPeriods()
})

// --- Report params ----------------------------------------------------------
// Trial Balance
const trialBalanceAccountScope = ref<TrialBalanceAccountScope>('all')
const tbRevalue = ref(false)
const tbGl = ref(false)
const tbAr = ref(false)
const tbAp = ref(false)
// Prior Period
const priorWithoutTransactions = ref(false)
// Fx Revaluations
const fxGl = ref(false)
const fxAr = ref(false)
const fxAp = ref(false)

// --- Generate (UI only: generation is connected in the functionality step) --
watch(
  [
    reportType,
    trialBalanceSubtype,
    fxSubtype,
    startDate,
    endDate,
    accountId,
    selectedPeriodId,
    trialBalanceAccountScope,
    tbRevalue,
    tbGl,
    tbAr,
    tbAp,
    priorWithoutTransactions,
    fxGl,
    fxAr,
    fxAp,
  ],
  () => {
    notice.value = ''
  },
)
function generate() {
  notice.value = `${activeReportLabel.value} — report generation will be connected here once the functionality details are confirmed.`
}

onMounted(async () => {
  unitsLoading.value = true
  try {
    units.value = await api.units()
    if (!units.value.some((unit) => unit.id === unitId.value)) unitId.value = units.value[0]?.id || ''
    else {
      // Shared OU already selected elsewhere: load its options and periods.
      void loadDirectories()
      void loadPeriods()
    }
  } catch (e: any) {
    error.value = e?.data?.statusMessage || 'Unable to load accounting units.'
  } finally {
    unitsLoading.value = false
  }
})
onBeforeUnmount(() => {
  ++directoryGeneration
  ++periodGeneration
})
</script>

<template>
  <div class="min-w-0 space-y-6">
    <PageHeader
      title="General Ledger reports"
      icon="chart-bar-square"
      subtitle="Choose a report type, its option and parameters, then generate the report."
    />

    <!-- Last closed period -->
    <section
      aria-label="Last closed period"
      class="flex flex-wrap items-center gap-4 rounded-xl border border-line bg-primary-soft/40 px-5 py-4"
    >
      <span class="flex h-11 w-11 shrink-0 items-center justify-center rounded-xl bg-primary text-on-primary">
        <AppIcon name="calendar-days" :size="20" />
      </span>
      <div class="min-w-0 flex-1">
        <p class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">Last closed period</p>
        <p v-if="periodsLoading" role="status" class="mt-0.5 text-sm text-ink-soft">Loading accounting periods…</p>
        <template v-else-if="lastClosedPeriod">
          <p class="mt-0.5 text-base font-semibold text-ink">
            {{ periodTitle(lastClosedPeriod) }}
            <span class="tnum text-sm font-medium text-ink-faint">({{ lastClosedPeriod.period }})</span>
          </p>
          <p class="mt-0.5 text-xs text-ink-soft tnum">
            {{ formatReportDate(lastClosedPeriod.beginDate, 'UTC') }} –
            {{ formatReportDate(lastClosedPeriod.endDate, 'UTC') }} · {{ selectedUnitLabel }}
          </p>
        </template>
        <p v-else-if="periodsError" role="alert" class="mt-0.5 text-sm text-rose-700 dark:text-rose-300">
          {{ periodsError }}
          <button type="button" class="font-medium underline" @click="loadPeriods">Retry</button>
        </p>
        <p v-else class="mt-0.5 text-sm text-ink-soft">
          {{ unitId ? 'No closed period yet for the selected OU.' : 'Select an OU to see its last closed period.' }}
        </p>
      </div>
      <Badge
        v-if="lastClosedPeriod"
        :tone="lastClosedPeriod.status === 'locked' ? 'gray' : 'amber'"
        dot
        size="sm"
      >
        {{ lastClosedPeriod.status }}
      </Badge>
    </section>

    <p v-if="error" role="alert" class="report-alert border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
      <AppIcon name="exclamation-triangle" :size="18" /> {{ error }}
    </p>
    <p v-if="directoryError" role="alert" class="report-alert border-amber-200 bg-amber-50 text-amber-900 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-200">
      <AppIcon name="exclamation-triangle" :size="18" />
      <span>
        {{ directoryError }}
        <button type="button" class="font-medium underline" @click="loadDirectories">Retry account options</button>
      </span>
    </p>

    <!-- 1. Report Type -->
    <BaseCard title="1 · Report Type" icon="document-text" subtitle="Select the report to run.">
      <fieldset>
        <legend class="sr-only">Report type</legend>
        <div class="grid gap-3 sm:grid-cols-3">
          <label
            v-for="type in REPORT_TYPES"
            :key="type.id"
            class="option-card"
            :class="{ 'option-card-active': reportType === type.id }"
          >
            <input
              v-model="reportType"
              type="radio"
              name="report-type"
              :value="type.id"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
            />
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-ink">{{ type.label }}</span>
              <span class="mt-0.5 block text-xs text-ink-faint">{{ type.description }}</span>
            </span>
          </label>
        </div>
      </fieldset>
    </BaseCard>

    <!-- 2. Report Options -->
    <BaseCard title="2 · Report Options" icon="cog-6-tooth" :subtitle="optionsSubtitle">
      <fieldset v-if="reportType === 'trial-balance'">
        <legend class="sr-only">Trial Balance sub-type</legend>
        <div class="grid gap-3 sm:grid-cols-3">
          <label
            v-for="subtype in TRIAL_BALANCE_SUBTYPES"
            :key="subtype"
            class="option-card"
            :class="{ 'option-card-active': trialBalanceSubtype === subtype }"
          >
            <input
              v-model="trialBalanceSubtype"
              type="radio"
              name="trial-balance-subtype"
              :value="subtype"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
            />
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-ink">Sub-type {{ subtype }}</span>
              <span class="mt-0.5 block text-xs text-ink-faint">Trial Balance {{ subtype }}</span>
            </span>
          </label>
        </div>
      </fieldset>
      <fieldset v-else-if="reportType === 'fx-revaluations'">
        <legend class="sr-only">Fx Revaluations sub-type</legend>
        <div class="grid gap-3 sm:grid-cols-2">
          <label
            v-for="subtype in FX_SUBTYPES"
            :key="subtype"
            class="option-card"
            :class="{ 'option-card-active': fxSubtype === subtype }"
          >
            <input
              v-model="fxSubtype"
              type="radio"
              name="fx-revaluations-subtype"
              :value="subtype"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
            />
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-ink">Sub-type {{ subtype }}</span>
              <span class="mt-0.5 block text-xs text-ink-faint">Fx Revaluations {{ subtype }}</span>
            </span>
          </label>
        </div>
      </fieldset>
      <div
        v-else
        class="flex items-center gap-3 rounded-lg border border-dashed border-line bg-canvas/50 px-4 py-5 text-sm text-ink-faint"
      >
        <AppIcon name="information-circle" :size="18" class="shrink-0" />
        <p><span class="font-semibold text-ink-soft">None</span> — Prior Period has no sub-types.</p>
      </div>
    </BaseCard>

    <!-- 3. Report Params -->
    <BaseCard title="3 · Report Params" icon="funnel" :subtitle="`Parameters for ${activeReportLabel}.`">
      <form @submit.prevent="generate">
        <div class="grid gap-4 sm:grid-cols-2 xl:grid-cols-3">
          <!-- OU (shared by all report types) -->
          <FormField label="OU" required hint="Accounting unit">
            <select
              v-model="unitId"
              required
              aria-label="OU"
              :disabled="unitsLoading"
              class="report-input"
            >
              <option value="" disabled>{{ unitsLoading ? 'Loading OUs…' : 'Select an OU' }}</option>
              <option v-for="unit in units" :key="unit.id" :value="unit.id">
                {{ unit.code }} · {{ unit.name }}
              </option>
            </select>
          </FormField>

          <!-- Trial Balance -->
          <template v-if="reportType === 'trial-balance'">
            <FormField label="Start date">
              <input
                v-model="startDate"
                required
                type="date"
                min="1900-01-01"
                :max="endDate"
                class="report-input tnum"
              />
            </FormField>
            <FormField label="End date">
              <input
                v-model="endDate"
                required
                type="date"
                :min="startDate"
                max="2999-12-31"
                class="report-input tnum"
              />
            </FormField>
            <AccountControlPicker
              show-label
              v-model="accountId"
              kind="accounts"
              label="Account no."
              empty-label="All accounts"
              :options="accountChoices"
              :disabled="directoryLoading || !unitId"
            />
            <FormField label="Accounts">
              <select
                v-model="trialBalanceAccountScope"
                aria-label="Accounts"
                class="report-input"
              >
                <option value="all">All</option>
                <option value="without-transactions">Accounts without transactions</option>
                <option value="with-transactions">Accounts with transactions</option>
              </select>
            </FormField>
            <fieldset class="sm:col-span-2 xl:col-span-3">
              <legend class="param-label">Include</legend>
              <div
                class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2"
              >
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="tbRevalue" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  Revalue
                </label>
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="tbGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  G/L
                </label>
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="tbAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  A/R
                </label>
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="tbAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  AP
                </label>
              </div>
            </fieldset>
          </template>

          <!-- Prior Period -->
          <template v-else-if="reportType === 'prior-period'">
            <FormField label="Accounting period" required>
              <select
                v-model="selectedPeriodId"
                required
                aria-label="Accounting period"
                :disabled="periodsLoading || !unitId"
                class="report-input"
              >
                <option value="" disabled>
                  {{ periodsLoading ? 'Loading periods…' : 'Select an accounting period' }}
                </option>
                <option v-for="period in periods" :key="period.id" :value="period.id">
                  {{ periodOptionLabel(period) }}
                </option>
              </select>
            </FormField>
            <AccountControlPicker
              show-label
              v-model="accountId"
              kind="accounts"
              label="Account no."
              empty-label="All accounts"
              :options="accountChoices"
              :disabled="directoryLoading || !unitId"
            />
            <FormField label="Options">
              <label class="flex h-10 items-center gap-2 text-sm text-ink">
                <input
                  v-model="priorWithoutTransactions"
                  type="checkbox"
                  class="h-4 w-4 rounded border-line accent-brand-700"
                />
                Accounts without transactions
              </label>
            </FormField>
          </template>

          <!-- Fx Revaluations -->
          <template v-else>
            <FormField label="Start date">
              <input
                v-model="startDate"
                required
                type="date"
                min="1900-01-01"
                :max="endDate"
                class="report-input tnum"
              />
            </FormField>
            <FormField label="End date">
              <input
                v-model="endDate"
                required
                type="date"
                :min="startDate"
                max="2999-12-31"
                class="report-input tnum"
              />
            </FormField>
            <AccountControlPicker
              show-label
              v-model="accountId"
              kind="accounts"
              label="Account no."
              empty-label="All accounts"
              :options="accountChoices"
              :disabled="directoryLoading || !unitId"
            />
            <fieldset class="sm:col-span-2 xl:col-span-3">
              <legend class="param-label">Include</legend>
              <div
                class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2"
              >
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="fxGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  G/L
                </label>
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="fxAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  A/R
                </label>
                <label class="flex items-center gap-2 text-sm text-ink">
                  <input v-model="fxAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
                  AP
                </label>
              </div>
            </fieldset>
          </template>
        </div>

        <div class="mt-6 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4">
          <p class="text-xs text-ink-faint">
            {{ activeReportLabel }}<span v-if="selectedUnit"> · {{ selectedUnitLabel }}</span>
          </p>
          <BaseButton type="submit" icon="document-text" :disabled="!unitId">Generate report</BaseButton>
        </div>
      </form>
    </BaseCard>

    <p
      v-if="notice"
      role="status"
      class="report-alert border-amber-200 bg-amber-50 text-amber-900 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-200"
    >
      <AppIcon name="information-circle" :size="18" class="shrink-0" /> {{ notice }}
    </p>

    <p v-else class="text-sm text-ink-faint">
      Select a report type, option and parameters above, then generate a fresh snapshot.
    </p>
  </div>
</template>

<style scoped>
@reference "../../../../layers/shared/app/assets/css/main.css";

.report-input {
  @apply block w-full min-w-0 rounded-lg border border-line bg-surface px-3 py-2 text-sm text-ink transition placeholder:text-ink-faint focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/30 disabled:cursor-not-allowed disabled:bg-canvas disabled:opacity-50;
}
.report-alert {
  @apply flex items-start gap-2 rounded-lg border p-3 text-sm;
}
.param-label {
  @apply block text-xs font-semibold leading-[18px] text-ink-soft;
}
.option-card {
  @apply flex cursor-pointer items-start gap-3 rounded-xl border border-line bg-surface px-4 py-4 transition hover:border-primary/50 focus-within:border-primary focus-within:ring-2 focus-within:ring-primary/30;
}
.option-card-active {
  @apply border-primary bg-primary-soft/40 ring-2 ring-primary/30;
}
</style>
