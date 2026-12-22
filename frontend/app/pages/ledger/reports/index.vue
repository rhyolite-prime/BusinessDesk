<script setup lang="ts">
import type { AccountDetail } from '../../../features/ledger/account-detail-types'
import { formatReportDate, formatReportTimestamp } from '../../../features/reports/report-timestamp'
import { buildStandardTrialBalance } from '../../../features/reports/standard-trial-balance'
import { buildPriorPeriodTrialBalance } from '../../../features/reports/prior-period-trial-balance'
import { chartOfAccountsReport } from '../../../features/reports/chart-of-accounts'
import { costCenterOptions } from '../../../features/ledger/cost-center-options'
import type { EmbeddedReport } from '../../../features/reports/report-types'
import {
  REPORT_STRUCTURE,
  findReportOption,
  findReportType,
  reportSubtypeLabel,
} from '../../../features/reports/report-structure'
import { createReportParams } from '../../../features/reports/report-params'
import {
  buildReportGenerationRequest,
  type ReportGenerationResponse,
} from '../../../features/reports/report-generation'
import { useJournals } from '../../../features/ledger/useJournals'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'General Ledger reports' })

/**
 * Report page layout: a single selection card containing the last closed
 * period for the selected OU (bold) plus Report Type / Report Options /
 * Sub-type dropdowns, and — below a divider line — the Report Params of
 * the selected option with Generate. Changing a dropdown shows/hides the
 * params of the newly selected option. Generated reports are displayed in
 * the Report Results card below; once at least 80% of the selection card
 * has scrolled out of view, a floating action button reopens the same
 * configuration in a small modal
 * prefilled with the current selection and params.
 * The catalogue lives in `features/reports/report-structure.ts`.
 * Selection and params are memory-only state: they are never written to
 * the page URL, and every Generate call POSTs them (plus the globally
 * selected accounting unit) to `/api/ledger/reports/generate`.
 * Standard Trial Balance I/II/III and Prior Period Trial Balance generation
 * are implemented from the `report-templates/` samples; other options remain
 * UI-only for now.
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
const route = useRoute()
const request = useRequestFetch()
const api = useJournals()
const { unitId } = api

// --- Selection: Report Type -> Report Option -> Sub-type -------------------
// Memory-only by design: the selection is never written to the page URL.
// It is sent to the server in the POST body on Generate instead.
type SelectionState = { typeId: string; optionId: string; subtype: string }
const selection = reactive<SelectionState>({
  typeId: REPORT_STRUCTURE[0]!.id,
  optionId: REPORT_STRUCTURE[0]!.options[0]!.id,
  subtype: '',
})
const optionMemory = reactive<Record<string, string>>({})
const subtypeMemory = reactive<Record<string, string>>({})

const activeType = computed(() => findReportType(selection.typeId) ?? REPORT_STRUCTURE[0]!)
const activeOption = computed(
  () => findReportOption(activeType.value, selection.optionId) ?? activeType.value.options[0]!,
)
const activeLabel = computed(
  () =>
    `${activeType.value.label} · ${activeOption.value.label}${selection.subtype ? ` · ${reportSubtypeLabel(activeOption.value, selection.subtype)}` : ''}`,
)

function subtypeFor(typeId: string, optionId: string): string {
  const type = findReportType(typeId)
  const option = type ? findReportOption(type, optionId) : undefined
  if (!option?.subtypes.length) return ''
  const remembered = subtypeMemory[`${typeId}/${optionId}`]
  return option.subtypes.some((subtype) => subtype.value === remembered)
    ? remembered!
    : option.subtypes[0]!.value
}
function applyTypeSelection(target: SelectionState, typeId: string) {
  const type = findReportType(typeId)
  if (!type || type.id === target.typeId) return
  const option =
    findReportOption(type, optionMemory[type.id]) ?? type.options[0]!
  target.typeId = type.id
  target.optionId = option.id
  target.subtype = subtypeFor(type.id, option.id)
}
function applyOptionSelection(target: SelectionState, optionId: string) {
  const type = findReportType(target.typeId) ?? REPORT_STRUCTURE[0]!
  const option = findReportOption(type, optionId)
  if (!option) return
  target.optionId = option.id
  target.subtype = subtypeFor(type.id, option.id)
}
function selectType(typeId: string) {
  applyTypeSelection(selection, typeId)
}
function selectOption(optionId: string) {
  applyOptionSelection(selection, optionId)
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

// Dates default to the current month, as on the previous report page.
const today = new Date().toISOString().slice(0, 10)
const params = reactive(createReportParams(today))

// --- Results FAB configuration modal ---------------------------------------
// The modal edits a cloned draft; nothing is committed to the live
// selection/params until the user submits, which also regenerates.
const draftSelection = reactive<SelectionState>({ ...selection })
const draftParams = reactive(createReportParams(today))
const draftActiveType = computed(() => findReportType(draftSelection.typeId) ?? REPORT_STRUCTURE[0]!)
const draftActiveOption = computed(
  () => findReportOption(draftActiveType.value, draftSelection.optionId) ?? draftActiveType.value.options[0]!,
)
function onDraftTypeChange(event: Event) {
  applyTypeSelection(draftSelection, (event.target as HTMLSelectElement).value)
}
function onDraftOptionChange(event: Event) {
  applyOptionSelection(draftSelection, (event.target as HTMLSelectElement).value)
}
function onDraftSubtypeChange(event: Event) {
  draftSelection.subtype = (event.target as HTMLSelectElement).value
}

// --- OU (accounting unit) -------------------------------------------------
const units = ref<Awaited<ReturnType<typeof api.units>>>([])
const unitsLoading = ref(false)
const error = ref('')
const selectedUnit = computed(() => units.value.find((unit) => unit.id === unitId.value) || null)
const selectedUnitLabel = computed(() =>
  selectedUnit.value ? `${selectedUnit.value.code} · ${selectedUnit.value.name}` : 'No accounting unit selected',
)

// --- Account no. directory -------------------------------------------------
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
// Set by the Generate stub below; cleared whenever a selection changes.
const notice = ref('')
watch(unitId, () => {
  params.accountId = ''
  params.costCenterId = ''
  params.selectedPeriodId = ''
  notice.value = ''
  void loadDirectories()
  void loadPeriods()
})

// --- Generate -----------------------------------------------------------------
// Every Generate (from the inline card or the Results FAB modal) POSTs the
// full selection + params to /api/ledger/reports/generate. Any direct
// selection/param change invalidates the last report; submitting the FAB
// modal suppresses that invalidation while it commits its draft, then
// regenerates explicitly.
const report = shallowRef<EmbeddedReport | null>(null)
const reportWarnings = ref<string[]>([])
const reportError = ref('')
const generating = ref(false)
let generation = 0
let suppressReportInvalidation = false
watch([selection, params], () => {
  if (suppressReportInvalidation) return
  notice.value = ''
  report.value = null
  reportWarnings.value = []
  reportError.value = ''
  ++generation
  generating.value = false
})

// --- Report selection FAB ---------------------------------------------------
// The FAB activates only after the user has scrolled at least 80% of the
// Report Selection card above the viewport top. Requiring the card's top
// to be at or past -80% of its own height (rather than merely not
// intersecting) also prevents activation while the card is below the fold.
const configModalOpen = ref(false)
const reportSelectionRef = ref<HTMLElement | null>(null)
const reportResultsRef = ref<HTMLElement | null>(null)
const showConfigFab = ref(false)
let selectionResizeObserver: ResizeObserver | undefined
function updateConfigFabVisibility() {
  const rect = reportSelectionRef.value?.getBoundingClientRect()
  showConfigFab.value = !!rect && rect.height > 0 && rect.top <= -rect.height * 0.8
}
function scrollReportResultsIntoView() {
  // Align the results card's top (below the fixed header, via scroll-mt-24)
  // with the viewport top: that shows the whole card whenever it fits, and
  // its top otherwise. Respect reduced-motion preferences.
  const reduceMotion =
    typeof window !== 'undefined' &&
    typeof window.matchMedia === 'function' &&
    window.matchMedia('(prefers-reduced-motion: reduce)').matches
  reportResultsRef.value?.scrollIntoView({ behavior: reduceMotion ? 'auto' : 'smooth', block: 'start' })
}
function openConfigModal() {
  Object.assign(draftSelection, selection)
  Object.assign(draftParams, params)
  configModalOpen.value = true
}
function closeConfigModal() {
  configModalOpen.value = false
}
async function submitConfigModal() {
  suppressReportInvalidation = true
  try {
    Object.assign(selection, draftSelection)
    Object.assign(params, draftParams)
    configModalOpen.value = false
    await nextTick()
  } finally {
    suppressReportInvalidation = false
  }
  await generate()
}

function periodStateFor(end: string): string {
  const covering = periods.value.find((p) => p.beginDate <= end && end <= p.endDate)
  if (covering && covering.status !== 'open') return 'Closed Period'
  if (lastClosedPeriod.value && end <= lastClosedPeriod.value.endDate) return 'Closed Period'
  return 'Unclosed Period'
}
async function generate() {
  // On Generate, bring the Report Results card into view (smoothly) so the
  // generating status, result, or error is immediately visible.
  scrollReportResultsIntoView()
  if (!unitId.value) {
    report.value = null
    reportWarnings.value = []
    reportError.value = 'Select an accounting unit first — reports follow the globally selected accounting unit.'
    notice.value = ''
    return
  }
  // One POST carries the report type, option, sub-type and params; nothing
  // about the selection is placed in the page URL.
  const current = ++generation
  generating.value = true
  report.value = null
  reportWarnings.value = []
  reportError.value = ''
  notice.value = ''
  try {
    const data = await request<ReportGenerationResponse>('/api/ledger/reports/generate', {
      method: 'POST',
      body: buildReportGenerationRequest({
        accountingUnitId: unitId.value,
        selection,
        params,
      }),
    })
    if (current !== generation) return
    if (!data.implemented) {
      notice.value = `${activeLabel.value} — report generation will be connected here once the functionality details are confirmed.`
      return
    }
    if (data.kind === 'chart-of-accounts') {
      // Chart of Accounts has no sub-types or params: the POST returns the
      // full chart for the globally selected accounting unit.
      if (!data.companyName)
        reportWarnings.value = ['Company profile is not configured. The report header will indicate this.']
      report.value = chartOfAccountsReport({
        accounts: data.accounts,
        controls: data.controls,
        heads: data.heads,
        currencies: data.currencies,
        companyName: data.companyName,
        unitName: data.unit.name,
        baseCurrencyId: data.unit.baseCurrencyId,
        generatedAt: formatReportTimestamp(new Date(), data.unit.timeZone),
      })
      return
    }
    // Trial Balance reports from the posted-ledger snapshot.
    const snapshot = data.snapshot
    // Retain historical cost centers from the snapshot for the picker.
    for (const line of snapshot.lines)
      if (line.costCenterId && !directoryCenters.value.some((c) => c.id === line.costCenterId))
        directoryCenters.value.push({
          id: line.costCenterId,
          name: line.costCenter || 'Unavailable cost center',
          parentId: null,
        })
    const accountLabel = accountChoices.value.find((a) => a.id === params.accountId)?.label || ''
    const costCenterName =
      params.costCenterId === 'unassigned'
        ? 'Unassigned cost center'
        : directoryCenters.value.find((c) => c.id === params.costCenterId)?.name || ''
    const result =
      data.kind === 'prior-period-trial-balance'
        ? buildPriorPeriodTrialBalance(
            { ...snapshot, generatedAt: formatReportTimestamp(snapshot.generatedAt, data.unitTimeZone || 'UTC') },
            {
              beginDate: data.period.beginDate,
              endDate: data.period.endDate,
              accountId: params.accountId,
              accountLabel,
              costCenterId: params.costCenterId,
              costCenterName,
              withoutTransactions: params.priorWithoutTransactions,
            },
          )
        : buildStandardTrialBalance(
            { ...snapshot, generatedAt: formatReportTimestamp(snapshot.generatedAt, data.unitTimeZone || 'UTC') },
            {
              subtype: selection.subtype as 'I' | 'II' | 'III',
              startDate: params.startDate,
              endDate: params.endDate,
              accountId: params.accountId,
              accountLabel,
              scope: params.trialBalanceAccountScope,
              costCenterId: params.costCenterId,
              costCenterName,
              ledgerFilters: { revalue: params.tbRevalue, gl: params.tbGl, ar: params.tbAr, ap: params.tbAp },
              periodState: periodStateFor(params.endDate),
            },
          )
    if (current !== generation) return
    report.value = result.report
    reportWarnings.value = result.warnings
  } catch (e: any) {
    if (current === generation)
      reportError.value = e?.data?.statusMessage || e?.message || 'Unable to generate the report.'
  } finally {
    if (current === generation) generating.value = false
  }
}

onMounted(async () => {
  // Selection/params are never carried in the page URL: strip any legacy
  // selection query parameters from old deep links as soon as we mount.
  if (Object.keys(route.query).length)
    void navigateTo({ path: route.path }, { replace: true })
  updateConfigFabVisibility()
  window.addEventListener('scroll', updateConfigFabVisibility, { passive: true, capture: true })
  window.addEventListener('resize', updateConfigFabVisibility)
  if (reportSelectionRef.value && typeof ResizeObserver !== 'undefined') {
    selectionResizeObserver = new ResizeObserver(() => updateConfigFabVisibility())
    selectionResizeObserver.observe(reportSelectionRef.value)
  }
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
  window.removeEventListener('scroll', updateConfigFabVisibility, true)
  window.removeEventListener('resize', updateConfigFabVisibility)
  selectionResizeObserver?.disconnect()
})
</script>

<template>
  <div class="min-w-0 space-y-6">
    <PageHeader
      title="General Ledger reports"
      icon="chart-bar-square"
      subtitle="Choose a report type, option and sub-type from the dropdowns, configure the report params, then generate."
    />

    <!-- Report Selection & Params (single card): last closed period + Type / Option / Sub-type dropdowns, then params below a divider line. Observed so the FAB activates once 80% of this card is out of view. -->
    <div ref="reportSelectionRef">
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
            <option v-for="subtype in activeOption.subtypes" :key="subtype.value" :value="subtype.value">
              {{ subtype.label }}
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
        <ReportParamsForm
          :params="params"
          :option="activeOption"
          :account-options="accountChoices"
          :center-options="centerChoices"
          :periods="periods"
          :periods-loading="periodsLoading"
          :directory-loading="directoryLoading"
          :has-unit="!!unitId"
        />

        <div class="mt-6 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4">
          <p class="text-xs text-ink-faint">
            {{ activeLabel }}<span v-if="selectedUnit"> · {{ selectedUnitLabel }}</span>
          </p>
          <BaseButton type="submit" icon="document-text" :disabled="!unitId || generating" :loading="generating">Generate report</BaseButton>
        </div>
        </form>
      </div>
    </BaseCard>
    </div>

    <!-- Report Results -->
    <div ref="reportResultsRef" class="scroll-mt-24">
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

    <!-- Floating configure action, shown only once at least 80% of the selection card is out of view -->
    <Teleport v-if="showConfigFab && !configModalOpen" to="body">
      <button
        type="button"
        aria-label="Configure report"
        title="Configure report"
        class="fixed right-5 z-40 inline-flex h-12 items-center gap-2 rounded-full bg-brand-700 px-4 text-sm font-semibold text-white shadow-lg ring-1 ring-black/5 hover:bg-brand-800 focus-visible:outline-none focus-visible:ring-4 focus-visible:ring-brand-300 sm:right-8"
        style="bottom: calc(1.5rem + env(safe-area-inset-bottom, 0px))"
        @click="openConfigModal"
      >
        <AppIcon name="funnel" :size="20" aria-hidden="true" />
        Configure report
      </button>
    </Teleport>

    <!-- Configuration modal: current type/option/sub-type and params, preselected -->
    <ModalShell
      :open="configModalOpen"
      title="Configure report"
      :subtitle="`${draftActiveType.label} · ${draftActiveOption.label}${draftSelection.subtype ? ` · ${reportSubtypeLabel(draftActiveOption, draftSelection.subtype)}` : ''} · ${selectedUnitLabel}`"
      width="max-w-2xl"
      @close="closeConfigModal"
    >
      <form @submit.prevent="submitConfigModal">
        <div class="grid gap-4 sm:grid-cols-3">
          <FormField label="Report Type" required>
            <select :value="draftSelection.typeId" aria-label="Report Type" class="report-input" @change="onDraftTypeChange">
              <option v-for="type in REPORT_STRUCTURE" :key="type.id" :value="type.id">{{ type.label }}</option>
            </select>
          </FormField>
          <FormField label="Report Options" required>
            <select :value="draftSelection.optionId" aria-label="Report Options" class="report-input" @change="onDraftOptionChange">
              <option v-for="option in draftActiveType.options" :key="option.id" :value="option.id">{{ option.label }}</option>
            </select>
          </FormField>
          <FormField
            label="Sub-type"
            :hint="draftActiveOption.subtypes.length ? `${draftActiveOption.label} sub-type` : `None — ${draftActiveOption.label} has no sub-types`"
          >
            <select
              :value="draftSelection.subtype"
              aria-label="Sub-type"
              :disabled="!draftActiveOption.subtypes.length"
              class="report-input"
              @change="onDraftSubtypeChange"
            >
              <option v-if="!draftActiveOption.subtypes.length" value="">None</option>
              <option v-for="subtype in draftActiveOption.subtypes" :key="subtype.value" :value="subtype.value">{{ subtype.label }}</option>
            </select>
          </FormField>
        </div>
        <p class="mt-3 text-xs text-ink-faint">{{ draftActiveOption.description }}</p>

        <div class="mt-5 border-t border-line pt-5">
          <div class="flex flex-wrap items-baseline justify-between gap-2">
            <h3 class="text-sm font-semibold text-ink">Report Params</h3>
            <p class="text-xs text-ink-faint">Parameters for {{ draftActiveOption.label }}.</p>
          </div>
          <div class="mt-4">
            <ReportParamsForm
              compact
              :params="draftParams"
              :option="draftActiveOption"
              :account-options="accountChoices"
              :center-options="centerChoices"
              :periods="periods"
              :periods-loading="periodsLoading"
              :directory-loading="directoryLoading"
              :has-unit="!!unitId"
            />
          </div>
        </div>

        <div class="mt-6 flex flex-wrap items-center justify-end gap-3 border-t border-line pt-4">
          <BaseButton type="button" variant="secondary" :disabled="generating" @click="closeConfigModal">Cancel</BaseButton>
          <BaseButton type="submit" icon="document-text" :disabled="!unitId || generating" :loading="generating">Generate report</BaseButton>
        </div>
      </form>
    </ModalShell>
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
