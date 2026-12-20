import { isBusinessAllowed } from '../features/ledger/unit-permissions'

export interface BusinessOption {
  id: string
  code: string
  name: string
  isActive: boolean
  /** User allow-list; absent/empty means the business is unrestricted. */
  allowedUserIds?: string[]
}

/**
 * Global active-business (accounting unit) context for the workspace.
 *
 * Every module composable reads the same `ledger-accounting-unit` state key,
 * so selecting a business here switches the business context for the whole
 * workspace: ledger, vouchers, inventory, supply chain, documents, fleet and
 * notifications all follow it.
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
   * Make sure a valid business is selected: loads the catalog when empty and
   * falls back to the first active business when the selection is missing or
   * no longer active (e.g. after deactivation or a tenant reset).
   */
  async function ensureBusiness(): Promise<void> {
    let list = businesses.value
    if (!list.length) list = await loadBusinesses()
    if (!list.length) {
      businessId.value = ''
      return
    }
    if (!list.some(business => business.id === businessId.value)) {
      businessId.value = list[0]!.id
    }
  }

  /** Drop the catalog and selection (identity changed: login/logout). */
  function resetBusinesses(): void {
    allBusinesses.value = []
    businessId.value = ''
  }

  function selectBusiness(id: string): void {
    // Only businesses the current user may use can become the active context.
    if (id && id !== businessId.value && businesses.value.some(business => business.id === id))
      businessId.value = id
  }

  return { businessId, businesses, loading, error, loadBusinesses, ensureBusiness, selectBusiness, resetBusinesses }
}
