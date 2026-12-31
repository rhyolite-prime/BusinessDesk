import {
  micros,
  type BalanceSnapshot,
  type LedgerRevaluation,
  type ReportAccount,
} from './financial-reports'
import { formatReportDate } from './report-timestamp'
import type { EmbeddedReport, ReportColumn, ReportSection } from './report-types'

/**
 * Standard Trial Balance reports, built to the legacy samples in
 * `report-templates/`:
 *   I   Closing Balances Only (type-2.pdf) — closing Debit/Credit balances
 *                               for the period; only accounts with a non-zero
 *                               ending balance.
 *   II  Activity Detail — Accounts with Transactions (type-1.pdf) —
 *                               Beginning Balance | Transactions (Debit /
 *                               Credit) | Ending Balance; only accounts with
 *                               transactions in the period.
 *   III Full Account Listing — All Accounts (type-3.pdf) — same columns as
 *                               II, for every account in the chart (including
 *                               zero balances/activity).
 *
 * Signed columns (Beginning/Ending) are debit-positive; credit balances are
 * shown in parentheses. Ending = Beginning + Debit − Credit. Grand totals
 * are shown under Beginning and Ending only (transactions columns blank),
 * as in the samples. Inputs are the posted totals per account for one
 * accounting unit (posted journal batches only; drafts/unposted excluded).
 * Classification uses AccountType only (Asset, Liability, Equity, Revenue,
 * Expense, Unknown), as elsewhere in reporting.
 *
 * The OU param is a cost-center filter (all centers, one center, or
 * unassigned-only); the database applies it, the account filter and the G/L
 * filter before adding up the lines. The Accounts scope dropdown (All / with /
 * without transactions) further filters the sub-type's base rows by period
 * activity. G/L — the default — keeps posted batches whose
 * transaction_source is `gl`, `general_journal`, or `general`; clearing it
 * includes all posted sources.
 * The Revalue option restates in-scope foreign lines' local equivalents at
 * user-entered rates and presents the signed gain/loss as an "Other Income"
 * section row when the caller supplies the revaluation (see
 * `fx-revaluation.ts`); a warning is emitted when Revalue is selected but
 * not applied, or when the A/R · AP checkboxes are selected (no subledger
 * split in the snapshot).
 */
export type StandardTrialBalanceSubtype = 'I' | 'II' | 'III'
export type TrialBalanceAccountScope = 'all' | 'without-transactions' | 'with-transactions'

/** User-facing names for the stable I/II/III sub-type values. */
export const standardTrialBalanceSubtypeLabels: Record<StandardTrialBalanceSubtype, string> = {
  I: 'Closing Balances Only',
  II: 'Activity Detail — Accounts with Transactions',
  III: 'Full Account Listing — All Accounts',
}

/** User-driven FX revaluation applied to the report (from fx-revaluation.ts). */
export interface TrialBalanceRevaluation {
  /** Restated less recorded local (base) amounts per account. */
  changes: LedgerRevaluation['changes']
  /** Signed base gain/loss total (6-decimal string). */
  total: string
  /** The chart account holding unrealized FX gains/losses; null = not available. */
  fxAccount: { id: string; number: string; name: string } | null
  /** Report section title for the FX row (the chart head, "Other Income"). */
  sectionTitle: string
}

export interface StandardTrialBalanceOptions {
  subtype: StandardTrialBalanceSubtype
  startDate: string
  endDate: string
  accountId?: string
  accountLabel?: string
  /** Cost-center (OU) filter; 'unassigned' means lines with no cost center. */
  costCenterId?: string
  costCenterName?: string
  scope?: TrialBalanceAccountScope
  ledgerFilters?: { revalue: boolean; ar: boolean; ap: boolean }
  revalue?: TrialBalanceRevaluation
  /** 'Closed Period' when the end date falls in a closed accounting period. */
  periodState?: string
}

const decimal = (value: bigint) =>
  `${value < 0n ? '-' : ''}${(value < 0n ? -value : value) / 1000000n}.${String((value < 0n ? -value : value) % 1000000n).padStart(6, '0')}`
function day(value: string): Date {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) throw Error('Select valid report dates.')
  const date = new Date(value + 'T00:00:00Z')
  if (!Number.isFinite(+date) || date.toISOString().slice(0, 10) !== value) throw Error('Select valid report dates.')
  return date
}

interface AccountFigures {
  beginning: bigint
  debit: bigint
  credit: bigint
  ending: bigint
  hasTransactions: boolean
}

export function buildStandardTrialBalance(
  snapshot: BalanceSnapshot,
  options: StandardTrialBalanceOptions,
): { report: EmbeddedReport; warnings: string[] } {
  const { subtype, startDate, endDate } = options
  const scope: TrialBalanceAccountScope = options.scope ?? 'all'
  day(startDate)
  day(endDate)
  if (startDate > endDate) throw Error('Start date must be on or before the end date.')
  if (endDate > snapshot.through) throw Error('End date must be within the loaded snapshot.')

  const digits = Math.max(0, Math.min(6, snapshot.decimals ?? 2))
  const formatter = new Intl.NumberFormat('en-GH', { minimumFractionDigits: digits, maximumFractionDigits: digits })
  const money = (value: bigint) => (formatter.format as unknown as (decimal: string) => string)(decimal(value))
  const signedMoney = (value: bigint) => (value < 0n ? `(${money(-value)})` : money(value))

  const accountType = (value: number) => (Number.isInteger(value) && value >= 0 && value <= 4 ? value : -1)
  const filters = options.ledgerFilters
  const accounts = new Map<string, ReportAccount>(snapshot.accounts.map((a) => [a.id, { ...a, type: accountType(a.type) }]))
  const historical = snapshot.postedAccounts.filter((posted) => !accounts.has(posted.id))
  for (const { id, name, type } of historical)
    if (!accounts.has(id))
      accounts.set(id, { id, number: '[historical]', name: name || 'Unavailable account', type: accountType(type) })
  const accountList = [...accounts.values()].sort(
    (a, b) => a.type - b.type || a.number.localeCompare(b.number, 'en', { numeric: true }) || a.id.localeCompare(b.id),
  )

  const accountFilter = options.accountId || ''
  if (accountFilter && !accounts.has(accountFilter))
    throw Error('Selected account is no longer available. Reload the report options.')

  const figures = new Map<string, AccountFigures>()
  const bucket = (accountId: string): AccountFigures => {
    let row = figures.get(accountId)
    if (!row) {
      row = { beginning: 0n, debit: 0n, credit: 0n, ending: 0n, hasTransactions: false }
      figures.set(accountId, row)
    }
    return row
  }
  const centerFilter = options.costCenterId || ''
  const revalue = options.revalue?.fxAccount ? options.revalue : null
  for (const posted of snapshot.balances) {
    const row = bucket(posted.accountId)
    if (posted.date < startDate) row.beginning += micros(posted.debit) - micros(posted.credit)
    else if (posted.date <= endDate) {
      row.debit += micros(posted.debit)
      row.credit += micros(posted.credit)
      row.hasTransactions = true
    }
  }
  // Foreign lines of the period at the entered rates instead of the recorded ones.
  for (const change of revalue?.changes ?? []) {
    const row = bucket(change.accountId)
    row.debit += micros(change.debit)
    row.credit += micros(change.credit)
  }
  for (const row of figures.values()) row.ending = row.beginning + row.debit - row.credit

  const warnings: string[] = []
  if (!snapshot.balances.length)
    warnings.push('No posted ledger lines match this scope. Draft, approved-only, voided and unposted entries are excluded.')
  if (!snapshot.companyName) warnings.push('Company profile is not configured.')
  if (snapshot.postedAccounts.some((posted) => accounts.get(posted.id)?.type !== posted.type))
    warnings.push('Historical account types differ from the current chart. Statements use the current chart classification; review reclassifications.')
  if (historical.length)
    warnings.push('Historical deleted/unavailable accounts are included using their posted line identity; review their AccountType in the Chart of Accounts.')
  if (centerFilter)
    warnings.push('Cost-center-filtered trial balance may not balance if only one side of a journal carries this cost center.')
  // Warn only about the checkboxes that did NOT change the numbers: G/L is
  // applied by the database snapshot query, and Revalue counts as applied
  // when the caller supplied a revaluation with a provisioned FX account.
  const pendingFilters = [
    ...(filters?.revalue && !revalue ? ['Revalue'] : []),
    ...(filters?.ar ? ['A/R'] : []),
    ...(filters?.ap ? ['AP'] : []),
  ]
  if (pendingFilters.length)
    warnings.push(
      `${pendingFilters.join(' and ')} ledger-type filter${pendingFilters.length > 1 ? 's' : ''} not applied yet; G/L transaction-source filtering is applied by the database snapshot query.`,
    )

  const included = (account: ReportAccount): AccountFigures | null => {
    if (accountFilter && account.id !== accountFilter) return null
    const row = figures.get(account.id) ?? { beginning: 0n, debit: 0n, credit: 0n, ending: 0n, hasTransactions: false }
    // Sub-type base rows (from the template samples), then the scope filter.
    if (subtype === 'I' && row.ending === 0n) return null
    if (subtype === 'II' && !row.hasTransactions) return null
    if (scope === 'with-transactions' && !row.hasTransactions) return null
    if (scope === 'without-transactions' && row.hasTransactions) return null
    return row
  }

  const periodState = options.periodState === 'Closed Period' ? 'Closed Period' : 'Unclosed Period'
  const accountLabel =
    options.accountLabel?.trim() ||
    (accountFilter
      ? (() => {
          const a = accounts.get(accountFilter)
          return a ? `${a.number} · ${a.name}` : ''
        })()
      : '')
  const centerName = !centerFilter
    ? ''
    : centerFilter === 'unassigned'
      ? 'Unassigned cost center'
      : options.costCenterName?.trim() ||
        snapshot.costCenters.find((center) => center.id === centerFilter)?.name ||
        'Unavailable cost center'
  const scopeLabel =
    scope === 'with-transactions'
      ? ' · Accounts with transactions'
      : scope === 'without-transactions'
        ? ' · Accounts without transactions'
        : ''

  // The FX gain/loss row replaces the account's normal type-section row when
  // revaluation is applied and there is something to present (a non-zero
  // revaluation total or the account's own posted figures).
  const fxAccount = revalue?.fxAccount || null
  const fxTotal = revalue ? micros(revalue.total) : 0n
  const fxFigures = fxAccount ? figures.get(fxAccount.id) : undefined
  const showFx =
    !!fxAccount &&
    (fxTotal !== 0n ||
      (!!fxFigures && (fxFigures.beginning !== 0n || fxFigures.debit !== 0n || fxFigures.credit !== 0n)))

  let columns: ReportColumn[]
  const sections: ReportSection[] = []
  const section = (title: string, rows: string[][]) => sections.push({ title, rows })
  const typeGroups: [number, string][] = [
    [0, 'Asset'],
    [1, 'Liability'],
    [2, 'Equity'],
    [3, 'Revenue'],
    [4, 'Expense'],
    [-1, 'Unknown'],
  ]

  if (subtype === 'I') {
    columns = [
      { key: 'number', title: 'General Ledger #', width: 14 },
      { key: 'name', title: '', width: 46 },
      { key: 'debit', title: 'Debit', width: 20, alignment: 'right' },
      { key: 'credit', title: 'Credit', width: 20, alignment: 'right' },
    ]
    let totalDebit = 0n
    let totalCredit = 0n
    for (const [type, label] of typeGroups) {
      const rows: string[][] = []
      for (const account of accountList.filter((a) => a.type === type)) {
        if (showFx && account.id === fxAccount!.id) continue
        const row = included(account)
        if (!row) continue
        const debit = row.ending > 0n ? row.ending : 0n
        const credit = row.ending < 0n ? -row.ending : 0n
        totalDebit += debit
        totalCredit += credit
        rows.push([account.number, account.name, money(debit), money(credit)])
      }
      if (rows.length) section(label, rows)
    }
    if (showFx) {
      // Booking the revaluation moves the FX account by -total (a gain is a
      // credit balance): ending = own posted ending - signed total.
      const fxRow = fxFigures ?? { beginning: 0n, debit: 0n, credit: 0n, ending: 0n, hasTransactions: false }
      const ending = fxRow.ending - fxTotal
      const debit = ending > 0n ? ending : 0n
      const credit = ending < 0n ? -ending : 0n
      totalDebit += debit
      totalCredit += credit
      section(revalue!.sectionTitle, [[fxAccount!.number, fxAccount!.name, money(debit), money(credit)]])
    }
    if (totalDebit !== totalCredit)
      warnings.push('Trial balance does not balance in the selected scope. Investigate missing/opening entries.')
    if (!sections.length) warnings.push('No accounts match the selected scope.')
    const unique = [...new Set(warnings)]
    if (unique.length) section('Report notes', unique.map((w) => [w, '', '', '']))
    sections.push({
      title: 'Grand total',
      hideHeading: true,
      emphasized: true,
      rows: [['', 'GRAND TOTAL', money(totalDebit), money(totalCredit)]],
    })
    warnings.length = 0
    warnings.push(...unique)
  } else {
    columns = [
      { key: 'number', title: 'General Ledger #', width: 12 },
      { key: 'name', title: '', width: 30 },
      { key: 'beginning', title: 'Beginning Balance', width: 14, alignment: 'right' },
      { key: 'debit', title: 'Debit', width: 12, alignment: 'right' },
      { key: 'credit', title: 'Credit', width: 12, alignment: 'right' },
      { key: 'ending', title: 'Ending Balance', width: 20, alignment: 'right' },
    ]
    let totalBeginning = 0n
    let totalEnding = 0n
    for (const [type, label] of typeGroups) {
      const rows: string[][] = []
      for (const account of accountList.filter((a) => a.type === type)) {
        if (showFx && account.id === fxAccount!.id) continue
        const row = included(account)
        if (!row) continue
        totalBeginning += row.beginning
        totalEnding += row.ending
        rows.push([
          account.number,
          account.name,
          signedMoney(row.beginning),
          money(row.debit),
          money(row.credit),
          signedMoney(row.ending),
        ])
      }
      if (rows.length) section(label, rows)
    }
    if (showFx) {
      const fxRow = fxFigures ?? { beginning: 0n, debit: 0n, credit: 0n, ending: 0n, hasTransactions: false }
      const debit = fxRow.debit + (fxTotal < 0n ? -fxTotal : 0n)
      const credit = fxRow.credit + (fxTotal > 0n ? fxTotal : 0n)
      const ending = fxRow.beginning + debit - credit
      totalBeginning += fxRow.beginning
      totalEnding += ending
      section(revalue!.sectionTitle, [
        [fxAccount!.number, fxAccount!.name, signedMoney(fxRow.beginning), money(debit), money(credit), signedMoney(ending)],
      ])
    }
    if (!sections.length) warnings.push('No accounts match the selected scope.')
    if (subtype === 'III' && !accountFilter && scope === 'all' && totalEnding !== 0n)
      warnings.push('Trial balance does not balance in the selected scope. Investigate missing/opening entries.')
    const unique = [...new Set(warnings)]
    if (unique.length)
      section('Report notes', unique.map((w) => [w, '', '', '', '', '']))
    sections.push({
      title: 'Grand total',
      hideHeading: true,
      emphasized: true,
      rows: [['', 'GRAND TOTAL', signedMoney(totalBeginning), '', '', signedMoney(totalEnding)]],
    })
    warnings.length = 0
    warnings.push(...unique)
  }

  return {
    warnings,
    report: {
      id: `standard-trial-balance-${subtype.toLowerCase()}`,
      title: `STANDARD TRIAL BALANCE — ${standardTrialBalanceSubtypeLabels[subtype].toUpperCase()}`,
      companyName: snapshot.companyName || 'Company profile not configured',
      generatedAt: snapshot.generatedAt,
      subtitle: `${snapshot.unitName} · ${snapshot.currencyCode} (base) · Trial Balance for the Period ${formatReportDate(startDate)} to ${formatReportDate(endDate)} (${periodState})${centerName ? ` · Cost center: ${centerName}` : ''}${accountLabel ? ` · Account: ${accountLabel}` : ''}${scopeLabel}${revalue ? ' · Revalued' : ''}`,
      columns,
      sections,
      landscape: subtype !== 'I',
    },
  }
}
