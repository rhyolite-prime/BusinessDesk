<script setup lang="ts">
import { useJournals } from '../useJournals'
import { usePeriodClosing } from '../usePeriodClosing'
import {
  CLOSE_WIZARD_STEPS,
  EXECUTE_STAGES,
  canLeavePrepare,
  canLeaveReview,
  checkCounts,
  formatLedgerAmount,
  formatMoney,
  netResultLabel,
  parseLedgerAmount,
  periodLabel,
  stepIndexForRun,
  wizardProgressPercent,
  type ClosePolicy,
} from '../period-closing'
import type { PeriodCloseRun } from '../period-closing-types'
import { sumLedgerAmounts } from '../money'

const props = defineProps<{ periodId: string; unitIdHint?: string }>()

const api = useJournals()
const closing = usePeriodClosing()
const run = ref<PeriodCloseRun | null>(null)
const unitName = ref('')
const loading = ref(false)
const reviewing = ref(false)
const executing = ref(false)
const executeStage = ref(0)
const initError = ref('')
const actionError = ref('')
const stepIndex = ref(0)
const cutoffConfirmed = ref(false)
const policy = ref<ClosePolicy | null>(null)
const warningsAcknowledged = ref(false)
const reason = ref('')
const finalConfirmed = ref(false)
let executeTimer: ReturnType<typeof setInterval> | null = null

const message = (e: any) =>
  e?.data?.statusMessage ||
  e?.statusMessage ||
  'Request failed. Please retry.'

const counts = computed(() => checkCounts(run.value?.checks))
const hasBlockers = computed(() => counts.value.blocker > 0)
const hasWarnings = computed(() => counts.value.warning > 0)
const checksLoaded = computed(() => !!run.value && counts.value.total > 0)
const completed = computed(() => run.value?.status === 'closed')
const reviewLoaded = computed(
  () => policy.value != null && run.value?.policy === policy.value,
)
const retainedLine = computed(() =>
  (run.value?.closingPreview || []).find(
    (line) => line.kind === 'retained_earnings',
  ),
)
const previewDebitTotal = computed(() => {
  const total = sumLedgerAmounts(
    (run.value?.closingPreview || []).map((line) => line.debit),
  )
  return total === null ? '—' : formatLedgerAmount(total)
})
const previewCreditTotal = computed(() => {
  const total = sumLedgerAmounts(
    (run.value?.closingPreview || []).map((line) => line.credit),
  )
  return total === null ? '—' : formatLedgerAmount(total)
})
const retainedTransfer = computed(() => {
  const line = retainedLine.value
  if (!line) return null
  const credit = parseLedgerAmount(line.credit, true) || BigInt(0)
  const debit = parseLedgerAmount(line.debit, true) || BigInt(0)
  return credit >= debit
    ? { kind: 'profit' as const, amount: formatLedgerAmount(credit - debit) }
    : { kind: 'loss' as const, amount: formatLedgerAmount(debit - credit) }
})
const activity = computed(() => run.value?.trialBalance.periodActivity)
const net = computed(() => netResultLabel(activity.value?.netResult))
const gateFacts = computed(() => ({
  checksLoaded: checksLoaded.value,
  hasBlockers: hasBlockers.value,
  cutoffConfirmed: cutoffConfirmed.value,
  policy: policy.value,
  reviewLoaded: reviewLoaded.value,
  hasWarnings: hasWarnings.value,
  warningsAcknowledged: warningsAcknowledged.value,
}))
const canPrepare = computed(() => canLeavePrepare(gateFacts.value))
const canReview = computed(() => canLeaveReview(gateFacts.value))
const reasonValid = computed(
  () =>
    reason.value.trim().length >= 1 && reason.value.trim().length <= 500,
)
const canExecute = computed(
  () =>
    !!run.value &&
    run.value.status === 'ready' &&
    !hasBlockers.value &&
    cutoffConfirmed.value &&
    (!hasWarnings.value || warningsAcknowledged.value) &&
    reasonValid.value &&
    finalConfirmed.value &&
    !executing.value &&
    !reviewing.value,
)
const progress = computed(() =>
  wizardProgressPercent({
    stepIndex: stepIndex.value,
    checksLoaded: checksLoaded.value,
    hasBlockers: hasBlockers.value,
    cutoffConfirmed: cutoffConfirmed.value,
    policyChosen: policy.value != null,
    reviewLoaded: reviewLoaded.value,
    warningsAcknowledged: warningsAcknowledged.value,
    hasWarnings: hasWarnings.value,
    reasonValid: reasonValid.value,
    finalConfirmed: finalConfirmed.value,
    executing: executing.value,
    completed: completed.value,
  }),
)
const busy = computed(() => loading.value || reviewing.value || executing.value)
const statusTone = (status: string) =>
  status === 'pass' ? 'green' : status === 'blocker' ? 'red' : 'amber'
const statusIcon = (status: string) =>
  status === 'pass'
    ? 'check-circle'
    : status === 'blocker'
      ? 'x-circle'
      : 'exclamation-triangle'

function applyRun(next: PeriodCloseRun) {
  run.value = next
  policy.value = next.policy
  if (next.cutoffConfirmed) cutoffConfirmed.value = true
}

async function load() {
  if (loading.value) return
  loading.value = true
  initError.value = ''
  actionError.value = ''
  try {
    if (props.unitIdHint && props.unitIdHint !== api.unitId.value)
      api.unitId.value = props.unitIdHint
    const started = await closing.start(props.periodId)
    applyRun(started)
    if (started.status === 'closed') {
      stepIndex.value = 2
    } else {
      // Refresh the validation snapshot without changing any chosen policy.
      const refreshed = await closing.review(
        props.periodId,
        started.id,
        started.policy,
      )
      applyRun(refreshed)
      warningsAcknowledged.value = false
      stepIndex.value = stepIndexForRun(refreshed)
    }
    try {
      const units = await api.units()
      const unit = units.find((u) => u.id === api.unitId.value)
      unitName.value = unit ? `${unit.code} · ${unit.name}` : ''
    } catch {
      unitName.value = ''
    }
  } catch (e) {
    initError.value = message(e)
  } finally {
    loading.value = false
  }
}

async function refreshChecks() {
  if (!run.value || reviewing.value || executing.value) return
  reviewing.value = true
  actionError.value = ''
  try {
    const refreshed = await closing.review(
      props.periodId,
      run.value.id,
      run.value.policy,
    )
    applyRun(refreshed)
    warningsAcknowledged.value = false
  } catch (e) {
    actionError.value = message(e)
  } finally {
    reviewing.value = false
  }
}

async function choosePolicy(next: ClosePolicy) {
  if (!run.value || executing.value) return
  policy.value = next
  reviewing.value = true
  actionError.value = ''
  try {
    const reviewed = await closing.review(props.periodId, run.value.id, next)
    applyRun(reviewed)
    warningsAcknowledged.value = false
  } catch (e) {
    actionError.value = message(e)
  } finally {
    reviewing.value = false
  }
}

function nextStep() {
  if (executing.value) return
  if (stepIndex.value === 0 && canPrepare.value) stepIndex.value = 1
  else if (stepIndex.value === 1 && canReview.value) stepIndex.value = 2
}

function previousStep() {
  if (executing.value || stepIndex.value === 0) return
  stepIndex.value--
}

async function cancelRun() {
  if (!run.value || busy.value) return
  actionError.value = ''
  try {
    await closing.cancel(props.periodId, run.value.id)
    await navigateTo('/ledger/accounting-periods')
  } catch (e) {
    actionError.value = message(e)
  }
}

async function executeClose() {
  if (!run.value || !canExecute.value) return
  executing.value = true
  executeStage.value = 0
  actionError.value = ''
  executeTimer = setInterval(() => {
    if (executeStage.value < EXECUTE_STAGES.length - 1) executeStage.value++
  }, 1100)
  try {
    const closed = await closing.execute(props.periodId, run.value.id, {
      periodVersion: run.value.periodVersion,
      reason: reason.value.trim(),
      cutoffConfirmed: cutoffConfirmed.value,
      warningsAcknowledged: !hasWarnings.value || warningsAcknowledged.value,
    })
    applyRun(closed)
  } catch (e) {
    actionError.value = message(e)
  } finally {
    if (executeTimer) clearInterval(executeTimer)
    executeTimer = null
    executing.value = false
  }
}

onMounted(() => {
  void load()
})
onUnmounted(() => {
  if (executeTimer) clearInterval(executeTimer)
})
</script>

<template>
  <div class="min-w-0 space-y-6">
    <PageHeader
      title="Close accounting period"
      icon="shield-check"
      :subtitle="
        run
          ? `${periodLabel(run.period)} (${run.beginDate} to ${run.endDate})`
          : 'Guided period close'
      "
    >
      <BaseButton
        to="/ledger/accounting-periods"
        variant="secondary"
        :disabled="executing"
      >
        Accounting periods
      </BaseButton>
    </PageHeader>

    <!-- Progress header: stepper + percentage bar -->
    <BaseCard pad>
      <ol
        class="flex flex-wrap gap-x-6 gap-y-3"
        aria-label="Period closing steps"
      >
        <li
          v-for="(step, index) in CLOSE_WIZARD_STEPS"
          :key="step.key"
          class="flex min-w-0 items-start gap-2.5"
          :aria-current="index === stepIndex ? 'step' : undefined"
        >
          <span
            class="mt-0.5 flex h-7 w-7 shrink-0 items-center justify-center rounded-full text-xs font-bold"
            :class="
              completed || index < stepIndex
                ? 'bg-emerald-600 text-white'
                : index === stepIndex
                  ? 'bg-primary text-on-primary'
                  : 'bg-canvas text-ink-faint ring-1 ring-line'
            "
          >
            <AppIcon
              v-if="completed || index < stepIndex"
              name="check"
              :size="14"
            />
            <template v-else>{{ index + 1 }}</template>
          </span>
          <span class="min-w-0">
            <span
              class="block text-sm font-semibold"
              :class="index === stepIndex ? 'text-ink' : 'text-ink-soft'"
            >
              {{ step.title }}
            </span>
            <span class="block text-xs text-ink-faint">{{ step.subtitle }}</span>
          </span>
        </li>
      </ol>
      <div class="mt-5">
        <div class="flex items-center justify-between gap-3 text-xs">
          <span class="font-medium text-ink-soft">
            {{
              completed
                ? 'Period closed'
                : `Step ${stepIndex + 1} of 3: ${CLOSE_WIZARD_STEPS[stepIndex].title}`
            }}
          </span>
          <span class="font-bold text-ink tnum">{{ progress }}%</span>
        </div>
        <div
          role="progressbar"
          :aria-valuenow="progress"
          aria-valuemin="0"
          aria-valuemax="100"
          aria-label="Period closing progress"
          class="mt-2 h-2.5 overflow-hidden rounded-full bg-canvas ring-1 ring-line"
        >
          <div
            class="h-full rounded-full bg-primary transition-all duration-500"
            :style="{ width: `${progress}%` }"
          />
        </div>
      </div>
      <p v-if="run" class="mt-4 flex flex-wrap items-center gap-2 text-xs text-ink-soft">
        <Badge tone="blue" size="sm" dot>
          Period {{ run.period }} · {{ run.beginDate }} — {{ run.endDate }}
        </Badge>
        <Badge
          :tone="run.periodStatus === 'open' ? 'green' : 'amber'"
          size="sm"
          dot
        >
          {{ run.periodStatus }}
        </Badge>
        <span v-if="unitName" class="text-ink-faint">{{ unitName }}</span>
        <span class="text-ink-faint">
          Run started {{ new Date(run.startedAt).toLocaleString() }}
          <template v-if="run.startedByName">by {{ run.startedByName }}</template>
        </span>
      </p>
    </BaseCard>

    <p
      v-if="loading"
      role="status"
      class="flex items-center gap-2 text-sm text-ink-faint"
    >
      <AppIcon
        name="arrow-path"
        :size="16"
        class="animate-spin motion-reduce:animate-none"
      />
      Starting the closing run and running pre-close checks behind the scenes…
    </p>
    <div
      v-else-if="initError"
      role="alert"
      class="close-alert border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300"
    >
      <AppIcon name="exclamation-triangle" :size="18" />
      <span class="min-w-0 flex-1">{{ initError }}</span>
      <BaseButton variant="secondary" size="sm" @click="load">Retry</BaseButton>
    </div>
    <p
      v-if="actionError"
      role="alert"
      class="close-alert border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300"
    >
      <AppIcon name="exclamation-triangle" :size="18" /> {{ actionError }}
    </p>

    <template v-if="run">
      <!-- Step 1: Prepare & validate -->
      <BaseCard
        v-if="stepIndex === 0 && !completed"
        title="Step 1 · Prepare & validate"
        icon="shield-check"
        subtitle="The system checks cut-off, posting completion, reconciliations and the trial balance for you (Procedures §§2–7)."
      >
        <div
          v-if="checksLoaded && hasBlockers"
          role="alert"
          class="close-alert mb-4 border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300"
        >
          <AppIcon name="exclamation-triangle" :size="18" />
          <span>
            {{ counts.blocker }} blocker(s) must be resolved before this
            period can close. Fix them, then re-run the checks.
          </span>
        </div>
        <div
          v-else-if="checksLoaded && hasWarnings"
          role="status"
          class="close-alert mb-4 border-amber-200 bg-amber-50 text-amber-800 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-300"
        >
          <AppIcon name="information-circle" :size="18" />
          <span>
            No blockers. {{ counts.warning }} warning(s) need acknowledgement
            as documented exceptions in Step 2.
          </span>
        </div>
        <div
          v-if="reviewing"
          role="status"
          class="mb-4 flex items-center gap-2 text-sm text-ink-faint"
        >
          <AppIcon
            name="arrow-path"
            :size="16"
            class="animate-spin motion-reduce:animate-none"
          />
          Re-running checks…
        </div>

        <ul class="divide-y divide-line/60">
          <li
            v-for="check in run.checks"
            :key="check.key"
            class="flex items-start gap-3 py-3"
          >
            <AppIcon
              :name="statusIcon(check.status)"
              :size="19"
              class="mt-0.5 shrink-0"
              :class="
                check.status === 'pass'
                  ? 'text-emerald-600'
                  : check.status === 'blocker'
                    ? 'text-rose-600'
                    : 'text-amber-600'
              "
            />
            <div class="min-w-0 flex-1">
              <p class="text-sm font-semibold text-ink">{{ check.label }}</p>
              <p class="mt-0.5 text-xs leading-relaxed text-ink-soft">
                {{ check.detail }}
              </p>
            </div>
            <div class="flex shrink-0 flex-col items-end gap-1">
              <Badge :tone="statusTone(check.status)" size="sm">{{
                check.status
              }}</Badge>
              <span
                v-if="check.count != null"
                class="text-[11px] text-ink-faint tnum"
              >
                {{ check.count }} item(s)
              </span>
            </div>
          </li>
        </ul>
        <EmptyState
          v-if="!checksLoaded && !reviewing"
          icon="shield-check"
          title="No checks yet"
          message="Re-run the checks to validate this period."
        />

        <label
          class="mt-5 flex cursor-pointer items-start gap-3 rounded-xl border border-line bg-canvas/50 p-4"
        >
          <input
            v-model="cutoffConfirmed"
            type="checkbox"
            :disabled="busy"
            class="mt-0.5 h-4 w-4 shrink-0 accent-primary"
          />
          <span>
            <span class="block text-sm font-semibold text-ink">
              Transaction cut-off is complete
            </span>
            <span class="mt-1 block text-xs leading-relaxed text-ink-soft">
              I confirm all transactions belonging to
              {{ run.beginDate }} to {{ run.endDate }} have been captured from
              every source module (sales, purchases, cash/bank, inventory,
              payroll, fixed assets and others), assigned by accounting date
              rather than entry date, and that late items will follow the
              controlled late-adjustment process (Procedures §2, checklist
              item 2).
            </span>
          </span>
        </label>

        <div
          class="mt-5 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4"
        >
          <div class="flex flex-wrap gap-2">
            <BaseButton
              variant="secondary"
              icon="arrow-path"
              :loading="reviewing"
              :disabled="busy"
              @click="refreshChecks"
            >
              Re-run checks
            </BaseButton>
            <BaseButton
              v-if="hasBlockers"
              variant="secondary"
              icon="book-open"
              to="/ledger/journals"
              :disabled="busy"
            >
              Open journal history
            </BaseButton>
          </div>
          <BaseButton
            icon="arrow-right"
            :disabled="!canPrepare || busy"
            @click="nextStep"
          >
            Continue to review
          </BaseButton>
        </div>
      </BaseCard>

      <!-- Step 2: Review & closing entries -->
      <BaseCard
        v-else-if="stepIndex === 1 && !completed"
        title="Step 2 · Review & closing entries"
        icon="scale"
        subtitle="Review the adjusted trial balance and choose how nominal accounts close (Procedures §§7–8)."
      >
        <div
          v-if="hasBlockers"
          role="alert"
          class="close-alert mb-4 border-rose-200 bg-rose-50 text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300"
        >
          <AppIcon name="exclamation-triangle" :size="18" />
          <span>
            The latest checks report blockers, so this close cannot continue
            until they are resolved.
          </span>
          <BaseButton
            variant="secondary"
            size="sm"
            icon="arrow-path"
            :loading="reviewing"
            :disabled="busy"
            @click="refreshChecks"
          >
            Re-run checks
          </BaseButton>
        </div>

        <h3 class="text-sm font-semibold text-ink">
          Adjusted trial balance through {{ run.endDate }}
        </h3>
        <div class="mt-3 overflow-x-auto">
          <table class="w-full min-w-[520px] text-left text-sm">
            <thead
              class="border-b border-line text-[11px] font-semibold uppercase tracking-wide text-ink-faint"
            >
              <tr>
                <th scope="col" class="py-2 pr-4">Account type</th>
                <th scope="col" class="py-2 pr-4 text-right">Debit</th>
                <th scope="col" class="py-2 text-right">Credit</th>
              </tr>
            </thead>
            <tbody class="divide-y divide-line/60">
              <tr v-for="row in run.trialBalance.byType" :key="row.type">
                <td class="py-2.5 pr-4 text-ink-soft">{{ row.label }}</td>
                <td class="py-2.5 pr-4 text-right text-ink tnum">
                  {{ formatMoney(row.debit) }}
                </td>
                <td class="py-2.5 text-right text-ink tnum">
                  {{ formatMoney(row.credit) }}
                </td>
              </tr>
            </tbody>
            <tfoot>
              <tr class="border-t border-line font-semibold">
                <td class="py-2.5 pr-4 text-ink">Total</td>
                <td class="py-2.5 pr-4 text-right text-ink tnum">
                  {{ formatMoney(run.trialBalance.totalDebit) }}
                </td>
                <td class="py-2.5 text-right text-ink tnum">
                  {{ formatMoney(run.trialBalance.totalCredit) }}
                </td>
              </tr>
            </tfoot>
          </table>
        </div>
        <p class="mt-2 flex items-center gap-2 text-xs">
          <Badge
            :tone="run.trialBalance.balanced ? 'green' : 'red'"
            size="sm"
            dot
          >
            {{
              run.trialBalance.balanced
                ? 'Balanced — debits equal credits'
                : `Out of balance by ${formatMoney(run.trialBalance.difference)}`
            }}
          </Badge>
          <span class="text-ink-faint">
            A balanced trial balance is necessary but not sufficient; the
            Step 1 checks cover the analytical review.
          </span>
        </p>

        <div
          v-if="activity"
          class="mt-5 grid gap-3 sm:grid-cols-3"
          aria-label="Period activity"
        >
          <div class="rounded-xl border border-line bg-canvas/50 p-4">
            <p class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
              Revenue in period
            </p>
            <p class="mt-1 text-lg font-bold text-emerald-700 tnum">
              {{ formatMoney(activity.revenueNetCredit) }}
            </p>
          </div>
          <div class="rounded-xl border border-line bg-canvas/50 p-4">
            <p class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
              Expenses in period
            </p>
            <p class="mt-1 text-lg font-bold text-rose-700 tnum">
              {{ formatMoney(activity.expenseNetDebit) }}
            </p>
          </div>
          <div class="rounded-xl border border-line bg-canvas/50 p-4">
            <p class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
              Net result in period
            </p>
            <p
              class="mt-1 text-lg font-bold tnum"
              :class="
                net.kind === 'profit'
                  ? 'text-emerald-700'
                  : net.kind === 'loss'
                    ? 'text-rose-700'
                    : 'text-ink'
              "
            >
              {{ net.amount }}
              <span
                v-if="net.kind !== 'zero'"
                class="text-xs font-semibold uppercase"
              >
                {{ net.kind }}
              </span>
            </p>
            <p class="mt-1 text-[11px] text-ink-faint">
              {{ activity.postedBatchCount }} posted journal(s) ·
              {{ activity.postedLineCount }} line(s)
            </p>
          </div>
        </div>

        <h3 class="mt-7 text-sm font-semibold text-ink">
          Nominal-account closing policy
        </h3>
        <p class="mt-1 text-xs text-ink-soft">
          The timing of revenue/expense closing depends on your accounting
          policy (Procedures §8.2). Balance-sheet accounts are never closed
          to zero; they carry forward either way.
        </p>
        <div class="mt-3 grid gap-3 md:grid-cols-2" role="radiogroup" aria-label="Closing policy">
          <label
            class="cursor-pointer rounded-xl border p-4 transition"
            :class="
              policy === 'retain'
                ? 'border-primary bg-primary-soft/50 ring-1 ring-primary/40'
                : 'border-line hover:border-primary/50'
            "
          >
            <span class="flex items-start gap-3">
              <input
                v-model="policy"
                type="radio"
                value="retain"
                :disabled="busy"
                class="mt-0.5 h-4 w-4 accent-primary"
                @change="choosePolicy('retain')"
              />
              <span>
                <span class="block text-sm font-semibold text-ink">
                  Retain year-to-date balances
                </span>
                <span class="mt-1 block text-xs leading-relaxed text-ink-soft">
                  Routine monthly/periodic close. No closing journal is
                  posted; revenue and expense balances stay year-to-date for
                  reporting.
                </span>
              </span>
            </span>
          </label>
          <label
            class="cursor-pointer rounded-xl border p-4 transition"
            :class="
              policy === 'transfer'
                ? 'border-primary bg-primary-soft/50 ring-1 ring-primary/40'
                : 'border-line hover:border-primary/50'
            "
          >
            <span class="flex items-start gap-3">
              <input
                v-model="policy"
                type="radio"
                value="transfer"
                :disabled="busy"
                class="mt-0.5 h-4 w-4 accent-primary"
                @change="choosePolicy('transfer')"
              />
              <span>
                <span class="block text-sm font-semibold text-ink">
                  Transfer to retained earnings
                </span>
                <span class="mt-1 block text-xs leading-relaxed text-ink-soft">
                  Formal year-end close. A balanced closing journal zeroes
                  every revenue/expense balance into the configured retained
                  earnings account.
                </span>
              </span>
            </span>
          </label>
        </div>
        <p
          v-if="reviewing"
          role="status"
          class="mt-3 flex items-center gap-2 text-xs text-ink-faint"
        >
          <AppIcon
            name="arrow-path"
            :size="14"
            class="animate-spin motion-reduce:animate-none"
          />
          Re-running checks and previewing the closing entries…
        </p>

        <div
          v-if="policy === 'transfer' && reviewLoaded"
          class="mt-5"
        >
          <h4 class="text-sm font-semibold text-ink">
            Closing journal preview
            <span class="font-normal text-ink-faint">
              (posted dated {{ run.endDate }} when you close)
            </span>
          </h4>
          <div
            v-if="run.closingPreview.length"
            class="mt-3 overflow-x-auto"
          >
            <table class="w-full min-w-[620px] text-left text-sm">
              <thead
                class="border-b border-line text-[11px] font-semibold uppercase tracking-wide text-ink-faint"
              >
                <tr>
                  <th scope="col" class="py-2 pr-4">Account</th>
                  <th scope="col" class="py-2 pr-4">Cost centre</th>
                  <th scope="col" class="py-2 pr-4 text-right">Debit</th>
                  <th scope="col" class="py-2 text-right">Credit</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-line/60">
                <tr
                  v-for="(line, index) in run.closingPreview"
                  :key="`${line.accountId}-${line.costCenterId || 'none'}-${index}`"
                  :class="
                    line.kind === 'retained_earnings'
                      ? 'bg-primary-soft/40 font-semibold'
                      : ''
                  "
                >
                  <td class="py-2.5 pr-4">
                    <span class="font-medium text-ink tnum">{{
                      line.accountNumber
                    }}</span>
                    <span class="text-ink-soft"> · {{ line.accountName }}</span>
                    <span
                      v-if="line.kind === 'retained_earnings'"
                      class="ml-2 text-[11px] font-semibold uppercase tracking-wide text-primary"
                    >
                      Retained earnings
                    </span>
                  </td>
                  <td class="py-2.5 pr-4 text-xs text-ink-soft">
                    {{ line.costCenterName || '—' }}
                  </td>
                  <td class="py-2.5 pr-4 text-right text-ink tnum">
                    {{ line.debit === '0' ? '—' : formatMoney(line.debit) }}
                  </td>
                  <td class="py-2.5 text-right text-ink tnum">
                    {{ line.credit === '0' ? '—' : formatMoney(line.credit) }}
                  </td>
                </tr>
              </tbody>
              <tfoot>
                <tr class="border-t border-line font-semibold">
                  <td class="py-2.5 pr-4 text-ink" colspan="2">Total</td>
                  <td class="py-2.5 pr-4 text-right text-ink tnum">
                    {{ formatMoney(previewDebitTotal) }}
                  </td>
                  <td class="py-2.5 text-right text-ink tnum">
                    {{ formatMoney(previewCreditTotal) }}
                  </td>
                </tr>
              </tfoot>
            </table>
          </div>
          <p
            v-else
            class="mt-3 rounded-lg border border-line bg-canvas/50 p-3 text-xs text-ink-soft"
          >
            No nominal balances remain to transfer, so no closing journal
            will be posted.
          </p>
          <p
            v-if="retainedTransfer"
            class="mt-3 text-sm text-ink-soft"
          >
            Net
            <strong
              :class="
                retainedTransfer.kind === 'profit'
                  ? 'text-emerald-700'
                  : 'text-rose-700'
              "
            >
              {{ retainedTransfer.kind }}
            </strong>
            of
            <strong class="text-ink tnum">{{
              formatMoney(retainedTransfer.amount)
            }}</strong>
            transfers to retained earnings
            <template v-if="retainedLine">
              ({{ retainedLine.accountNumber }} · {{ retainedLine.accountName }})
            </template>
            .
          </p>
        </div>
        <div
          v-else-if="policy === 'retain' && reviewLoaded"
          class="mt-5 rounded-lg border border-line bg-canvas/50 p-3 text-xs text-ink-soft"
        >
          No closing journal will be posted. Revenue and expense balances
          remain year-to-date and carry into the next period.
        </div>

        <label
          v-if="hasWarnings"
          class="mt-6 flex cursor-pointer items-start gap-3 rounded-xl border border-amber-200 bg-amber-50 p-4 dark:border-amber-900 dark:bg-amber-950/30"
        >
          <input
            v-model="warningsAcknowledged"
            type="checkbox"
            :disabled="busy"
            class="mt-0.5 h-4 w-4 shrink-0 accent-amber-600"
          />
          <span>
            <span class="block text-sm font-semibold text-amber-900 dark:text-amber-200">
              Acknowledge {{ counts.warning }} warning(s) as exceptions
            </span>
            <span class="mt-1 block text-xs leading-relaxed text-amber-800 dark:text-amber-300">
              {{
                run.checks
                  .filter((check) => check.status === 'warning')
                  .map((check) => check.label)
                  .join(' · ')
              }}.
              These stay recorded on the closing run as approved exceptions
              (Procedures §3).
            </span>
          </span>
        </label>

        <div
          class="mt-6 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4"
        >
          <BaseButton
            variant="secondary"
                :disabled="busy"
            @click="previousStep"
          >
            Back to preparation
          </BaseButton>
          <BaseButton
            icon="arrow-right"
            :disabled="!canReview || busy"
            @click="nextStep"
          >
            Continue to approval
          </BaseButton>
        </div>
      </BaseCard>

      <!-- Step 3: Approve & close -->
      <BaseCard
        v-else-if="stepIndex === 2"
        :title="completed ? 'Period closed' : 'Step 3 · Approve & close'"
        icon="shield-check"
        :subtitle="
          completed
            ? 'The period is locked and the close evidence is recorded.'
            : 'One atomic transaction re-validates, posts any closing journal, locks the period and verifies carry-forward.'
        "
      >
        <div v-if="completed" class="space-y-5">
          <div
            role="status"
            class="close-alert border-emerald-200 bg-emerald-50 text-emerald-900 dark:border-emerald-900 dark:bg-emerald-950/30 dark:text-emerald-300"
          >
            <AppIcon name="check-circle" :size="20" />
            <span>
              Period {{ run.period }} ({{ periodLabel(run.period) }}) is
              <strong>{{ run.periodStatus }}</strong>. Routine and automated
              postings dated in this period are now blocked.
            </span>
          </div>
          <dl class="grid gap-3 text-sm sm:grid-cols-2">
            <div class="rounded-xl border border-line bg-canvas/50 p-4">
              <dt class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
                Closed at
              </dt>
              <dd class="mt-1 font-medium text-ink">
                {{
                  run.completedAt
                    ? new Date(run.completedAt).toLocaleString()
                    : '—'
                }}
                <span v-if="run.completedByName" class="text-ink-soft">
                  · {{ run.completedByName }}
                </span>
              </dd>
            </div>
            <div class="rounded-xl border border-line bg-canvas/50 p-4">
              <dt class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
                Closing policy
              </dt>
              <dd class="mt-1 font-medium text-ink">
                {{
                  run.policy === 'transfer'
                    ? 'Nominal accounts transferred to retained earnings'
                    : 'Year-to-date nominal balances retained'
                }}
              </dd>
            </div>
            <div class="rounded-xl border border-line bg-canvas/50 p-4">
              <dt class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
                Closing journal
              </dt>
              <dd class="mt-1 font-medium text-ink tnum">
                {{
                  run.closingJournalBatchNumber ||
                  (run.policy === 'transfer'
                    ? 'Not required — no nominal balances'
                    : 'Not posted (retain policy)')
                }}
              </dd>
            </div>
            <div class="rounded-xl border border-line bg-canvas/50 p-4">
              <dt class="text-[11px] font-semibold uppercase tracking-wide text-ink-faint">
                Carry-forward
              </dt>
              <dd class="mt-1 font-medium text-ink">
                {{
                  run.carryForwardVerified
                    ? 'Verified — next period opens from these balances'
                    : 'Not verified'
                }}
                <span v-if="run.nextPeriod" class="block text-xs text-ink-soft">
                  Next period {{ run.nextPeriod }} is
                  {{ run.nextPeriodStatus }}.
                </span>
                <span v-else class="block text-xs text-ink-soft">
                  No next period configured yet; create it in Accounting
                  Periods.
                </span>
              </dd>
            </div>
          </dl>
          <p v-if="run.reason" class="text-xs text-ink-soft">
            Close reason recorded: “{{ run.reason }}”
          </p>
          <div class="flex flex-wrap gap-2 border-t border-line pt-4">
            <BaseButton to="/ledger/accounting-periods" icon="calendar-days">
              Back to accounting periods
            </BaseButton>
            <BaseButton
              variant="secondary"
              icon="book-open"
              to="/ledger/journals"
            >
              View journals
            </BaseButton>
          </div>
        </div>

        <form v-else @submit.prevent="executeClose">
          <div class="grid gap-5 lg:grid-cols-[minmax(0,1fr)_minmax(0,1fr)]">
            <div>
              <h3 class="text-sm font-semibold text-ink">
                What happens behind the scenes
              </h3>
              <ul class="mt-3 space-y-2.5 text-sm text-ink-soft">
                <li
                  v-for="(stage, index) in EXECUTE_STAGES"
                  :key="stage"
                  class="flex items-start gap-2.5"
                >
                  <AppIcon
                    v-if="executing && index < executeStage"
                    name="check-circle"
                    :size="17"
                    class="mt-0.5 shrink-0 text-emerald-600"
                  />
                  <AppIcon
                    v-else-if="executing && index === executeStage"
                    name="arrow-path"
                    :size="17"
                    class="mt-0.5 shrink-0 animate-spin text-primary motion-reduce:animate-none"
                  />
                  <AppIcon
                    v-else
                    name="clock"
                    :size="17"
                    class="mt-0.5 shrink-0 text-ink-faint"
                  />
                  <span>{{ stage }}</span>
                </li>
              </ul>
              <p class="mt-3 text-xs leading-relaxed text-ink-faint">
                If any validation fails, nothing is posted and the period
                stays open. Reopening later requires a reason and leaves a
                full audit trail.
              </p>
            </div>

            <div>
              <h3 class="text-sm font-semibold text-ink">Close summary</h3>
              <dl class="mt-3 space-y-2 text-sm">
                <div class="flex items-start justify-between gap-4">
                  <dt class="text-ink-soft">Period</dt>
                  <dd class="text-right font-medium text-ink tnum">
                    {{ run.period }} · {{ run.beginDate }} — {{ run.endDate }}
                  </dd>
                </div>
                <div class="flex items-start justify-between gap-4">
                  <dt class="text-ink-soft">Policy</dt>
                  <dd class="text-right font-medium text-ink">
                    {{
                      run.policy === 'transfer'
                        ? 'Transfer to retained earnings'
                        : 'Retain year-to-date balances'
                    }}
                  </dd>
                </div>
                <div
                  v-if="run.policy === 'transfer'"
                  class="flex items-start justify-between gap-4"
                >
                  <dt class="text-ink-soft">Closing journal</dt>
                  <dd class="text-right font-medium text-ink">
                    {{
                      run.closingPreview.length
                        ? `${run.closingPreview.length} line(s), dated ${run.endDate}`
                        : 'Not required — balances already zero'
                    }}
                  </dd>
                </div>
                <div class="flex items-start justify-between gap-4">
                  <dt class="text-ink-soft">Warnings accepted</dt>
                  <dd class="text-right font-medium text-ink tnum">
                    {{ counts.warning }}
                  </dd>
                </div>
                <div class="flex items-start justify-between gap-4">
                  <dt class="text-ink-soft">Trial balance</dt>
                  <dd class="text-right font-medium text-ink">
                    {{
                      run.trialBalance.balanced ? 'Balanced' : 'Not balanced'
                    }}
                  </dd>
                </div>
              </dl>

              <FormField label="Close reason" class="mt-5">
                <textarea
                  v-model="reason"
                  required
                  maxlength="500"
                  :disabled="executing"
                  rows="3"
                  placeholder="Why is this period being closed now? Recorded permanently in the audit trail…"
                  class="close-input min-h-24 resize-y"
                />
              </FormField>
              <p class="mt-1 text-right text-[11px] text-ink-faint tnum">
                {{ reason.trim().length }}/500
              </p>
            </div>
          </div>

          <div class="mt-5 space-y-2.5">
            <label class="flex cursor-pointer items-start gap-3 text-sm text-ink-soft">
              <input
                v-model="cutoffConfirmed"
                type="checkbox"
                :disabled="executing"
                class="mt-0.5 h-4 w-4 shrink-0 accent-primary"
              />
              <span>
                Transaction cut-off is complete for this period (confirmed in
                Step 1).
              </span>
            </label>
            <label
              v-if="hasWarnings"
              class="flex cursor-pointer items-start gap-3 text-sm text-ink-soft"
            >
              <input
                v-model="warningsAcknowledged"
                type="checkbox"
                :disabled="executing"
                class="mt-0.5 h-4 w-4 shrink-0 accent-amber-600"
              />
              <span>
                I acknowledge the {{ counts.warning }} warning(s) as
                documented exceptions on this closing run.
              </span>
            </label>
            <label class="flex cursor-pointer items-start gap-3 text-sm text-ink-soft">
              <input
                v-model="finalConfirmed"
                type="checkbox"
                :disabled="executing"
                class="mt-0.5 h-4 w-4 shrink-0 accent-primary"
              />
              <span>
                I understand closing locks period {{ run.period }} against
                further routine postings, and that the close is recorded with
                the preparer, timestamp, checklist results and reason
                (Procedures §9).
              </span>
            </label>
          </div>

          <div
            class="mt-6 flex flex-wrap items-center justify-between gap-3 border-t border-line pt-4"
          >
            <BaseButton
              variant="secondary"
                    :disabled="executing"
              @click="previousStep"
            >
              Back to review
            </BaseButton>
            <BaseButton
              type="submit"
              variant="danger"
              icon="shield-check"
              :loading="executing"
              :disabled="!canExecute"
            >
              {{ executing ? 'Closing period…' : `Close period ${run.period}` }}
            </BaseButton>
          </div>
        </form>
      </BaseCard>

      <div
        v-if="!completed && run.status !== 'cancelled'"
        class="flex flex-wrap items-center justify-between gap-3 text-xs text-ink-faint"
      >
        <p>
          This closing run stays resumable until you close or cancel it.
          Leaving now keeps your place.
        </p>
        <button
          type="button"
          class="font-medium text-rose-700 transition hover:text-rose-800 disabled:opacity-50"
          :disabled="busy"
          @click="cancelRun"
        >
          Cancel this closing run
        </button>
      </div>
    </template>
  </div>
</template>

<style scoped>
@reference "../../../../layers/shared/app/assets/css/main.css";

.close-input {
  @apply block w-full min-w-0 rounded-lg border border-line bg-surface px-3 py-2 text-sm text-ink transition placeholder:text-ink-faint focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/30 disabled:cursor-not-allowed disabled:bg-canvas disabled:opacity-50;
}
.close-alert {
  @apply flex items-start gap-2 rounded-lg border p-3 text-sm;
}
</style>
