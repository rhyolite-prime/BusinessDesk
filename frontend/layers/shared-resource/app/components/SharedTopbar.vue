<script setup lang="ts">
import { ArrowRight, Bell, Building2, Check, ChevronDown, LayoutGrid, LogOut, Menu, Moon, Search, Settings, Sun, X } from '@lucide/vue'
import { dashboardDateRange } from '../../../../app/features/ledger/dashboard-filters'

interface SearchNavigationItem {
  label: string
  detail: string
  to: string
}

const props = withDefaults(defineProps<{
  dark: boolean
  moduleId?: string
  moduleName?: string
  dashboardTo?: string
  pageTitle?: string
  searchItems?: SearchNavigationItem[]
}>(), {
  dark: false,
  moduleId: 'general-ledger',
  moduleName: 'General Ledger',
  dashboardTo: '/ledger',
  pageTitle: '',
  searchItems: undefined,
})
const emit = defineEmits<{ toggleMenu: []; toggleTheme: [] }>()
const route = useRoute()
const router = useRouter()
const { user, logout } = useBusinessDeskAuth()
const isLedgerWorkspace = computed(() => props.moduleId === 'general-ledger')

const searchQuery = ref('')
const searchFocused = ref(false)
const notificationsOpen = ref(false)
const userMenuOpen = ref(false)
const searchInput = ref<HTMLInputElement | null>(null)
const notificationJournals = ref<Array<{ id: string; batchNumber: string; description: string; date: string }>>([])
const notificationsLoading = ref(false)
const notificationsLoaded = ref(false)
const notificationsError = ref(false)
const notificationUnit = useState<string>('ledger-accounting-unit', () => '')
let notificationGeneration = 0
watch([notificationUnit, () => `${user.value?.accountId}:${user.value?.username}`], () => {
  notificationGeneration++
  notificationJournals.value = []
  notificationsLoaded.value = false
  notificationsLoading.value = false
  notificationsError.value = false
  notificationsOpen.value = false
})

// Global active-business switcher: one shared selection drives every module.
const { businessId, businesses, loading: businessesLoading, error: businessesError, ensureBusiness, loadBusinesses, selectBusiness, resetBusinesses } = useActiveBusiness()
const businessMenuOpen = ref(false)
const currentBusiness = computed(() => businesses.value.find(business => business.id === businessId.value))
const businessLabel = computed(() =>
  currentBusiness.value ? `${currentBusiness.value.code} · ${currentBusiness.value.name}` : 'Select business')

// Above five businesses the plain menu becomes an AccountControlPicker-style
// combobox: a search field, filtered results and arrow-key navigation.
const businessSearchThreshold = 5
const businessSearch = ref('')
const businessSearchInput = ref<HTMLInputElement | null>(null)
const businessTrigger = ref<HTMLButtonElement | null>(null)
const businessList = ref<HTMLElement | null>(null)
const businessActive = ref(0)
const searchableBusinesses = computed(() => businesses.value.length > businessSearchThreshold)
const filteredBusinesses = computed(() => {
  const terms = businessSearch.value.trim().toLowerCase().split(/\s+/).filter(Boolean)
  if (!terms.length) return businesses.value
  return businesses.value.filter(business =>
    terms.every(term => `${business.name} ${business.code}`.toLowerCase().includes(term)),
  )
})
const visibleBusinesses = computed(() =>
  searchableBusinesses.value ? filteredBusinesses.value : businesses.value)

async function toggleBusinessMenu() {
  businessMenuOpen.value = !businessMenuOpen.value
  notificationsOpen.value = false
  userMenuOpen.value = false
  searchFocused.value = false
  if (businessMenuOpen.value) {
    businessSearch.value = ''
    // Always re-read the catalog when opening so deactivations and new
    // businesses appear without a full page reload.
    void loadBusinesses()
    if (searchableBusinesses.value) {
      await nextTick() // let the search reset settle before positioning the cursor
      businessSearchInput.value?.focus({ preventScroll: true })
      businessActive.value = Math.max(0, visibleBusinesses.value.findIndex(business => business.id === businessId.value))
    }
  }
}

function chooseBusiness(id: string) {
  selectBusiness(id)
  businessMenuOpen.value = false
  businessTrigger.value?.focus({ preventScroll: true })
}

function hoverBusiness(index: number) {
  if (searchableBusinesses.value) businessActive.value = index
}

function businessMenuKeydown(event: KeyboardEvent) {
  if (event.key === 'Escape') {
    event.preventDefault()
    event.stopPropagation()
    businessMenuOpen.value = false
    businessTrigger.value?.focus({ preventScroll: true })
    return
  }
  const count = filteredBusinesses.value.length
  if (!count) return
  if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
    event.preventDefault()
    businessActive.value = Math.max(0, Math.min(count - 1,
      businessActive.value + (event.key === 'ArrowDown' ? 1 : -1)))
    void nextTick(() => {
      businessList.value
        ?.querySelector<HTMLElement>(`[data-business-index="${businessActive.value}"]`)
        ?.scrollIntoView({ block: 'nearest' })
    })
  } else if (event.key === 'Enter') {
    event.preventDefault()
    const option = filteredBusinesses.value[businessActive.value]
    if (option) chooseBusiness(option.id)
  }
}

// Typing restarts the highlight at the top, matching the account control picker.
watch(businessSearch, () => { businessActive.value = 0 })
// The catalog can shrink while the menu is open (reload, deactivation).
watch(visibleBusinesses, (list) => {
  if (businessActive.value >= list.length) businessActive.value = Math.max(0, list.length - 1)
})

// A changed identity (login/logout) invalidates the previous tenant's catalog.
watch(() => `${user.value?.accountId}:${user.value?.username}`, () => {
  businessMenuOpen.value = false
  resetBusinesses()
  if (user.value) void ensureBusiness()
})

const currentName = computed(() => user.value?.displayName || user.value?.username || 'BusinessDesk user')
const avatarInitials = computed(() => currentName.value.split(/\s+/).filter(Boolean).slice(0, 2).map((part) => part.charAt(0).toUpperCase()).join('') || 'BD')
const pageTitle = computed(() => {
  if (props.pageTitle) return props.pageTitle
  if (route.path.startsWith('/modules/')) return props.moduleName
  if (route.path === '/ledger/account-heads') return 'Account Heads'
  if (route.path === '/ledger/account-controls') return 'Chart of Account Control'
  if (route.path === '/ledger/budgets') return 'Budget'
  if (route.path === '/ledger/default-gl-numbers') return 'Default GL Numbers'
  if (route.path === '/ledger/imprest-categories') return 'Imprest Categories'
  if (route.path === '/ledger/imprests/payroll-loans') return 'Convert Outstanding Balance to Payroll Loans'
  if (route.path.startsWith('/ledger/imprests')) return 'Accountable imprests'
  if (route.path === '/ledger/petty-cash') return 'Petty Cash Transactions'
  if (route.path === '/ledger/petty-cash/register') return 'Petty Cash Register'
  if (route.path === '/ledger/petty-cash/history') return 'Petty Cash History'
  if (route.path === '/ledger/petty-cash/new') return 'New Petty Cash Batch'
  if (route.path === '/ledger/petty-cash-recipients') return 'Petty Cash Recipients'
  if (route.path === '/ledger/bank-accounts') return 'Bank Accounts'
  if (route.path.startsWith('/ledger/accounts')) return 'Chart of Account Detail'
  if (route.path === '/ledger/journals/new') return 'New journal'
  if (route.path.startsWith('/ledger/journals')) return 'Journal entries'
  return 'Overview'
})

const fallbackSearchItems = computed(() => isLedgerWorkspace.value
  ? [
      { label: 'Overview', detail: 'General Ledger dashboard', to: '/ledger' },
      { label: 'Chart of Accounts', detail: 'Maintain the chart-of-accounts hierarchy', to: '/ledger/chart-of-accounts' },
      { label: 'Bank Account', detail: 'Manage bank accounts and GL links', to: '/ledger/bank-accounts' },
      { label: 'Chart of Account Control', detail: 'Set control headers and number ranges', to: '/ledger/account-controls' },
      { label: 'Chart of Account Detail', detail: 'Manage posting accounts and balances', to: '/ledger/accounts' },
      { label: 'Budget', detail: 'Plan account budgets by period and unit', to: '/ledger/budgets' },
      { label: 'Default GL Numbers', detail: 'Maintain default posting-account mappings', to: '/ledger/default-gl-numbers' },
      { label: 'Imprest Categories', detail: 'Maintain accountable imprest classifications', to: '/ledger/imprest-categories' },
      { label: 'Accountable imprests', detail: 'Issue, retire, refund and write off imprests', to: '/ledger/imprests' },
      { label: 'Convert outstanding balance to payroll loans', detail: 'Select open imprest balances and create payroll deduction loans', to: '/ledger/imprests/payroll-loans' },
      { label: 'Petty Cash Transactions', detail: 'Record petty cash expense batches and preview journal entries', to: '/ledger/petty-cash' },
      { label: 'Petty Cash Register', detail: 'Review petty cash batches, expenses, and their posting status', to: '/ledger/petty-cash/register' },
      { label: 'Petty Cash Recipients', detail: 'Maintain the petty cash recipient directory', to: '/ledger/petty-cash-recipients' },
      { label: 'Journal register', detail: 'Review journal batches', to: '/ledger/journals' },
      { label: 'New journal draft', detail: 'Record an accounting entry', to: '/ledger/journals/new' },
      { label: 'Module manager', detail: 'Switch workspaces', to: '/modules' },
    ]
  : [
      { label: `${props.moduleName} overview`, detail: 'Open this module landing dashboard', to: props.dashboardTo },
      { label: 'Module manager', detail: 'Browse all ERP workspaces', to: '/modules' },
    ])
const searchItems = computed(() => props.searchItems ?? fallbackSearchItems.value)
const searchResults = computed(() => {
  const query = searchQuery.value.trim().toLowerCase()
  if (!query) return []
  return searchItems.value.filter((item) => `${item.label} ${item.detail}`.toLowerCase().includes(query))
})

function go(to: string) {
  searchQuery.value = ''
  searchFocused.value = false
  notificationsOpen.value = false
  userMenuOpen.value = false
  businessMenuOpen.value = false
  router.push(to)
}

async function toggleNotifications() {
  notificationsOpen.value = !notificationsOpen.value
  userMenuOpen.value = false
  businessMenuOpen.value = false
  searchFocused.value = false
  if (!notificationsOpen.value || notificationsLoaded.value || notificationsLoading.value) return

  if (!notificationUnit.value) { notificationsError.value = true; return }
  const generation = ++notificationGeneration
  notificationsLoading.value = true
  notificationsError.value = false
  try {
    const response = await $fetch<{ pendingJournals: Array<{ id: string; batchNumber: string; description: string; date: string }> }>('/api/ledger/dashboard', {
      query: { accountingUnitId: notificationUnit.value, dateFrom: '1900-01-01', dateTo: dashboardDateRange('year-to-date').dateTo, status: 'pending_approval' },
    })
    if (generation !== notificationGeneration) return
    notificationJournals.value = response.pendingJournals.slice(0, 4)
    notificationsLoaded.value = true
  } catch {
    if (generation === notificationGeneration) notificationsError.value = true
  } finally {
    if (generation === notificationGeneration) notificationsLoading.value = false
  }
}

function closePopovers() {
  searchFocused.value = false
  notificationsOpen.value = false
  userMenuOpen.value = false
  businessMenuOpen.value = false
}

function handleDocumentClick(event: MouseEvent) {
  if (!(event.target as HTMLElement).closest('[data-popover]')) closePopovers()
}

watch(searchFocused, async (open) => {
  if (open) {
    await nextTick()
    searchInput.value?.focus()
  }
})

onMounted(() => {
  document.addEventListener('click', handleDocumentClick)
  void ensureBusiness()
})
onBeforeUnmount(() => document.removeEventListener('click', handleDocumentClick))
</script>

<template>
  <header class="sticky top-0 z-30 border-b border-line bg-surface/90 backdrop-blur">
    <div class="flex h-16 items-center gap-3 px-4 sm:px-6">
      <button
        type="button"
        class="-ml-1.5 rounded-lg p-1.5 text-ink-soft transition hover:bg-canvas lg:hidden"
        aria-label="Open navigation"
        @click="emit('toggleMenu')"
      >
        <Menu :size="21" />
      </button>

      <div class="hidden shrink-0 items-center gap-2 text-xs text-ink-faint lg:flex">
        <span>Workspace</span>
        <span class="text-slate-300">/</span>
        <span class="font-semibold text-ink-soft">{{ pageTitle }}</span>
      </div>

      <div class="relative mx-auto min-w-0 max-w-xl flex-1" data-popover>
        <div class="relative">
          <Search :size="17" class="absolute left-3 top-1/2 -translate-y-1/2 text-ink-faint" />
          <input
            ref="searchInput"
            v-model="searchQuery"
            type="search"
            autocomplete="off"
            :placeholder="isLedgerWorkspace ? 'Search ledger pages…' : 'Search workspace…'"
            class="w-full rounded-full border border-transparent bg-canvas py-2.5 pl-10 pr-10 text-sm text-ink placeholder:text-ink-faint transition focus:border-primary/30 focus:bg-surface focus:outline-none focus:ring-2 focus:ring-primary/15"
            @focus="searchFocused = true"
            @keydown.esc="searchQuery = ''; searchFocused = false"
            @keydown.enter.prevent="searchResults[0] && go(searchResults[0].to)"
          >
          <button
            v-if="searchQuery"
            type="button"
            class="absolute right-3 top-1/2 -translate-y-1/2 text-ink-faint transition hover:text-ink"
            aria-label="Clear search"
            @click="searchQuery = ''; searchInput?.focus()"
          >
            <X :size="15" />
          </button>
        </div>

        <Transition name="pop">
          <div v-if="searchFocused && searchQuery.trim()" class="absolute left-0 right-0 mt-2 overflow-hidden rounded-xl border border-line bg-surface shadow-xl">
            <p v-if="!searchResults.length" class="px-4 py-6 text-center text-xs text-ink-faint">No pages match “{{ searchQuery }}”.</p>
            <div v-else class="py-2">
              <p class="px-4 pb-1 pt-1 text-[10px] font-bold uppercase tracking-wider text-ink-faint">Quick navigation</p>
              <button
                v-for="result in searchResults"
                :key="result.to"
                type="button"
                class="flex w-full items-center gap-3 px-4 py-2.5 text-left transition hover:bg-primary-soft/60"
                @click="go(result.to)"
              >
                <span class="min-w-0 flex-1">
                  <span class="block truncate text-sm font-medium text-ink">{{ result.label }}</span>
                  <span class="mt-0.5 block truncate text-[11px] text-ink-faint">{{ result.detail }}</span>
                </span>
                <ArrowRight :size="14" class="shrink-0 text-ink-faint" />
              </button>
            </div>
          </div>
        </Transition>
      </div>

      <div class="ml-auto flex shrink-0 items-center gap-1 sm:gap-1.5">
        <div v-if="businesses.length" class="relative" data-popover>
          <button
            ref="businessTrigger"
            type="button"
            class="flex max-w-[14rem] items-center gap-2 rounded-lg border border-line bg-canvas px-3 py-2 text-xs font-semibold text-ink-soft transition hover:bg-surface"
            :aria-label="`Active business: ${businessLabel}`"
            :aria-haspopup="searchableBusinesses ? 'listbox' : 'menu'"
            :aria-expanded="businessMenuOpen"
            aria-controls="business-menu-list"
            :title="`Active business: ${businessLabel}`"
            @click="toggleBusinessMenu"
          >
            <Building2 :size="15" class="shrink-0 text-ink-faint" />
            <span class="truncate">{{ businessLabel }}</span>
            <ChevronDown :size="14" class="shrink-0 text-ink-faint" />
          </button>
          <Transition name="pop">
            <div
              v-if="businessMenuOpen"
              class="absolute right-0 mt-2 w-72 overflow-hidden rounded-xl border border-line bg-surface shadow-xl"
            >
              <p class="px-4 pb-1 pt-3 text-[10px] font-bold uppercase tracking-wider text-ink-faint">Active business</p>
              <div v-if="searchableBusinesses" class="relative border-b border-line p-2">
                <Search :size="15" class="pointer-events-none absolute left-5 top-5 text-ink-faint" />
                <input
                  ref="businessSearchInput"
                  v-model="businessSearch"
                  type="search"
                  autocomplete="off"
                  role="combobox"
                  aria-label="Search businesses"
                  aria-autocomplete="list"
                  aria-controls="business-menu-list"
                  placeholder="Search name or code…"
                  class="h-10 w-full rounded-lg bg-canvas pl-9 pr-3 text-sm text-ink placeholder:text-ink-faint focus:border-primary/30 focus:outline-none focus:ring-2 focus:ring-primary/15"
                  @keydown="businessMenuKeydown"
                >
              </div>
              <div
                id="business-menu-list"
                ref="businessList"
                :role="searchableBusinesses ? 'listbox' : 'menu'"
                :aria-label="searchableBusinesses ? 'Businesses' : undefined"
                :class="searchableBusinesses ? 'max-h-72 overflow-y-auto' : 'max-h-80 overflow-y-auto'"
              >
                <button
                  v-for="(business, index) in visibleBusinesses"
                  :key="business.id"
                  type="button"
                  :role="searchableBusinesses ? 'option' : 'menuitem'"
                  :aria-selected="searchableBusinesses ? business.id === businessId : undefined"
                  :data-business-index="searchableBusinesses ? index : undefined"
                  class="flex w-full items-center gap-3 px-4 py-2.5 text-left transition hover:bg-primary-soft/60"
                  :class="searchableBusinesses && businessActive === index ? 'bg-primary-soft/60' : ''"
                  @click="chooseBusiness(business.id)"
                  @pointermove="hoverBusiness(index)"
                >
                  <span class="min-w-0 flex-1">
                    <span class="block truncate text-sm font-medium text-ink">{{ business.name }}</span>
                    <span class="mt-0.5 block truncate text-[11px] text-ink-faint">{{ business.code }}</span>
                  </span>
                  <Check v-if="business.id === businessId" :size="15" class="shrink-0 text-primary" />
                </button>
                <p v-if="!visibleBusinesses.length" role="status" class="px-4 py-5 text-center text-sm text-ink-faint">No matching businesses.</p>
                <p v-if="businessesLoading" class="px-4 py-3 text-[11px] text-ink-faint">Loading businesses…</p>
                <p v-else-if="businessesError" class="px-4 py-3 text-[11px] text-rose-500">{{ businessesError }}</p>
              </div>
              <p v-if="searchableBusinesses" class="border-t border-line px-3 py-2 text-[10px] text-ink-faint">
                {{ filteredBusinesses.length }} of {{ businesses.length }} businesses · ↑ ↓ to navigate · Enter to select
              </p>
            </div>
          </Transition>
        </div>

        <button
          type="button"
          class="rounded-lg p-2 text-ink-soft transition hover:bg-canvas"
          :aria-label="props.dark ? 'Switch to light theme' : 'Switch to dark theme'"
          :title="props.dark ? 'Switch to light theme' : 'Switch to dark theme'"
          @click="emit('toggleTheme')"
        >
          <Sun v-if="props.dark" :size="18" />
          <Moon v-else :size="18" />
        </button>

        <div v-if="isLedgerWorkspace" class="relative" data-popover>
          <button
            type="button"
            class="relative rounded-lg p-2 text-ink-soft transition hover:bg-canvas"
            :aria-label="notificationJournals.length ? `${notificationJournals.length} journal approvals` : 'Notifications'"
            :aria-expanded="notificationsOpen"
            @click="toggleNotifications"
          >
            <Bell :size="18" />
            <span v-if="notificationJournals.length" class="absolute -right-0.5 -top-0.5 flex h-4 min-w-4 items-center justify-center rounded-full bg-red-500 px-1 text-[9px] font-bold text-white ring-2 ring-surface">{{ notificationJournals.length }}</span>
          </button>
          <Transition name="pop">
            <div v-if="notificationsOpen" class="absolute right-0 mt-2 w-[min(88vw,320px)] overflow-hidden rounded-xl border border-line bg-surface shadow-xl">
              <div class="flex items-center justify-between border-b border-line px-4 py-3">
                <div>
                  <p class="text-sm font-semibold text-ink">Awaiting approval</p>
                  <p class="mt-0.5 text-[11px] text-ink-faint">Oldest pending batches · through today</p>
                </div>
                <Badge v-if="notificationJournals.length" tone="amber" size="sm">{{ notificationJournals.length }} listed</Badge>
              </div>
              <div v-if="notificationsLoading" class="px-4 py-7 text-center text-xs text-ink-faint">Loading approvals…</div>
              <div v-else-if="notificationsError" class="px-4 py-7 text-center text-xs text-rose-600">{{ notificationUnit ? 'Unable to load approvals. Close and reopen to retry.' : 'Select an accounting unit on the ledger dashboard first.' }}</div>
              <div v-else-if="notificationJournals.length" class="max-h-72 divide-y divide-line overflow-y-auto">
                <NuxtLink v-for="journal in notificationJournals" :key="journal.id" to="/ledger/journals" class="block px-4 py-3 transition hover:bg-primary-soft/40" @click="notificationsOpen = false">
                  <span class="block truncate text-xs font-semibold text-ink">{{ journal.description }}</span>
                  <span class="mt-1 flex items-center justify-between gap-3 text-[10px] text-ink-faint">
                    <span class="truncate">{{ journal.batchNumber }}</span>
                    <span class="shrink-0">{{ formatDate(journal.date) }}</span>
                  </span>
                </NuxtLink>
              </div>
              <div v-else class="px-4 py-7 text-center">
                <span class="mx-auto flex h-10 w-10 items-center justify-center rounded-full bg-canvas text-ink-faint"><Bell :size="18" /></span>
                <p class="mt-3 text-xs font-semibold text-ink">All caught up</p>
                <p class="mt-1 text-[11px] leading-relaxed text-ink-faint">No journal batches are awaiting approval in this accounting unit.</p>
              </div>
              <NuxtLink to="/ledger/journals" class="block border-t border-line px-4 py-2.5 text-center text-xs font-semibold text-primary transition hover:bg-primary-soft/60" @click="notificationsOpen = false">
                Open journal register <ArrowRight :size="13" class="ml-1 inline" />
              </NuxtLink>
            </div>
          </Transition>
        </div>

        <div class="mx-1 hidden h-7 w-px bg-line sm:block" />
        <NuxtLink
          to="/modules"
          class="rounded-lg p-2 text-ink-soft transition hover:bg-canvas hover:text-primary"
          aria-label="Switch to module manager"
          title="Switch workspace"
        >
          <LayoutGrid :size="18" />
        </NuxtLink>

        <div class="relative ml-1 border-l border-line pl-2" data-popover>
          <button
            type="button"
            class="flex items-center gap-2 rounded-lg p-1 transition hover:bg-canvas sm:gap-2.5"
            aria-label="Open user menu"
            :aria-expanded="userMenuOpen"
            @click="userMenuOpen = !userMenuOpen; notificationsOpen = false; searchFocused = false"
          >
            <span class="flex h-9 w-9 items-center justify-center rounded-full bg-primary text-xs font-bold text-on-primary">{{ avatarInitials }}</span>
            <span class="hidden max-w-[140px] text-left leading-tight sm:block">
              <span class="block truncate text-xs font-semibold text-ink">{{ currentName }}</span>
              <span class="mt-0.5 block truncate text-[10px] text-ink-faint">{{ user?.accountId || user?.username }}</span>
            </span>
            <ChevronDown :size="14" class="hidden text-ink-faint sm:block" />
          </button>
          <Transition name="pop">
            <div v-if="userMenuOpen" class="absolute right-0 mt-2 w-64 overflow-hidden rounded-xl border border-line bg-surface shadow-xl">
              <div class="border-b border-line bg-canvas/60 px-4 py-3">
                <p class="truncate text-sm font-semibold text-ink">{{ currentName }}</p>
                <p class="mt-0.5 truncate text-[11px] text-ink-faint">{{ user?.username }} · {{ user?.accountId }}</p>
              </div>
              <NuxtLink to="/account" class="flex items-center gap-3 px-4 py-3 text-sm text-ink-soft transition hover:bg-primary-soft/60" @click="userMenuOpen = false">
                <Building2 :size="16" class="text-ink-faint" /> Account &amp; subscription
              </NuxtLink>
              <NuxtLink to="/preferences" class="flex items-center gap-3 px-4 py-3 text-sm text-ink-soft transition hover:bg-primary-soft/60" @click="userMenuOpen = false">
                <Settings :size="16" class="text-ink-faint" /> Preferences
              </NuxtLink>
              <NuxtLink to="/modules" class="flex items-center gap-3 px-4 py-3 text-sm text-ink-soft transition hover:bg-primary-soft/60" @click="userMenuOpen = false">
                <LayoutGrid :size="16" class="text-ink-faint" /> Switch workspace
              </NuxtLink>
              <button type="button" class="flex w-full items-center gap-3 border-t border-line px-4 py-3 text-sm text-red-600 transition hover:bg-red-50" @click="logout()">
                <LogOut :size="16" /> Sign out
              </button>
            </div>
          </Transition>
        </div>
      </div>
    </div>
  </header>
</template>
