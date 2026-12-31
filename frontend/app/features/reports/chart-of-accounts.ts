import type { AccountDetail } from '../ledger/account-detail-types'
import type { LedgerAccountControl } from '../ledger/setup-data'
import type { EmbeddedReport, ReportSection } from './report-types'

interface Currency { id: string; code: string; name: string }
// Backend AccountType enum: primary report order, independent of names/numbers.
const types = ['Asset', 'Liability', 'Equity', 'Revenue', 'Expense']
type HierarchyAccount = Pick<AccountDetail, 'accountType' | 'accountHeaderId' | 'accountGroupId'>
type HierarchyControl = Pick<LedgerAccountControl, 'id' | 'accountHeaderName' | 'accountGroupId' | 'parentAccountHeaderId'>
type HierarchyHead = { id: string; name: string; parentId?: string | null }

/**
 * Resolve an account's report headings: type, then head and control ancestry.
 * `keepRoot` keeps a root head named after the type ("Asset / Assets / ..."),
 * as printed on the balance sheets; the chart listing drops it as redundant.
 */
export function accountHierarchyResolver(controlRows: readonly HierarchyControl[], headRows: readonly HierarchyHead[]): (account: HierarchyAccount, options?: { keepRoot?: boolean }) => string[] {
  const controls = new Map(controlRows.map(control => [control.id, control]))
  const heads = new Map(headRows.map(head => [head.id, head]))
  const aliases: Record<string, string[]> = { Asset: ['asset', 'assets'], Liability: ['liability', 'liabilities'], Equity: ['equity'], Revenue: ['revenue'], Expense: ['expense', 'expenses'], Unknown: ['unknown'] }
  // Section hierarchy as in the legacy Chart of Accounts listing:
  // account type, then account-head (group) ancestry, then account-control
  // ancestry. Parent links are followed by ID; any '/' path segments in
  // legacy control/head names are expanded in place. IDs only — never
  // account-number ranges.
  const nameParts = (name?: string | null) => (name || '').split('/').map(part => part.trim()).filter(Boolean)
  // Join path segments the same way the Accounts form does: if the next
  // node's path already ends with the accumulated path's prefix (for
  // example a UI-created control whose stored name is the full head path,
  // such as "Assets / Current Assets / Stocks"), keep only its new tail.
  // Flat leaf names, however, are appended in full.
  const appendParts = (target: string[], parts: string[]) => {
    let overlap = Math.min(target.length, parts.length)
    while (overlap > 0 && !parts.slice(0, overlap).every((part, index) => part === target[target.length - overlap + index])) overlap--
    target.push(...parts.slice(overlap))
    return target
  }
  const stripLeadingTypeAlias = (parts: string[], type: string) =>
    parts[0] && aliases[type]!.includes(parts[0].toLowerCase()) ? parts.slice(1) : parts
  function ancestryParts<T>(startId: string | null | undefined, get: (id: string) => T | undefined, parent: (node: T) => string | null | undefined, partsOf: (node: T) => string[]): string[] {
    const chain: T[] = []
    const seen = new Set<string>()
    let id = startId
    while (id && !seen.has(id)) {
      seen.add(id)
      const node = get(id)
      if (!node) break
      chain.push(node)
      id = parent(node)
    }
    chain.reverse()
    const parts: string[] = []
    for (const node of chain) appendParts(parts, partsOf(node))
    return parts
  }
  return (account, options = {}) => {
    const type = types[account.accountType] || 'Unknown'
    const control = controls.get(account.accountHeaderId)
    // The posting account carries the same group ID; fall back to it if a
    // control record is unavailable so its head headings are not lost.
    const groupId = control?.accountGroupId || account.accountGroupId
    const rawHeadParts = ancestryParts(groupId, id => heads.get(id), head => head.parentId, head => nameParts(head.name))
    // The root named after the type itself ("Assets") is dropped by default.
    const root = (parts: string[]) => options.keepRoot && parts[0] && stripLeadingTypeAlias(parts, type) !== parts ? [parts[0]] : []
    if (!control) return [type, ...root(rawHeadParts), ...stripLeadingTypeAlias(rawHeadParts, type), 'Unavailable control']
    const rawControlParts = ancestryParts(control.id, id => controls.get(id), row => row.parentAccountHeaderId, row => nameParts(row.accountHeaderName))
    if (!rawHeadParts.length && !rawControlParts.length) return [type, 'Unavailable control']
    const parts: string[] = []
    appendParts(parts, stripLeadingTypeAlias(rawHeadParts, type))
    appendParts(parts, stripLeadingTypeAlias(rawControlParts, type))
    // A control named only by the type alias (e.g. "Assets") is a valid
    // root: it contributes no extra heading below the type heading.
    return [type, ...root(rawHeadParts.length ? rawHeadParts : rawControlParts), ...stripLeadingTypeAlias(parts, type)]
  }
}

/** Join by IDs; never by account-number ranges, which may overlap. */
export function chartOfAccountsReport(input: {
  accounts: AccountDetail[]; controls: LedgerAccountControl[]; currencies: Currency[]
  heads?: readonly { id: string; name: string; parentId?: string | null }[]
  companyName: string; unitName: string; baseCurrencyId: string; generatedAt: string
  status?: string; type?: string; query?: string
}): EmbeddedReport {
  const accountTypeRank = (value: number) => Number.isInteger(value) && value >= 0 && value < types.length ? value : types.length
  const headingRank = (label: string) => { const rank = types.indexOf(label); return rank < 0 ? types.length : rank }
  const controls = new Map(input.controls.map(control => [control.id, control]))
  const currencies = new Map(input.currencies.map(currency => [currency.id, currency.name || currency.code]))
  const hierarchyFor = accountHierarchyResolver(input.controls, input.heads || [])
  const query = input.query?.trim().toLowerCase() || ''
  const accounts = input.accounts.filter(account => (!input.status || account.status === input.status)
    && (!input.type || String(account.accountType) === input.type)
    && (!query || `${account.accountNumber} ${account.accountName} ${hierarchyFor(account).join(' ')}`.toLowerCase().includes(query)))
    .sort((a, b) => accountTypeRank(a.accountType) - accountTypeRank(b.accountType) || (controls.get(a.accountHeaderId)?.accountHeaderName || '').localeCompare(controls.get(b.accountHeaderId)?.accountHeaderName || '') || a.accountNumber.localeCompare(b.accountNumber, 'en', { numeric: true }) || a.id.localeCompare(b.id))
  const sections = new Map<string, ReportSection>()
  for (const account of accounts) {
    const hierarchy = hierarchyFor(account)
    const key = JSON.stringify([account.accountType, hierarchy])
    let section = sections.get(key)
    if (!section) { section = { title: hierarchy.join(' / '), path: hierarchy, rows: [] }; sections.set(key, section) }
    const currency = currencies.get(account.currencyId || input.baseCurrencyId) || (account.currencyId ? 'Unavailable currency' : 'Unit base currency (unavailable)')
    section.rows.push([account.accountNumber, account.accountName, currency])
  }
  // Rank each sibling branch by its lowest posting-account number, including
  // descendants. Keep prefixes together so shared headings are emitted once.
  const branchMinimum = new Map<string, string>()
  const compareNumber = (a: string, b: string) => a.localeCompare(b, 'en', { numeric: true })
  for (const section of sections.values()) {
    for (const row of section.rows) {
      for (let depth = 1; depth <= section.path!.length; depth++) {
        const key = JSON.stringify(section.path!.slice(0, depth)), previous = branchMinimum.get(key)
        if (previous === undefined || compareNumber(row[0]!, previous) < 0) branchMinimum.set(key, row[0]!)
      }
    }
  }
  const orderedSections = [...sections.values()].sort((a, b) => {
    const first = a.path!, second = b.path!
    const typeOrder = headingRank(first[0]!) - headingRank(second[0]!)
    if (typeOrder) return typeOrder
    for (let i = 1; i < Math.min(first.length, second.length); i++) {
      if (first[i] !== second[i]) {
        const firstMinimum = branchMinimum.get(JSON.stringify(first.slice(0, i + 1)))!
        const secondMinimum = branchMinimum.get(JSON.stringify(second.slice(0, i + 1)))!
        return compareNumber(firstMinimum, secondMinimum) || first[i]!.localeCompare(second[i]!)
      }
    }
    return first.length - second.length
  })
  for (const section of orderedSections) section.rows.sort((a, b) => a[0]!.localeCompare(b[0]!, 'en', { numeric: true }) || a[1]!.localeCompare(b[1]!))
  const filters = [input.status ? `Status: ${input.status}` : 'All statuses', input.type ? `Type: ${types[Number(input.type)] || 'Unknown'}` : 'All account types', query ? `Search: ${input.query!.trim()}` : ''].filter(Boolean)
  return { id: 'chart-of-accounts', title: 'CHART OF ACCOUNTS', companyName: input.companyName || 'Company profile not configured', subtitle: `${input.unitName} · ${filters.join(' · ')}`, generatedAt: input.generatedAt,
    columns: [{ key: 'number', title: 'Account No.', width: 19 }, { key: 'name', title: 'Account Name', width: 59 }, { key: 'currency', title: 'Currency', width: 22 }], sections: orderedSections }
}
