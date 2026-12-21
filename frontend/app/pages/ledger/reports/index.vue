<script setup lang="ts">
import type { AccountDetail } from '../../../features/ledger/account-detail-types'
import { formatReportDate } from '../../../features/reports/report-timestamp'
import {
  REPORT_STRUCTURE,
  findReportOption,
  findReportType,
} from '../../../features/reports/report-structure'
import { useJournals } from '../../../features/ledger/useJournals'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'General Ledger reports' })

/**
 * Report page layout (UI only for now). The user picks, in order:
 *   1. Report Type    — e.g. Trial Balance, Balance Sheet
 *   2. Report Options — a report within the selected type
 *   3. Sub-type       — if the selected option has sub-types
 *   4. Report Params  — parameters of the selected option, then Generate
 * The catalogue lives in `features/reports/report-structure.ts`.
 * Generation is intentionally not connected yet; functionality follows.
 * The last closed period for the selected OU is shown at the top.
 */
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
type TrialBalanceAccountScope = 'all' | 'without-transactions' | 'with-transactions'

const route = useRoute()
const request = useRequestFetch()
const api = useJournals()
const { unitId } = api

// --- Selection: Report Type -> Report Option -> Sub-type -------------------
const selection = reactive({ typeId: REPORT_STRUCTURE[0]!.id, optionId: '', subtype: '' })
const optionMemory = reactive<Record<string, string>>({})
const subtypeMemory = reactive<Record<string, string>>({})

function resolveSelection(query: Record<string, unknown>): { typeId: string; optionId: string; subtype: string } {
  const rawType = String(query.type || '')
  const rawOption = String(query.option || '')
  const rawSubtype = String(query.subtype || '')
  // Back-compat: the first layout used ?type=prior-period / ?type=fx-revaluations
  // for options of the Trial Balance type.
  const legacyOption =
    !rawOption && (rawType === 'prior-period' || rawType === 'fx-revaluations') ? rawType : ''
  const type = findReportType(legacyOption ? 'trial-balance' : rawType) ?? REPORT_STRUCTURE[0]!
  const option = findReportOption(type, legacyOption || rawOption) ?? type.options[0]!
  const subtype = option.subtypes.includes(rawSubtype) ? rawSubtype : (option.subtypes[0] ?? '')
  return { typeId: type.id, optionId: option.id, subtype }
}
Object.assign(selection, resolveSelection(route.query as Record<string, unknown>))

const activeType = computed(() => findReportType(selection.typeId) ?? REPORT_STRUCTURE[0]!)
const activeOption = computed(
  () => findReportOption(activeType.value, selection.optionId) ?? activeType.value.options[0]!,
)
const activeLabel = computed(
  () =>
    `${activeType.value.label} · ${activeOption.value.label}${selection.subtype ? ` ${selection.subtype}` : ''}`,
)

function subtypeFor(typeId: string, optionId: string): string {
  const type = findReportType(typeId)
  const option = type ? findReportOption(type, optionId) : undefined
  if (!option?.subtypes.length) return ''
  const remembered = subtypeMemory[`${typeId}/${optionId}`]
  return option.subtypes.includes(remembered || '') ? remembered! : option.subtypes[0]!
}
function selectType(typeId: string) {
  const type = findReportType(typeId)
  if (!type || type.id === selection.typeId) return
  const option =
    findReportOption(type, optionMemory[type.id]) ?? type.options[0]!
  selection.typeId = type.id
  selection.optionId = option.id
  selection.subtype = subtypeFor(type.id, option.id)
}
function selectOption(optionId: string) {
  const option = findReportOption(activeType.value, optionId)
  if (!option) return
  selection.optionId = option.id
  selection.subtype = subtypeFor(activeType.value.id, option.id)
}
function selectSubtype(subtype: string) {
  selection.subtype = subtype
}
// Remember the last option/sub-type chosen per type so switching away and
// back restores the user's place.
watch(selection, () => {
  optionMemory[selection.typeId] = selection.optionId
  if (selection.subtype) subtypeMemory[`${selection.typeId}/${selection.optionId}`] = selection.subtype
})
// Keep the URL (?type=&option=&subtype=) and the selection in sync both ways.
watch(
  () => route.query,
  (query) => {
    const resolved = resolveSelection(query as Record<string, unknown>)
    if (
      resolved.typeId !== selection.typeId ||
      resolved.optionId !== selection.optionId ||
      resolved.subtype !== selection.subtype
    )
      Object.assign(selection, resolved)
  },
)
watch(selection, () => {
  const query: Record<string, string> = { type: selection.typeId, option: selection.optionId }
  if (selection.subtype) query.subtype = selection.subtype
  if (
    String(route.query.type || '') !== query.type ||
    String(route.query.option || '') !== query.option ||
    String(route.query.subtype || '') !== (query.subtype || '')
  )
    void navigateTo({ path: '/ledger/reports', query: { ...route.query, ...query } }, { replace: true })
})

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

// --- Accounting periods (last-closed banner + Prior Period dropdowns) -----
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
  // to populate the Prior Period dropdowns.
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
// Trial Balance option
const trialBalanceAccountScope = ref<TrialBalanceAccountScope>('all')
const tbRevalue = ref(false)
const tbGl = ref(false)
const tbAr = ref(false)
const tbAp = ref(false)
// Prior Period option (Trial Balance type)
const priorWithoutTransactions = ref(false)
// Fx Revaluations option
const fxGl = ref(false)
const fxAr = ref(false)
const fxAp = ref(false)
// Prior Period option (Balance Sheet type)
const bsPriorWithoutTransactions = ref(false)

// --- Generate (UI only: generation is connected in the functionality step) --
watch(
  [
    selection,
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
    bsPriorWithoutTransactions,
  ],
  () => {
    notice.value = ''
  },
)
function generate() {
  notice.value = `${activeLabel.value} — report generation will be connected here once the functionality details are confirmed.`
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
      subtitle="Select a report type, report option and sub-type, then configure the report params and generate."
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
    <BaseCard title="1 · Report Type" icon="document-text" subtitle="Select a report type.">
      <fieldset>
        <legend class="sr-only">Report type</legend>
        <div class="grid gap-3 sm:grid-cols-2">
          <label
            v-for="type in REPORT_STRUCTURE"
            :key="type.id"
            class="option-card"
            :class="{ 'option-card-active': selection.typeId === type.id }"
          >
            <input
              type="radio"
              name="report-type"
              :value="type.id"
              :checked="selection.typeId === type.id"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
              @change="selectType(type.id)"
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
    <BaseCard title="2 · Report Options" icon="cog-6-tooth" :subtitle="`${activeType.label} reports — select a report option.`">
      <fieldset>
        <legend class="sr-only">Report options for {{ activeType.label }}</legend>
        <div class="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
          <label
            v-for="option in activeType.options"
            :key="option.id"
            class="option-card"
            :class="{ 'option-card-active': selection.optionId === option.id }"
          >
            <input
              type="radio"
              name="report-option"
              :value="option.id"
              :checked="selection.optionId === option.id"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
              @change="selectOption(option.id)"
            />
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-ink">{{ option.label }}</span>
              <span class="mt-0.5 block text-xs text-ink-faint">{{ option.description }}</span>
            </span>
          </label>
        </div>
      </fieldset>
    </BaseCard>

    <!-- 3. Sub-type (if any) -->
    <BaseCard
      title="3 · Sub-type"
      icon="list-bullet"
      :subtitle="activeOption.subtypes.length ? `${activeOption.label} sub-type` : `${activeOption.label} has no sub-types`"
    >
      <fieldset v-if="activeOption.subtypes.length">
        <legend class="sr-only">Sub-type for {{ activeOption.label }}</legend>
        <div class="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
          <label
            v-for="subtype in activeOption.subtypes"
            :key="subtype"
            class="option-card"
            :class="{ 'option-card-active': selection.subtype === subtype }"
          >
            <input
              type="radio"
              name="report-subtype"
              :value="subtype"
              :checked="selection.subtype === subtype"
              class="mt-0.5 h-4 w-4 shrink-0 accent-brand-700"
              @change="selectSubtype(subtype)"
            />
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-ink">Sub-type {{ subtype }}</span>
              <span class="mt-0.5 block text-xs text-ink-faint">{{ activeOption.label }} {{ subtype }}</span>
            </span>
          </label>
        </div>
      </fieldset>
      <div
        v-else
        class="flex items-center gap-3 rounded-lg border border-dashed border-line bg-canvas/50 px-4 py-5 text-sm text-ink-faint"
      >
        <AppIcon name="information-circle" :size="18" class="shrink-0" />
        <p><span class="font-semibold text-ink-soft">None</span> — {{ activeOption.label }} has no sub-types.</p>
      </div>
    </BaseCard>

    <!-- 4. Report Params -->
    <BaseCard title="4 · Report Params" icon="funnel" :subtitle="`Parameters for ${activeOption.label}.`">
      <form @submit.prevent="generate">
        <div class="grid gap-4 sm:grid-cols-2 xl:grid-cols-3">
          <!-- OU (shared by all report options) -->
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

          <!-- Trial Balance option -->
          <template v-if="activeOption.params === 'trial-balance'">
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

          <!-- Prior Period option (Trial Balance type) -->
          <template v-else-if="activeOption.params === 'prior-period'">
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

          <!-- Fx Revaluations option -->
          <template v-else-if="activeOption.params === 'fx-revaluations'">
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

          <!-- Balance Sheet option (params provisional, pending specification) -->
          <template v-else-if="activeOption.params === 'balance-sheet'">
            <FormField label="End date">
              <input
                v-model="endDate"
                required
                type="date"
                min="1900-01-01"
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
          </template>

          <!-- Prior Period option (Balance Sheet type; params provisional) -->
          <template v-else-if="activeOption.params === 'balance-sheet-prior-period'">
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
                  v-model="bsPriorWithoutTransactions"
                  type="checkbox"
                  class="h-4 w-4 rounded border-line accent-brand-700"
                />
                Accounts without transactions
              </label>
            </FormField>
          </template>

          <!-- Comparative Balance Sheet option (params provisional) -->
          <template v-else>
            <FormField label="End date">
              <input
                v-model="endDate"
                required
                type="date"
                min="1900-01-01"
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
          </template>
        </div>

        <div class="mt-6 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4">
          <p class="text-xs text-ink-faint">
            {{ activeLabel }}<span v-if="selectedUnit"> · {{ selectedUnitLabel }}</span>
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
      Select a report type, option and sub-type, configure the params, then generate a fresh snapshot.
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
