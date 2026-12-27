<script setup lang="ts">
import type { ReportParamsState } from '../features/reports/report-params'
import type { ReportOptionDef } from '../features/reports/report-structure'
import { formatReportDate } from '../features/reports/report-timestamp'

interface PickerOption {
  id: string
  label: string
  type: string
  groupKey?: string
}

interface PeriodOption {
  id: string
  period: number
  beginDate: string
  endDate: string
}

const props = withDefaults(defineProps<{
  params: ReportParamsState
  option: ReportOptionDef
  accountOptions: PickerOption[]
  centerOptions: PickerOption[]
  periods: readonly PeriodOption[]
  periodsLoading?: boolean
  directoryLoading?: boolean
  hasUnit?: boolean
  compact?: boolean
}>(), {
  periodsLoading: false,
  directoryLoading: false,
  hasUnit: false,
  compact: false,
})

function periodTitle(period: PeriodOption): string {
  const year = Math.floor(period.period / 100)
  const month = period.period % 100
  if (month < 1 || month > 12) return String(period.period)
  const monthName = new Intl.DateTimeFormat('en-GB', { month: 'short', timeZone: 'UTC' }).format(
    new Date(Date.UTC(year, month - 1, 1)),
  )
  return `${monthName} ${year}`
}

// GL Transactions reports call the cost-center picker "Org. unit" (OU).
const orgUnitLabel = computed(() => (props.option.params.startsWith('gl-') ? 'Org. unit' : 'Cost center'))

function periodOptionLabel(period: PeriodOption): string {
  return `${period.period} · ${periodTitle(period)} (${formatReportDate(period.beginDate, 'UTC')} – ${formatReportDate(period.endDate, 'UTC')})`
}
</script>

<template>
  <div :class="compact ? 'grid gap-4 sm:grid-cols-2' : 'grid gap-4 sm:grid-cols-2 xl:grid-cols-3'">
    <!-- OU = cost center (shared by all report options except the parameter-free chart) -->
    <AccountControlPicker
      v-if="option.params !== 'none' && option.params !== 'gl-date'"
      show-label
      v-model="params.costCenterId"
      kind="cost-centers"
      :label="orgUnitLabel"
      empty-label="All cost centers"
      :options="centerOptions"
      :disabled="directoryLoading || !hasUnit"
    />

    <!-- Chart of Accounts: no parameters -->
    <template v-if="option.params === 'none'">
      <p
        class="flex items-center gap-2 text-sm text-ink-faint"
        :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'"
      >
        <AppIcon name="information-circle" :size="18" class="shrink-0" />
        N/A
      </p>
    </template>

    <!-- Trial Balance option -->
    <template v-else-if="option.params === 'trial-balance'">
      <FormField label="Start date">
        <input v-model="params.startDate" required type="date" min="1900-01-01" :max="params.endDate" class="report-input tnum" />
      </FormField>
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" :min="params.startDate" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <AccountControlPicker
        show-label
        v-model="params.accountId"
        kind="accounts"
        label="Account no."
        empty-label="All accounts"
        :options="accountOptions"
        :disabled="directoryLoading || !hasUnit"
      />
      <FormField label="Accounts">
        <select v-model="params.trialBalanceAccountScope" aria-label="Accounts" class="report-input">
          <option value="all">All</option>
          <option value="without-transactions">Accounts without transactions</option>
          <option value="with-transactions">Accounts with transactions</option>
        </select>
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.tbRevalue" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Revalue
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.tbGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            G/L
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.tbAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            A/R
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.tbAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            AP
          </label>
        </div>
      </fieldset>
    </template>

    <!-- Prior Period option (Trial Balance type) -->
    <template v-else-if="option.params === 'prior-period'">
      <FormField label="Accounting period" required>
        <select
          v-model="params.selectedPeriodId"
          required
          aria-label="Accounting period"
          :disabled="periodsLoading || !hasUnit"
          class="report-input"
        >
          <option value="" disabled>{{ periodsLoading ? 'Loading periods…' : 'Select an accounting period' }}</option>
          <option v-for="period in periods" :key="period.id" :value="period.id">{{ periodOptionLabel(period) }}</option>
        </select>
      </FormField>
      <AccountControlPicker
        show-label
        v-model="params.accountId"
        kind="accounts"
        label="Account no."
        empty-label="All accounts"
        :options="accountOptions"
        :disabled="directoryLoading || !hasUnit"
      />
      <FormField label="Options">
        <label class="flex h-10 items-center gap-2 text-sm text-ink">
          <input v-model="params.priorWithoutTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
          Accounts without transactions
        </label>
      </FormField>
    </template>

    <!-- Standard Balance Sheet option (sub-types I, II and III) -->
    <template v-else-if="option.params === 'balance-sheet'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.bsGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            G/L
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.bsAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            A/R
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.bsAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            AP
          </label>
        </div>
      </fieldset>
    </template>

    <!-- Prior Period option (Balance Sheet type, sub-types I and II) -->
    <template v-else-if="option.params === 'balance-sheet-prior-period'">
      <FormField label="Accounting period" required>
        <select
          v-model="params.selectedPeriodId"
          required
          aria-label="Accounting period"
          :disabled="periodsLoading || !hasUnit"
          class="report-input"
        >
          <option value="" disabled>{{ periodsLoading ? 'Loading periods…' : 'Select an accounting period' }}</option>
          <option v-for="period in periods" :key="period.id" :value="period.id">{{ periodOptionLabel(period) }}</option>
        </select>
      </FormField>
    </template>

    <!-- Basic Operating Statement option -->
    <template v-else-if="option.params === 'operating-basic'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            G/L
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            A/R
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            AP
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osWithoutTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Accounts without transactions
          </label>
        </div>
      </fieldset>
    </template>

    <!-- Budget option (Operating Statement type) -->
    <template v-else-if="option.params === 'operating-budget'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osWithoutTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Accounts without transactions
          </label>
        </div>
      </fieldset>
    </template>

    <!-- Prior Period option (Operating Statement type) -->
    <template v-else-if="option.params === 'operating-prior-period'">
      <FormField label="Accounting period" required>
        <select
          v-model="params.selectedPeriodId"
          required
          aria-label="Accounting period"
          :disabled="periodsLoading || !hasUnit"
          class="report-input"
        >
          <option value="" disabled>{{ periodsLoading ? 'Loading periods…' : 'Select an accounting period' }}</option>
          <option v-for="period in periods" :key="period.id" :value="period.id">{{ periodOptionLabel(period) }}</option>
        </select>
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osWithoutTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Accounts without transactions
          </label>
        </div>
      </fieldset>
    </template>

    <!-- Expenditure Returns option -->
    <template v-else-if="option.params === 'operating-expenditure'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
    </template>

    <!-- Comparative Operating Statement option -->
    <template v-else-if="option.params === 'operating-comparative'">
      <FormField label="1st month" required>
        <input v-model="params.osFirstMonth" required type="month" min="1900-01" max="2999-12" placeholder="YYYY-MM" pattern="[0-9]{4}-(0[1-9]|1[0-2])" class="report-input tnum" />
      </FormField>
      <FormField label="2nd month" required>
        <input v-model="params.osSecondMonth" required type="month" min="1900-01" max="2999-12" placeholder="YYYY-MM" pattern="[0-9]{4}-(0[1-9]|1[0-2])" class="report-input tnum" />
      </FormField>
    </template>

    <!-- Revenue option -->
    <template v-else-if="option.params === 'operating-revenue'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
    </template>

    <!-- Cross Tab option (Operating Statement type) -->
    <template v-else-if="option.params === 'operating-crosstab'">
      <FormField label="End date">
        <input v-model="params.endDate" required type="date" min="1900-01-01" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Include</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osGl" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            G/L
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osAr" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            A/R
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osAp" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            AP
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.osWithoutTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Accounts without transactions
          </label>
        </div>
      </fieldset>
    </template>

    <!-- GL Transactions: account ledgers (By Account, Prior, All, No Balance) -->
    <template v-else-if="option.params === 'gl-account-ledger'">
      <FormField label="Start date" required>
        <input v-model="params.startDate" required type="date" min="1900-01-01" :max="params.endDate" class="report-input tnum" />
      </FormField>
      <FormField label="End date" required>
        <input v-model="params.endDate" required type="date" :min="params.startDate" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <AccountControlPicker
        show-label
        v-model="params.accountId"
        kind="accounts"
        label="Account no."
        empty-label="All accounts"
        :options="accountOptions"
        :disabled="directoryLoading || !hasUnit"
      />
      <FormField label="Batch no.">
        <input v-model="params.batchNo" type="text" maxlength="50" placeholder="All batches" class="report-input tnum" />
      </FormField>
      <fieldset :class="compact ? 'sm:col-span-2' : 'sm:col-span-2 xl:col-span-3'">
        <legend class="param-label">Currency transactions</legend>
        <div class="mt-1.5 flex min-h-10 flex-wrap items-center gap-x-6 gap-y-2 rounded-lg border border-line bg-canvas/50 px-3 py-2">
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.glLocalTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Local currency transactions
          </label>
          <label class="flex items-center gap-2 text-sm text-ink">
            <input v-model="params.glForeignTransactions" type="checkbox" class="h-4 w-4 rounded border-line accent-brand-700" />
            Foreign currency transactions
          </label>
        </div>
      </fieldset>
    </template>

    <!-- GL Transactions: batch transactions -->
    <template v-else-if="option.params === 'gl-batch'">
      <FormField label="Start date" required>
        <input v-model="params.startDate" required type="date" min="1900-01-01" :max="params.endDate" class="report-input tnum" />
      </FormField>
      <FormField label="End date" required>
        <input v-model="params.endDate" required type="date" :min="params.startDate" max="2999-12-31" class="report-input tnum" />
      </FormField>
      <AccountControlPicker
        show-label
        v-model="params.accountId"
        kind="accounts"
        label="Account no."
        empty-label="All accounts"
        :options="accountOptions"
        :disabled="directoryLoading || !hasUnit"
      />
      <FormField label="Batch no.">
        <input v-model="params.batchNo" type="text" maxlength="50" placeholder="All batches" class="report-input tnum" />
      </FormField>
    </template>

    <!-- GL Transactions: date range only, plus org unit where the report lists it -->
    <template v-else-if="option.params === 'gl-org-unit-date' || option.params === 'gl-date'">
      <FormField label="Start date" required>
        <input v-model="params.startDate" required type="date" min="1900-01-01" :max="params.endDate" class="report-input tnum" />
      </FormField>
      <FormField label="End date" required>
        <input v-model="params.endDate" required type="date" :min="params.startDate" max="2999-12-31" class="report-input tnum" />
      </FormField>
    </template>

    <!-- Comparative Balance Sheet option -->
    <template v-else>
      <FormField label="1st month" required>
        <input v-model="params.bsFirstMonth" required type="month" min="1900-01" max="2999-12" placeholder="YYYY-MM" pattern="[0-9]{4}-(0[1-9]|1[0-2])" class="report-input tnum" />
      </FormField>
      <FormField label="2nd month" required>
        <input v-model="params.bsSecondMonth" required type="month" min="1900-01" max="2999-12" placeholder="YYYY-MM" pattern="[0-9]{4}-(0[1-9]|1[0-2])" class="report-input tnum" />
      </FormField>
      <FormField label="Accounts">
        <select v-model="params.bsAccountScope" aria-label="Accounts" class="report-input">
          <option value="all">All</option>
          <option value="without-transactions">Accounts without transactions</option>
          <option value="with-transactions">Accounts with transactions</option>
        </select>
      </FormField>
    </template>
  </div>
</template>

<style scoped>
@reference "../../layers/shared/app/assets/css/main.css";

.report-input {
  @apply block w-full min-w-0 rounded-lg border border-line bg-surface px-3 py-2 text-sm text-ink transition placeholder:text-ink-faint focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/30 disabled:cursor-not-allowed disabled:bg-canvas disabled:opacity-50;
}
.param-label {
  @apply block text-xs font-semibold leading-[18px] text-ink-soft;
}
</style>
