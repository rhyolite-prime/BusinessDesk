import { accountHierarchyResolver } from './chart-of-accounts'
import { micros, type FinancialSnapshot, type ReportAccount } from './financial-reports'
import { formatReportDate } from './report-timestamp'
import type { EmbeddedReport, ReportColumn, ReportSection } from './report-types'

/**
 * Balance Sheet reports, built to the legacy samples in `report-templates/`:
 *   Standard I    balance-sheet-detail.pdf               every account, with a subtotal per heading
 *   Standard II   balance-sheet-summary-type-i.pdf       top-level heads only
 *   Standard III  balance-sheet-summary-type-ii.pdf      every heading, no accounts
 *   Prior I       balance-sheet-prior-period.pdf         accounts under two heading levels
 *   Prior II      balance-sheet-prior-period-summary.pdf same layout as Standard II
 *   Comparative   balance-comparative-balance.pdf        accounts, one column per month end
 *
 * Balances are cumulative posted base amounts through the report date. Assets
 * are debit-positive; liabilities and equity are credit-positive; negative
 * amounts are in parentheses. Headings come from the chart's heads and
 * controls, and classification from AccountType only.
 *
 * Unclosed revenue less expense is part of equity. As in the samples, the
 * current fiscal year's result is on the Current Earnings account and earlier
 * years' on Retained Earnings (both from Default GL Numbers), on top of
 * anything posted to those accounts. An unmapped one is shown as an unnumbered
 * line under an "Earnings" heading. Differences are reported, never plugged.
 */
export type StandardBalanceSheetSubtype = 'I' | 'II' | 'III'
export type PriorPeriodBalanceSheetSubtype = 'I' | 'II'
export type BalanceSheetAccountScope = 'all' | 'without-transactions' | 'with-transactions'

/** Chart data needed for headings; the snapshot itself has no hierarchy. */
export interface BalanceSheetChart {
  accounts: { id: string; accountHeaderId: string; accountGroupId: string }[]
  controls: { id: string; accountHeaderName: string; accountGroupId: string; parentAccountHeaderId: string | null }[]
  heads: { id: string; name: string; parentId?: string | null }[]
  /** Default GL Numbers mappings; empty when not configured. */
  currentEarningsAccountId: string
  retainedEarningsAccountId: string
  /** The mappings could not be read, which is not the same as not configured. */
  earningsMappingsUnavailable?: boolean
}

interface CenterFilter {
  /** Cost-center (OU) filter; 'unassigned' means lines with no cost center. */
  costCenterId?: string
  costCenterName?: string
}
export interface StandardBalanceSheetOptions extends CenterFilter {
  subtype: StandardBalanceSheetSubtype
  endDate: string
  ledgerFilters?: { ar: boolean; ap: boolean }
}
export interface PriorPeriodBalanceSheetOptions extends CenterFilter {
  subtype: PriorPeriodBalanceSheetSubtype
  endDate: string
}
export interface ComparativeBalanceSheetOptions extends CenterFilter {
  /** Months as YYYY-MM, in the order they are shown. */
  firstMonth: string
  secondMonth: string
  scope?: BalanceSheetAccountScope
}
export interface BalanceSheetResult { report: EmbeddedReport; warnings: string[] }

interface Row { number: string; name: string; amounts: bigint[] }
interface Group { name: string; accounts: Row[]; groups: Group[]; amounts: bigint[] }
interface Statement {
  /** Asset, Liability and Equity, in that order. */
  types: Group[]
  unknown: Row[]
  liabilityAndEquity: bigint[]
  warnings: string[]
  money: (value: bigint) => string
  centerName: string
}
interface AccountState { amounts: bigint[]; hasTransactions: boolean; isEarnings: boolean }

const typeNames = ['Asset', 'Liability', 'Equity']
const EQUITY = 2
const HISTORICAL = '[historical]'

function day(value: string): Date {
  const date = new Date(`${value}T00:00:00Z`)
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value) || !Number.isFinite(+date) || date.toISOString().slice(0, 10) !== value)
    throw Error('Select valid report dates.')
  return date
}

/** Last calendar day of a YYYY-MM month, as an ISO date. */
export function monthEnd(month: string): string {
  const date = day(`${month}-01`)
  date.setUTCMonth(date.getUTCMonth() + 1, 0)
  return date.toISOString().slice(0, 10)
}

function fiscalYearStart(date: string, firstMonth: number): string {
  const year = Number(date.slice(0, 4)) - (Number(date.slice(5, 7)) < firstMonth ? 1 : 0)
  return `${year}-${String(firstMonth).padStart(2, '0')}-01`
}

function moneyFormatter(decimals: number | undefined): (value: bigint) => string {
  const digits = Math.max(0, Math.min(6, decimals ?? 2))
  const formatter = new Intl.NumberFormat('en-GH', { minimumFractionDigits: digits, maximumFractionDigits: digits })
  const format = (value: bigint) =>
    (formatter.format as unknown as (decimal: string) => string)(`${value / 1000000n}.${String(value % 1000000n).padStart(6, '0')}`)
  return (value) => (value < 0n ? `(${format(-value)})` : format(value))
}

/** Account-number order; rows without a usable number go last. */
function compareNumbers(a: string, b: string): number {
  const unnumbered = (value: string) => (!value || value === HISTORICAL ? 1 : 0)
  return unnumbered(a) - unnumbered(b) || a.localeCompare(b, 'en', { numeric: true })
}
const lowestNumber = (group: Group): string =>
  [...group.accounts.map((row) => row.number), ...group.groups.map(lowestNumber)].sort(compareNumbers)[0] ?? ''
function sortGroup(group: Group) {
  group.accounts.sort((a, b) => compareNumbers(a.number, b.number))
  group.groups.sort((a, b) => compareNumbers(lowestNumber(a), lowestNumber(b)))
  group.groups.forEach(sortGroup)
}

function buildStatement(
  snapshot: FinancialSnapshot,
  chart: BalanceSheetChart,
  options: CenterFilter & {
    /** As-of dates, one per amount column. */
    dates: string[]
    /** Heading levels to keep below the type; deeper ones fold into their parent. */
    headingLevels?: number
    include: (account: AccountState) => boolean
  },
): Statement {
  const { dates } = options
  dates.forEach(day)
  const through = dates.reduce((a, b) => (a > b ? a : b))
  if (through > snapshot.through) throw Error('Report date must be within the loaded snapshot.')
  const yearStarts = dates.map((date) => fiscalYearStart(date, snapshot.fiscalMonth || 1))
  const zero = () => dates.map(() => 0n)
  const add = (target: bigint[], amounts: bigint[]) => amounts.forEach((amount, i) => { target[i]! += amount })
  const accountType = (value: number) => (Number.isInteger(value) && value >= 0 && value <= 4 ? value : -1)

  const center = options.costCenterId || ''
  const lines = snapshot.lines.filter(
    (line) => line.date <= through && (!center || (center === 'unassigned' ? !line.costCenterId : line.costCenterId === center)),
  )
  const live = new Map(snapshot.accounts.map((account) => [account.id, { ...account, type: accountType(account.type) }]))
  const accounts = new Map<string, ReportAccount>(live)
  for (const line of lines)
    if (!accounts.has(line.accountId))
      accounts.set(line.accountId, {
        id: line.accountId,
        number: HISTORICAL,
        name: line.accountName || 'Unavailable account',
        type: accountType(line.type),
      })

  // Signed balances per account, and unclosed profit/(loss) split by fiscal year.
  const balances = new Map<string, bigint[]>()
  const earnings = {
    retained: { label: 'Retained Earnings', accountId: chart.retainedEarningsAccountId, amounts: zero(), hasTransactions: false },
    current: { label: 'Current Earning <Loss>', accountId: chart.currentEarningsAccountId, amounts: zero(), hasTransactions: false },
  }
  for (const line of lines) {
    const { type } = accounts.get(line.accountId)!
    const debit = micros(line.debit) - micros(line.credit)
    if (type === 3 || type === 4) {
      dates.forEach((date, i) => {
        if (line.date > date) return
        const target = line.date >= yearStarts[i]! ? earnings.current : earnings.retained
        target.amounts[i]! -= debit
        target.hasTransactions = true
      })
      continue
    }
    let amounts = balances.get(line.accountId)
    if (!amounts) balances.set(line.accountId, (amounts = zero()))
    // Unknown accounts stay debit-positive: they belong to no side.
    const amount = type === 1 || type === EQUITY ? -debit : debit
    dates.forEach((date, i) => { if (line.date <= date) amounts[i]! += amount })
  }

  const roots: Group[] = typeNames.map((name) => ({ name, accounts: [], groups: [], amounts: zero() }))
  const place = (type: number, headings: string[], row: Row) => {
    let group = roots[type]!
    add(group.amounts, row.amounts)
    for (const name of headings.slice(0, options.headingLevels)) {
      let child = group.groups.find((item) => item.name === name)
      if (!child) group.groups.push((child = { name, accounts: [], groups: [], amounts: zero() }))
      add(child.amounts, row.amounts)
      group = child
    }
    group.accounts.push(row)
  }

  const hierarchy = accountHierarchyResolver(chart.controls, chart.heads)
  const placement = new Map(chart.accounts.map((account) => [account.id, account]))
  const unknown: Row[] = []
  // Only a live equity account can carry computed earnings.
  const mapped = Object.values(earnings).filter((item) => live.get(item.accountId)?.type === EQUITY)
  for (const account of accounts.values()) {
    if (account.type === 3 || account.type === 4) continue
    const own = mapped.filter((item) => item.accountId === account.id)
    const amounts = [...(balances.get(account.id) ?? zero())]
    own.forEach((item) => add(amounts, item.amounts))
    const hasTransactions = balances.has(account.id) || own.some((item) => item.hasTransactions)
    const row = { number: account.number, name: account.name, amounts }
    if (account.type === -1) {
      if (hasTransactions) unknown.push(row)
      continue
    }
    if (!options.include({ amounts, hasTransactions, isEarnings: own.length > 0 })) continue
    const { accountHeaderId = '', accountGroupId = '' } = placement.get(account.id) ?? {}
    place(account.type, hierarchy({ accountType: account.type, accountHeaderId, accountGroupId }, { keepRoot: true }).slice(1), row)
  }
  const unmapped = Object.values(earnings).filter((item) => !mapped.includes(item) && item.hasTransactions)
  for (const { label, amounts, hasTransactions } of unmapped)
    if (options.include({ amounts, hasTransactions, isEarnings: true }))
      place(EQUITY, ['Earnings'], { number: '', name: label, amounts })
  roots.forEach(sortGroup)
  unknown.sort((a, b) => compareNumbers(a.number, b.number))

  const money = moneyFormatter(snapshot.decimals)
  const liabilityAndEquity = dates.map((_, i) => roots[1]!.amounts[i]! + roots[EQUITY]!.amounts[i]!)
  const warnings: string[] = []
  if (!lines.length)
    warnings.push('No posted ledger lines match this scope. Draft, approved-only, voided and unposted entries are excluded.')
  if (!snapshot.companyName) warnings.push('Company profile is not configured.')
  if (lines.some((line) => live.has(line.accountId) && live.get(line.accountId)!.type !== accountType(line.type)))
    warnings.push('Historical account types differ from the current chart. Statements use the current chart classification; review reclassifications.')
  if (lines.some((line) => !live.has(line.accountId)))
    warnings.push('Historical deleted/unavailable accounts are included using their posted line identity; review their AccountType in the Chart of Accounts.')
  if (unmapped.length)
    warnings.push(`${chart.earningsMappingsUnavailable
      ? 'Default GL Numbers could not be read'
      : `No equity account is mapped for ${unmapped.map((item) => item.label).join(' or ')} in Default GL Numbers`}, so the computed amount is shown under Earnings without an account number.`)
  if (center)
    warnings.push('Cost-center-filtered balance sheet may not balance if only one side of a journal carries this cost center.')
  if (unknown.length)
    warnings.push('Unknown AccountType accounts are shown separately and excluded from the balance sheet totals. Review the Chart of Accounts.')
  dates.forEach((date, i) => {
    const difference = roots[0]!.amounts[i]! - liabilityAndEquity[i]!
    if (difference !== 0n)
      warnings.push(`Balance sheet does not balance as of ${formatReportDate(date)}: Total Asset less Total Liability & Equity is ${money(difference)}.`)
  })

  const centerName = !center
    ? ''
    : center === 'unassigned'
      ? 'Unassigned cost center'
      : options.costCenterName?.trim() || lines.find((line) => line.costCenter)?.costCenter || 'Unavailable cost center'
  return { types: roots, unknown, liabilityAndEquity, warnings, money, centerName }
}

/** Closing rows shared by every layout: grand total, Unknown accounts, notes. */
function closingSections(statement: Statement, textColumns: number): ReportSection[] {
  const amounts = (values: bigint[]) => values.map(statement.money)
  const blanks = (count: number) => Array<string>(count).fill('')
  const sections: ReportSection[] = [{
    title: 'Total Liability & Equity',
    hideHeading: true,
    emphasized: true,
    total: true,
    rows: [['Total Liability & Equity', ...blanks(textColumns - 1), ...amounts(statement.liabilityAndEquity)]],
  }]
  if (statement.unknown.length)
    sections.push({
      title: 'Unknown accounts (excluded from balance sheet totals; Dr + / Cr −)',
      indent: 0,
      rows: statement.unknown.map((row) => [
        ...(textColumns > 1 ? [row.number, row.name] : [`${row.number} · ${row.name}`]),
        ...amounts(row.amounts),
      ]),
    })
  if (statement.warnings.length)
    sections.push({
      title: 'Report notes',
      rows: statement.warnings.map((warning) => [warning, ...blanks(textColumns - 1 + statement.liabilityAndEquity.length)]),
    })
  return sections
}

/** Account-level body: headings, accounts, a total per heading and per type. */
function accountSections(
  statement: Statement,
  labels: { group: (name: string, level: number) => string; type: (name: string) => string },
): ReportSection[] {
  const sections: ReportSection[] = []
  const amounts = (values: bigint[]) => values.map(statement.money)
  const total = (label: string, path: string[], values: bigint[]) =>
    sections.push({ title: label, path, indent: path.length - 1, emphasized: true, total: true, rows: [[label, '', ...amounts(values)]] })
  const visit = (group: Group, path: string[]) => {
    if (group.accounts.length)
      sections.push({
        title: path.join(' / '),
        path,
        indent: 0,
        rows: group.accounts.map((row) => [row.number, row.name, ...amounts(row.amounts)]),
      })
    for (const child of group.groups) {
      const childPath = [...path, child.name]
      visit(child, childPath)
      const label = labels.group(child.name, childPath.length - 1)
      if (label) total(label, childPath, child.amounts)
    }
  }
  for (const type of statement.types) {
    visit(type, [type.name])
    total(labels.type(type.name), [type.name], type.amounts)
  }
  return [...sections, ...closingSections(statement, 2)]
}

/** Heading-level body: one row per heading, down to `levels`. */
function summarySections(statement: Statement, levels: number): ReportSection[] {
  const sections: ReportSection[] = []
  for (const type of statement.types) {
    const path = [type.name]
    const visit = (group: Group, level: number) => {
      if (level > levels) return
      for (const child of group.groups) {
        sections.push({ title: child.name, path, indent: level, emphasized: true, rows: [[child.name, ...child.amounts.map(statement.money)]] })
        visit(child, level + 1)
      }
    }
    visit(type, 1)
    sections.push({
      title: `Total ${type.name}`,
      path,
      indent: 0,
      emphasized: true,
      total: true,
      rows: [[`Total ${type.name}`, ...type.amounts.map(statement.money)]],
    })
  }
  return [...sections, ...closingSections(statement, 1)]
}

const detailColumns: ReportColumn[] = [
  { key: 'number', title: 'Account No.', width: 16 },
  { key: 'name', title: 'Account Name', width: 60 },
  { key: 'balance', title: 'Balance', width: 24, alignment: 'right' },
]
// The summary samples have no column headings.
const summaryColumns: ReportColumn[] = [
  { key: 'name', title: '', width: 74 },
  { key: 'balance', title: '', width: 26, alignment: 'right' },
]

function finish(
  snapshot: FinancialSnapshot,
  statement: Statement,
  parts: { id: string; title: string; details: string[]; columns: ReportColumn[]; sections: ReportSection[] },
): BalanceSheetResult {
  const { id, title, columns, sections } = parts
  const subtitle = [
    snapshot.unitName,
    `${snapshot.currencyCode} (base)`,
    ...parts.details,
    statement.centerName && `Cost center: ${statement.centerName}`,
  ].filter(Boolean).join(' · ')
  return {
    warnings: statement.warnings,
    report: {
      id,
      title,
      subtitle,
      companyName: snapshot.companyName || 'Company profile not configured',
      generatedAt: snapshot.generatedAt,
      columns,
      sections,
      landscape: false,
      statement: true,
    },
  }
}

/** Accounts with a balance, plus the earnings accounts even at zero, as in the samples. */
const withBalance = (account: AccountState) => account.isEarnings || account.amounts.some((amount) => amount !== 0n)

export function buildStandardBalanceSheet(
  snapshot: FinancialSnapshot,
  chart: BalanceSheetChart,
  options: StandardBalanceSheetOptions,
): BalanceSheetResult {
  const { subtype, endDate, ledgerFilters } = options
  const statement = buildStatement(snapshot, chart, { ...options, dates: [endDate], include: withBalance })
  // G/L is applied by the snapshot query. Posted batches carry no A/R or A/P
  // source yet, so say so rather than imply those boxes changed the figures.
  const pending = [...(ledgerFilters?.ar ? ['A/R'] : []), ...(ledgerFilters?.ap ? ['AP'] : [])]
  if (pending.length)
    statement.warnings.push(
      `${pending.join(' and ')} ledger-type filter${pending.length > 1 ? 's' : ''} not applied yet; G/L transaction-source filtering is applied by the database snapshot query.`,
    )
  const detail = subtype === 'I'
  return finish(snapshot, statement, {
    id: `standard-balance-sheet-${subtype.toLowerCase()}`,
    title: `STANDARD BALANCE SHEET AS OF ${formatReportDate(endDate).toUpperCase()}`,
    details: [],
    columns: detail ? detailColumns : summaryColumns,
    sections: detail
      ? accountSections(statement, { group: (name) => `Sub-Total For ${name}`, type: (name) => `Total For ${name}` })
      : summarySections(statement, subtype === 'II' ? 1 : Infinity),
  })
}

export function buildPriorPeriodBalanceSheet(
  snapshot: FinancialSnapshot,
  chart: BalanceSheetChart,
  options: PriorPeriodBalanceSheetOptions,
): BalanceSheetResult {
  const { subtype, endDate } = options
  const detail = subtype === 'I'
  const statement = buildStatement(snapshot, chart, { ...options, dates: [endDate], headingLevels: 2, include: withBalance })
  return finish(snapshot, statement, {
    id: `prior-period-balance-sheet-${subtype.toLowerCase()}`,
    title: 'PRIOR PERIOD BALANCE SHEET',
    details: [`Balance Sheet for the Period Ending: ${formatReportDate(endDate)}`],
    columns: detail ? detailColumns : summaryColumns,
    sections: detail
      ? accountSections(statement, {
          // The sample subtotals the top-level head only.
          group: (name, level) => (level === 1 ? `Sub-Total ${name}` : ''),
          type: (name) => `Total for ${name}`,
        })
      : summarySections(statement, 1),
  })
}

/**
 * `scope` looks at posted transactions up to the later month end, so "with
 * transactions" keeps every balance and totals stay complete; "without" lists
 * the accounts never posted to by then.
 */
export function buildComparativeBalanceSheet(
  snapshot: FinancialSnapshot,
  chart: BalanceSheetChart,
  options: ComparativeBalanceSheetOptions,
): BalanceSheetResult {
  const { scope = 'all' } = options
  const dates = [monthEnd(options.firstMonth), monthEnd(options.secondMonth)]
  const monthLabel = (date: string) => formatReportDate(date).slice(3)
  const statement = buildStatement(snapshot, chart, {
    ...options,
    dates,
    headingLevels: 2,
    include: (account) => scope === 'all' || account.hasTransactions === (scope === 'with-transactions'),
  })
  return finish(snapshot, statement, {
    id: 'comparative-balance-sheet',
    title: 'COMPARATIVE BALANCE SHEET',
    details: [
      `${monthLabel(dates[0]!)} and ${monthLabel(dates[1]!)}`,
      scope === 'all' ? '' : `Accounts ${scope === 'with-transactions' ? 'with' : 'without'} transactions`,
    ],
    columns: [
      { key: 'number', title: 'Account No.', width: 14 },
      { key: 'name', title: 'Account Name', width: 36 },
      ...dates.map((date, i): ReportColumn => ({ key: `balance-${i + 1}`, title: `Balance As Of ${monthLabel(date)}`, width: 25, alignment: 'right' })),
    ],
    sections: accountSections(statement, { group: (name) => `Total For ${name}`, type: (name) => `Total For ${name}` }),
  })
}
