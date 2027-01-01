<script setup lang="ts">
import { ArrowLeft, ArrowRight, CheckCircle2, Rocket, X } from '@lucide/vue'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Provision business' })

interface Currency { id: string; code: string; name: string }
interface IndustryClassification { id: string; code: string; name: string; description?: string; isActive?: boolean; template?: { id: string; templateVersion: number } | null }
interface ProvisionResult {
  id: string
  code: string
  name: string
  seed: {
    chart: 'starter' | 'cloned' | 'none'
    groups?: number
    controls?: number
    accounts?: number
    periods?: number
    systemNumbers: 'ready' | 'missing'
  }
}

const request = useRequestFetch()
const router = useRouter()
const toast = useToast()
const { businesses, businessId, loadBusinesses, selectBusiness } = useActiveBusiness()

const step = ref(1)
const saving = ref(false)
const error = ref('')
const currencies = ref<Currency[]>([])
const currencyLoading = ref(true)
const classifications = ref<IndustryClassification[]>([])
const classificationLoading = ref(true)
const result = ref<ProvisionResult | null>(null)

const form = reactive({
  code: '',
  name: '',
  baseCurrencyId: '',
  industryClassificationId: '',
  timeZone: 'UTC',
  fiscalYearStartMonth: 1,
})
const chartChoice = ref<'starter' | 'clone' | 'none'>('starter')
const sourceUnitId = ref('')
const currentYear = new Date().getFullYear()
const years = ref<number[]>([currentYear])

const months = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December']
const timeZones = ['UTC', 'Africa/Accra', 'Africa/Lagos', 'Africa/Johannesburg', 'Europe/London', 'America/New_York', 'Asia/Dubai']
const chartOptions = [
  { value: 'starter', label: 'Starter chart of accounts', hint: 'Five account types with conventional controls and eight posting accounts, ready for journals.' },
  { value: 'clone', label: 'Clone from an existing business', hint: 'Copy chart, bank accounts, imprest categories and default GL references from another business of this firm.' },
  { value: 'none', label: 'No chart yet', hint: 'Create the business now and build its chart manually in Account Heads.' },
] as const

const errorMessage = (error: any) => error?.data?.statusMessage || error?.message || 'Request failed. Please retry.'

function toggleYear(year: number) {
  const index = years.value.indexOf(year)
  if (index >= 0) years.value.splice(index, 1)
  else years.value.push(year)
  years.value.sort()
}

async function loadCurrencies() {
  currencyLoading.value = true
  try {
    currencies.value = await request('/api/ledger/accounting-unit-currencies')
    if (!form.baseCurrencyId && currencies.value.length) form.baseCurrencyId = currencies.value[0]!.id
  } catch (e: any) { error.value = errorMessage(e) }
  finally { currencyLoading.value = false }
}

async function loadClassifications() {
  classificationLoading.value = true
  try {
    const result = await request<{ data: IndustryClassification[] }>('/api/shared/industry-classifications', {
      query: { pageNo: 1, pageSize: 100, query: '' },
    })
    classifications.value = (result.data || []).filter((item) => item.isActive !== false)
    // The business is always linked to a classification; preselect the first
    // selectable one so a quick wizard run never creates an unlinked business.
    if (!form.industryClassificationId && classifications.value.length) form.industryClassificationId = classifications.value[0]!.id
  } catch (e: any) { error.value = errorMessage(e) }
  finally { classificationLoading.value = false }
}

onMounted(() => {
  void loadCurrencies()
  void loadClassifications()
  void loadBusinesses()
})

function validateStep1(): string {
  if (!form.code.trim() || form.code.trim().length > 40) return 'Enter a business code (max 40 characters).'
  if (!form.name.trim() || form.name.trim().length > 160) return 'Enter a business name (max 160 characters).'
  if (!form.baseCurrencyId) return 'Select a base currency.'
  if (!form.industryClassificationId) return 'Select the industry classification this business belongs to.'
  try { new Intl.DateTimeFormat('en', { timeZone: form.timeZone.trim() }).format() }
  catch { return 'Enter a valid IANA time zone, for example Africa/Accra.' }
  if (chartChoice.value === 'clone' && !sourceUnitId.value) return 'Choose the business to clone the chart from.'
  return ''
}

function next() {
  error.value = ''
  if (step.value === 1) {
    const problem = validateStep1()
    if (problem) { error.value = problem; return }
  }
  step.value = Math.min(4, step.value + 1)
}
function back() { error.value = ''; step.value = Math.max(1, step.value - 1) }

async function submit() {
  if (saving.value) return
  error.value = ''
  saving.value = true
  try {
    const body = {
      code: form.code.trim(),
      name: form.name.trim(),
      baseCurrencyId: form.baseCurrencyId,
      industryClassificationId: form.industryClassificationId,
      timeZone: form.timeZone.trim(),
      fiscalYearStartMonth: form.fiscalYearStartMonth,
      isActive: true,
      seed: {
        chart: chartChoice.value,
        sourceUnitId: chartChoice.value === 'clone' ? sourceUnitId.value : '',
        fiscalYears: years.value,
      },
    }
    const created = await request<ProvisionResult>('/api/ledger/accounting-units/provision', { method: 'POST', body })
    result.value = created
    selectBusiness(created.id)
    toast.success('Business provisioned', `${created.code} · ${created.name} is ready to use.`)
  } catch (e: any) { error.value = errorMessage(e) }
  finally { saving.value = false }
}

function openBooks() {
  if (!result.value) return
  selectBusiness(result.value.id)
  void router.push('/ledger/chart-of-accounts')
}
</script>

<template>
  <div class="space-y-6">
    <header class="flex items-start gap-3">
      <button class="mt-1 rounded-lg p-1.5 text-slate-500 hover:bg-slate-100 dark:hover:bg-slate-800" aria-label="Back to businesses" @click="router.push('/ledger/accounting-units')">
        <ArrowLeft :size="18" />
      </button>
      <div>
        <p class="text-xs text-slate-500">General Ledger</p>
        <h1 class="mt-2 text-3xl font-semibold text-slate-900 dark:text-white">Provision a business</h1>
        <p class="mt-2 max-w-2xl text-sm text-slate-500">Create a new accounting unit with its chart of accounts and open accounting periods in one step. The company profile stays shared across the firm.</p>
      </div>
    </header>

    <ol class="flex gap-2 text-xs font-semibold" aria-label="Wizard steps">
      <li v-for="label in ['Business details', 'Chart of accounts', 'Accounting periods', 'Review']" :key="label" class="flex items-center gap-1.5 rounded-full px-3 py-1.5"
        :class="label === ['Business details', 'Chart of accounts', 'Accounting periods', 'Review'][step - 1] ? 'bg-brand-700 text-white' : 'bg-slate-100 text-slate-500 dark:bg-slate-800'">
        <CheckCircle2 v-if="['Business details', 'Chart of accounts', 'Accounting periods', 'Review'][step - 1] === label" :size="13" />
        {{ label }}
      </li>
    </ol>

    <!-- Step 1: details -->
    <section v-if="step === 1" class="max-w-xl rounded-2xl border bg-white p-6 dark:bg-slate-900">
      <h2 class="text-lg font-semibold">Business details</h2>
      <div class="mt-4 space-y-4">
        <label class="block text-sm">Business code
          <input v-model="form.code" maxlength="40" required placeholder="CLIENT-01" class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950" />
        </label>
        <label class="block text-sm">Business name
          <input v-model="form.name" maxlength="160" required placeholder="Kwame Trading Ltd" class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950" />
        </label>
        <label class="block text-sm">Base currency
          <select v-model="form.baseCurrencyId" :disabled="currencyLoading" required class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950">
            <option value="" disabled>{{ currencyLoading ? 'Loading currencies…' : 'Select a currency' }}</option>
            <option v-for="currency in currencies" :key="currency.id" :value="currency.id">{{ currency.code }} — {{ currency.name }}</option>
          </select>
        </label>
        <label class="block text-sm">Industry classification
          <select v-model="form.industryClassificationId" :disabled="classificationLoading" required class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950">
            <option value="" disabled>{{ classificationLoading ? 'Loading classifications…' : 'Select a classification' }}</option>
            <option v-for="classification in classifications" :key="classification.id" :value="classification.id">{{ classification.name }}</option>
          </select>
          <span class="mt-1 block text-xs text-slate-500">
            Links the business to its Annual Report &amp; Financial Statements template. Host-managed: ask a host administrator for a new classification.
          </span>
        </label>
        <div class="grid gap-4 sm:grid-cols-2">
          <label class="block text-sm">Time zone
            <select v-model="form.timeZone" class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950">
              <option v-for="zone in timeZones" :key="zone" :value="zone">{{ zone }}</option>
            </select>
          </label>
          <label class="block text-sm">Fiscal year starts
            <select v-model.number="form.fiscalYearStartMonth" class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950">
              <option v-for="(month, index) in months" :key="month" :value="index + 1">{{ month }}</option>
            </select>
          </label>
        </div>
      </div>
    </section>

    <!-- Step 2: chart -->
    <section v-else-if="step === 2" class="max-w-xl rounded-2xl border bg-white p-6 dark:bg-slate-900">
      <h2 class="text-lg font-semibold">Chart of accounts</h2>
      <div class="mt-4 space-y-3">
        <label v-for="option in chartOptions" :key="option.value" class="flex cursor-pointer gap-3 rounded-xl border p-4"
          :class="chartChoice === option.value ? 'border-brand-600 ring-1 ring-brand-600' : 'border-slate-200 dark:border-slate-700'">
          <input v-model="chartChoice" type="radio" name="chart" :value="option.value" class="mt-1" />
          <span>
            <span class="block text-sm font-semibold">{{ option.label }}</span>
            <span class="mt-0.5 block text-xs text-slate-500">{{ option.hint }}</span>
          </span>
        </label>
        <label v-if="chartChoice === 'clone'" class="block text-sm">Clone from business
          <select v-model="sourceUnitId" required class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-950">
            <option value="" disabled>Select a business</option>
            <option v-for="business in businesses.filter(item => item.id !== sourceUnitId)" :key="business.id" :value="business.id">{{ business.code }} · {{ business.name }}</option>
          </select>
        </label>
        <p class="text-xs text-slate-500">Balances are never copied: the new business starts at zero.</p>
      </div>
    </section>

    <!-- Step 3: periods -->
    <section v-else-if="step === 3" class="max-w-xl rounded-2xl border bg-white p-6 dark:bg-slate-900">
      <h2 class="text-lg font-semibold">Accounting periods</h2>
      <p class="mt-1 text-sm text-slate-500">Open monthly periods are created for each selected fiscal year, aligned to the fiscal year start chosen for this business.</p>
      <div class="mt-4 flex flex-wrap gap-2">
        <button v-for="year in [currentYear - 1, currentYear, currentYear + 1]" :key="year" type="button"
          class="rounded-lg border px-4 py-2 text-sm font-semibold"
          :class="years.includes(year) ? 'border-brand-600 bg-brand-50 text-brand-700 dark:bg-brand-950' : 'border-slate-200 text-slate-600 dark:border-slate-700'"
          @click="toggleYear(year)">
          {{ year }}{{ years.includes(year) ? ' ✓' : '' }}
        </button>
      </div>
      <p class="mt-3 text-xs text-slate-500">No periods selected means the business starts without open periods; create them later in Accounting periods.</p>
    </section>

    <!-- Step 4: review -->
    <section v-else class="max-w-xl rounded-2xl border bg-white p-6 dark:bg-slate-900">
      <h2 class="text-lg font-semibold">Review</h2>
      <dl class="mt-4 space-y-2 text-sm">
        <div class="flex justify-between gap-4"><dt class="text-slate-500">Code · name</dt><dd class="font-medium">{{ form.code }} · {{ form.name }}</dd></div>
        <div class="flex justify-between gap-4"><dt class="text-slate-500">Base currency</dt><dd class="font-medium">{{ currencies.find(c => c.id === form.baseCurrencyId)?.code || '—' }}</dd></div>
        <div class="flex justify-between gap-4"><dt class="text-slate-500">Time zone · fiscal start</dt><dd class="font-medium">{{ form.timeZone }} · {{ months[form.fiscalYearStartMonth - 1] }}</dd></div>
        <div class="flex justify-between gap-4"><dt class="text-slate-500">Chart</dt><dd class="font-medium">{{ chartOptions.find(o => o.value === chartChoice)?.label }}</dd></div>
        <div class="flex justify-between gap-4"><dt class="text-slate-500">Periods</dt><dd class="font-medium">{{ years.length ? years.join(', ') : 'None' }}</dd></div>
      </dl>
      <p class="mt-4 text-xs text-slate-500">Provisioning runs in one transaction: if any step fails, nothing is created.</p>
    </section>

    <p v-if="error" role="alert" class="max-w-xl rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ error }}</p>

    <div v-if="!result" class="flex gap-3">
      <button v-if="step > 1" class="rounded-lg border px-4 py-2 text-sm font-semibold" :disabled="saving" @click="back">Back</button>
      <button v-if="step < 4" class="inline-flex items-center gap-2 rounded-lg bg-brand-700 px-4 py-2 text-sm font-semibold text-white disabled:opacity-50" :disabled="saving" @click="next">
        Next <ArrowRight :size="15" />
      </button>
      <button v-else class="inline-flex items-center gap-2 rounded-lg bg-brand-700 px-4 py-2 text-sm font-semibold text-white disabled:opacity-50" :disabled="saving" @click="submit">
        <Rocket :size="15" /> {{ saving ? 'Provisioning…' : 'Provision business' }}
      </button>
    </div>

    <!-- Success -->
    <section v-else class="max-w-xl rounded-2xl border border-emerald-200 bg-emerald-50 p-6 dark:border-emerald-900 dark:bg-emerald-950">
      <h2 class="flex items-center gap-2 text-lg font-semibold text-emerald-800 dark:text-emerald-200">
        <CheckCircle2 :size="20" /> {{ result.code }} · {{ result.name }} is ready
      </h2>
      <dl class="mt-4 space-y-2 text-sm text-emerald-900 dark:text-emerald-100">
        <div class="flex justify-between gap-4"><dt>Chart</dt><dd class="font-medium">{{ result.seed.chart }} — {{ result.seed.groups ?? 0 }} groups, {{ result.seed.controls ?? 0 }} controls, {{ result.seed.accounts ?? 0 }} accounts</dd></div>
        <div class="flex justify-between gap-4"><dt>Open periods</dt><dd class="font-medium">{{ result.seed.periods ?? 0 }}</dd></div>
      </dl>
      <p v-if="result.seed.systemNumbers === 'missing'" class="mt-4 rounded-lg bg-amber-100 p-3 text-xs text-amber-900 dark:bg-amber-950 dark:text-amber-100">
        Tenant system numbers are not configured yet. Ask your host administrator to sync number templates before creating journals or vouchers for this business.
      </p>
      <div class="mt-5 flex flex-wrap gap-3">
        <button class="inline-flex items-center gap-2 rounded-lg bg-brand-700 px-4 py-2 text-sm font-semibold text-white" @click="openBooks">
          Open chart of accounts <ArrowRight :size="15" />
        </button>
        <button class="rounded-lg border border-emerald-300 px-4 py-2 text-sm font-semibold dark:border-emerald-800" @click="router.push('/ledger/accounting-units')">Back to businesses</button>
      </div>
    </section>

    <button v-if="result" class="fixed right-5 top-20 rounded-lg p-1.5 text-slate-400 hover:text-slate-600" aria-label="Dismiss" @click="result = null">
      <X :size="16" />
    </button>
  </div>
</template>
