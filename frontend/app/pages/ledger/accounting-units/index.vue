<script setup lang="ts">
import { Plus, Pencil, Trash2, X, RefreshCw, Search, Archive, Rocket, ShieldCheck, Check } from '@lucide/vue'
definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Accounting Units' })
interface IndustryClassification { id: string; code: string; name: string }
interface AccountingUnit { id: string; code: string; name: string; baseCurrencyId: string; industryClassificationId: string; industryClassification?: IndustryClassification | null; timeZone: string; fiscalYearStartMonth: number; isActive: boolean; allowedUserIds?: string[] }
interface SystemUser { id: string; username: string; name?: string; firstName?: string; lastName?: string; email?: string; isActive?: boolean }
interface Currency { id: string; code: string; name: string }
const request = useRequestFetch()
const router = useRouter()
const toast = useToast()
const units = ref<AccountingUnit[]>([])
const currencies = ref<Currency[]>([])
const classifications = ref<IndustryClassification[]>([])
const classificationError = ref('')
const page = ref(1), total = ref(0), totalPages = ref(0), search = ref(''), query = ref('')
const loading = ref(true), saving = ref(false), currencyLoading = ref(true)
const loadError = ref(''), currencyError = ref(''), formError = ref(''), deleteError = ref('')
const showForm = ref(false), editingId = ref<string | null>(null), deleteTarget = ref<AccountingUnit | null>(null)
const archiveTarget = ref<AccountingUnit | null>(null), archiveError = ref('')
const permissionsDialog = ref(false), permissionsUnit = ref<AccountingUnit | null>(null), systemUsers = ref<SystemUser[]>([])
const selectedUserIds = ref<Set<string>>(new Set()), permissionsLoading = ref(false), permissionsSaving = ref(false), permissionsError = ref(''), userSearch = ref('')
const form = reactive({ code: '', name: '', baseCurrencyId: '', industryClassificationId: '', timeZone: 'UTC', fiscalYearStartMonth: 1, isActive: true })
const months = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December']
const timeZones = ['UTC', 'Africa/Accra', 'Africa/Lagos', 'Africa/Johannesburg', 'Europe/London', 'America/New_York', 'Asia/Dubai']
let version = 0
let debounce: ReturnType<typeof setTimeout> | undefined
const errorMessage = (error: any) => error?.data?.statusMessage || error?.message || 'Request failed. Please retry.'
const currencyName = (id: string) => currencies.value.find(currency => currency.id === id)?.code || 'Unavailable currency'
const classificationName = (unit: AccountingUnit) => unit.industryClassification?.name || classifications.value.find(item => item.id === unit.industryClassificationId)?.name || 'Not linked'
async function loadUnits() {
  const current = ++version
  loading.value = true; loadError.value = ''
  try {
    const result = await request<any>('/api/ledger/accounting-units', { query: { pageNo: page.value, pageSize: 20, query: query.value } })
    if (current !== version) return
    units.value = result.data; total.value = result.totalCount; totalPages.value = result.totalPages
    if (page.value > Math.max(1, totalPages.value)) page.value = Math.max(1, totalPages.value)
  } catch (error) { if (current === version) { units.value = []; loadError.value = errorMessage(error) } }
  finally { if (current === version) loading.value = false }
}
async function loadClassifications() {
  classificationError.value = ''
  try {
    const result = await request<{ data: IndustryClassification[] }>('/api/shared/industry-classifications', { query: { pageNo: 1, pageSize: 100, query: '' } })
    classifications.value = (result.data || []).filter(item => (item as any).isActive !== false)
  } catch (error) { classificationError.value = errorMessage(error) }
}
async function loadCurrencies() {
  currencyLoading.value = true; currencyError.value = ''
  try { currencies.value = await request('/api/ledger/accounting-unit-currencies') }
  catch (error) { currencyError.value = errorMessage(error) }
  finally { currencyLoading.value = false }
}
watch(search, value => {
  clearTimeout(debounce)
  debounce = setTimeout(() => { query.value = value.trim(); page.value = 1 }, 300)
})
watch([page, query], () => { void loadUnits() })
onMounted(() => { void loadUnits(); void loadCurrencies(); void loadClassifications() })
onUnmounted(() => { clearTimeout(debounce); version++ })
function openCreate() {
  editingId.value = null; formError.value = ''
  Object.assign(form, { code: '', name: '', baseCurrencyId: currencies.value[0]?.id || '', industryClassificationId: classifications.value[0]?.id || '', timeZone: 'UTC', fiscalYearStartMonth: 1, isActive: true })
  showForm.value = true
}
async function openEdit(id: string) {
  if (saving.value) return
  saving.value = true; loadError.value = ''; formError.value = ''
  try {
    const unit = await request<AccountingUnit>(`/api/ledger/accounting-units/${id}`)
    editingId.value = id
    Object.assign(form, { code: unit.code, name: unit.name, baseCurrencyId: unit.baseCurrencyId, industryClassificationId: unit.industryClassificationId || '', timeZone: unit.timeZone, fiscalYearStartMonth: unit.fiscalYearStartMonth, isActive: unit.isActive })
    showForm.value = true
  } catch (error) { loadError.value = errorMessage(error) }
  finally { saving.value = false }
}
async function saveUnit() {
  if (saving.value) return
  formError.value = ''
  if (!form.industryClassificationId) { formError.value = 'Select the industry classification this business belongs to.'; return }
  try { new Intl.DateTimeFormat('en', { timeZone: form.timeZone.trim() }).format() }
  catch { formError.value = 'Enter a valid IANA time zone.'; return }
  saving.value = true
  try {
    const body = { ...form, code: form.code.trim(), name: form.name.trim(), timeZone: form.timeZone.trim() }
    if (editingId.value) await request(`/api/ledger/accounting-units/${editingId.value}`, { method: 'PUT', body })
    else await request('/api/ledger/accounting-units', { method: 'POST', body })
    showForm.value = false
    await loadUnits()
  } catch (error) { formError.value = errorMessage(error) }
  finally { saving.value = false }
}
async function openPermissions(unit: AccountingUnit) {
  permissionsUnit.value = unit
  permissionsDialog.value = true
  permissionsLoading.value = true
  permissionsError.value = ''
  userSearch.value = ''
  selectedUserIds.value = new Set(unit.allowedUserIds || [])
  try {
    const res = await request<{
      unitId: string
      unitCode: string
      unitName: string
      allowedUserIds: string[]
      users: SystemUser[]
    }>(`/api/ledger/accounting-units/${unit.id}/permissions`)
    systemUsers.value = res.users || []
    selectedUserIds.value = new Set(res.allowedUserIds || [])
  } catch (error) {
    permissionsError.value = errorMessage(error)
  } finally {
    permissionsLoading.value = false
  }
}
const filteredUsers = computed(() => {
  const q = userSearch.value.trim().toLowerCase()
  if (!q) return systemUsers.value
  return systemUsers.value.filter((u) => {
    const fullName = (u.name || `${u.firstName || ''} ${u.lastName || ''}`).toLowerCase()
    return fullName.includes(q) || u.username.toLowerCase().includes(q) || (u.email && u.email.toLowerCase().includes(q))
  })
})
function toggleUser(id: string) {
  const next = new Set(selectedUserIds.value)
  if (next.has(id)) next.delete(id)
  else next.add(id)
  selectedUserIds.value = next
}
function selectAllUsers() {
  const next = new Set(selectedUserIds.value)
  for (const u of filteredUsers.value) next.add(u.id)
  selectedUserIds.value = next
}
function deselectAllUsers() {
  const next = new Set(selectedUserIds.value)
  for (const u of filteredUsers.value) next.delete(u.id)
  selectedUserIds.value = next
}
async function savePermissions() {
  if (!permissionsUnit.value || permissionsSaving.value) return
  permissionsSaving.value = true
  permissionsError.value = ''
  try {
    const allowedUserIds = Array.from(selectedUserIds.value)
    await request(`/api/ledger/accounting-units/${permissionsUnit.value.id}/permissions`, {
      method: 'PUT',
      body: { allowedUserIds },
    })
    const target = units.value.find((u) => u.id === permissionsUnit.value!.id)
    if (target) target.allowedUserIds = allowedUserIds
    permissionsDialog.value = false
  } catch (error) {
    permissionsError.value = errorMessage(error)
  } finally {
    permissionsSaving.value = false
  }
}
async function archiveUnit() {
  if (!archiveTarget.value || saving.value) return
  saving.value = true; archiveError.value = ''
  try {
    await request(`/api/ledger/accounting-units/${archiveTarget.value.id}/archive`, { method: 'POST' })
    toast.success('Business archived', `${archiveTarget.value.code} · ${archiveTarget.value.name} is frozen: open periods were closed and new postings are blocked.`)
    archiveTarget.value = null
    await loadUnits()
  } catch (error) { archiveError.value = errorMessage(error) }
  finally { saving.value = false }
}
async function deleteUnit() {
  if (!deleteTarget.value || saving.value) return
  saving.value = true; deleteError.value = ''
  try {
    await request(`/api/ledger/accounting-units/${deleteTarget.value.id}`, { method: 'DELETE' })
    deleteTarget.value = null
    await loadUnits()
  } catch (error) { deleteError.value = errorMessage(error) }
  finally { saving.value = false }
}
</script>

<template>
  <div class="space-y-6">
    <header class="flex flex-wrap items-end justify-between gap-4">
      <div>
        <p class="text-xs text-slate-500">General Ledger</p>
        <h1 class="mt-2 text-3xl font-semibold text-slate-900 dark:text-white">Accounting Units</h1>
        <p class="mt-2 max-w-2xl text-sm text-slate-500">Manage your tenant's accounting units, base currencies, fiscal years and activation status.</p>
      </div>
      <div class="flex flex-wrap gap-3">
        <button :disabled="saving" class="inline-flex items-center gap-2 rounded-lg border border-slate-300 px-4 py-2.5 text-sm font-semibold text-slate-700 disabled:opacity-50 dark:border-slate-600 dark:text-slate-200" @click="router.push('/ledger/accounting-units/provision')"><Rocket :size="16" /> Provision business</button>
        <button :disabled="saving || currencyLoading || !currencies.length" class="inline-flex items-center gap-2 rounded-lg bg-brand-700 px-4 py-2.5 text-sm font-semibold text-white disabled:opacity-50" @click="openCreate"><Plus :size="16" /> New accounting unit</button>
      </div>
    </header>
    <p v-if="currencyError" role="alert" class="rounded-lg bg-amber-50 p-3 text-sm text-amber-800">{{ currencyError }} <button class="underline" @click="loadCurrencies">Retry currencies</button></p>
    <p v-else-if="!currencyLoading && !currencies.length" class="rounded-lg bg-amber-50 p-3 text-sm text-amber-800">No active base currencies are available. Ask your administrator to configure the currency catalog before creating units.</p>
    <p v-if="loadError" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ loadError }}</p>
    <section class="overflow-hidden rounded-xl border border-slate-200 bg-white dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-wrap items-center justify-between gap-3 border-b border-slate-100 p-4 dark:border-slate-800">
        <label class="flex items-center gap-2"><Search :size="16" class="text-slate-400" /><input v-model="search" aria-label="Search accounting units" type="search" placeholder="Search code or name…" class="rounded-lg border border-slate-200 bg-transparent px-3 py-2 text-sm dark:border-slate-700" /></label>
        <button :disabled="loading || saving" class="inline-flex items-center gap-2 text-sm text-brand-700 disabled:opacity-50" @click="loadUnits"><RefreshCw :size="15" /> Refresh</button>
      </div>
      <div class="overflow-x-auto">
        <table class="w-full min-w-[800px] text-left text-sm">
          <thead class="bg-slate-50 text-xs uppercase text-slate-500 dark:bg-slate-900"><tr><th class="p-4">Code / name</th><th class="p-4">Base currency</th><th class="p-4">Industry classification</th><th class="p-4">Time zone</th><th class="p-4">Fiscal year starts</th><th class="p-4">Status</th><th class="p-4 text-right">Actions</th></tr></thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-if="loading"><td colspan="6" class="p-8 text-center" role="status">Loading accounting units…</td></tr>
            <tr v-for="unit in loading ? [] : units" :key="unit.id">
              <td class="p-4"><strong>{{ unit.code }}</strong><p class="mt-1 text-slate-500">{{ unit.name }}</p><span v-if="unit.allowedUserIds && unit.allowedUserIds.length" class="mt-1.5 inline-flex items-center gap-1 rounded-full bg-brand-50 px-2 py-0.5 text-[10px] font-medium text-brand-700 dark:bg-brand-950 dark:text-brand-300" :title="`${unit.allowedUserIds.length} user(s) permitted to work in this business`"><ShieldCheck :size="11" />{{ unit.allowedUserIds.length }} user{{ unit.allowedUserIds.length === 1 ? '' : 's' }}</span></td>
              <td class="p-4">{{ currencyName(unit.baseCurrencyId) }}</td><td class="p-4">{{ classificationName(unit) }}</td><td class="p-4">{{ unit.timeZone }}</td><td class="p-4">{{ months[unit.fiscalYearStartMonth - 1] }}</td>
              <td class="p-4"><span :class="unit.isActive ? 'text-emerald-700' : 'text-slate-500'">{{ unit.isActive ? 'Active' : 'Inactive' }}</span></td>
              <td class="p-4 text-right"><button :disabled="saving" class="rounded-lg p-2 text-slate-500 hover:bg-slate-100 disabled:opacity-50" aria-label="Set user permissions for accounting unit" title="Set which users may work in this business" @click="permissionsError = ''; openPermissions(unit)"><ShieldCheck :size="16" /></button><button v-if="unit.isActive" :disabled="saving" class="rounded-lg p-2 text-slate-500 hover:bg-slate-100 disabled:opacity-50" aria-label="Archive accounting unit" title="Archive: freeze the business and close its open periods" @click="archiveError = ''; archiveTarget = unit"><Archive :size="16" /></button><button :disabled="saving" class="rounded-lg p-2 text-slate-500 hover:bg-slate-100 disabled:opacity-50" aria-label="Edit accounting unit" @click="openEdit(unit.id)"><Pencil :size="16" /></button><button :disabled="saving" class="rounded-lg p-2 text-rose-600 hover:bg-rose-50 disabled:opacity-50" aria-label="Delete accounting unit" @click="deleteError = ''; deleteTarget = unit"><Trash2 :size="16" /></button></td>
            </tr>
            <tr v-if="!loading && !loadError && !units.length"><td colspan="6" class="p-10 text-center text-slate-500">{{ query ? 'No matching accounting units.' : 'No accounting units yet. Create your first unit to start adding account heads.' }}</td></tr>
          </tbody>
        </table>
      </div>
      <footer class="flex flex-wrap items-center justify-between gap-3 border-t border-slate-100 p-4 text-xs text-slate-500 dark:border-slate-800">
        <span>{{ total }} units · Page {{ page }} of {{ Math.max(1, totalPages) }}</span>
        <div class="flex gap-3"><button :disabled="loading || saving || page <= 1" class="disabled:opacity-40" @click="page--">Previous</button><button :disabled="loading || saving || page >= totalPages" class="disabled:opacity-40" @click="page++">Next</button></div>
        <NuxtLink to="/ledger/account-heads" class="font-semibold text-brand-700 hover:underline">Continue to Account Heads →</NuxtLink>
      </footer>
    </section>

    <div v-if="showForm" class="fixed inset-0 z-[70] flex items-center justify-center overflow-y-auto bg-slate-950/40 p-4 backdrop-blur-sm" @click.self="!saving && (showForm = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="unit-form-title" class="w-full max-w-xl rounded-2xl bg-white p-6 shadow-xl dark:bg-[#172321]">
        <header class="flex justify-between gap-4"><h2 id="unit-form-title" class="text-xl font-semibold">{{ editingId ? 'Edit accounting unit' : 'New accounting unit' }}</h2><button :disabled="saving" aria-label="Close dialog" @click="showForm = false"><X :size="20" /></button></header>
        <form class="mt-5" @submit.prevent="saveUnit"><fieldset :disabled="saving" class="space-y-4">
          <div class="grid gap-4 sm:grid-cols-2"><label class="block text-sm">Code<input v-model="form.code" required maxlength="40" class="mt-1 w-full rounded-lg border bg-transparent px-3 py-2" placeholder="HQ" /></label><label class="block text-sm">Name<input v-model="form.name" required maxlength="160" class="mt-1 w-full rounded-lg border bg-transparent px-3 py-2" placeholder="Head office" /></label></div>
          <label class="block text-sm">Base currency<select v-model="form.baseCurrencyId" required class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-900"><option value="" disabled>Select a currency</option><option v-if="form.baseCurrencyId && !currencies.some(c => c.id === form.baseCurrencyId)" :value="form.baseCurrencyId" disabled>Current currency is inactive/unavailable</option><option v-for="currency in currencies" :key="currency.id" :value="currency.id">{{ currency.code }} — {{ currency.name }}</option></select></label>
          <label class="block text-sm">Industry classification<select v-model="form.industryClassificationId" required class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-900"><option value="" disabled>Select a classification</option><option v-if="form.industryClassificationId && !classifications.some(item => item.id === form.industryClassificationId)" :value="form.industryClassificationId" disabled>Current classification is unavailable</option><option v-for="classification in classifications" :key="classification.id" :value="classification.id">{{ classification.name }}</option></select><span class="mt-1 block text-[11px] text-slate-500">Selects the Annual Report &amp; Financial Statements template for this business.</span></label>
          <p v-if="editingId" class="text-xs text-slate-500">The base currency cannot be changed after this unit has ledger dependencies.</p>
          <label class="block text-sm">IANA time zone<input v-model="form.timeZone" required maxlength="80" list="unit-time-zones" class="mt-1 w-full rounded-lg border bg-transparent px-3 py-2" placeholder="Africa/Accra" /><datalist id="unit-time-zones"><option v-for="zone in timeZones" :key="zone" :value="zone" /></datalist></label>
          <label class="block text-sm">Fiscal year start month<select v-model.number="form.fiscalYearStartMonth" class="mt-1 w-full rounded-lg border bg-white px-3 py-2 dark:bg-slate-900"><option v-for="(month, index) in months" :key="month" :value="index + 1">{{ month }}</option></select></label>
          <label class="flex items-center gap-2 text-sm"><input v-model="form.isActive" type="checkbox" /> Active (available for Account Heads)</label>
          <p v-if="formError" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ formError }}</p>
          <footer class="flex justify-end gap-3 border-t pt-4"><button type="button" class="rounded-lg border px-4 py-2 text-sm" @click="showForm = false">Cancel</button><button type="submit" :disabled="saving || !currencies.length" class="rounded-lg bg-brand-700 px-4 py-2 text-sm font-semibold text-white disabled:opacity-50">{{ saving ? 'Saving…' : editingId ? 'Save changes' : 'Create accounting unit' }}</button></footer>
        </fieldset></form>
      </section>
    </div>
    <div v-if="archiveTarget" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4" @click.self="!saving && (archiveTarget = null)">
      <section role="dialog" aria-modal="true" aria-labelledby="unit-archive-title" class="w-full max-w-md rounded-2xl bg-white p-6 dark:bg-[#172321]">
        <h2 id="unit-archive-title" class="text-lg font-semibold">Archive {{ archiveTarget.code }} · {{ archiveTarget.name }}?</h2>
        <p class="mt-3 text-sm text-slate-500">The business is deactivated and every open accounting period is closed, so no new postings can be made. History and reports stay available; reactivate the business and reopen periods deliberately to resume.</p>
        <p v-if="archiveError" role="alert" class="mt-3 text-sm text-rose-600">{{ archiveError }}</p>
        <footer class="mt-5 flex justify-end gap-3 border-t pt-4">
          <button type="button" class="rounded-lg border px-4 py-2 text-sm" :disabled="saving" @click="archiveTarget = null">Cancel</button>
          <button type="button" class="rounded-lg bg-brand-700 px-4 py-2 text-sm font-semibold text-white disabled:opacity-50" :disabled="saving" @click="archiveUnit">{{ saving ? 'Archiving…' : 'Archive business' }}</button>
        </footer>
      </section>
    </div>
    <div v-if="deleteTarget" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4" @click.self="!saving && (deleteTarget = null)">
      <section role="dialog" aria-modal="true" aria-labelledby="unit-delete-title" class="w-full max-w-md rounded-2xl bg-white p-6 dark:bg-[#172321]">
        <h2 id="unit-delete-title" class="text-xl font-semibold">Delete accounting unit?</h2><p class="mt-3 text-sm text-slate-500">Soft-delete {{ deleteTarget.code }} — {{ deleteTarget.name }}? Units with live ledger dependencies cannot be deleted.</p>
        <p v-if="deleteError" role="alert" class="mt-3 text-sm text-rose-600">{{ deleteError }}</p>
        <footer class="mt-5 flex justify-end gap-3"><button :disabled="saving" class="rounded-lg border px-3 py-2 text-sm" @click="deleteTarget = null">Cancel</button><button :disabled="saving" class="rounded-lg bg-rose-600 px-3 py-2 text-sm font-semibold text-white disabled:opacity-50" @click="deleteUnit">{{ saving ? 'Deleting…' : 'Delete accounting unit' }}</button></footer>
      </section>
    </div>
  </div>
    <div v-if="permissionsDialog" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm">
      <section role="dialog" aria-modal="true" aria-labelledby="unit-permissions-title" class="flex max-h-[92vh] w-full max-w-xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-xl dark:border-slate-700 dark:bg-[#172321]">
        <div class="flex items-center justify-between border-b border-slate-100 p-6 dark:border-slate-800">
          <div>
            <h2 id="unit-permissions-title" class="text-lg font-semibold text-slate-900 dark:text-white">
              Business permissions
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Set which system users may work in <strong class="text-slate-800 dark:text-slate-200">{{ permissionsUnit?.code }} · {{ permissionsUnit?.name }}</strong>. Leave everyone unselected to keep the business open to all users.
            </p>
          </div>
          <button :disabled="permissionsSaving" aria-label="Close dialog" class="rounded-lg p-1.5 text-slate-500 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800 dark:hover:text-slate-200" @click="permissionsDialog = false">
            <X :size="18" />
          </button>
        </div>
        <div class="border-b border-slate-100 bg-slate-50/50 p-4 dark:border-slate-800 dark:bg-slate-900/30">
          <div class="flex flex-col gap-3 sm:flex-row sm:items-center sm:justify-between">
            <div class="relative flex-1">
              <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
              <input v-model="userSearch" type="search" placeholder="Search system users by name, username or email…" class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-8 pr-3 text-xs outline-none focus:border-brand-500 focus:ring-1 focus:ring-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </div>
            <div class="flex items-center gap-2">
              <button type="button" :disabled="permissionsLoading || permissionsSaving || !filteredUsers.length" class="rounded border border-slate-200 bg-white px-2.5 py-1 text-xs font-medium text-slate-700 hover:bg-slate-50 disabled:opacity-40 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300" @click="selectAllUsers">Select all</button>
              <button type="button" :disabled="permissionsLoading || permissionsSaving || !selectedUserIds.size" class="rounded border border-slate-200 bg-white px-2.5 py-1 text-xs font-medium text-slate-700 hover:bg-slate-50 disabled:opacity-40 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300" @click="deselectAllUsers">Clear all</button>
            </div>
          </div>
          <div class="mt-2 flex items-center justify-between text-[11px] text-slate-500">
            <span>{{ selectedUserIds.size }} user{{ selectedUserIds.size === 1 ? '' : 's' }} selected</span>
            <span v-if="selectedUserIds.size === 0" class="text-amber-600 dark:text-amber-400">
              No users selected — the business stays open to every user
            </span>
            <span v-else class="text-brand-700 dark:text-brand-400">
              Restricted to the selected users
            </span>
          </div>
        </div>
        <div class="max-h-[380px] min-h-[220px] flex-1 overflow-y-auto p-4 sm:p-6">
          <div v-if="permissionsLoading" class="py-12 text-center text-xs text-slate-400">
            Loading system users…
          </div>
          <div v-else-if="permissionsError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 p-3 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
            {{ permissionsError }}
          </div>
          <div v-else-if="!filteredUsers.length" class="py-12 text-center text-xs text-slate-400">
            {{ userSearch ? 'No system users match your search.' : 'No system users found in this organization.' }}
          </div>
          <div v-else class="divide-y divide-slate-100 rounded-lg border border-slate-200 dark:divide-slate-800 dark:border-slate-800">
            <label v-for="user in filteredUsers" :key="user.id" class="flex cursor-pointer items-center justify-between gap-3 p-3 transition hover:bg-slate-50/80 dark:hover:bg-slate-900/40" :class="selectedUserIds.has(user.id) ? 'bg-brand-50/40 dark:bg-brand-950/20' : ''">
              <div class="flex items-center gap-3">
                <input type="checkbox" :checked="selectedUserIds.has(user.id)" class="h-4 w-4 rounded border-slate-300 text-brand-700 focus:ring-brand-500 dark:border-slate-700 dark:bg-slate-900" @change="toggleUser(user.id)" />
                <div>
                  <div class="flex items-center gap-2">
                    <span class="text-xs font-semibold text-slate-800 dark:text-slate-200">
                      {{ user.name || `${user.firstName || ''} ${user.lastName || ''}`.trim() || user.username }}
                    </span>
                    <span class="rounded bg-slate-100 px-1.5 py-0.5 font-mono text-[10px] text-slate-600 dark:bg-slate-800 dark:text-slate-400">
                      @{{ user.username }}
                    </span>
                    <span v-if="user.isActive === false" class="rounded bg-amber-50 px-1 py-0.5 text-[9px] font-medium text-amber-700 dark:bg-amber-950/50 dark:text-amber-400">
                      Inactive
                    </span>
                  </div>
                  <p v-if="user.email" class="mt-0.5 text-[11px] text-slate-500">
                    {{ user.email }}
                  </p>
                </div>
              </div>
              <span v-if="selectedUserIds.has(user.id)" class="text-[11px] font-semibold text-brand-700 dark:text-brand-400">
                Allowed
              </span>
            </label>
          </div>
        </div>
        <div class="flex items-center justify-between border-t border-slate-100 bg-slate-50/30 px-6 py-4 dark:border-slate-800 dark:bg-slate-900/20">
          <span class="text-xs text-slate-400">
            {{ selectedUserIds.size }} user{{ selectedUserIds.size === 1 ? '' : 's' }} will be saved
          </span>
          <div class="flex items-center gap-3">
            <button type="button" :disabled="permissionsSaving" class="px-3 text-xs text-slate-500 hover:text-slate-700 dark:hover:text-slate-300" @click="permissionsDialog = false">
              Cancel
            </button>
            <button type="button" :disabled="permissionsSaving || permissionsLoading" class="inline-flex items-center gap-2 rounded-lg bg-brand-700 px-4 py-2.5 text-xs font-semibold text-white hover:bg-brand-800 disabled:opacity-40" @click="savePermissions">
              <Check :size="14" />
              {{ permissionsSaving ? 'Saving…' : 'Save permissions' }}
            </button>
          </div>
        </div>
      </section>
    </div>
</template>
