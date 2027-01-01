<script setup lang="ts">
import { Check, Pencil, X } from '@lucide/vue'

// Payroll posting accounts: the eleven GL accounts the payroll journal needs.
// The page mirrors the Default GL Numbers catalog (unit selector, summary
// cards, sectioned mapping list, one picker dialog) but presents only the
// payroll fields, so the "0 of 11 payroll posting accounts are mapped"
// warning on the Process Pay wizard has a dedicated fix surface.

interface PostingAccountRow {
  key: string
  label: string
  accountId: string
  accountName: string
  accountNumber: string
  mapped: boolean
}
interface PostingAccountMapping {
  id: string
  version: number
  accounts: PostingAccountRow[]
}
interface MappingOption {
  value: string
  label: string
}
interface PostingField {
  key: string
  label: string
  hint: string
}
interface PostingSection {
  title: string
  description: string
  fields: PostingField[]
}

const request = useRequestFetch()
const { businessId } = useActiveBusiness()
const mapping = ref<PostingAccountMapping | null>(null)
const units = ref<{ id: string; name: string; code: string; isActive: boolean }[]>([])
const unitId = useState<string>('ledger-accounting-unit', () => '')
const accountOptions = ref<MappingOption[]>([])
const loading = ref(true), saving = ref(false), loaded = ref(false), loadError = ref('')
const showForm = ref(false), saveError = ref('')
const draft = reactive<Record<string, string>>({})
let loadVersion = 0

const errorMessage = (e: any) => e?.data?.statusMessage || 'Request failed. Please retry.'

// Mirrors kAccountSpecs in PayrollProcessingService.cc — the journal debits
// the expense accounts and credits the payables/receivables and clearing.
const postingSections: PostingSection[] = [
  {
    title: 'Expense accounts',
    description: 'Debited with what the business owes for the period’s work.',
    fields: [
      { key: 'salaryExpense', label: 'Salary expense', hint: 'Basic salaries for the period' },
      { key: 'allowanceExpense', label: 'Allowances & overtime expense', hint: 'Taxable and non-taxable allowances plus overtime' },
      { key: 'employerContributionExpense', label: 'Employer contribution expense', hint: 'Employer SSNIT, provident fund and superannuation' },
    ],
  },
  {
    title: 'Statutory payables',
    description: 'Credited with amounts owed to the revenue authority and schemes.',
    fields: [
      { key: 'payePayable', label: 'PAYE payable', hint: 'Graduated income tax withheld' },
      { key: 'ssnitPayable', label: 'SSNIT payable', hint: 'Employee and employer social security' },
      { key: 'pensionPayable', label: 'Pension payable', hint: 'Provident fund, second provident fund and superannuation' },
    ],
  },
  {
    title: 'Deductions & recoveries',
    description: 'Credited with third-party deductions and staff recoveries.',
    fields: [
      { key: 'deductionsPayable', label: 'Other deductions payable', hint: 'Voluntary and one-time deductions remitted to third parties' },
      { key: 'loansReceivable', label: 'Staff loans receivable', hint: 'Loan recoveries from net pay' },
      { key: 'advancesReceivable', label: 'Salary advances receivable', hint: 'Approved salary advances recovered this period' },
    ],
  },
  {
    title: 'Net pay & float',
    description: 'Clears the salaries the float account pays out.',
    fields: [
      { key: 'netPayPayable', label: 'Net pay payable', hint: 'The net salaries owed to employees' },
      { key: 'floatClearing', label: 'Float clearing account', hint: 'Settles the salary float when payouts complete' },
    ],
  },
]
const postingFields = postingSections.flatMap((section) => section.fields)

const mappedCount = computed(() =>
  mapping.value ? mapping.value.accounts.filter((row) => row.mapped).length : 0,
)
const sectionMappedCount = (section: PostingSection) =>
  mapping.value
    ? section.fields.filter((field) =>
        mapping.value!.accounts.find((row) => row.key === field.key)?.mapped,
      ).length
    : 0

function rowFor(key: string): PostingAccountRow | undefined {
  return mapping.value?.accounts.find((row) => row.key === key)
}
function mappingLabel(key: string): string {
  const row = rowFor(key)
  if (!row?.mapped) return 'Not mapped'
  return row.accountNumber
    ? `${row.accountNumber} · ${row.accountName}`
    : row.accountName || `Unavailable reference · ${row.accountId}`
}
function optionLabelFor(value: string): string {
  return accountOptions.value.find((option) => option.value === value)?.label || ''
}

async function loadUnits() {
  try {
    const all: typeof units.value = []
    for (let pageNo = 1; ; pageNo++) {
      const r = await request<{ data: typeof units.value; totalPages: number }>('/api/ledger/accounting-units', { query: { pageNo, pageSize: 200 } })
      all.push(...r.data); if (pageNo >= r.totalPages || !r.data.length) break
      if (pageNo >= 50) throw new Error('Too many accounting units')
    }
    units.value = all.filter(u => u.isActive)
    if (unitId.value && !units.value.some(u => u.id === unitId.value)) unitId.value = ''
  } catch (e) { loadError.value = errorMessage(e) }
}

async function loadMapping() {
  const version = ++loadVersion, unit = unitId.value
  mapping.value = null; loaded.value = false; loadError.value = ''; showForm.value = false
  if (!unit) { loading.value = false; return }
  loading.value = true
  try {
    const [rows, options] = await Promise.all([
      request<PostingAccountMapping>('/api/payroll-processing/posting-accounts', { query: { accountingUnitId: unit } }),
      request<{ account: MappingOption[]; bank: MappingOption[]; category: MappingOption[] }>('/api/ledger/default-gl-numbers/options', { query: { accountingUnitId: unit } }),
    ])
    if (version !== loadVersion) return
    mapping.value = {
      id: rows?.id || '',
      version: Number(rows?.version || 0),
      accounts: postingFields.map((field) => {
        const row = (Array.isArray(rows?.accounts) ? rows.accounts : []).find((item) => item.key === field.key)
        return {
          key: field.key,
          label: field.label,
          accountId: row?.accountId || '',
          accountName: row?.accountName || '',
          accountNumber: row?.accountNumber || '',
          mapped: Boolean(row?.mapped),
        }
      }),
    }
    // GL account choices come from the ledger default-GL options endpoint;
    // the backend still re-validates every account on save.
    accountOptions.value = [...(options?.account || [])].sort((a, b) => a.label.localeCompare(b.label))
    loaded.value = true
  } catch (e) { if (version === loadVersion) loadError.value = errorMessage(e) }
  finally { if (version === loadVersion) loading.value = false }
}

watch(unitId, () => { void loadMapping() })
onMounted(async () => { await loadUnits(); if (unitId.value) await loadMapping() })
onUnmounted(() => { loadVersion++ })

function openEditor() {
  if (!loaded.value || loading.value || saving.value) return
  saveError.value = ''
  for (const field of postingFields) draft[field.key] = rowFor(field.key)?.accountId || ''
  showForm.value = true
}

function unavailableText(key: string): string | undefined {
  const current = draft[key]
  return current && !accountOptions.value.some((option) => option.value === current)
    ? `Unavailable reference · ${current}`
    : undefined
}

async function saveMapping() {
  if (saving.value || !loaded.value) return
  saveError.value = ''
  saving.value = true
  try {
    const accounts = Object.fromEntries(postingFields.map((field) => [field.key, draft[field.key] || '']))
    const saved = await request<PostingAccountMapping>('/api/payroll-processing/posting-accounts', {
      method: 'PUT',
      body: { accounts },
      query: { accountingUnitId: unitId.value },
    })
    mapping.value = {
      id: saved?.id || mapping.value?.id || '',
      version: Number(saved?.version || 0),
      accounts: (Array.isArray(saved?.accounts) ? saved.accounts : []).length
        ? saved.accounts
        : mapping.value!.accounts.map((row) => ({ ...row, accountId: accounts[row.key] || '', mapped: Boolean(accounts[row.key]) })),
    }
    showForm.value = false
  } catch (e) { saveError.value = errorMessage(e) }
  finally { saving.value = false }
}
</script>

<template>
  <div class="space-y-6">
    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">Payroll <span class="mx-1 text-slate-300">/</span> Process pay</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">Payroll posting accounts</h1>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">Map the eleven GL accounts the payroll journal uses. Posting a pay run needs every account the run touches — expense accounts, statutory payables, recoveries, net pay and the float clearing account.</p>
      </div>
      <button type="button" :disabled="saving || !loaded || loading" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm shadow-brand-900/15 hover:bg-brand-800" @click="openEditor"><Pencil v-if="mappedCount" :size="14" /><Check v-else :size="15" />{{ mappedCount ? 'Edit mapping' : 'Map posting accounts' }}</button>
    </section>

    <section class="flex flex-wrap items-end gap-3 rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-800 dark:bg-[#15201e]">
      <label class="min-w-[240px] text-xs font-semibold text-slate-600 dark:text-slate-300">Accounting unit<select v-model="unitId" :disabled="loading || saving" class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm dark:border-slate-700"><option value="">Select an accounting unit</option><option v-for="unit in units" :key="unit.id" :value="unit.id">{{ unit.code }} · {{ unit.name }}</option></select></label>
      <button type="button" :disabled="loading || saving" class="rounded-lg border border-slate-200 px-3 py-2 text-xs dark:border-slate-700" @click="unitId ? loadMapping() : loadUnits()">Refresh</button>
      <p class="text-xs text-slate-400">One mapping per accounting unit. Every choice must be a live, active, manually postable GL account.</p>
    </section>
    <p v-if="loading" role="status" class="text-sm text-slate-400">Loading payroll posting accounts…</p>
    <p v-if="loadError" role="alert" class="rounded-lg bg-rose-50 p-3 text-xs text-rose-700">{{ loadError }}</p>

    <section v-if="loaded" class="grid gap-3 sm:grid-cols-3">
      <article class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Accounts mapped</p>
        <p class="mt-2 text-2xl font-semibold tracking-tight text-slate-900 dark:text-white">{{ mappedCount }} <span class="text-sm font-medium text-slate-400">/ {{ postingFields.length }}</span></p>
        <p class="mt-1 text-[11px] text-slate-400">Posting a run needs all eleven</p>
      </article>
      <article class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Expense &amp; statutory accounts</p>
        <p class="mt-2 text-2xl font-semibold tracking-tight text-slate-900 dark:text-white">{{ sectionMappedCount(postingSections[0]) + sectionMappedCount(postingSections[1]) }} <span class="text-sm font-medium text-slate-400">/ 6</span></p>
        <p class="mt-1 text-[11px] text-slate-400">Salary, allowances, employer cost, PAYE, SSNIT, pension</p>
      </article>
      <article class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]">
        <p class="text-[11px] font-medium text-slate-500 dark:text-slate-400">Recoveries &amp; clearing</p>
        <p class="mt-2 text-2xl font-semibold tracking-tight text-slate-900 dark:text-white">{{ sectionMappedCount(postingSections[2]) + sectionMappedCount(postingSections[3]) }} <span class="text-sm font-medium text-slate-400">/ 5</span></p>
        <p class="mt-1 text-[11px] text-slate-400">Deductions, loans, advances, net pay, float clearing</p>
      </article>
    </section>

    <section v-if="loaded && mapping" class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-[0_1px_2px_rgba(15,23,42,0.03)] dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-5 py-4 sm:flex-row sm:items-center dark:border-slate-800">
        <div>
          <div class="flex flex-wrap items-center gap-2">
            <h2 class="text-sm font-semibold text-slate-900 dark:text-white">Payroll journal mapping</h2>
            <span :class="['rounded-full px-2 py-1 text-[10px] font-semibold', mappedCount === postingFields.length ? 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/30 dark:text-emerald-300' : 'bg-amber-50 text-amber-700 dark:bg-amber-900/30 dark:text-amber-300']">{{ mappedCount === postingFields.length ? 'Ready to post' : `${postingFields.length - mappedCount} still to map` }}</span>
          </div>
          <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">One active, manually postable GL account per line. The journal preview refuses to post while any used account is missing.</p>
        </div>
        <div class="flex items-center gap-2">
          <button type="button" :disabled="saving" class="inline-flex h-9 items-center gap-1.5 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="openEditor"><Pencil :size="13" /> Edit</button>
        </div>
      </div>
      <div class="grid gap-4 p-4 md:grid-cols-2 md:p-5">
        <section v-for="section in postingSections" :key="section.title" class="rounded-xl border border-slate-200/80 p-4 dark:border-slate-800">
          <div class="mb-3">
            <h3 class="text-xs font-semibold text-slate-800 dark:text-slate-100">{{ section.title }}</h3>
            <p class="mt-1 text-[10px] leading-relaxed text-slate-400">{{ section.description }}</p>
          </div>
          <dl class="divide-y divide-slate-100 dark:divide-slate-800">
            <div v-for="field in section.fields" :key="field.key" class="flex items-start justify-between gap-3 py-2.5 first:pt-0 last:pb-0">
              <dt class="min-w-0"><p class="text-[11px] text-slate-500 dark:text-slate-400">{{ field.label }}</p><p class="mt-0.5 text-[10px] text-slate-400">{{ field.hint }}</p></dt>
              <dd :class="['max-w-[58%] text-right text-[11px] font-medium', rowFor(field.key)?.mapped ? 'text-slate-800 dark:text-slate-200' : 'text-amber-700 dark:text-amber-300']">{{ mappingLabel(field.key) }}</dd>
            </div>
          </dl>
        </section>
      </div>
      <div class="flex flex-col justify-between gap-2 border-t border-slate-100 px-5 py-3 text-[10px] text-slate-400 sm:flex-row dark:border-slate-800">
        <span>Posting accounts are validated on save: live, active, manually postable and not a control account.</span>
        <NuxtLink to="/payroll/process/run-payroll" class="font-semibold text-brand-700 hover:underline dark:text-brand-300">Back to Process Pay →</NuxtLink>
      </div>
    </section>

    <div v-if="showForm" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/50 p-3 backdrop-blur-[2px] sm:p-5" role="presentation" @click.self="!saving && (showForm = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="posting-accounts-form-title" class="flex h-[calc(100dvh-3rem)] max-h-[900px] w-full max-w-[1020px] flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]">
        <header class="flex shrink-0 items-start justify-between gap-4 border-b border-slate-100 px-5 py-4 dark:border-slate-800 sm:px-6">
          <div><h2 id="posting-accounts-form-title" class="text-lg font-semibold text-slate-900 dark:text-white">Payroll posting accounts</h2><p class="mt-1 text-xs text-slate-500">Choose a GL account for each payroll journal line. Accounts must be live, active, manually postable and not control accounts.</p></div>
          <button type="button" :disabled="saving" class="rounded-lg p-2 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" aria-label="Close dialog" @click="showForm = false"><X :size="17" /></button>
        </header>
        <form class="flex min-h-0 flex-1 flex-col overflow-hidden" @submit.prevent="saveMapping">
          <div class="min-h-0 flex-1 overflow-y-auto overscroll-contain">
            <fieldset :disabled="saving" class="min-w-0 space-y-4 p-4 sm:p-6">
              <section v-for="section in postingSections" :key="section.title" class="rounded-xl border border-slate-200/80 p-4 dark:border-slate-800">
                <div class="mb-3"><h3 class="text-xs font-semibold text-slate-800 dark:text-slate-100">{{ section.title }}</h3><p class="mt-1 text-[10px] text-slate-400">{{ section.description }}</p></div>
                <div class="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
                  <div v-for="field in section.fields" :key="field.key" class="min-w-0">
                    <AccountControlPicker show-label portal class="min-w-0" :label="field.label" kind="accounts" :model-value="draft[field.key]" :options="accountOptions.map(option => ({ id: option.value, label: option.label, type: 'GL accounts' }))" :disabled="saving" empty-label="Not mapped" :unavailable-text="unavailableText(field.key)" @update:model-value="value => { draft[field.key] = value }" />
                    <p class="mt-1 text-[10px] text-slate-400">{{ field.hint }}</p>
                  </div>
                </div>
              </section>
              <p v-if="saveError" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ saveError }}</p>
            </fieldset>
          </div>
          <footer class="flex shrink-0 items-center justify-between gap-3 border-t border-slate-100 bg-white px-5 py-3 dark:border-slate-800 dark:bg-[#172321] sm:px-6">
            <p class="hidden text-[10px] text-slate-400 sm:block">The payroll journal preview and post re-check this mapping server-side.</p>
            <div class="ml-auto flex gap-2">
              <button type="button" :disabled="saving" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="showForm = false">Cancel</button>
              <button type="submit" :disabled="saving" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white hover:bg-brand-800"><Check :size="14" />{{ saving ? 'Saving…' : 'Save mapping' }}</button>
            </div>
          </footer>
        </form>
      </section>
    </div>
  </div>
</template>
