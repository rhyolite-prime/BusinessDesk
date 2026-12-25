import {
  loadEmployeeVoucherOptions,
  type EmployeeOptionsPage,
  type EmployeeVoucherOption,
} from '../employees/voucher-options'
import type { BankAccount } from './bank-account-types'
import type { SupplierRecord } from './supplier-fields'
import { useActiveBusiness } from '../../composables/useActiveBusiness'
import { isBusinessAllowed } from './unit-permissions'
export interface VoucherAccount {
  id: string
  accountNumber: string
  accountName: string
  status: string
  currencyId: string | null
  accountType: number
  accountingUnitId?: string
}
export interface CustomerVoucherOption {
  id: string
  name: string
  accountNumber: string
  accountingUnitId: string
  receivableAccountId: string
  currencyCode: string
  currencyId: string
  isActive: boolean
  version: number
}
interface Unit {
  id: string
  name: string
  code: string
  isActive: boolean
  baseCurrencyId: string
  allowedUserIds?: string[]
}
interface Currency {
  id: string
  code: string
  name: string
  isActive: boolean
}
interface Center {
  id: string
  name: string
  parentId: string | null
  accountingUnitId?: string
  allowedUserIds?: string[]
}
export function useVoucherLookups(
  includeEmployees: () => boolean = () => false,
  includeCustomers: () => boolean = () => false,
) {
  const request = useRequestFetch(),
    { user } = useBusinessDeskAuth()
  // The workspace switcher owns the accounting-unit selection. Voucher lookups
  // only consume it; they must not maintain a second, form-local selection.
  const { ensureBusiness, error: businessError } = useActiveBusiness()
  const unitId = useState<string>('ledger-accounting-unit', () => ''),
    units = ref<Unit[]>([]),
    currencies = ref<Currency[]>([]),
    suppliers = ref<SupplierRecord[]>([]),
    employees = ref<EmployeeVoucherOption[]>([]),
    customers = ref<CustomerVoucherOption[]>([]),
    centers = ref<Center[]>([]),
    accounts = ref<VoucherAccount[]>([]),
    banks = ref<BankAccount[]>([]),
    loading = ref(true),
    error = ref('')
  let generation = 0
  const identity = () => `${user.value?.accountId}:${user.value?.username}`
  const currentUserId = computed(
    () => user.value?.id || user.value?.userId || user.value?.accountId || '',
  )
  async function pages<T>(path: string, query: Record<string, string> = {}) {
    const data: T[] = []
    for (let pageNo = 1; pageNo <= 100; pageNo++) {
      const r = await request<{ data: T[]; totalPages: number }>(path, {
        query: { ...query, pageNo, pageSize: 100 },
      })
      if (!Array.isArray(r.data) || !Number.isInteger(r.totalPages))
        throw new Error('Invalid catalog response')
      data.push(...r.data)
      if (!r.data.length || pageNo >= r.totalPages) return data
    }
    throw new Error(
      'Catalog exceeds supported size. Narrow your configuration before continuing.',
    )
  }
  async function load() {
    const current = ++generation,
      who = identity()
    loading.value = true
    error.value = ''
    employees.value = []
    customers.value = []
    suppliers.value = []
    centers.value = []
    currencies.value = []
    accounts.value = []
    banks.value = []
    try {
      // Resolve the active business first: shared-config lookups below are
      // scoped to it and reject requests without one. ensureBusiness also
      // restores and revalidates the global switcher's persisted selection.
      await ensureBusiness()
      if (current !== generation || who !== identity()) return
      const u = await pages<Unit>('/api/ledger/accounting-units')
      if (current !== generation || who !== identity()) return
      units.value = u.filter(
        (x) => x.isActive && isBusinessAllowed(x, currentUserId.value),
      )
      if (!unitId.value)
        throw new Error(
          businessError.value || 'Create an active accounting unit first.',
        )
      const scope = unitId.value
      const [c, s, o, e, customerOptions] = await Promise.all([
        pages<Currency>('/api/shared/currencies'),
        pages<SupplierRecord>('/api/shared/suppliers', {
          accountingUnitId: scope,
        }),
        request<{ data: Center[] }>('/api/shared/cost-centers', {
          query: { accountingUnitId: scope },
        }),
        includeEmployees()
          ? loadEmployeeVoucherOptions((query) =>
              request<EmployeeOptionsPage>('/api/shared/employees/options', {
                query: { ...query, accountingUnitId: scope },
              }),
            )
          : Promise.resolve([] as EmployeeVoucherOption[]),
        includeCustomers()
          ? pages<CustomerVoucherOption>('/api/shared/customers', {
              accountingUnitId: scope,
            })
          : Promise.resolve([] as CustomerVoucherOption[]),
      ])
      if (
        current !== generation ||
        who !== identity() ||
        scope !== unitId.value
      )
        return
      currencies.value = c.filter((x) => x.isActive)
      suppliers.value = s.filter(
        (x) =>
          x.statusId !== 'inactive' &&
          (!x.accountingUnitId || x.accountingUnitId === scope),
      )
      centers.value = o.data.filter(
        (x) => !x.accountingUnitId || x.accountingUnitId === scope,
      )
      employees.value = e.filter(
        (x) => !x.accountingUnitId || x.accountingUnitId === scope,
      )
      customers.value = customerOptions.filter(
        (c) =>
          c.isActive &&
          (!c.accountingUnitId || c.accountingUnitId === scope),
      )
      const [a, b] = await Promise.all([
        pages<VoucherAccount>('/api/ledger/accounts', {
          accountingUnitId: scope,
        }),
        request<{ data: BankAccount[] }>('/api/ledger/bank-accounts', {
          query: { accountingUnitId: scope },
        }),
      ])
      if (
        current !== generation ||
        who !== identity() ||
        scope !== unitId.value
      )
        return
      accounts.value = a.filter(
        (x) =>
          x.status === 'active' &&
          (!x.accountingUnitId || x.accountingUnitId === scope),
      )
      banks.value = b.data.filter(
        (x) =>
          x.isActive && (!x.accountingUnitId || x.accountingUnitId === scope),
      )
    } catch (e: any) {
      if (current === generation && who === identity())
        error.value =
          e?.data?.statusMessage ||
          e?.message ||
          'Voucher configuration unavailable.'
    } finally {
      if (current === generation && who === identity()) loading.value = false
    }
  }
  const baseCurrency = computed(
    () =>
      currencies.value.find(
        (c) =>
          c.id ===
          units.value.find((u) => u.id === unitId.value)?.baseCurrencyId,
      )?.code || '',
  )
  const costCenters = computed(() =>
    centers.value.map((c) => {
      const path: string[] = [],
        seen = new Set<string>()
      let node: Center | undefined = c
      while (node && !seen.has(node.id)) {
        seen.add(node.id)
        path.unshift(node.name)
        node = centers.value.find((x) => x.id === node?.parentId)
      }
      return { ...c, path: path.join(' / ') }
    }),
  )
  watch(unitId, () => void load())
  watch(includeCustomers, () => void load())
  watch(includeEmployees, () => void load())
  onMounted(load)
  watch(identity, () => {
    generation++
    units.value = []
    currencies.value = []
    suppliers.value = []
    employees.value = []
    customers.value = []
    centers.value = []
    accounts.value = []
    banks.value = []
    unitId.value = ''
    if (user.value) void load()
  })
  onUnmounted(() => {
    generation++
  })
  return {
    unitId,
    units,
    currencies,
    suppliers,
    employees,
    customers,
    costCenters,
    accounts,
    banks,
    baseCurrency,
    loading,
    error,
    load,
  }
}
