<script setup lang="ts">
import {
  accountModules,
  type AccountModule,
  type ModuleSubscription,
} from '../features/tenant-account'

type Currency = { id: string; code: string; isActive: boolean }
type CurrencyPage = { data: Currency[]; totalPages: number }
type OnboardingModule = Omit<ModuleSubscription, 'effective'>
type OnboardingResult = {
  id: string
  tenancyName: string
  name: string
  adminEmailAddress: string
  temporaryPassword: string
}

const moduleKeys = Object.keys(accountModules) as AccountModule[]
const steps = ['Organization', 'Modules & fees', 'Billing & security', 'Review']
const cycleOptions = [
  { value: 'monthly', label: 'Monthly' },
  { value: 'quarterly', label: 'Quarterly' },
  { value: 'annually', label: 'Annually' },
  { value: 'one_time', label: 'One-time' },
]
const paymentOptions = [
  { value: 'invoice', label: 'Invoice' },
  { value: 'bank_transfer', label: 'Bank transfer' },
  { value: 'mobile_money', label: 'Mobile money' },
  { value: 'card', label: 'Card' },
  { value: 'unconfigured', label: 'Unconfigured' },
]
const uuidPattern = /^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$/
const feePattern = /^(0|[1-9][0-9]{0,13})(\.[0-9]{1,6})?$/
const emailPattern = /^[^\s@]+@[^\s@]+\.[^\s@]+$/
const adminEmailPattern = /^[^\s@]+@[^\s@]+$/

function blankModule(): ModuleSubscription {
  return {
    enabled: false,
    startDate: null,
    endDate: null,
    fee: '0',
    billingCycle: '',
    nextRenewalDate: null,
    effective: false,
  }
}
function blankModules() {
  return Object.fromEntries(
    moduleKeys.map((key) => [key, blankModule()]),
  ) as Record<AccountModule, ModuleSubscription>
}
function blankForm() {
  return {
    tenancyName: '',
    name: '',
    adminEmailAddress: '',
    defaultCurrencyId: '',
    country: '',
    isActive: true,
    requireTwoFactorAuth: false,
    billing: {
      currencyId: '',
      email: '',
      phone: '',
      paymentMethod: 'invoice',
    },
  }
}

const form = reactive(blankForm())
const modules = reactive<Record<AccountModule, ModuleSubscription>>(blankModules())
const currencies = ref<Currency[]>([])
const currencyLoading = ref(true)
const currencyError = ref('')
const currentStep = ref(0)
const errors = ref<string[]>([])
const busy = ref(false)
const submitError = ref('')
const created = ref<OnboardingResult | null>(null)

const currencyOptions = computed(() =>
  currencies.value.map((currency) => ({
    value: currency.id,
    label: currency.code,
  })),
)
const selectedModules = computed(() =>
  moduleKeys.filter((key) => modules[key].enabled),
)

async function loadCurrencies() {
  currencyLoading.value = true
  currencyError.value = ''
  try {
    const first = await $fetch<CurrencyPage>('/api/host/currencies', {
      query: { pageNo: 1, pageSize: 100 },
    })
    const all = [...first.data]
    for (let pageNo = 2; pageNo <= Math.min(first.totalPages, 100); pageNo++) {
      const page = await $fetch<CurrencyPage>('/api/host/currencies', {
        query: { pageNo, pageSize: 100 },
      })
      all.push(...page.data)
    }
    currencies.value = all.filter((currency) => currency.isActive)
  } catch {
    currencies.value = []
    currencyError.value =
      'Billing currencies could not be loaded. Retry before creating the tenant.'
  } finally {
    currencyLoading.value = false
  }
}
onMounted(loadCurrencies)

watch(
  () => form.defaultCurrencyId,
  (value) => {
    if (value && !form.billing.currencyId) form.billing.currencyId = value
  },
)

function validDate(value: string | null) {
  if (!value) return true
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) return false
  const [year, month, day] = value.split('-').map(Number)
  if (year < 1900 || year > 2999) return false
  const date = new Date(Date.UTC(year, month - 1, day))
  return (
    date.getUTCFullYear() === year &&
    date.getUTCMonth() === month - 1 &&
    date.getUTCDate() === day
  )
}
function validateOrganization() {
  const result: string[] = []
  const tenancyName = form.tenancyName.trim()
  const name = form.name.trim()
  const email = form.adminEmailAddress.trim()
  if (!/^[A-Za-z0-9_-]{1,64}$/.test(tenancyName))
    result.push('Tenancy name must use 1–64 letters, digits, hyphens or underscores.')
  if (tenancyName.toLowerCase() === 'host')
    result.push('The host tenancy name is reserved.')
  if (!name || name.length > 128) result.push('Organization name is required (128 characters maximum).')
  if (email.length > 255 || !adminEmailPattern.test(email))
    result.push('Enter a valid administrator email address.')
  if (!uuidPattern.test(form.defaultCurrencyId))
    result.push('Select an active default currency.')
  if (form.country.length > 20) result.push('Country cannot exceed 20 characters.')
  return result
}
function validateModules() {
  const result: string[] = []
  for (const key of selectedModules.value) {
    const module = modules[key]
    const label = accountModules[key]
    if (!feePattern.test(module.fee.trim()))
      result.push(`${label} fee must be a nonnegative decimal with at most 6 decimal places.`)
    if (!validDate(module.startDate) || !validDate(module.endDate) || !validDate(module.nextRenewalDate))
      result.push(`${label} contains an invalid date.`)
    if (
      module.startDate &&
      module.endDate &&
      module.endDate < module.startDate
    )
      result.push(`${label} end date cannot precede its start date.`)
  }
  return result
}
function validateBilling() {
  const result: string[] = []
  if (!uuidPattern.test(form.billing.currencyId))
    result.push('Select an active billing currency.')
  const email = form.billing.email.trim()
  if (email.length > 254 || (email && !emailPattern.test(email)))
    result.push('Enter a valid billing email address or leave it blank.')
  if (form.billing.phone.length > 50) result.push('Billing phone cannot exceed 50 characters.')
  if (!paymentOptions.some((option) => option.value === form.billing.paymentMethod))
    result.push('Select a valid payment method.')
  return result
}
function next() {
  errors.value =
    currentStep.value === 0
      ? validateOrganization()
      : currentStep.value === 1
        ? validateModules()
        : validateBilling()
  if (errors.value.length) return
  if (currentStep.value < steps.length - 1) {
    currentStep.value++
    submitError.value = ''
  }
}
function back() {
  errors.value = []
  submitError.value = ''
  if (currentStep.value > 0) currentStep.value--
}
function payload() {
  const moduleTerms = Object.fromEntries(
    moduleKeys.map((key) => {
      const module = modules[key]
      const value: OnboardingModule = module.enabled
        ? {
            enabled: true,
            startDate: module.startDate || null,
            endDate: module.endDate || null,
            fee: module.fee.trim(),
            billingCycle: module.billingCycle,
            nextRenewalDate: module.nextRenewalDate || null,
          }
        : {
            enabled: false,
            startDate: null,
            endDate: null,
            fee: '0',
            billingCycle: '',
            nextRenewalDate: null,
          }
      return [key, value]
    }),
  )
  return {
    tenancyName: form.tenancyName.trim(),
    name: form.name.trim(),
    adminEmailAddress: form.adminEmailAddress.trim(),
    defaultCurrencyId: form.defaultCurrencyId,
    account: {
      version: 1,
      name: form.name.trim(),
      country: form.country.trim(),
      isActive: form.isActive,
      requireTwoFactorAuth: form.requireTwoFactorAuth,
      modules: moduleTerms,
      billing: {
        currencyId: form.billing.currencyId,
        email: form.billing.email.trim(),
        phone: form.billing.phone.trim(),
        paymentMethod: form.billing.paymentMethod,
      },
    },
  }
}
async function submit() {
  if (busy.value) return
  const organizationErrors = validateOrganization()
  const moduleErrors = validateModules()
  const billingErrors = validateBilling()
  if (organizationErrors.length || moduleErrors.length || billingErrors.length || currencyError.value) {
    errors.value = [...organizationErrors, ...moduleErrors, ...billingErrors]
    if (currencyError.value) errors.value.push(currencyError.value)
    currentStep.value = organizationErrors.length
      ? 0
      : moduleErrors.length
        ? 1
        : 2
    return
  }
  busy.value = true
  errors.value = []
  submitError.value = ''
  try {
    created.value = await $fetch<OnboardingResult>('/api/host/tenants/onboard', {
      method: 'POST',
      body: payload(),
    })
  } catch (error: any) {
    submitError.value =
      error?.data?.statusMessage ||
      error?.statusMessage ||
      'Tenant onboarding failed. No successful creation is assumed; retry or contact support.'
  } finally {
    busy.value = false
  }
}
function reset() {
  Object.assign(form, blankForm())
  Object.assign(modules, blankModules())
  created.value = null
  currentStep.value = 0
  errors.value = []
  submitError.value = ''
}
function currencyCode(id: string) {
  return currencies.value.find((currency) => currency.id === id)?.code || id
}
</script>

<template>
  <section v-if="created" class="space-y-5 rounded-xl border border-emerald-200 bg-white p-6 shadow-sm dark:border-emerald-900 dark:bg-[#15201e]">
    <div>
      <p class="text-xs font-semibold uppercase tracking-wide text-emerald-700">Provisioning complete</p>
      <h2 class="mt-2 text-xl font-semibold text-ink">{{ created.name }} is ready</h2>
      <p class="mt-2 text-sm text-ink-soft">The tenant, administrator, modules and billing settings were committed together.</p>
    </div>
    <div class="rounded-lg bg-amber-50 p-4 text-sm text-amber-900 dark:bg-amber-950 dark:text-amber-100">
      <p class="font-semibold">Copy the temporary password now</p>
      <p class="mt-1 text-xs">It is shown only once. Do not share it through chat or store it in the browser.</p>
      <code class="mt-3 block break-all rounded bg-white px-3 py-2 font-mono text-sm dark:bg-[#15201e]">{{ created.temporaryPassword }}</code>
      <p class="mt-2 text-xs">Administrator: {{ created.adminEmailAddress }} · Username: admin</p>
    </div>
    <div class="flex flex-wrap gap-3">
      <BaseButton :to="`/host/tenants/${encodeURIComponent(created.id)}`">Manage account</BaseButton>
      <BaseButton variant="secondary" @click="reset">Onboard another tenant</BaseButton>
    </div>
  </section>

  <form v-else class="space-y-5" @submit.prevent="submit">
    <div class="flex flex-wrap items-start justify-between gap-3">
      <div>
        <NuxtLink to="/host/tenants" class="text-xs font-medium text-brand-700">← Tenant accounts</NuxtLink>
        <h1 class="mt-2 text-2xl font-semibold text-ink">Onboard a tenant</h1>
        <p class="mt-2 max-w-2xl text-sm text-ink-soft">Provision the organization, choose its modules and set the commercial terms in one guided flow.</p>
      </div>
      <span class="rounded-full bg-brand-50 px-3 py-1 text-xs font-medium text-brand-700 dark:bg-brand-950">Step {{ currentStep + 1 }} of {{ steps.length }}</span>
    </div>

    <ol class="grid gap-2 sm:grid-cols-4" aria-label="Onboarding progress">
      <li v-for="(label, index) in steps" :key="label" class="flex items-center gap-2 rounded-lg border px-3 py-2 text-xs" :class="index === currentStep ? 'border-brand-300 bg-brand-50 text-brand-800 dark:bg-brand-950' : index < currentStep ? 'border-emerald-200 text-emerald-700' : 'border-line text-ink-faint'" :aria-current="index === currentStep ? 'step' : undefined">
        <span class="flex h-5 w-5 shrink-0 items-center justify-center rounded-full border text-[10px] font-bold">{{ index < currentStep ? '✓' : index + 1 }}</span>
        {{ label }}
      </li>
    </ol>

    <div v-if="errors.length" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 p-3 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950">
      <span class="font-semibold">Please review:</span>
      <ul class="mt-1 list-inside list-disc"><li v-for="error in errors" :key="error">{{ error }}</li></ul>
    </div>
    <p v-if="currencyError" role="alert" class="rounded-lg bg-rose-50 p-3 text-xs text-rose-700">
      {{ currencyError }} <button type="button" class="ml-2 font-semibold underline" @click="loadCurrencies">Retry</button>
    </p>
    <p v-if="submitError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 p-3 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950">{{ submitError }}</p>

    <section v-if="currentStep === 0" class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
      <h2 class="text-base font-semibold text-ink">Organization and administrator</h2>
      <p class="mt-1 text-xs text-ink-faint">The tenancy name is the permanent account identifier. The administrator receives a one-time password after creation.</p>
      <div class="mt-5 grid gap-4 sm:grid-cols-2">
        <label class="block text-xs font-semibold text-ink-soft">Tenancy name *
          <div class="mt-1.5"><TextInput v-model="form.tenancyName" maxlength="64" placeholder="acme-ltd" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Organization name *
          <div class="mt-1.5"><TextInput v-model="form.name" maxlength="128" placeholder="Acme Limited" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Administrator email *
          <div class="mt-1.5"><TextInput v-model="form.adminEmailAddress" type="email" maxlength="255" placeholder="admin@example.com" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Default currency *
          <div class="mt-1.5"><SelectInput v-model="form.defaultCurrencyId" :options="currencyOptions" :disabled="currencyLoading || !!currencyError" :placeholder="currencyLoading ? 'Loading currencies…' : 'Select currency'" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Country
          <div class="mt-1.5"><TextInput v-model="form.country" maxlength="20" placeholder="Ghana" /></div>
        </label>
      </div>
    </section>

    <section v-if="currentStep === 1" class="space-y-4">
      <div>
        <h2 class="text-base font-semibold text-ink">Preferred modules and fees</h2>
        <p class="mt-1 text-xs text-ink-faint">Select only the modules this tenant needs. Fees use the selected billing currency; a cycle can remain unconfigured, and leaving a module unselected keeps it disabled.</p>
      </div>
      <div v-for="key in moduleKeys" :key="key" class="rounded-xl border border-line bg-surface p-4 shadow-sm">
        <label class="flex items-center gap-2 text-sm font-semibold text-ink">
          <input v-model="modules[key].enabled" type="checkbox" class="h-4 w-4 accent-brand-700" />
          {{ accountModules[key] }}
        </label>
        <div v-if="modules[key].enabled" class="mt-4 grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
          <label class="block text-xs font-medium text-ink-soft">{{ accountModules[key] }} fee
            <div class="mt-1.5"><TextInput v-model="modules[key].fee" inputmode="decimal" placeholder="0" /></div>
          </label>
          <label class="block text-xs font-medium text-ink-soft">{{ accountModules[key] }} billing cycle
            <div class="mt-1.5">
              <select v-model="modules[key].billingCycle" class="w-full rounded-lg border border-line bg-white px-3 py-2 text-sm text-ink focus:outline-none focus:ring-2 focus:ring-primary/30 focus:border-primary">
                <option value="">Not configured</option>
                <option v-for="option in cycleOptions" :key="option.value" :value="option.value">{{ option.label }}</option>
              </select>
            </div>
          </label>
          <label class="block text-xs font-medium text-ink-soft">{{ accountModules[key] }} start date
            <div class="mt-1.5"><TextInput v-model="modules[key].startDate" type="date" /></div>
          </label>
          <label class="block text-xs font-medium text-ink-soft">{{ accountModules[key] }} end date
            <div class="mt-1.5"><TextInput v-model="modules[key].endDate" type="date" /></div>
          </label>
          <label class="block text-xs font-medium text-ink-soft">{{ accountModules[key] }} next renewal
            <div class="mt-1.5"><TextInput v-model="modules[key].nextRenewalDate" type="date" /></div>
          </label>
        </div>
        <p v-else class="mt-2 text-xs text-ink-faint">Not selected</p>
      </div>
    </section>

    <section v-if="currentStep === 2" class="space-y-5 rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
      <div>
        <h2 class="text-base font-semibold text-ink">Billing and security</h2>
        <p class="mt-1 text-xs text-ink-faint">These settings configure the account record. They do not collect payments automatically.</p>
      </div>
      <div class="grid gap-4 sm:grid-cols-2">
        <label class="block text-xs font-semibold text-ink-soft">Billing currency *
          <div class="mt-1.5"><SelectInput v-model="form.billing.currencyId" :options="currencyOptions" :disabled="currencyLoading || !!currencyError" placeholder="Select currency" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Payment method
          <div class="mt-1.5"><SelectInput v-model="form.billing.paymentMethod" :options="paymentOptions" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Billing email
          <div class="mt-1.5"><TextInput v-model="form.billing.email" type="email" maxlength="254" placeholder="billing@example.com" /></div>
        </label>
        <label class="block text-xs font-semibold text-ink-soft">Billing phone
          <div class="mt-1.5"><TextInput v-model="form.billing.phone" maxlength="50" placeholder="Optional" /></div>
        </label>
      </div>
      <div class="space-y-3 border-t border-line pt-4">
        <label class="flex items-center gap-2 text-sm text-ink"><input v-model="form.isActive" type="checkbox" class="h-4 w-4 accent-brand-700" /> Account active</label>
        <label class="flex items-center gap-2 text-sm text-ink"><input v-model="form.requireTwoFactorAuth" type="checkbox" class="h-4 w-4 accent-brand-700" /> Require two-factor authentication</label>
      </div>
    </section>

    <section v-if="currentStep === 3" class="space-y-5 rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
      <div>
        <h2 class="text-base font-semibold text-ink">Review and provision</h2>
        <p class="mt-1 text-xs text-ink-faint">Check the details before creating the tenant and its initial administrator.</p>
      </div>
      <dl class="grid gap-4 text-sm sm:grid-cols-2">
        <div><dt class="text-xs text-ink-faint">Organization</dt><dd class="mt-1 font-medium text-ink">{{ form.name }} ({{ form.tenancyName }})</dd></div>
        <div><dt class="text-xs text-ink-faint">Administrator</dt><dd class="mt-1 text-ink">{{ form.adminEmailAddress }}</dd></div>
        <div><dt class="text-xs text-ink-faint">Default / billing currency</dt><dd class="mt-1 text-ink">{{ currencyCode(form.defaultCurrencyId) }} / {{ currencyCode(form.billing.currencyId) }}</dd></div>
        <div><dt class="text-xs text-ink-faint">Account</dt><dd class="mt-1 text-ink">{{ form.isActive ? 'Active' : 'Suspended' }} · {{ form.requireTwoFactorAuth ? '2FA required' : 'Standard sign-in' }}</dd></div>
      </dl>
      <div class="border-t border-line pt-4">
        <h3 class="text-xs font-semibold text-ink-soft">Selected modules ({{ selectedModules.length }})</h3>
        <p v-if="!selectedModules.length" class="mt-2 text-xs text-ink-faint">No modules selected; the tenant will be created without module access.</p>
        <ul v-else class="mt-3 space-y-2">
          <li v-for="key in selectedModules" :key="key" class="flex flex-wrap justify-between gap-2 rounded-lg bg-canvas px-3 py-2 text-xs">
            <span class="font-medium text-ink">{{ accountModules[key] }}</span>
            <span class="text-ink-soft">{{ modules[key].fee }} {{ currencyCode(form.billing.currencyId) }} · {{ cycleOptions.find((option) => option.value === modules[key].billingCycle)?.label || 'Not configured' }}</span>
          </li>
        </ul>
      </div>
      <p class="rounded-lg bg-amber-50 p-3 text-xs text-amber-900 dark:bg-amber-950 dark:text-amber-100">A temporary administrator password will be generated and displayed once after the transaction commits.</p>
    </section>

    <div class="flex items-center justify-between gap-3 border-t border-line pt-4">
      <BaseButton v-if="currentStep > 0" variant="secondary" :disabled="busy" @click="back">Back</BaseButton>
      <span v-else />
      <BaseButton v-if="currentStep < steps.length - 1" :disabled="busy" @click="next">{{ currentStep === 2 ? 'Review' : 'Continue' }}</BaseButton>
      <BaseButton v-else type="submit" :loading="busy" :disabled="busy || currencyLoading || !!currencyError">{{ busy ? 'Creating…' : 'Create tenant' }}</BaseButton>
    </div>
  </form>
</template>
