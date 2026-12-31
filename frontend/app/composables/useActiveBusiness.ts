import { isBusinessAllowed } from '../features/ledger/unit-permissions'

export interface BusinessOption {
  id: string
  code: string
  name: string
  isActive: boolean
  /** User allow-list; absent/empty means the business is unrestricted. */
  allowedUserIds?: string[]
}

const ACCOUNTING_UNIT_STORAGE_PREFIX = 'businessdesk.ledger-accounting-unit'

type AccountingUnitStorageIdentity = {
  accountId?: string
  id?: string
  userId?: string
  username?: string
} | null | undefined

function accountingUnitStorageKey(identity: AccountingUnitStorageIdentity): string {
  const accountId = identity?.accountId?.trim() || ''
  const userId = identity?.id?.trim() || identity?.userId?.trim() || ''
  const username = identity?.username?.trim() || ''
  const userPart = [userId && userId !== accountId ? userId : '', username].filter(Boolean).join(':')
  return accountId && userPart
    ? `${ACCOUNTING_UNIT_STORAGE_PREFIX}:${encodeURIComponent(accountId)}:${encodeURIComponent(userPart)}`
    : ''
}

function readPersistedAccountingUnit(key: string): string {
  if (!key || typeof window === 'undefined') return ''
  try {
    return window.localStorage.getItem(key)?.trim() || ''
  } catch {
    return ''
  }
}

function persistAccountingUnit(key: string, id: string): void {
  if (!key || typeof window === 'undefined') return
  try {
    if (id) window.localStorage.setItem(key, id)
    else window.localStorage.removeItem(key)
  } catch {
    // Storage restrictions must not break the workspace selection.
  }
}

let accountingUnitPersistenceInstalled = false

/**
 * Global active-business (accounting unit) context for the workspace.
 *
 * Every module composable reads the same `ledger-accounting-unit` state key,
 * so selecting a business here switches the business context for the whole
 * workspace: ledger, vouchers, inventory, supply chain, documents, fleet and
 * notifications all follow it. The selected unit is also cached in browser
 * local storage (scoped to the signed-in tenant/user) so a page reload
 * restores the user's preferred unit; `ensureBusiness` revalidates the
 * cached id against the current user's allowed catalog before using it.
 */
export function useActiveBusiness() {
  const businessId = useState<string>('ledger-accounting-unit', () => '')
  const allBusinesses = useState<BusinessOption[]>('active-businesses', () => [])
  const loading = useState<boolean>('active-businesses-loading', () => false)
  const error = useState<string>('active-businesses-error', () => '')
  const requestFetch = useRequestFetch()
  const { user } = useBusinessDeskAuth()
  const currentUserId = computed(
    () => user.value?.id || user.value?.userId || user.value?.accountId || '',
  )
  /** Businesses the signed-in user may actually use (unit permissions, Phase 4). */
  const businesses = computed(() =>
    allBusinesses.value.filter(
      business => business.isActive !== false && isBusinessAllowed(business, currentUserId.value),
    ),
  )
  const accountingUnitStorageKeyForUser = () => accountingUnitStorageKey(user.value)

  function persistBusinessSelection(id: string = businessId.value): void {
    persistAccountingUnit(accountingUnitStorageKeyForUser(), id)
  }

  function hydratePersistedBusinessSelection(): void {
    if (!import.meta.client || businessId.value) return
    const saved = readPersistedAccountingUnit(accountingUnitStorageKeyForUser())
    if (saved) businessId.value = saved
  }

  // Restore the preferred unit immediately on the client when the signed-in
  // identity is already known (e.g. after a reload).
  hydratePersistedBusinessSelection()

  // Cache every later change to the shared selection (global dropdown,
  // module-layout dropdowns bound to the same state, deep links, fallbacks).
  // Installed once against the singleton Nuxt state refs; the explicit
  // saves in selectBusiness/ensureBusiness remain as a synchronous backup.
  if (import.meta.client && !accountingUnitPersistenceInstalled) {
    accountingUnitPersistenceInstalled = true
    watch(businessId, (id) => {
      persistAccountingUnit(accountingUnitStorageKey(user.value), id)
    })
  }

  let generation = 0

  /** Reload the tenant's active businesses (soft-deleted and inactive units excluded). */
  async function loadBusinesses(): Promise<BusinessOption[]> {
    const current = ++generation
    loading.value = true
    error.value = ''
    try {
      const collected: BusinessOption[] = []
      let pageNo = 1
      let totalPages = 1
      do {
        const page = await requestFetch<{ data: BusinessOption[]; totalPages: number }>(
          '/api/ledger/accounting-units',
          { query: { pageNo, pageSize: 200 } },
        )
        if (current !== generation) return businesses.value
        collected.push(...(page.data || []))
        totalPages = page.totalPages || 1
        pageNo += 1
      } while (pageNo <= totalPages && pageNo <= 25)
      const active = collected.filter(unit => unit.isActive !== false)
      allBusinesses.value = active
      return businesses.value
    } catch (e: any) {
      if (current === generation) {
        error.value = e?.data?.statusMessage || 'Could not load businesses.'
      }
      return businesses.value
    } finally {
      if (current === generation) loading.value = false
    }
  }

  /**
   * Make sure a valid business is selected: restores the persisted preferred
   * unit, loads the catalog when empty and falls back to the first active
   * business when the selection is missing or no longer active/allowed
   * (e.g. after deactivation or a tenant reset). The validated selection is
   * written back to local storage.
   */
  async function ensureBusiness(): Promise<void> {
    hydratePersistedBusinessSelection()
    let list = businesses.value
    if (!list.length) list = await loadBusinesses()
    if (!list.length) {
      businessId.value = ''
      persistBusinessSelection('')
      return
    }
    if (!list.some(business => business.id === businessId.value)) {
      businessId.value = list[0]!.id
    }
    persistBusinessSelection()
  }

  /**
   * Drop the catalog and selection (identity changed: login/logout). The
   * persisted preference is left in place under its own tenant/user key;
   * `ensureBusiness` rehydrates and revalidates it for the next identity.
   */
  function resetBusinesses(): void {
    allBusinesses.value = []
    businessId.value = ''
  }

  function selectBusiness(id: string): void {
    // Only businesses the current user may use can become the active context.
    if (id && businesses.value.some(business => business.id === id)) {
      businessId.value = id
      persistBusinessSelection(id)
    }
  }

  return { businessId, businesses, loading, error, loadBusinesses, ensureBusiness, selectBusiness, resetBusinesses }
}
