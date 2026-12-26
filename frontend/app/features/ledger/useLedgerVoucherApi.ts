import { withVoucherAccountingUnit } from './voucher-data'
import type {
  CreateLedgerVoucherInput,
  LedgerVoucher,
  LedgerVouchersResponse,
} from './voucher-data'

export function useLedgerVoucherApi() {
  const requestFetch = useRequestFetch()
  // Keep every voucher operation on the workspace's global business. Callers
  // can still provide an explicit scope for a captured request, but the normal
  // path never falls back to a tenant-wide list or action.
  const unitId = useState<string>('ledger-accounting-unit', () => '')
  const scopeQuery = (unit: string): Record<string, string> =>
    unit ? { accountingUnitId: unit } : {}
  const actionBody = (version: number, unit: string) => ({
    version,
    ...scopeQuery(unit),
  })
  const getRequest = <T,>(path: string, query?: Record<string, string>) =>
    requestFetch<T>(
      `/api/ledger/vouchers${path}`,
      query ? { query } : undefined,
    )
  const requireScope = (unit?: string): string => {
    const scope = unit || unitId.value
    if (!scope)
      throw new Error('Select an active accounting unit in the global switcher.')
    return scope
  }

  return {
    list: async (query: Record<string, string> = {}) => {
      // An explicit scope belongs to the captured request and must not be
      // replaced by a later switcher change while that request is in flight.
      const scope = query.accountingUnitId || unitId.value || ''
      if (!scope) return { items: [], total: 0 }
      const response = await getRequest<LedgerVouchersResponse>('', {
        ...query,
        accountingUnitId: scope,
      })
      return {
        ...response,
        items: response.items.map((voucher) =>
          withVoucherAccountingUnit(voucher, scope),
        ),
      }
    },
    get: async (id: string, unit?: string) => {
      const scope = requireScope(unit)
      const voucher = await getRequest<LedgerVoucher>(
        `/${encodeURIComponent(id)}`,
        scopeQuery(scope),
      )
      return withVoucherAccountingUnit(voucher, scope)
    },
    create: (input: CreateLedgerVoucherInput) =>
      $fetch<LedgerVoucher>('/api/ledger/vouchers', {
        method: 'POST',
        body: input,
      }),
    update: (id: string, input: CreateLedgerVoucherInput) =>
      $fetch<LedgerVoucher>(`/api/ledger/vouchers/${encodeURIComponent(id)}`, {
        method: 'PUT',
        body: input,
      }),
    remove: async (id: string, version: number, unit?: string) => {
      const scope = requireScope(unit)
      return $fetch<{ id: string; deleted: true }>(
        `/api/ledger/vouchers/${encodeURIComponent(id)}`,
        { method: 'DELETE', query: { version, ...scopeQuery(scope) } },
      )
    },
    submit: async (id: string, version: number, unit?: string) => {
      const scope = requireScope(unit)
      return $fetch<LedgerVoucher>(
        `/api/ledger/vouchers/${encodeURIComponent(id)}/submit`,
        { method: 'POST', body: actionBody(version, scope) },
      )
    },
    approve: async (id: string, version: number, unit?: string) => {
      const scope = requireScope(unit)
      return $fetch<LedgerVoucher>(
        `/api/ledger/vouchers/${encodeURIComponent(id)}/approve`,
        { method: 'POST', body: actionBody(version, scope) },
      )
    },
    post: async (id: string, version: number, unit?: string) => {
      const scope = requireScope(unit)
      return $fetch<LedgerVoucher>(
        `/api/ledger/vouchers/${encodeURIComponent(id)}/post`,
        { method: 'POST', body: actionBody(version, scope) },
      )
    },
  }
}
