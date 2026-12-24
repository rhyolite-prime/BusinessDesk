import { accountHierarchyResolver } from './chart-of-accounts'
import { micros, type BalanceSnapshot, type PostedBalance, type ReportAccount, type ReportBudget } from './financial-reports'
import type { OperatingStatementChart, OperatingStatementColumn, ReportGenerationResponse } from './report-generation'
import { formatReportDate } from './report-timestamp'
import type { EmbeddedReport, ReportColumn, ReportSection } from './report-types'

/**
 * Operating Statement reports, built to the legacy samples in
 * `report-templates/`:
 *   Basic       basic.pdf                        Income/Expenditure as at the
 *                                                end date: Current (the month
 *                                                of the end date) and YTD
 *                                                columns, chart headings with
 *                                                "Sub total for" rows and a
 *                                                Net income row.
 *   Budget      budget.pdf                       Operating statement for the
 *                                                year ending: cumulative and
 *                                                month actual/budget/variance/
 *                                                % over every classification.
 *   Prior       prior-period.pdf                 The same body as Basic for a
 *                                                selected accounting period.
 *   Expenditure expenditure-returns-*.pdf        Budget-execution return: the
 *                                                template's columns (approved
 *                                                estimate A, month B, prior
 *                                                months C, to date D, balance
 *                                                A−D) developed into one
 *                                                report with a section per
 *                                                classification.
 *   Comparative comparative-operating-statement  Two selected months side by
 *               .pdf                             side, every classification.
 *   Revenue     revenue.pdf                      Revenue sources: Actual
 *                                                against the Expected (approved
 *                                                budget) for the year to date,
 *                                                with "Total For" rows and a
 *                                                grand Total.
 *   Cross Tab   cross-tab*.pdf                   Income/expenditure per month
 *                                                (Cumulative) or per quarter
 *                                                (Quarter 1…4 shows quarters
 *                                                1..N).
 *
 * Classification is AccountType only, as everywhere in reporting: amounts are
 * the natural-direction movement (Dr − Cr for Asset/Expense, Cr − Dr for
 * Liability/Equity/Revenue) of posted ledger lines inside each window, added
 * up in exact BigInt arithmetic. Headings come from the chart's account heads
 * and controls — never from account names or number ranges. AccountType cannot
 * separate cost of sales from operating or other expense, so the samples'
 * Gross Profit and Operating Profit rows are not manufactured; a warning says
 * so and Net income / (loss) (revenue less all expenses) is presented instead.
 *
 * The OU param is the cost-center filter (all centers, one center, or
 * unassigned-only); the database applies it to the posted totals before they
 * reach the report, and it filters the approved budgets here. Budget figures
 * use the revised monthly budget of approved/closed budgets. A/R and AP
 * checkboxes do not change amounts yet (posted batches carry no A/R or A/P
 * source) and add a warning; G/L is applied by the database snapshot query.
 */
export type OperatingReportKind =
  | 'operating-basic'
  | 'operating-budget'
  | 'operating-prior-period'
  | 'operating-expenditure'
  | 'operating-comparative'
  | 'operating-revenue'
  | 'operating-cross-tab'

export type OperatingReportResponse = Extract<ReportGenerationResponse, { kind: OperatingReportKind }>

export type CrossTabSubtype = 'cumulative' | 'q1' | 'q2' | 'q3' | 'q4'

/** User-facing names for the stable cross-tab sub-type values. */
export const crossTabSubtypeLabels: Record<CrossTabSubtype, string> = {
  cumulative: 'Cumulative',
  q1: 'Quarter 1',
  q2: 'Quarter 2',
  q3: 'Quarter 3',
  q4: 'Quarter 4',
}

/** Shared options every operating statement builder takes. */
export interface OperatingScopeOptions {
  chart: OperatingStatementChart
  /** Cost-center (OU) filter; 'unassigned' means lines with no cost center. */
  costCenterId?: string
  costCenterName?: string
}

export interface OperatingDateOptions extends OperatingScopeOptions {
  endDate: string
  withoutTransactions?: boolean
  ledgerFilters?: { ar: boolean; ap: boolean }
}

export interface OperatingPriorPeriodOptions extends OperatingScopeOptions {
  period: { beginDate: string; endDate: string }
  withoutTransactions?: boolean
}

export interface OperatingComparativeOptions extends OperatingScopeOptions {
  /** Months as YYYY-MM, in the order they are shown. */
  firstMonth?: string
  secondMonth?: string
}

export interface OperatingCrossTabOptions extends OperatingDateOptions {
  subtype: CrossTabSubtype
}

/** Page-side context filled from the report params when dispatching. */
export interface OperatingReportContext {
  endDate?: string
  firstMonth?: string
  secondMonth?: string
  withoutTransactions?: boolean
  ledgerFilters?: { ar: boolean; ap: boolean }
  costCenterId?: string
  costCenterName?: string
}

export type OperatingReportResult = { report: EmbeddedReport; warnings: string[] }

const typeNames = ['Asset', 'Liability', 'Equity', 'Revenue', 'Expense']
const INCOME_TYPES = [3, 4]
const ALL_TYPES = [0, 1, 2, 3, 4]
const HISTORICAL = '[historical]'

// --- dates, money and percentages ------------------------------------------

function day(value: string): Date {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) throw Error('Select valid report dates.')
  const date = new Date(`${value}T00:00:00Z`)
  if (!Number.isFinite(+date) || date.toISOString().slice(0, 10) !== value) throw Error('Select valid report dates.')
  return date
}

const iso = (date: Date) => date.toISOString().slice(0, 10)

/** First day of the calendar month containing `value`. */
function monthStart(value: string): string {
  return `${day(value).toISOString().slice(0, 7)}-01`
}

/** Last day of the calendar month containing `value`. */
function monthEnd(value: string): string {
  const date = day(monthStart(value))
  date.setUTCMonth(date.getUTCMonth() + 1, 0)
  return iso(date)
}

/** First day of the fiscal year containing `value`; fiscalMonth is 1-12. */
function fiscalStart(value: string, fiscalMonth: number): string {
  const date = day(value)
  const month = fiscalMonth || 1
  const year = date.getUTCFullYear() - (date.getUTCMonth() + 1 < month ? 1 : 0)
  return `${year}-${String(month).padStart(2, '0')}-01`
}

/** Last day of the fiscal year containing `value`. */
function fiscalEnd(value: string, fiscalMonth: number): string {
  const start = day(fiscalStart(value, fiscalMonth))
  start.setUTCFullYear(start.getUTCFullYear() + 1)
  start.setUTCDate(0)
  return iso(start)
}

function moneyFormatter(decimals: number | undefined) {
  const digits = Math.max(0, Math.min(6, decimals ?? 2))
  const formatter = new Intl.NumberFormat('en-GH', { minimumFractionDigits: digits, maximumFractionDigits: digits })
  const format = (value: bigint) =>
    (formatter.format as unknown as (decimal: string) => string)(
      `${value / 1000000n}.${String(value % 1000000n).padStart(6, '0')}`,
    )
  /** Negative amounts are parenthesised, as in the samples. */
  return (value: bigint) => (value < 0n ? `(${format(-value)})` : format(value))
}

/** Variance percentage of `base`; N/A when there is no budget to divide by. */
function percent(value: bigint, base: bigint): string {
  if (base === 0n) return 'N/A'
  const scaled = (value * 10000n) / base
  const magnitude = scaled < 0n ? -scaled : scaled
  return `${scaled < 0n ? '-' : ''}${magnitude / 100n}.${String(magnitude % 100n).padStart(2, '0')}%`
}

const monthShort = (value: string) => new Intl.DateTimeFormat('en-GB', { month: 'short', timeZone: 'UTC' }).format(day(value))
const monthLong = (value: string) => new Intl.DateTimeFormat('en-GB', { month: 'long', timeZone: 'UTC' }).format(day(value))

/** Account-number order; rows without a usable number go last. */
function compareNumbers(a: string, b: string): number {
  const unnumbered = (value: string) => (!value || value === HISTORICAL ? 1 : 0)
  return unnumbered(a) - unnumbered(b) || a.localeCompare(b, 'en', { numeric: true })
}

// --- roster: the chart accounts a statement can show ------------------------

interface StatementAccount extends ReportAccount {
  accountHeaderId: string | null
  accountGroupId: string | null
}

interface Roster {
  accounts: Map<string, StatementAccount>
  list: StatementAccount[]
  warnings: string[]
}

function roster(snapshot: BalanceSnapshot): Roster {
  const accountType = (value: number) => (Number.isInteger(value) && value >= 0 && value <= 4 ? value : -1)
  const accounts = new Map<string, StatementAccount>()
  for (const account of snapshot.accounts) accounts.set(account.id, { ...account, type: accountType(account.type) })
  const missing: StatementAccount[] = []
  for (const posted of snapshot.postedAccounts) {
    if (accounts.has(posted.id)) continue
    const row: StatementAccount = {
      id: posted.id,
      number: HISTORICAL,
      name: posted.name || 'Unavailable account',
      type: accountType(posted.type),
      accountHeaderId: null,
      accountGroupId: null,
    }
    accounts.set(posted.id, row)
    missing.push(row)
  }
  const warnings: string[] = []
  if (
    snapshot.postedAccounts.some((posted) => {
      const live = accounts.get(posted.id)
      return !!live && live.type !== accountType(posted.type)
    })
  )
    warnings.push(
      'Historical account types differ from the current chart. Statements use the current chart classification; review reclassifications.',
    )
  if (missing.length)
    warnings.push(
      'Historical deleted/unavailable accounts are included using their posted line identity; review their AccountType in the Chart of Accounts.',
    )
  const list = [...accounts.values()].sort(
    (a, b) => a.type - b.type || compareNumbers(a.number, b.number) || a.id.localeCompare(b.id),
  )
  return { accounts, list, warnings }
}

// --- amounts ----------------------------------------------------------------

/** Natural-direction movement: Dr − Cr for Asset/Expense, Cr − Dr otherwise. */
function natural(type: number, net: bigint): bigint {
  return type === 1 || type === 2 || type === 3 ? -net : net
}

/** Posted net (Dr − Cr) per account for postings dated inside [from, to]. */
function windowFigures(balances: PostedBalance[], from: string, to: string): Map<string, bigint> {
  const figures = new Map<string, bigint>()
  for (const row of balances) {
    if (row.date < from || row.date > to) continue
    figures.set(row.accountId, (figures.get(row.accountId) ?? 0n) + micros(row.debit) - micros(row.credit))
  }
  return figures
}

function naturalFigures(
  balances: PostedBalance[],
  from: string,
  to: string,
  accounts: Map<string, StatementAccount>,
): Map<string, bigint> {
  const figures = new Map<string, bigint>()
  for (const [accountId, net] of windowFigures(balances, from, to))
    figures.set(accountId, natural(accounts.get(accountId)?.type ?? -1, net))
  return figures
}

const centerMatches = (budget: ReportBudget, costCenterId: string | undefined): boolean =>
  !costCenterId || (costCenterId === 'unassigned' ? !budget.costCenterId : budget.costCenterId === costCenterId)

/** Revised monthly budgets summed per account for the months in [from, to] (YYYY-MM). */
function budgetFigures(
  budgets: ReportBudget[],
  from: string,
  to: string,
  costCenterId: string | undefined,
): Map<string, bigint> {
  const figures = new Map<string, bigint>()
  for (const budget of budgets) {
    if (!centerMatches(budget, costCenterId)) continue
    const key = `${budget.year}-${String(budget.month).padStart(2, '0')}`
    if (key < from || key > to) continue
    figures.set(budget.accountId, (figures.get(budget.accountId) ?? 0n) + micros(budget.revised))
  }
  return figures
}

const monthKey = (value: string) => value.slice(0, 7)

// --- headings and section assembly -----------------------------------------

interface StatementRow {
  account: StatementAccount
  headings: string[]
  values: bigint[]
}

interface HeadingGroup {
  name: string
  path: string[]
  rows: StatementRow[]
  groups: HeadingGroup[]
  amounts: bigint[]
}

interface TypeGroup {
  type: number
  name: string
  rows: StatementRow[]
  groups: HeadingGroup[]
  amounts: bigint[]
}

const zeroValues = (count: number) => Array.from({ length: count }, () => 0n)
const addValues = (target: bigint[], values: bigint[]) => values.forEach((value, index) => { target[index]! += value })

function buildTypeGroups(rows: StatementRow[], types: number[], amountCount: number, useHeadings: boolean): TypeGroup[] {
  const byType = new Map<number, TypeGroup>()
  for (const type of types)
    byType.set(type, { type, name: typeNames[type] ?? 'Unknown', rows: [], groups: [], amounts: zeroValues(amountCount) })
  for (const row of rows) {
    const typeGroup = byType.get(row.account.type)
    if (!typeGroup) continue
    addValues(typeGroup.amounts, row.values)
    if (!useHeadings || !row.headings.length) {
      typeGroup.rows.push(row)
      continue
    }
    let list = typeGroup.groups
    let path: string[] = []
    let deepest: { rows: StatementRow[] } = typeGroup
    for (const name of row.headings) {
      path = [...path, name]
      let child = list.find((group) => group.name === name)
      if (!child) list.push((child = { name, path, rows: [], groups: [], amounts: zeroValues(amountCount) }))
      addValues(child.amounts, row.values)
      list = child.groups
      deepest = child
    }
    deepest.rows.push(row)
  }
  for (const group of byType.values()) {
    group.rows.sort((a, b) => compareNumbers(a.account.number, b.account.number))
    sortGroups(group.groups)
  }
  return [...byType.values()]
}

const lowestNumber = (group: HeadingGroup): string =>
  [...group.rows.map((row) => row.account.number), ...group.groups.map(lowestNumber)].sort(compareNumbers)[0] ?? ''

function sortGroups(groups: HeadingGroup[]) {
  groups.sort((a, b) => compareNumbers(lowestNumber(a), lowestNumber(b)))
  for (const group of groups) {
    group.rows.sort((a, b) => compareNumbers(a.account.number, b.account.number))
    sortGroups(group.groups)
  }
}

interface RenderContext {
  /** Cells of one account row: text columns, then one cell per amount column. */
  rowCells: (row: StatementRow) => string[]
  /** Subtotal/total row: label, text filler, then one cell per amount column. */
  totalCells: (label: string, values: bigint[]) => string[]
  /** Heading-level subtotal rows; undefined omits them (flat reports). */
  groupLabel?: (name: string, depth: number) => string
  /** Type-level total row; undefined omits it (the grand Total replaces it). */
  typeLabel?: (name: string) => string
}

const accountLabel = (account: StatementAccount) => `${account.number} - ${account.name}`

function renderGroupedSections(sections: ReportSection[], typeGroup: TypeGroup, context: RenderContext) {
  const visit = (group: HeadingGroup, path: string[]) => {
    if (group.rows.length)
      sections.push({ title: path.join(' / '), path, indent: 0, rows: group.rows.map(context.rowCells) })
    for (const child of group.groups) {
      const childPath = [...path, child.name]
      visit(child, childPath)
      const label = context.groupLabel?.(child.name, childPath.length - 1)
      if (label)
        sections.push({
          title: label,
          path: childPath,
          indent: childPath.length - 1,
          emphasized: true,
          total: true,
          rows: [context.totalCells(label, child.amounts)],
        })
    }
  }
  if (typeGroup.rows.length)
    sections.push({ title: typeGroup.name, path: [typeGroup.name], indent: 0, rows: typeGroup.rows.map(context.rowCells) })
  visit(
    { name: typeGroup.name, path: [typeGroup.name], rows: [], groups: typeGroup.groups, amounts: typeGroup.amounts },
    [typeGroup.name],
  )
  const label = context.typeLabel?.(typeGroup.name)
  if (label)
    sections.push({
      title: label,
      path: [typeGroup.name],
      indent: 0,
      emphasized: true,
      total: true,
      rows: [context.totalCells(label, typeGroup.amounts)],
    })
}

/** Flat body: every account of the classification in one section, then its total. */
function renderFlatSections(sections: ReportSection[], typeGroup: TypeGroup, context: RenderContext) {
  const rows = [...typeGroup.rows]
  const collect = (groups: HeadingGroup[]) => {
    for (const group of groups) {
      rows.push(...group.rows)
      collect(group.groups)
    }
  }
  collect(typeGroup.groups)
  if (!rows.length) return
  sections.push({ title: typeGroup.name, path: [typeGroup.name], indent: 0, rows: rows.map(context.rowCells) })
  const label = context.typeLabel?.(typeGroup.name)
  if (label)
    sections.push({
      title: label,
      path: [typeGroup.name],
      indent: 0,
      emphasized: true,
      total: true,
      rows: [context.totalCells(label, typeGroup.amounts)],
    })
}

// --- shared warnings and framing -------------------------------------------

interface WarningInput {
  snapshot: BalanceSnapshot
  rosterWarnings: string[]
  /** Whether any posted line is in scope (column reports pass their own). */
  hasPostings: boolean
  costCenterId?: string
  costCenterName?: string
  ledgerFilters?: { ar: boolean; ap: boolean }
}

function statementWarnings(input: WarningInput): string[] {
  const warnings: string[] = [...input.rosterWarnings]
  if (!input.hasPostings)
    warnings.push('No posted ledger lines match this scope. Draft, approved-only, voided and unposted entries are excluded.')
  if (!input.snapshot.companyName) warnings.push('Company profile is not configured.')
  if (input.costCenterId)
    warnings.push('Cost-center-filtered statements may not balance if only one side of a journal carries this cost center.')
  const pending = [...(input.ledgerFilters?.ar ? ['A/R'] : []), ...(input.ledgerFilters?.ap ? ['AP'] : [])]
  if (pending.length)
    warnings.push(
      `${pending.join(' and ')} ledger-type filter${pending.length > 1 ? 's' : ''} not applied yet; G/L transaction-source filtering is applied by the database snapshot query.`,
    )
  return warnings
}

const MULTISTEP_NOTE =
  'AccountType cannot separate cost of sales, operating expense and other expense, so the Gross Profit and Operating Profit rows of the sample are not presented; Net income / (loss) is revenue less all expenses.'

function centerNameFor(options: OperatingScopeOptions, snapshot: BalanceSnapshot): string {
  const center = options.costCenterId || ''
  if (!center) return ''
  if (center === 'unassigned') return 'Unassigned cost center'
  return (
    options.costCenterName?.trim() ||
    snapshot.costCenters.find((item) => item.id === center)?.name ||
    'Unavailable cost center'
  )
}

function unknownSection(rows: StatementRow[], context: RenderContext, title: string): ReportSection | null {
  if (!rows.length) return null
  return { title, rows: rows.map(context.rowCells) }
}

function finishReport(parts: {
  id: string
  title: string
  subtitle: string
  snapshot: BalanceSnapshot
  columns: ReportColumn[]
  sections: ReportSection[]
  landscape?: boolean
}): EmbeddedReport {
  return {
    id: parts.id,
    title: parts.title,
    companyName: parts.snapshot.companyName || 'Company profile not configured',
    generatedAt: parts.snapshot.generatedAt,
    subtitle: parts.subtitle,
    columns: parts.columns,
    sections: parts.sections,
    landscape: parts.landscape ?? parts.columns.length >= 6,
    statement: true,
  }
}

function buildRows(
  accounts: readonly StatementAccount[],
  include: (account: StatementAccount) => boolean,
  values: (account: StatementAccount) => bigint[],
  headings: (account: StatementAccount) => string[],
): StatementRow[] {
  const rows: StatementRow[] = []
  for (const account of accounts) {
    if (!include(account)) continue
    rows.push({ account, headings: headings(account), values: values(account) })
  }
  return rows
}

const UNKNOWN_INCOME_TITLE = 'Unknown accounts (excluded from income totals; Dr + / Cr −)'
const UNKNOWN_STATEMENT_TITLE = 'Unknown accounts (excluded from statement totals; Dr + / Cr −)'

// --- Basic Operating Statement (basic.pdf) ----------------------------------

export function buildBasicOperatingStatement(
  snapshot: BalanceSnapshot,
  options: OperatingDateOptions,
): OperatingReportResult {
  const { endDate } = options
  day(endDate)
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  const start = monthStart(endDate)
  const yearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  const current = naturalFigures(snapshot.balances, start, endDate, chart.accounts)
  const yearToDate = naturalFigures(snapshot.balances, yearStart, endDate, chart.accounts)
  const values = (account: StatementAccount) => [current.get(account.id) ?? 0n, yearToDate.get(account.id) ?? 0n]
  const inScope = (account: StatementAccount) =>
    INCOME_TYPES.includes(account.type) &&
    (options.withoutTransactions || current.has(account.id) || yearToDate.has(account.id))

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, INCOME_TYPES, 2, true)
  const context: RenderContext = {
    rowCells: (row) => [accountLabel(row.account), ...row.values.map(money)],
    totalCells: (label, amounts) => [label, ...amounts.map(money)],
    groupLabel: (name) => `Sub total for: ${name}`,
    typeLabel: (name) => `Sub total for: ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderGroupedSections(sections, group, context)

  const revenue = groups.find((group) => group.type === 3)?.amounts ?? [0n, 0n]
  const expense = groups.find((group) => group.type === 4)?.amounts ?? [0n, 0n]
  sections.push({
    title: 'Net income / (loss)',
    hideHeading: true,
    emphasized: true,
    total: true,
    rows: [['Net income / (loss)', money(revenue[0]! - expense[0]!), money(revenue[1]! - expense[1]!)]],
  })

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && (current.has(account.id) || yearToDate.has(account.id)),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: snapshot.balances.length > 0,
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
    ledgerFilters: options.ledgerFilters,
  })
  warnings.push(MULTISTEP_NOTE)
  const unknownRow = unknownSection(unknown, context, UNKNOWN_INCOME_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-basic',
      title: `INCOME / EXPENDITURE AS AT ${formatReportDate(endDate).toUpperCase()}`,
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        `Current: ${formatReportDate(start)} to ${formatReportDate(endDate)}`,
        `Fiscal year to date: ${formatReportDate(yearStart)} to ${formatReportDate(endDate)}`,
        centerName && `Cost center: ${centerName}`,
        options.withoutTransactions && 'Accounts without transactions',
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account', width: 50 },
        { key: 'current', title: 'Current', width: 25, alignment: 'right' },
        { key: 'ytd', title: 'YTD', width: 25, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Budget (budget.pdf) ----------------------------------------------------

export function buildBudgetOperatingStatement(
  snapshot: BalanceSnapshot,
  budgets: ReportBudget[],
  options: OperatingDateOptions,
): OperatingReportResult {
  const { endDate } = options
  day(endDate)
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  const start = monthStart(endDate)
  const yearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  const actual = naturalFigures(snapshot.balances, yearStart, endDate, chart.accounts)
  const monthActual = naturalFigures(snapshot.balances, start, endDate, chart.accounts)
  const cumulativeBudget = budgetFigures(budgets, monthKey(yearStart), monthKey(endDate), options.costCenterId)
  const monthlyBudget = budgetFigures(budgets, monthKey(start), monthKey(endDate), options.costCenterId)
  const values = (account: StatementAccount) => {
    const cumActual = actual.get(account.id) ?? 0n
    const cumBudget = cumulativeBudget.get(account.id) ?? 0n
    const monActual = monthActual.get(account.id) ?? 0n
    const monBudget = monthlyBudget.get(account.id) ?? 0n
    return [cumActual, cumBudget, cumActual - cumBudget, monBudget, monActual, monActual - monBudget]
  }
  const inScope = (account: StatementAccount) =>
    ALL_TYPES.includes(account.type) && (options.withoutTransactions || values(account).some((value) => value !== 0n))

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, ALL_TYPES, 6, true)
  const context: RenderContext = {
    rowCells: (row) => [
      accountLabel(row.account),
      ...row.values.map(money),
      // Sample column order: month % before cumulative %.
      percent(row.values[5]!, row.values[3]!),
      percent(row.values[2]!, row.values[1]!),
    ],
    totalCells: (label, amounts) => [
      label,
      ...amounts.map(money),
      percent(amounts[5]!, amounts[3]!),
      percent(amounts[2]!, amounts[1]!),
    ],
    groupLabel: (name) => `Sub total for: ${name}`,
    typeLabel: (name) => `Sub total for: ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderGroupedSections(sections, group, context)

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && values(account).some((value) => value !== 0n),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: snapshot.balances.length > 0,
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
    ledgerFilters: options.ledgerFilters,
  })
  if (!budgets.length)
    warnings.push('No approved/closed budgets match this period and cost-center scope. Budget values are zero, not inferred.')
  warnings.push(
    'Budget amounts use the revised approved monthly budget; amounts are unit base currency. Overlapping approved budgets are additive.',
  )
  const unknownRow = unknownSection(unknown, context, UNKNOWN_STATEMENT_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-budget',
      title: `OPERATING STATEMENT FOR THE YEAR ENDING ${formatReportDate(endDate).toUpperCase()}`,
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        `Cumulative: ${formatReportDate(yearStart)} to ${formatReportDate(endDate)}`,
        `Month: ${formatReportDate(start)} to ${formatReportDate(endDate)}`,
        centerName && `Cost center: ${centerName}`,
        options.withoutTransactions && 'Accounts without transactions',
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account', width: 18 },
        { key: 'cum-actual', title: 'Cumulative Actual', width: 11, alignment: 'right' },
        { key: 'cum-budget', title: 'Cumulative Budget', width: 11, alignment: 'right' },
        { key: 'cum-variance', title: 'Cumulative Variance', width: 11, alignment: 'right' },
        { key: 'month-budget', title: 'Month Budget', width: 11, alignment: 'right' },
        { key: 'month-actual', title: 'Month Actual', width: 11, alignment: 'right' },
        { key: 'month-variance', title: 'Month Variance', width: 11, alignment: 'right' },
        { key: 'month-percent', title: 'Month % Variance', width: 8, alignment: 'right' },
        { key: 'cum-percent', title: 'Cumulative % Variance', width: 8, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Prior period operating statement (prior-period.pdf) --------------------

export function buildPriorPeriodOperatingStatement(
  snapshot: BalanceSnapshot,
  options: OperatingPriorPeriodOptions,
): OperatingReportResult {
  const { beginDate, endDate } = options.period
  day(beginDate)
  day(endDate)
  if (beginDate > endDate) throw Error('Select valid report dates.')
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  const yearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  const current = naturalFigures(snapshot.balances, beginDate, endDate, chart.accounts)
  const yearToDate = naturalFigures(snapshot.balances, yearStart, endDate, chart.accounts)
  const values = (account: StatementAccount) => [current.get(account.id) ?? 0n, yearToDate.get(account.id) ?? 0n]
  const inScope = (account: StatementAccount) =>
    INCOME_TYPES.includes(account.type) &&
    (options.withoutTransactions || current.has(account.id) || yearToDate.has(account.id))

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, INCOME_TYPES, 2, true)
  const context: RenderContext = {
    rowCells: (row) => [accountLabel(row.account), ...row.values.map(money)],
    totalCells: (label, amounts) => [label, ...amounts.map(money)],
    groupLabel: (name) => `Sub total for: ${name}`,
    typeLabel: (name) => `Sub total for: ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderGroupedSections(sections, group, context)

  const revenue = groups.find((group) => group.type === 3)?.amounts ?? [0n, 0n]
  const expense = groups.find((group) => group.type === 4)?.amounts ?? [0n, 0n]
  sections.push({
    title: 'Net income / (loss)',
    hideHeading: true,
    emphasized: true,
    total: true,
    rows: [['Net income / (loss)', money(revenue[0]! - expense[0]!), money(revenue[1]! - expense[1]!)]],
  })

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && (current.has(account.id) || yearToDate.has(account.id)),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: snapshot.balances.length > 0,
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
  })
  warnings.push(MULTISTEP_NOTE)
  const unknownRow = unknownSection(unknown, context, UNKNOWN_INCOME_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-prior-period',
      title: 'OPERATING STATEMENT',
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        `Period: ${formatReportDate(beginDate)} to ${formatReportDate(endDate)}`,
        'Current: selected period',
        `YTD: fiscal year from ${formatReportDate(yearStart)}`,
        centerName && `Cost center: ${centerName}`,
        options.withoutTransactions && 'Accounts without transactions',
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account', width: 50 },
        { key: 'current', title: 'Current', width: 25, alignment: 'right' },
        { key: 'ytd', title: 'YTD', width: 25, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Expenditure Returns (expenditure-returns-*.pdf) ------------------------

export function buildExpenditureReturns(
  snapshot: BalanceSnapshot,
  budgets: ReportBudget[],
  options: OperatingDateOptions,
): OperatingReportResult {
  const { endDate } = options
  day(endDate)
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  const start = monthStart(endDate)
  const yearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const yearEnd = fiscalEnd(endDate, snapshot.fiscalMonth || 1)
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  // A: the approved (revised) estimate for the whole fiscal year.
  const estimate = budgetFigures(budgets, monthKey(yearStart), monthKey(yearEnd), options.costCenterId)
  // B: the reporting month; D: the fiscal year to date; C = D − B.
  const monthMovement = naturalFigures(snapshot.balances, start, endDate, chart.accounts)
  const yearMovement = naturalFigures(snapshot.balances, yearStart, endDate, chart.accounts)
  const values = (account: StatementAccount) => {
    const expended = monthMovement.get(account.id) ?? 0n
    const toDate = yearMovement.get(account.id) ?? 0n
    const approved = estimate.get(account.id) ?? 0n
    return [approved, expended, toDate - expended, toDate, approved - toDate]
  }
  const inScope = (account: StatementAccount) =>
    ALL_TYPES.includes(account.type) && values(account).some((value) => value !== 0n)

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, ALL_TYPES, 5, false)
  const context: RenderContext = {
    rowCells: (row) => [accountLabel(row.account), row.headings.join(' / '), ...row.values.map(money)],
    totalCells: (label, amounts) => [label, '', ...amounts.map(money)],
    typeLabel: (name) => `Sub total for: ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderFlatSections(sections, group, context)

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && values(account).some((value) => value !== 0n),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: snapshot.balances.length > 0,
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
  })
  if (!budgets.length)
    warnings.push(
      'No approved/closed budgets match this fiscal year and cost-center scope. The approved estimate is zero, not inferred.',
    )
  warnings.push(
    'Management expenditure return using the budget-execution scheme (approved estimate A, month B, prior months C, to date D, balance A−D); this is not a statutory/tax filing. Amounts are unit base currency; approved estimates use the revised approved monthly budget.',
  )
  const unknownRow = unknownSection(unknown, context, UNKNOWN_STATEMENT_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-expenditure',
      title: `EXPENDITURE RETURNS FOR THE MONTH OF ${monthLong(endDate).toUpperCase()}, YEAR ${endDate.slice(0, 4)}`,
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        `Returns on: ${ALL_TYPES.map((type) => typeNames[type]).join(', ')}`,
        `Reporting month: ${formatReportDate(start)} to ${formatReportDate(endDate)}`,
        `Fiscal year: ${formatReportDate(yearStart)} to ${formatReportDate(yearEnd)}`,
        centerName && `Cost center: ${centerName}`,
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account title', width: 26 },
        { key: 'classification', title: 'Ref: sub item / classification', width: 16 },
        { key: 'estimate', title: 'Approved budget estimate for the year (A)', width: 12, alignment: 'right' },
        { key: 'month', title: 'Amount expended during the reporting month (B)', width: 12, alignment: 'right' },
        { key: 'prior', title: 'Cumulative amount expended for previous months of the year (C)', width: 12, alignment: 'right' },
        { key: 'total', title: 'Total amount expended to date (B+C) = D', width: 12, alignment: 'right' },
        { key: 'balance', title: 'Balance (A−D)', width: 10, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Comparative Operating Statement (comparative-operating-statement.pdf) --

export function buildComparativeOperatingStatement(
  snapshot: BalanceSnapshot,
  columns: OperatingStatementColumn[],
  options: OperatingComparativeOptions,
): OperatingReportResult {
  const { firstMonth, secondMonth } = options
  if (firstMonth && !/^\d{4}-\d{2}$/.test(firstMonth)) throw Error('Select valid report dates.')
  if (secondMonth && !/^\d{4}-\d{2}$/.test(secondMonth)) throw Error('Select valid report dates.')
  if (firstMonth && secondMonth && firstMonth === secondMonth) throw Error('Select two different months to compare.')
  if (columns.length !== 2) throw Error('Select valid report dates.')
  const dates = [monthEnd(columns[0]!.start), monthEnd(columns[1]!.start)]
  if (dates.some((date) => date > snapshot.through)) throw Error('Report date must be within the loaded snapshot.')
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  const figures = columns.map((column) => naturalFigures(column.balances, column.start, column.end, chart.accounts))
  const values = (account: StatementAccount) => figures.map((figure) => figure.get(account.id) ?? 0n)
  const inScope = (account: StatementAccount) =>
    ALL_TYPES.includes(account.type) && values(account).some((value) => value !== 0n)

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, ALL_TYPES, 2, true)
  const context: RenderContext = {
    rowCells: (row) => [accountLabel(row.account), ...row.values.map(money)],
    totalCells: (label, amounts) => [label, ...amounts.map(money)],
    groupLabel: (name) => `Total For ${name}`,
    typeLabel: (name) => `Total For ${name}:`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderGroupedSections(sections, group, context)

  const revenue = groups.find((group) => group.type === 3)?.amounts ?? [0n, 0n]
  const expense = groups.find((group) => group.type === 4)?.amounts ?? [0n, 0n]
  sections.push({
    title: 'Net income / (loss)',
    hideHeading: true,
    emphasized: true,
    total: true,
    rows: [['Net income / (loss)', money(revenue[0]! - expense[0]!), money(revenue[1]! - expense[1]!)]],
  })

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && values(account).some((value) => value !== 0n),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: columns.some((column) => column.balances.length > 0),
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
  })
  warnings.push(MULTISTEP_NOTE)
  const unknownRow = unknownSection(unknown, context, UNKNOWN_STATEMENT_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const monthLabel = (date: string) => formatReportDate(date).slice(3)
  const titleMonth = (date: string) => `${monthLong(date).toUpperCase()}, YEAR ${date.slice(0, 4)}`
  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-comparative',
      title: `INCOME / EXPENDITURE AS AT ${titleMonth(dates[0]!)} IN COMPARISON TO ${titleMonth(dates[1]!)}`,
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        `1st month: ${monthLabel(dates[0]!)}`,
        `2nd month: ${monthLabel(dates[1]!)}`,
        centerName && `Cost center: ${centerName}`,
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account', width: 52 },
        { key: 'first', title: monthLabel(dates[0]!), width: 24, alignment: 'right' },
        { key: 'second', title: monthLabel(dates[1]!), width: 24, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Revenue (revenue.pdf) --------------------------------------------------

export function buildRevenueStatement(
  snapshot: BalanceSnapshot,
  budgets: ReportBudget[],
  options: OperatingDateOptions,
): OperatingReportResult {
  const { endDate } = options
  day(endDate)
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  const yearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  // Actual: revenue for the fiscal year to date. Expected: the approved
  // (revised) budget for the same months of that fiscal year.
  const actual = naturalFigures(snapshot.balances, yearStart, endDate, chart.accounts)
  const expected = budgetFigures(budgets, monthKey(yearStart), monthKey(endDate), options.costCenterId)
  const values = (account: StatementAccount) => [actual.get(account.id) ?? 0n, expected.get(account.id) ?? 0n]
  const inScope = (account: StatementAccount) => account.type === 3 && values(account).some((value) => value !== 0n)

  const rows = buildRows(chart.list, inScope, values, headings)
  const groups = buildTypeGroups(rows, [3], 2, true)
  const context: RenderContext = {
    rowCells: (row) => [accountLabel(row.account), ...row.values.map(money)],
    totalCells: (label, amounts) => [label, ...amounts.map(money)],
    groupLabel: (name) => `Total For ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderGroupedSections(sections, group, context)
  const revenue = groups.find((group) => group.type === 3)
  if (revenue && (revenue.rows.length || revenue.groups.length))
    sections.push({
      title: 'Total',
      hideHeading: true,
      emphasized: true,
      total: true,
      rows: [context.totalCells('Total', revenue.amounts)],
    })

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && values(account).some((value) => value !== 0n),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: snapshot.balances.length > 0,
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
  })
  if (!budgets.length)
    warnings.push('No approved/closed budgets match this fiscal year and cost-center scope. Expected amounts are zero, not inferred.')
  warnings.push(
    'Expected amounts use the revised approved monthly budget for the same months as the actuals; amounts are unit base currency.',
  )
  const unknownRow = unknownSection(unknown, context, 'Unknown accounts (excluded from revenue totals; Dr + / Cr −)')
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const centerName = centerNameFor(options, snapshot)
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: 'operating-revenue',
      title: 'REVENUE',
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        'Sources / accounts · Actual and expected',
        `Fiscal year to date: ${formatReportDate(yearStart)} to ${formatReportDate(endDate)}`,
        centerName && `Cost center: ${centerName}`,
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: [
        { key: 'account', title: 'Account', width: 52 },
        { key: 'actual', title: 'Actual', width: 24, alignment: 'right' },
        { key: 'expected', title: 'Expected', width: 24, alignment: 'right' },
      ],
      sections,
    }),
  }
}

// --- Cross Tab (cross-tab*.pdf) --------------------------------------------

/**
 * Fiscal-year month windows of the year containing `endDate`, capped at the
 * end date's month. Shared with the server, which loads one posted-totals
 * query per window so every month column is exact.
 */
export function crossTabMonths(endDate: string, fiscalMonth: number): { start: string; end: string }[] {
  const yearStart = fiscalStart(endDate, fiscalMonth || 1)
  const lastMonth = endDate.slice(0, 7)
  const months: { start: string; end: string }[] = []
  let cursor = yearStart
  while (cursor.slice(0, 7) <= lastMonth) {
    const end = monthEnd(cursor)
    months.push({ start: cursor, end: end > endDate ? endDate : end })
    const next = day(cursor)
    next.setUTCMonth(next.getUTCMonth() + 1)
    cursor = iso(next)
  }
  return months
}

/**
 * Fiscal quarters 1..count of the year containing `endDate`; a quarter that
 * has not started yet ends before it starts and is reported as an empty
 * column (the server loads nothing for it).
 */
export function crossTabQuarters(endDate: string, fiscalMonth: number, count: number): { start: string; end: string }[] {
  const yearStart = fiscalStart(endDate, fiscalMonth || 1)
  const quarters: { start: string; end: string }[] = []
  for (let index = 0; index < 4; index++) {
    const start = day(yearStart)
    start.setUTCMonth(start.getUTCMonth() + index * 3)
    const end = day(iso(start))
    end.setUTCMonth(end.getUTCMonth() + 3, 0)
    quarters.push({ start: iso(start), end: iso(end) })
  }
  return quarters.slice(0, Math.max(0, Math.min(4, count)))
}

export function buildCrossTabOperatingStatement(
  snapshot: BalanceSnapshot,
  columns: OperatingStatementColumn[],
  options: OperatingCrossTabOptions,
): OperatingReportResult {
  const { endDate, subtype } = options
  const validSubtypes: CrossTabSubtype[] = ['cumulative', 'q1', 'q2', 'q3', 'q4']
  if (!validSubtypes.includes(subtype)) throw Error('Select a valid sub-type for the selected report option.')
  day(endDate)
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')
  if (!columns.length) throw Error('Select valid report dates.')
  const money = moneyFormatter(snapshot.decimals)
  const chart = roster(snapshot)
  const hierarchy = accountHierarchyResolver(options.chart.controls, options.chart.heads)
  const headings = (account: StatementAccount) =>
    hierarchy({
      accountType: account.type,
      accountHeaderId: account.accountHeaderId ?? '',
      accountGroupId: account.accountGroupId ?? '',
    }).slice(1)

  const figures = columns.map((column) =>
    column.end < column.start
      ? new Map<string, bigint>()
      : naturalFigures(column.balances, column.start, column.end > endDate ? endDate : column.end, chart.accounts),
  )
  const values = (account: StatementAccount) => figures.map((figure) => figure.get(account.id) ?? 0n)
  const inScope = (account: StatementAccount) =>
    INCOME_TYPES.includes(account.type) &&
    (options.withoutTransactions || values(account).some((value) => value !== 0n))

  const rows = buildRows(chart.list, inScope, values, headings)
  const amountCount = columns.length
  const groups = buildTypeGroups(rows, INCOME_TYPES, amountCount, false)
  const withTotal = subtype === 'cumulative'
  const context: RenderContext = {
    rowCells: (row) => [
      accountLabel(row.account),
      ...row.values.map(money),
      ...(withTotal ? [money(row.values.reduce((total, value) => total + value, 0n))] : []),
    ],
    totalCells: (label, amounts) => [
      label,
      ...amounts.map(money),
      ...(withTotal ? [money(amounts.reduce((total, value) => total + value, 0n))] : []),
    ],
    typeLabel: (name) => `Sub total for: ${name}`,
  }
  const sections: ReportSection[] = []
  for (const group of groups) renderFlatSections(sections, group, context)

  const unknown = buildRows(
    chart.list,
    (account) => account.type === -1 && values(account).some((value) => value !== 0n),
    values,
    headings,
  )
  const warnings = statementWarnings({
    snapshot,
    rosterWarnings: chart.warnings,
    hasPostings: columns.some((column) => column.balances.length > 0),
    costCenterId: options.costCenterId,
    costCenterName: centerNameFor(options, snapshot),
    ledgerFilters: options.ledgerFilters,
  })
  const unknownRow = unknownSection(unknown, context, UNKNOWN_INCOME_TITLE)
  if (unknownRow) {
    sections.push(unknownRow)
    warnings.push(
      'Unknown AccountType accounts are shown separately and excluded from statement totals. Review the Chart of Accounts; reported totals may be incomplete.',
    )
  }

  const quarter = subtype !== 'cumulative'
  const quarterCount = quarter ? Number(subtype.slice(1)) : 0
  const ordinal = ['1st', '2nd', '3rd', '4th']
  const columnTitles = quarter
    ? columns.map((_, index) => `${ordinal[index] ?? `${index + 1}th`} Quarter`)
    : columns.map((column) => monthShort(column.start))
  const textWidth = quarter ? 30 : 14
  const amountWidth = Number(((100 - textWidth - (withTotal ? 8 : 0)) / Math.max(1, amountCount)).toFixed(4))
  const columnsDefinition: ReportColumn[] = [
    { key: 'account', title: 'Account', width: textWidth },
    ...columnTitles.map((title, index): ReportColumn => ({
      key: `column-${index}`,
      title,
      width: amountWidth,
      alignment: 'right',
    })),
  ]
  if (withTotal) columnsDefinition.push({ key: 'total', title: 'Total', width: 8, alignment: 'right' })

  const centerName = centerNameFor(options, snapshot)
  const fiscalYearStart = fiscalStart(endDate, snapshot.fiscalMonth || 1)
  const title = quarter
    ? `QUARTERLY INCOME/EXPENDITURE STATEMENT FOR THE PERIOD : ${formatReportDate(endDate).slice(3)}`
    : `INCOME / EXPENDITURE AS AT ${formatReportDate(endDate).toUpperCase()}`
  return {
    warnings: [...new Set(warnings)],
    report: finishReport({
      id: `operating-cross-tab-${subtype}`,
      title,
      subtitle: [
        snapshot.unitName,
        `${snapshot.currencyCode} (base)`,
        quarter
          ? `Quarters 1 to ${quarterCount} of the fiscal year from ${formatReportDate(fiscalYearStart)}`
          : `Months ${columnTitles[0]} to ${columnTitles[columnTitles.length - 1]} of the fiscal year from ${formatReportDate(fiscalYearStart)} · Total: fiscal year to date`,
        `As at ${formatReportDate(endDate)}`,
        centerName && `Cost center: ${centerName}`,
        options.withoutTransactions && 'Accounts without transactions',
      ]
        .filter(Boolean)
        .join(' · '),
      snapshot,
      columns: columnsDefinition,
      sections,
    }),
  }
}

// --- dispatcher -------------------------------------------------------------

export function isOperatingReportResponse(data: ReportGenerationResponse): data is OperatingReportResponse {
  return data.implemented && (data.kind as string).startsWith('operating-')
}

/** Build the EmbeddedReport for any operating-statement response. */
export function buildOperatingReport(
  response: OperatingReportResponse,
  context: OperatingReportContext,
): OperatingReportResult {
  const scope: OperatingScopeOptions = {
    chart: response.chart,
    costCenterId: context.costCenterId,
    costCenterName: context.costCenterName,
  }
  const dateOptions: OperatingDateOptions = {
    ...scope,
    endDate: context.endDate ?? '',
    withoutTransactions: context.withoutTransactions,
    ledgerFilters: context.ledgerFilters,
  }
  switch (response.kind) {
    case 'operating-basic':
      return buildBasicOperatingStatement(response.snapshot, dateOptions)
    case 'operating-budget':
      return buildBudgetOperatingStatement(response.snapshot, response.budgets, dateOptions)
    case 'operating-prior-period':
      return buildPriorPeriodOperatingStatement(response.snapshot, {
        ...scope,
        period: { beginDate: response.period.beginDate, endDate: response.period.endDate },
        withoutTransactions: context.withoutTransactions,
      })
    case 'operating-expenditure':
      return buildExpenditureReturns(response.snapshot, response.budgets, dateOptions)
    case 'operating-comparative':
      return buildComparativeOperatingStatement(response.snapshot, response.columns, {
        ...scope,
        firstMonth: context.firstMonth,
        secondMonth: context.secondMonth,
      })
    case 'operating-revenue':
      return buildRevenueStatement(response.snapshot, response.budgets, dateOptions)
    case 'operating-cross-tab':
      return buildCrossTabOperatingStatement(response.snapshot, response.columns, {
        ...dateOptions,
        subtype: (response.subtype || 'cumulative') as CrossTabSubtype,
      })
  }
}
