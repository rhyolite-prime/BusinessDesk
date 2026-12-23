<script setup lang="ts">
import { journalRateDisplay } from '../features/ledger/journal-rate-display'
import { parseLedgerRate } from '../features/ledger/money'

/**
 * Small revalue modal for the Standard Trial Balance: one row per distinct
 * foreign currency found on multi-currency journal lines inside the report
 * scope, in a Currency | Current Rate | New Rate table. New rates default
 * to the current rates, so running with untouched values cannot break the
 * report (nothing is restated away from what the journal recorded).
 */
const props = withDefaults(
  defineProps<{
    open: boolean
    currencies: { code: string; currentRate: string }[]
    loading?: boolean
  }>(),
  { loading: false },
)
const emit = defineEmits<{ run: [rates: Record<string, string>]; close: [] }>()

const draft = reactive<Record<string, string>>({})
const error = ref('')

function seed() {
  error.value = ''
  for (const key of Object.keys(draft)) delete draft[key]
  // Present both columns at the ledger's 4-decimal rate precision.
  for (const currency of props.currencies) draft[currency.code] = journalRateDisplay(currency.currentRate)
}
watch(
  () => props.open,
  (open) => {
    if (open) seed()
  },
)

/** Reformat a valid edited rate to 4 decimals on blur (invalid text is left alone for the run check). */
function reformat(code: string) {
  const value = (draft[code] ?? '').trim()
  if (value && parseLedgerRate(value) !== null) draft[code] = journalRateDisplay(value)
}

function run() {
  const rates: Record<string, string> = {}
  for (const currency of props.currencies) {
    // Normalize first so what runs is exactly the 4-decimal value presented.
    const value = journalRateDisplay((draft[currency.code] ?? '').trim())
    const units = parseLedgerRate(value)
    if (units === null || units <= 0n) {
      error.value = `Enter a valid new rate for ${currency.code}.`
      return
    }
    rates[currency.code] = value
  }
  error.value = ''
  emit('run', rates)
}
</script>

<template>
  <ModalShell
    :open="open"
    title="Revalue trial balance"
    subtitle="Enter the new rates for each foreign currency, then run the revalued report."
    width="max-w-xl"
    @close="emit('close')"
  >
    <p class="text-xs text-ink-faint">
      Amounts stay in the company-local currency. New rates default to the current
      rates from the journal — leave them unchanged to keep today's values.
    </p>
    <p v-if="!currencies.length" class="mt-4 rounded-lg border border-line bg-canvas/50 p-3 text-sm text-ink">
      No multi-currency transactions were found in this report's scope. Running
      will generate the standard trial balance without any restatement.
    </p>
    <table v-else class="mt-4 w-full border-collapse text-sm" aria-label="Foreign currency rates">
      <thead>
        <tr class="border-b border-line text-left text-xs font-semibold text-ink-soft">
          <th class="py-2 pr-3">Currency</th>
          <th class="py-2 pr-3">Current Rate</th>
          <th class="py-2">New Rate</th>
        </tr>
      </thead>
      <tbody>
        <tr v-for="currency in currencies" :key="currency.code" class="border-b border-line/60">
          <td class="py-2 pr-3 font-medium text-ink">{{ currency.code }}</td>
          <td class="py-2 pr-3 tnum text-ink-faint">{{ journalRateDisplay(currency.currentRate) }}</td>
          <td class="py-2">
            <input
              v-model="draft[currency.code]"
              :aria-label="`New rate for ${currency.code}`"
              inputmode="decimal"
              class="report-input tnum"
              @blur="reformat(currency.code)"
              @keyup.enter="run"
            />
          </td>
        </tr>
      </tbody>
    </table>
    <p v-if="error" role="alert" class="mt-3 text-sm text-rose-600">{{ error }}</p>
    <template #footer>
      <BaseButton type="button" variant="secondary" :disabled="loading" @click="emit('close')">Cancel</BaseButton>
      <BaseButton type="button" icon="document-text" :loading="loading" @click="run">Run</BaseButton>
    </template>
  </ModalShell>
</template>

<style scoped>
@reference "../../layers/shared/app/assets/css/main.css";

.report-input {
  @apply block w-full min-w-0 rounded-lg border border-line bg-surface px-3 py-2 text-sm text-ink transition placeholder:text-ink-faint focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/30 disabled:cursor-not-allowed disabled:bg-canvas disabled:opacity-50;
}
</style>
