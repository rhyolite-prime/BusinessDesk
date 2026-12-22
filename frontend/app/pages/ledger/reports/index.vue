<script setup lang="ts">
import type { AccountDetail } from '../../../features/ledger/account-detail-types'
import { formatReportDate, formatReportTimestamp } from '../../../features/reports/report-timestamp'
import { buildStandardTrialBalance } from '../../../features/reports/standard-trial-balance'
import { chartOfAccountsReport } from '../../../features/reports/chart-of-accounts'
import type { LedgerAccountControl } from '../../../features/ledger/setup-data'
import { costCenterOptions } from '../../../features/ledger/cost-center-options'
import type { FinancialSnapshot } from '../../../features/reports/financial-reports'
import type { EmbeddedReport } from '../../../features/reports/report-types'
import {
  REPORT_STRUCTURE,
  findReportOption,
  findReportType,
} from '../../../features/reports/report-structure'
import { useJournals } from '../../../features/ledger/useJournals'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'General Ledger reports' })

/**
 * Report page layout (UI only for now): a single selection card containing
 * the last closed period for the selected OU (bold) plus Report Type /
 * Report Options / Sub-type dropdowns, and — below a divider line — the
 * Report Params of the selected option with Generate. Changing a dropdown
 * shows/hides the params of the newly selected option. Generated reports
 * are displayed in the Report Results card below.
 * The catalogue lives in `features/reports/report-structure.ts`.
 * Standard Trial Balance I/II/III generation is implemented from the
 * `report-templates/` samples; other options remain UI-only for now.
 * All report data follows the globally selected accounting unit (shared
 * ledger state) and is based on posted ledger transactions only,
 * including posted vouchers, imprests and petty cash.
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
function onTypeChange(event: Event) {
  selectType((event.target as HTMLSelectElement).value)
}
function onOptionChange(event: Event) {
  selectOption((event.target as HTMLSelectElement).value)
}
function onSubtypeChange(event: Event) {
  selectSubtype((event.target as HTMLSelectElement).value)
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
  selectedUnit.value ? `${selectedUnit.value.code} · ${selectedUnit.value.name}` : 'No accounting unit selected',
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
// The "OU" report param is the cost-center searchable dropdown, as on the
// journal entry form (accounting unit itself comes from the shared ledger
// unit selection). Centers are scoped to that accounting unit.
const costCenterId = ref('')
const directoryCenters = ref<{ id: string; name: string; parentId?: string | null }[]>([])
const centerChoices = computed(() => [
  { id: 'unassigned', label: 'Unassigned only', type: 'Scope', groupKey: 'scope' },
  ...costCenterOptions(directoryCenters.value),
])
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
  directoryCenters.value = []
  directoryError.value = ''
  directoryLoading.value = !!unit
  if (!unit) return
  try {
    const [accounts, centers] = await Promise.all([
      allPages<AccountDetail>('accounts', unit, current, () => current === directoryGeneration),
      request<{ data: { id: string; name: string; parentId?: string | null }[] }>('/api/shared/cost-centers', {
        query: { accountingUnitId: unit },
      }),
    ])
    if (current !== directoryGeneration) return
    directoryAccounts.value = accounts
    directoryCenters.value = centers.data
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
  costCenterId.value = ''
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

// --- Generate -----------------------------------------------------------------
// Standard Trial Balance (sub-types I/II/III) generates from the posted-ledger
// snapshot. Other report options keep the UI-only notice until their
// functionality step. Any selection/param change invalidates the last report.
const report = shallowRef<EmbeddedReport | null>(null)
const reportWarnings = ref<string[]>([])
const reportError = ref('')
const generating = ref(false)
let generation = 0
const isStandardTrialBalance = computed(
  () => selection.typeId === 'trial-balance' && selection.optionId === 'trial-balance',
)
const isChartOfAccounts = computed(
  () => selection.typeId === 'chart-of-accounts' && selection.optionId === 'chart-of-accounts',
)
watch(
  [
    selection,
    startDate,
    endDate,
    accountId,
    costCenterId,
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
    report.value = null
    reportWarnings.value = []
    reportError.value = ''
    ++generation
    generating.value = false
  },
)
function periodStateFor(end: string): string {
  const covering = periods.value.find((p) => p.beginDate <= end && end <= p.endDate)
  if (covering && covering.status !== 'open') return 'Closed Period'
  if (lastClosedPeriod.value && end <= lastClosedPeriod.value.endDate) return 'Closed Period'
  return 'Unclosed Period'
}
async function generate() {
  if (!unitId.value) {
    report.value = null
    reportWarnings.value = []
    reportError.value = 'Select an accounting unit first — reports follow the globally selected accounting unit.'
    notice.value = ''
    return
  }
  if (isChartOfAccounts.value) {
    // Chart of Accounts has no sub-types or params: list the full chart for
    // the globally selected accounting unit.
    const current = ++generation
    generating.value = true
    report.value = null
    reportWarnings.value = []
    reportError.value = ''
    notice.value = ''
    const unit = unitId.value
    try {
      const [accounts, controls, heads, currencies, unitData, company] = await Promise.all([
        allPages<AccountDetail>('accounts', unit, current, () => current === generation),
        allPages<LedgerAccountControl>('account-controls', unit, current, () => current === generation),
        allPages<{ id: string; name: string; parentId?: string | null }>(
          'account-heads',
          unit,
          current,
          () => current === generation,
        ),
        request<{ id: string; name: string; code: string }[]>('/api/ledger/accounting-unit-currencies'),
        request<{ name: string; baseCurrencyId: string; timeZone: string }>(
          `/api/ledger/accounting-units/${unit}`,
        ),
        request<{ companyName: string }>('/api/shared/company-profile').catch((e: any) => {
          if (e?.statusCode === 404 || e?.status === 404) return null
          throw e
        }),
      ])
      if (current !== generation) return
      if (!company?.companyName)
        reportWarnings.value = ['Company profile is not configured. The report header will indicate this.']
      report.value = chartOfAccountsReport({
        accounts,
        controls,
        heads,
        currencies,
        companyName: company?.companyName || '',
        unitName: unitData.name,
        baseCurrencyId: unitData.baseCurrencyId,
        generatedAt: formatReportTimestamp(new Date(), unitData.timeZone),
      })
    } catch (e: any) {
      if (current === generation)
        reportError.value = e?.data?.statusMessage || e?.message || 'Unable to generate the chart of accounts.'
    } finally {
      if (current === generation) generating.value = false
    }
    return
  }
  if (!isStandardTrialBalance.value) {
    report.value = null
    reportWarnings.value = []
    reportError.value = ''
    notice.value = `${activeLabel.value} — report generation will be connected here once the functionality details are confirmed.`
    return
  }
  const current = ++generation
  generating.value = true
  report.value = null
  reportWarnings.value = []
  reportError.value = ''
  notice.value = ''
  const unit = unitId.value
  try {
    const [data, unitData] = await Promise.all([
      request<FinancialSnapshot>('/api/ledger/financial-reports', {
        query: { accountingUnitId: unit, through: endDate.value },
      }),
      request<{ timeZone: string }>(`/api/ledger/accounting-units/${unit}`).catch(() => null),
    ])
    if (current !== generation) return
    // Retain historical cost centers from the snapshot for the picker.
    for (const line of data.lines)
      if (line.costCenterId && !directoryCenters.value.some((c) => c.id === line.costCenterId))
        directoryCenters.value.push({
          id: line.costCenterId,
          name: line.costCenter || 'Unavailable cost center',
          parentId: null,
        })
    const result = buildStandardTrialBalance(
      { ...data, generatedAt: formatReportTimestamp(data.generatedAt, unitData?.timeZone || 'UTC') },
      {
        subtype: selection.subtype as 'I' | 'II' | 'III',
        startDate: startDate.value,
        endDate: endDate.value,
        accountId: accountId.value,
        accountLabel: accountChoices.value.find((a) => a.id === accountId.value)?.label || '',
        scope: trialBalanceAccountScope.value,
        costCenterId: costCenterId.value,
        costCenterName:
          costCenterId.value === 'unassigned'
            ? 'Unassigned cost center'
            : directoryCenters.value.find((c) => c.id === costCenterId.value)?.name || '',
        ledgerFilters: { revalue: tbRevalue.value, gl: tbGl.value, ar: tbAr.value, ap: tbAp.value },
        periodState: periodStateFor(endDate.value),
      },
    )
    if (current !== generation) return
    report.value = result.report
    reportWarnings.value = result.warnings
  } catch (e: any) {
    if (current === generation)
      reportError.value = e?.data?.statusMessage || e?.message || 'Unable to generate the trial balance.'
  } finally {
    if (current === generation) generating.value = false
  }
}

onMounted(async () => {
  unitsLoading.value = true
  try {
    units.value = await api.units()
    // Respect the globally selected accounting unit exactly (shared ledger
    // state): never auto-select a different unit here. If the global
    // selection is unset or no longer available, clear it and prompt —
    // the same behaviour as Accounting Periods.
    if (!units.value.some((unit) => unit.id === unitId.value)) unitId.value = ''
    if (unitId.value) {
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
      subtitle="Choose a report type, option and sub-type from the dropdowns, configure the report params, then generate."
    />

    <!-- Report Selection & Params (single card): last closed period + Type / Option / Sub-type dropdowns, then params below a divider line -->
    <BaseCard
      title="Report Selection"
      icon="document-text"
      subtitle="Select a report type, report option and sub-type, then configure the report params below."
    >
      <section
        aria-label="Last closed period"
        class="flex flex-wrap items-center gap-4 rounded-xl border border-primary/30 bg-primary-soft/50 px-5 py-4"
      >
        <span class="flex h-12 w-12 shrink-0 items-center justify-center rounded-xl bg-primary text-on-primary">
          <AppIcon name="calendar-days" :size="22" />
        </span>
        <div class="min-w-0 flex-1">
          <p class="text-[11px] font-bold uppercase tracking-wide text-ink-faint">Last closed period</p>
          <p v-if="periodsLoading" role="status" class="mt-1 text-sm text-ink-soft">Loading accounting periods…</p>
          <template v-else-if="lastClosedPeriod">
            <p class="mt-0.5 text-xl font-bold text-ink">
              {{ periodTitle(lastClosedPeriod) }}
              <span class="tnum text-base font-semibold text-ink-soft">({{ lastClosedPeriod.period }})</span>
            </p>
            <p class="mt-0.5 text-sm font-medium text-ink-soft tnum">
              {{ formatReportDate(lastClosedPeriod.beginDate, 'UTC') }} –
              {{ formatReportDate(lastClosedPeriod.endDate, 'UTC') }} · {{ selectedUnitLabel }}
            </p>
          </template>
          <p v-else-if="periodsError" role="alert" class="mt-1 text-sm text-rose-700 dark:text-rose-300">
            {{ periodsError }}
            <button type="button" class="font-medium underline" @click="loadPeriods">Retry</button>
          </p>
          <p v-else class="mt-1 text-sm text-ink-soft">
            {{ unitId ? 'No closed period yet for the selected accounting unit.' : 'Select an accounting unit to see its last closed period.' }}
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

      <div class="mt-5 grid gap-4 sm:grid-cols-2 xl:grid-cols-3">
        <FormField label="Report Type" required>
          <select
            :value="selection.typeId"
            aria-label="Report Type"
            class="report-input"
            @change="onTypeChange"
          >
            <option v-for="type in REPORT_STRUCTURE" :key="type.id" :value="type.id">
              {{ type.label }}
            </option>
          </select>
        </FormField>
        <FormField label="Report Options" required>
          <select
            :value="selection.optionId"
            aria-label="Report Options"
            class="report-input"
            @change="onOptionChange"
          >
            <option v-for="option in activeType.options" :key="option.id" :value="option.id">
              {{ option.label }}
            </option>
          </select>
        </FormField>
        <FormField
          label="Sub-type"
          :hint="activeOption.subtypes.length ? `${activeOption.label} sub-type` : `None — ${activeOption.label} has no sub-types`"
        >
          <select
            :value="selection.subtype"
            aria-label="Sub-type"
            :disabled="!activeOption.subtypes.length"
            class="report-input"
            @change="onSubtypeChange"
          >
            <option v-if="!activeOption.subtypes.length" value="">None</option>
            <option v-for="subtype in activeOption.subtypes" :key="subtype" :value="subtype">
              {{ subtype }}
            </option>
          </select>
        </FormField>
      </div>
      <p class="mt-3 text-xs text-ink-faint">{{ activeOption.description }}</p>

      <div class="mt-6 border-t border-line pt-5">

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

        <div class="flex flex-wrap items-baseline justify-between gap-2">
          <h3 class="text-sm font-semibold text-ink">Report Params</h3>
          <p class="text-xs text-ink-faint">Parameters for {{ activeOption.label }}.</p>
        </div>
        <form class="mt-4" @submit.prevent="generate">
        <div class="grid gap-4 sm:grid-cols-2 xl:grid-cols-3">
          <!-- OU = cost center (shared by all report options), as on the journal entry form -->
          <AccountControlPicker
            v-if="activeOption.params !== 'none'"
            show-label
            v-model="costCenterId"
            kind="cost-centers"
            label="Cost center"
            empty-label="All cost centers"
            :options="centerChoices"
            :disabled="directoryLoading || !unitId"
          />

          <!-- Chart of Accounts: no parameters -->
          <template v-if="activeOption.params === 'none'">
            <p class="flex items-center gap-2 text-sm text-ink-faint sm:col-span-2 xl:col-span-3">
              <AppIcon name="information-circle" :size="18" class="shrink-0" />
              Chart of Accounts has no report parameters — it lists every account in the selected accounting unit.
            </p>
          </template>

          <!-- Trial Balance option -->
          <template v-else-if="activeOption.params === 'trial-balance'">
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
          <BaseButton type="submit" icon="document-text" :disabled="!unitId || generating" :loading="generating">Generate report</BaseButton>
        </div>
        </form>
      </div>
    </BaseCard>

    <!-- Report Results -->
    <BaseCard title="Report Results" icon="chart-bar-square" :subtitle="activeLabel">
      <p v-if="generating" role="status" class="flex items-center gap-2 text-sm text-ink-soft">
        <AppIcon name="arrow-path" :size="16" class="animate-spin motion-reduce:animate-none" />
        Generating report…
      </p>
      <template v-else-if="report">
        <ul
          v-if="reportWarnings.length"
          class="mb-4 list-inside list-disc rounded-lg border border-amber-200 bg-amber-50 p-4 text-sm text-amber-900 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-200"
        >
          <li v-for="warning in reportWarnings" :key="warning">{{ warning }}</li>
        </ul>
        <ReportViewer :report="report" />
      </template>
      <div
        v-else-if="reportError"
        role="alert"
        class="report-alert border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300"
      >
        <AppIcon name="exclamation-triangle" :size="18" class="shrink-0" /> {{ reportError }}
      </div>
      <div
        v-else-if="notice"
        role="status"
        class="report-alert border-amber-200 bg-amber-50 text-amber-900 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-200"
      >
        <AppIcon name="information-circle" :size="18" class="shrink-0" /> {{ notice }}
      </div>
      <EmptyState
        v-else
        icon="document-text"
        title="No report generated yet"
        message="Reports are based on posted ledger transactions — including posted vouchers, imprests and petty cash — for the globally selected accounting unit. Select a report type, option and sub-type, configure the report params above, then click Generate report."
      />
    </BaseCard>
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
</style>
