<script setup lang="ts">
import {
  AlertTriangle,
  ArrowDownToLine,
  Banknote,
  Check,
  Info,
  Landmark,
  Loader2,
  Plus,
  RefreshCw,
  ShieldCheck,
  Users,
  Wallet,
} from '@lucide/vue'
import {
  DEFAULT_FLOAT_FEE_PERCENTAGE,
  computeFloatFee,
  floatHealth,
  formatDateTime,
  formatMoney,
  validateFunding,
  type FloatOverview,
} from '../../features/payroll/processing'

const request = useRequestFetch()
const toast = useToast()
const { businessId, ensureBusiness } = useActiveBusiness()

function withBusiness(url: string): string {
  const separator = url.includes('?') ? '&' : '?'
  return `${url}${separator}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scoped<T>(url: string, options?: Record<string, any>): Promise<T> {
  return (request as any)(withBusiness(url), options)
}

const overview = ref<FloatOverview | null>(null)
const loading = ref(false)
const loadError = ref('')
const actionError = ref('')
const notice = ref('')

const fundOpen = ref(false)
const fundAmount = ref('')
const fundChannel = ref('bank_transfer')
const payerName = ref('')
const payerAccount = ref('')
const externalReference = ref('')
const narration = ref('')
const funding = ref(false)
const fundError = ref('')

const payRunId = ref('')
const paying = ref(false)
const payoutNotice = ref('')

const channelOptions = [
  { value: 'bank_transfer', label: 'Bank transfer' },
  { value: 'mobile_money', label: 'Mobile money' },
  { value: 'card', label: 'Card' },
  { value: 'cheque', label: 'Cheque' },
]

const account = computed(() => overview.value?.account ?? null)
const feeSettings = computed(() => overview.value?.fee ?? {
  feePercentage: DEFAULT_FLOAT_FEE_PERCENTAGE,
  minimumFee: 0,
  maximumFee: 0,
})
const currencyCode = computed(() => account.value?.currencyCode || 'GHS')
const payableRuns = computed(() => overview.value?.runs ?? [])
const outstandingNet = computed(() =>
  payableRuns.value.reduce((sum, run) => sum + Number(run.unpaidTotal || 0), 0),
)
const health = computed(() => floatHealth(account.value, outstandingNet.value))
/** Net pay the float cannot cover right now. */
const shortfall = computed(() =>
  Math.max(0, Math.round((outstandingNet.value - Number(account.value?.balance || 0)) * 100) / 100),
)
/** To make `shortfall` spendable the float must be credited exactly that much. */
const topUpNeeded = computed(() => shortfall.value)
/** What the tenant is debited for closing the gap, fee included. */
const shortfallCost = computed(() =>
  computeFloatFee(shortfall.value, feeSettings.value.feePercentage, feeSettings.value.minimumFee, feeSettings.value.maximumFee),
)

const breakdown = computed(() =>
  computeFloatFee(
    fundAmount.value,
    feeSettings.value.feePercentage,
    feeSettings.value.minimumFee,
    feeSettings.value.maximumFee,
  ),
)
const fundProblem = computed(() => validateFunding(fundAmount.value || 0, feeSettings.value.feePercentage))

function openFund(preset?: number) {
  fundAmount.value = preset && preset > 0 ? String(preset) : ''
  fundChannel.value = 'bank_transfer'
  externalReference.value = ''
  narration.value = ''
  fundError.value = ''
  fundOpen.value = true
}

async function load() {
  if (!businessId.value) return
  loading.value = true
  loadError.value = ''
  try {
    overview.value = await scoped<FloatOverview>('/api/payroll-float/account', {
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
  } catch (error: any) {
    loadError.value = error?.data?.statusMessage || 'Could not load the payroll float account.'
    overview.value = null
  } finally {
    loading.value = false
  }
}

async function fund() {
  if (fundProblem.value) {
    fundError.value = fundProblem.value
    return
  }
  funding.value = true
  fundError.value = ''
  try {
    const result = await scoped<Record<string, any>>('/api/payroll-float/fund', {
      method: 'POST',
      body: {
        amount: Number(fundAmount.value),
        channel: fundChannel.value,
        payerName: payerName.value.trim(),
        payerAccount: payerAccount.value.trim(),
        externalReference: externalReference.value.trim(),
        narration: narration.value.trim(),
      },
      query: { accountingUnitId: businessId.value },
      timeout: 30000,
      retry: 0,
    })
    fundOpen.value = false
    notice.value = result?.message || 'Float funded.'
    toast.success('Float funded', notice.value)
    await load()
  } catch (error: any) {
    fundError.value = error?.data?.statusMessage || 'The float could not be funded.'
  } finally {
    funding.value = false
  }
}

async function payRun(runId: string) {
  paying.value = true
  payRunId.value = runId
  payoutNotice.value = ''
  actionError.value = ''
  try {
    const result = await scoped<Record<string, any>>('/api/payroll-float/payout', {
      method: 'POST',
      body: { processRunId: runId },
      query: { accountingUnitId: businessId.value },
      timeout: 90000,
      retry: 0,
    })
    payoutNotice.value = result?.message || 'Salaries paid from the float.'
    toast.success('Salaries paid', payoutNotice.value)
    await load()
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'The payout could not be completed.'
    toast.error('Payout failed', actionError.value)
  } finally {
    paying.value = false
    payRunId.value = ''
  }
}

function transactionLabel(kind: string) {
  if (kind === 'funding') return 'Top-up'
  if (kind === 'payroll_payout') return 'Salary payout'
  return kind
}

function periodLabel(month: number, year: number) {
  return new Intl.DateTimeFormat('en-GH', { month: 'long', year: 'numeric', timeZone: 'UTC' })
    .format(new Date(Date.UTC(year, month - 1, 1)))
}

onMounted(async () => {
  await ensureBusiness()
  if (businessId.value) await load()
})
</script>

<template>
  <div class="space-y-6">
    <PageHeader
      title="Payroll Float"
      subtitle="Fund the account that pays salaries straight into employee bank accounts."
      icon="wallet"
    >
      <BaseButton to="/payroll" variant="secondary" size="sm"><ArrowDownToLine :size="14" class="rotate-180" /> Dashboard</BaseButton>
      <BaseButton variant="secondary" size="sm" :disabled="loading" @click="load">
        <RefreshCw :size="14" :class="loading ? 'animate-spin' : ''" /> Refresh
      </BaseButton>
      <BaseButton size="sm" @click="openFund(topUpNeeded || undefined)"><Plus :size="15" /> Fund float</BaseButton>
    </PageHeader>

    <div v-if="loading" class="flex items-center gap-2 rounded-xl border border-line bg-surface px-4 py-10 text-sm text-ink-faint">
      <Loader2 :size="16" class="animate-spin" /> Loading the float account…
    </div>
    <p v-else-if="loadError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ loadError }}</p>

    <template v-else>
      <p v-if="actionError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ actionError }}</p>
      <p v-if="notice" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-900">{{ notice }}</p>
      <p v-if="payoutNotice" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-900">{{ payoutNotice }}</p>

      <section class="grid grid-cols-1 gap-4 lg:grid-cols-[minmax(0,1.4fr)_minmax(0,1fr)]">
        <article class="relative overflow-hidden rounded-2xl border border-primary/15 bg-gradient-to-br from-primary-soft via-surface to-surface p-5 shadow-sm sm:p-6">
          <div class="flex items-start justify-between gap-3">
            <div>
              <p class="text-[10px] font-semibold uppercase tracking-widest text-ink-faint">Available float balance</p>
              <p class="mt-2 text-3xl font-bold tracking-tight text-ink">{{ formatMoney(account?.balance ?? 0, currencyCode) }}</p>
              <p v-if="account?.lastFundedAt" class="mt-1 text-[11px] text-ink-faint">Last funded {{ formatDateTime(account.lastFundedAt) }}</p>
              <p v-else class="mt-1 text-[11px] text-ink-faint">No top-up recorded yet.</p>
            </div>
            <span class="grid h-11 w-11 place-items-center rounded-xl bg-white/80 text-primary shadow-sm">
              <Wallet :size="20" />
            </span>
          </div>

          <div class="mt-5 flex flex-wrap items-center gap-2">
            <Badge :tone="health.tone" dot size="sm">{{ health.label }}</Badge>
            <span class="text-[11px] text-ink-soft">{{ health.detail }}</span>
          </div>

          <div class="mt-5 grid grid-cols-2 gap-3 text-[11px] sm:grid-cols-3">
            <div class="rounded-lg border border-line bg-white/70 px-3 py-2">
              <p class="font-semibold uppercase tracking-wide text-ink-faint">Total funded</p>
              <p class="mt-1 text-sm font-semibold text-ink">{{ formatMoney(account?.totalFunded ?? 0, currencyCode) }}</p>
            </div>
            <div class="rounded-lg border border-line bg-white/70 px-3 py-2">
              <p class="font-semibold uppercase tracking-wide text-ink-faint">Paid to staff</p>
              <p class="mt-1 text-sm font-semibold text-ink">{{ formatMoney(account?.totalPaid ?? 0, currencyCode) }}</p>
            </div>
            <div class="rounded-lg border border-line bg-white/70 px-3 py-2">
              <p class="font-semibold uppercase tracking-wide text-ink-faint">Fees paid</p>
              <p class="mt-1 text-sm font-semibold text-ink">{{ formatMoney(account?.totalFees ?? 0, currencyCode) }}</p>
            </div>
          </div>

          <div class="mt-5 flex flex-wrap gap-2">
            <BaseButton size="sm" @click="openFund(topUpNeeded || undefined)"><Plus :size="14" /> Add funds</BaseButton>
            <BaseButton
              v-if="shortfall > 0"
              variant="secondary"
              size="sm"
              @click="openFund(topUpNeeded)"
            >
              Cover {{ formatMoney(shortfall, currencyCode) }} shortfall ({{ formatMoney(shortfallCost.total, currencyCode) }} charged)
            </BaseButton>
          </div>
        </article>

        <article class="rounded-2xl border border-line bg-surface p-5 shadow-sm sm:p-6">
          <p class="flex items-center gap-2 text-sm font-semibold text-ink"><ShieldCheck :size="16" class="text-primary" /> Funding terms</p>
          <dl class="mt-4 space-y-3 text-xs">
            <div class="flex items-center justify-between">
              <dt class="text-ink-soft">Host transaction fee</dt>
              <dd class="font-semibold text-ink">{{ feeSettings.feePercentage }}%</dd>
            </div>
            <div class="flex items-center justify-between">
              <dt class="text-ink-soft">Minimum fee</dt>
              <dd class="text-ink">{{ feeSettings.minimumFee > 0 ? formatMoney(feeSettings.minimumFee, currencyCode) : 'None' }}</dd>
            </div>
            <div class="flex items-center justify-between">
              <dt class="text-ink-soft">Maximum fee</dt>
              <dd class="text-ink">{{ feeSettings.maximumFee > 0 ? formatMoney(feeSettings.maximumFee, currencyCode) : 'No cap' }}</dd>
            </div>
          </dl>
          <p class="mt-4 rounded-lg border border-line bg-canvas/60 px-3 py-2 text-[11px] leading-5 text-ink-soft">
            Fund {{ formatMoney(1000, currencyCode) }} and your account is debited
            <span class="font-semibold text-ink">{{ formatMoney(computeFloatFee(1000, feeSettings.feePercentage, feeSettings.minimumFee, feeSettings.maximumFee).total, currencyCode) }}</span>;
            the float itself receives {{ formatMoney(1000, currencyCode) }} for salaries. The fee rate is set by the
            platform host, not this business.
          </p>
          <p v-if="account && account.status !== 'active'" class="mt-3 flex items-center gap-2 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">
            <AlertTriangle :size="13" /> This float is {{ account.status }}; funding and payouts are blocked.
          </p>
        </article>
      </section>

      <section class="grid grid-cols-1 gap-5 xl:grid-cols-[minmax(0,1.15fr)_minmax(0,0.85fr)]">
        <article class="rounded-xl border border-line bg-surface p-5 shadow-sm">
          <div class="flex items-center justify-between">
            <h2 class="flex items-center gap-2 text-sm font-semibold text-ink"><Users :size="15" /> Payroll runs awaiting payment</h2>
            <span class="text-[11px] text-ink-faint">{{ formatMoney(outstandingNet, currencyCode) }} outstanding</span>
          </div>
          <div v-if="!payableRuns.length" class="py-8 text-center text-[11px] text-ink-faint">
            Every processed run has been paid. Process payroll to create the next payout batch.
          </div>
          <div v-else class="mt-3 space-y-2">
            <div
              v-for="run in payableRuns"
              :key="run.id"
              class="flex flex-wrap items-center justify-between gap-3 rounded-lg border border-line px-3 py-2.5"
            >
              <div>
                <p class="text-xs font-semibold text-ink">{{ periodLabel(run.month, run.year) }} · Attempt {{ run.attempt }}</p>
                <p class="text-[11px] text-ink-faint">
                  {{ run.unpaidCount }} employees · {{ formatMoney(run.unpaidTotal, currencyCode) }}
                  <span v-if="run.status !== 'posted'"> · post the journal before paying</span>
                </p>
              </div>
              <BaseButton
                size="sm"
                :disabled="run.status !== 'posted' || paying || (account?.balance ?? 0) < run.unpaidTotal"
                :loading="paying && payRunId === run.id"
                @click="payRun(run.id)"
              >
                <Banknote :size="13" /> Pay run
              </BaseButton>
            </div>
          </div>
          <p class="mt-3 flex items-start gap-2 text-[11px] leading-5 text-ink-faint">
            <Info :size="13" class="mt-0.5 shrink-0" />
            Payouts settle each employee's net pay, mark the run's lines paid and post a journal from the float clearing
            account to net pay payable.
          </p>
        </article>

        <article class="rounded-xl border border-line bg-surface p-5 shadow-sm">
          <h2 class="flex items-center gap-2 text-sm font-semibold text-ink"><Landmark :size="15" /> Recent activity</h2>
          <div v-if="!overview?.transactions?.length" class="py-8 text-center text-[11px] text-ink-faint">
            No float transactions yet.
          </div>
          <ul v-else class="mt-3 space-y-2">
            <li v-for="tx in overview.transactions.slice(0, 8)" :key="tx.id" class="rounded-lg border border-line px-3 py-2">
              <div class="flex items-center justify-between gap-2">
                <p class="text-xs font-semibold text-ink">{{ transactionLabel(tx.kind) }}</p>
                <p class="text-xs font-semibold" :class="tx.kind === 'funding' ? 'text-emerald-700' : 'text-ink'">
                  {{ tx.kind === 'funding' ? '+' : '−' }}{{ formatMoney(tx.amount, currencyCode) }}
                </p>
              </div>
              <p class="text-[11px] text-ink-faint">
                {{ formatDateTime(tx.createdAt) }} · {{ tx.reference }}
                <span v-if="Number(tx.feeAmount) > 0"> · fee {{ formatMoney(tx.feeAmount, currencyCode) }}</span>
              </p>
              <p class="text-[10px] text-ink-faint">Balance after {{ formatMoney(tx.balanceAfter, currencyCode) }}</p>
            </li>
          </ul>
        </article>
      </section>
    </template>

    <ModalShell
      :open="fundOpen"
      title="Fund the payroll float"
      subtitle="The tenant is charged the amount plus the host transaction fee"
      width="max-w-xl"
      @close="fundOpen = false"
    >
      <div class="space-y-4">
        <FormField label="Amount to credit the float" required :hint="currencyCode">
          <TextInput v-model="fundAmount" type="number" min="1" step="0.01" placeholder="25000.00" />
        </FormField>

        <div class="rounded-xl border border-primary/20 bg-primary-soft/40 px-4 py-3">
          <div class="flex items-center justify-between text-xs">
            <span class="text-ink-soft">Float credit</span>
            <span class="font-semibold text-ink">{{ formatMoney(breakdown.amount, currencyCode) }}</span>
          </div>
          <div class="mt-1.5 flex items-center justify-between text-xs">
            <span class="text-ink-soft">Host fee ({{ breakdown.percentage }}%)</span>
            <span class="text-ink">{{ formatMoney(breakdown.fee, currencyCode) }}</span>
          </div>
          <div class="mt-2 flex items-center justify-between border-t border-primary/15 pt-2 text-sm">
            <span class="font-semibold text-ink">Total charged</span>
            <span class="font-bold text-ink">{{ formatMoney(breakdown.total, currencyCode) }}</span>
          </div>
        </div>

        <div class="grid grid-cols-1 gap-4 sm:grid-cols-2">
          <FormField label="Funding channel" required>
            <SelectInput v-model="fundChannel" :options="channelOptions" />
          </FormField>
          <FormField label="Payer name">
            <TextInput v-model="payerName" placeholder="Company account name" />
          </FormField>
          <FormField label="Payer account / wallet">
            <TextInput v-model="payerAccount" placeholder="Account or wallet number" />
          </FormField>
          <FormField label="Bank reference">
            <TextInput v-model="externalReference" placeholder="Optional transfer reference" />
          </FormField>
        </div>
        <FormField label="Narration">
          <TextInput v-model="narration" placeholder="e.g. November salary float" />
        </FormField>

        <p v-if="fundError || fundProblem" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">
          {{ fundError || fundProblem }}
        </p>
        <p class="flex items-start gap-2 text-[11px] leading-5 text-ink-faint">
          <Check :size="13" class="mt-0.5 shrink-0 text-emerald-600" />
          Settling the funding is recorded against this business with a reference and the exact fee split.
        </p>
      </div>
      <template #footer>
        <BaseButton variant="ghost" size="sm" @click="fundOpen = false">Cancel</BaseButton>
        <BaseButton size="sm" :loading="funding" :disabled="Boolean(fundProblem)" @click="fund">
          Fund {{ formatMoney(breakdown.total, currencyCode) }}
        </BaseButton>
      </template>
    </ModalShell>
  </div>
</template>
