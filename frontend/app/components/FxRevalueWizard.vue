<script setup lang="ts">
import { journalRateDisplay } from '../features/ledger/journal-rate-display'
import type { FxRevalueWizardState } from '../features/reports/fx-revaluation'

/**
 * Post-render form wizard for the Standard Trial Balance revaluation:
 *   1. FX account — first-timers name the on-the-fly created account;
 *      everyone else confirms their existing FX gain/loss account.
 *   2. Review entry — the proposed journal (per foreign account gains/
 *      losses plus the balancing Other Income line) before anything is saved.
 *   3. Commit — save the computed FX gain/loss as a journal transaction.
 */
const props = defineProps<{
  open: boolean
  state: FxRevalueWizardState | null
  saveName: (name: string) => Promise<string | null>
  commit: () => Promise<{ batchNumber?: string } | string>
}>()
const emit = defineEmits<{ close: [] }>()

const stepLabels = ['FX account', 'Review entry', 'Commit']
const step = ref(1)
const nameDraft = ref('')
const busy = ref(false)
const error = ref('')
const committed = ref<{ batchNumber?: string } | null>(null)

watch(
  () => props.open,
  (open) => {
    if (!open) return
    step.value = 1
    busy.value = false
    error.value = ''
    committed.value = null
    nameDraft.value = props.state?.account.name || ''
  },
)

const money = (value: string) =>
  Number(value || 0).toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 6 })
const signedTotal = computed(() => Number(props.state?.total || 0))
const netLabel = computed(() =>
  signedTotal.value > 0
    ? `Net unrealized gain ${money(props.state!.total)}`
    : signedTotal.value < 0
      ? `Net unrealized loss ${money(props.state!.total)}`
      : 'No net unrealized gain or loss',
)
const totals = computed(() => {
  let debit = 0
  let credit = 0
  for (const line of props.state?.proposal.lines || []) {
    debit += Number(line.debit || 0)
    credit += Number(line.credit || 0)
  }
  return { debit: money(String(debit)), credit: money(String(credit)) }
})

async function next() {
  error.value = ''
  if (step.value === 1 && props.state?.firstTimer) {
    const name = nameDraft.value.trim()
    if (!name) {
      error.value = 'Enter a name for the FX gain/loss account.'
      return
    }
    if (name !== props.state.account.name) {
      busy.value = true
      const problem = await props.saveName(name)
      busy.value = false
      if (problem) {
        error.value = problem
        return
      }
    }
  }
  step.value = Math.min(3, step.value + 1)
}

function back() {
  error.value = ''
  if (step.value > 1) step.value--
}

async function commit() {
  error.value = ''
  busy.value = true
  try {
    const result = await props.commit()
    if (typeof result === 'string') {
      error.value = result
      return
    }
    committed.value = result
  } finally {
    busy.value = false
  }
}
</script>

<template>
  <ModalShell
    :open="open"
    title="Record FX gains and losses"
    :subtitle="state ? `Revaluation for ${state.periodLabel}` : undefined"
    width="max-w-2xl"
    @close="emit('close')"
  >
    <template v-if="state">
      <ol class="flex flex-wrap gap-2 text-xs font-semibold" aria-label="Wizard steps">
        <li
          v-for="label in stepLabels"
          :key="label"
          class="flex items-center gap-1.5 rounded-full px-3 py-1.5"
          :class="label === stepLabels[step - 1] ? 'bg-brand-700 text-white' : 'bg-slate-100 text-slate-500 dark:bg-slate-800'"
        >
          <span v-if="label === stepLabels[step - 1]" aria-hidden="true">•</span>
          {{ label }}
        </li>
      </ol>

      <!-- Step 1: FX gain/loss account -->
      <section v-if="step === 1" class="mt-4">
        <div
          v-if="state.firstTimer"
          class="rounded-lg border border-amber-300 bg-amber-50 p-4 text-sm text-amber-900 dark:border-amber-700 dark:bg-amber-950 dark:text-amber-100"
          role="status"
        >
          <p class="font-semibold">Set up your FX gain/loss account</p>
          <p class="mt-1">
            This is your first revaluation, so account
            <strong>{{ state.account.number }}</strong> was created under
            <strong>Other Income</strong> to hold unrealized FX gains and losses
            from now on. Name it as you wish.
          </p>
        </div>
        <div
          v-else
          class="rounded-lg border border-line bg-canvas/50 p-4 text-sm text-ink"
          role="status"
        >
          <p class="font-semibold">FX gain/loss account found</p>
          <p class="mt-1">
            The computed FX gain or loss will be saved to
            <strong>{{ state.account.number }} · {{ state.account.name }}</strong>.
          </p>
        </div>
        <label v-if="state.firstTimer" class="mt-4 block text-xs font-semibold text-ink-soft">
          Account name
          <input
            v-model="nameDraft"
            maxlength="200"
            class="wizard-input mt-1.5"
            placeholder="Unrealized Foreign Exchange Gains"
            @keyup.enter="next"
          />
        </label>
      </section>

      <!-- Step 2: proposed journal entry -->
      <section v-else-if="step === 2" class="mt-4">
        <p class="text-xs text-ink-faint">
          Proposed journal entry — one line per foreign account for its gain/loss,
          plus the balancing <strong>Other Income</strong> line. Review before saving.
        </p>
        <div class="mt-3 overflow-x-auto">
          <table class="w-full border-collapse text-sm" aria-label="Proposed journal entry">
            <thead>
              <tr class="border-b border-line text-left text-xs font-semibold text-ink-soft">
                <th class="py-2 pr-3">Account</th>
                <th class="py-2 pr-3">Currency</th>
                <th class="py-2 pr-3">Rate</th>
                <th class="py-2 pr-3 text-right">Debit</th>
                <th class="py-2 text-right">Credit</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="(line, index) in state.proposal.lines" :key="index" class="border-b border-line/60">
                <td class="py-2 pr-3 text-ink">{{ line.accountLabel }}</td>
                <td class="py-2 pr-3">{{ line.currencyCode }}</td>
                <td class="py-2 pr-3 tnum">{{ journalRateDisplay(line.exchangeRate) }}</td>
                <td class="py-2 pr-3 text-right tnum">{{ Number(line.debit) ? money(line.debit) : '—' }}</td>
                <td class="py-2 text-right tnum">{{ Number(line.credit) ? money(line.credit) : '—' }}</td>
              </tr>
            </tbody>
            <tfoot>
              <tr class="border-t border-line text-xs font-semibold text-ink">
                <td colspan="3" class="py-2 pr-3">TOTAL ({{ state.baseCode }})</td>
                <td class="py-2 pr-3 text-right tnum">{{ totals.debit }}</td>
                <td class="py-2 text-right tnum">{{ totals.credit }}</td>
              </tr>
            </tfoot>
          </table>
        </div>
        <p class="mt-3 rounded-lg border border-line bg-canvas/50 px-3 py-2 text-sm font-medium text-ink">
          {{ netLabel }}
        </p>
      </section>

      <!-- Step 3: commit -->
      <section v-else class="mt-4">
        <div v-if="committed" class="rounded-lg border border-emerald-300 bg-emerald-50 p-4 text-sm text-emerald-900 dark:border-emerald-700 dark:bg-emerald-950 dark:text-emerald-100" role="status">
          <p class="font-semibold">Journal entry saved</p>
          <p class="mt-1">
            The FX gain/loss transaction
            <strong v-if="committed.batchNumber">{{ committed.batchNumber }}</strong>
            is now in your journals as a draft. Review and post it when ready.
          </p>
        </div>
        <p v-else class="text-sm text-ink">
          Save the computed FX gain/loss to
          <strong>{{ state.account.number }} · {{ state.account.name }}</strong>
          as a journal transaction dated {{ state.periodLabel }}. Nothing has been
          posted yet — the entry is saved as a draft for your review.
        </p>
        <p v-if="error" role="alert" class="mt-3 text-sm text-rose-600">{{ error }}</p>
      </section>
      <p v-if="error && step !== 3" role="alert" class="mt-3 text-sm text-rose-600">{{ error }}</p>
    </template>

    <template #footer>
      <BaseButton v-if="committed" type="button" @click="emit('close')">Done</BaseButton>
      <template v-else>
        <BaseButton type="button" variant="secondary" :disabled="busy" @click="step > 1 ? back() : emit('close')">
          {{ step > 1 ? 'Back' : 'Cancel' }}
        </BaseButton>
        <BaseButton v-if="step < 3" type="button" :loading="busy" :disabled="busy" @click="next">
          Continue
        </BaseButton>
        <BaseButton v-else type="button" icon="document-text" :loading="busy" :disabled="busy" @click="commit">
          Save journal entry
        </BaseButton>
      </template>
    </template>
  </ModalShell>
</template>

<style scoped>
@reference "../../layers/shared/app/assets/css/main.css";

.wizard-input {
  @apply block w-full min-w-0 rounded-lg border border-line bg-surface px-3 py-2 text-sm text-ink transition placeholder:text-ink-faint focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/30 disabled:cursor-not-allowed disabled:bg-canvas disabled:opacity-50;
}
</style>
