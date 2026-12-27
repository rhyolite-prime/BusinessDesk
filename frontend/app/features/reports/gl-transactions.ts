import { micros } from './financial-reports'
import { formatReportTimestamp } from './report-timestamp'
import type { EmbeddedReport, ReportColumn, ReportSection } from './report-types'

type Row = Record<string, any>

/**
 * Result of `GET /api/v1/ledger/gl-transactions/reports` (GlTransactionReportService).
 * Amounts are exact decimal strings at six places. `columns` lists the row keys
 * in display order; each group carries its own header fields and `rows`.
 */
export interface GlTransactionResult {
  accountingUnitId: string
  option: string
  subtype: string
  title: string
  unitName: string
  companyName: string
  currencyCode: string
  decimals: number
  startDate: string
  endDate: string
  generatedAt: string
  columns: string[]
  groups: Row[]
}

export interface GlTransactionReportOptions {
  /** Report option label, e.g. "Account Ledger". */
  title: string
  /** Sub-type label, e.g. "Period Ledger — Debit | Credit, Running Balance". */
  subtitle: string
  /** Filter summary such as "Account: 1000 Cash". Empty entries are dropped. */
  filters: string[]
  unitTimeZone: string
}

const titles: Record<string, string> = {
  date: 'Date',
  batchNumber: 'Batch No.',
  batchDate: 'Batch Date',
  journalDate: 'Journal Date',
  source: 'Source',
  reference: 'Reference',
  cheque: 'Cheque No.',
  description: 'Description',
  orgUnit: 'Org. Unit',
  accountNumber: 'Account No.',
  accountName: 'Account Name',
  debit: 'Debit',
  credit: 'Credit',
  balance: 'Balance',
  endingBalance: 'Ending Balance',
  withdrawal: 'Withdrawal',
  deposit: 'Deposit',
  month: 'Month',
  difference: 'Difference',
  totalDebit: 'Debit',
  totalCredit: 'Credit',
}

const amountKeys = new Set([
  'debit', 'credit', 'balance', 'endingBalance', 'withdrawal', 'deposit', 'difference', 'totalDebit', 'totalCredit',
])
// Detail rows leave a zero debit or credit blank, as the printed ledgers do.
const blankZeroKeys = new Set(['debit', 'credit', 'withdrawal', 'deposit'])
const textWeights: Record<string, number> = {
  description: 3,
  accountName: 2.2,
  orgUnit: 2,
  reference: 1.4,
  cheque: 1.1,
  month: 1,
}
const amountWeight = 1.5
const defaultTextWeight = 1.2

/** Money as a grouped decimal with `decimals` places, rounded half-up. */
function money(value: bigint, decimals: number): string {
  const places = Math.min(6, Math.max(0, decimals))
  const scale = 10n ** BigInt(6 - places)
  const magnitude = value < 0n ? -value : value
  let units = magnitude / scale
  if ((magnitude % scale) * 2n >= scale) units += 1n
  const digits = units.toString().padStart(places + 1, '0')
  const whole = digits.slice(0, digits.length - places).replace(/\B(?=(\d{3})+(?!\d))/g, ',')
  const fraction = places ? `.${digits.slice(digits.length - places)}` : ''
  return `${value < 0n && units !== 0n ? '-' : ''}${whole}${fraction}`
}

function cell(key: string, value: unknown, decimals: number): string {
  if (value === undefined || value === null) return ''
  if (!amountKeys.has(key)) return String(value)
  const amount = micros(String(value))
  if (amount === 0n && blankZeroKeys.has(key)) return ''
  return money(amount, decimals)
}

/** A row's own value, else the group's header value, else the group's total for debit/credit/balance. */
function valueOf(row: Row, group: Row, key: string): unknown {
  if (row[key] !== undefined && row[key] !== null) return row[key]
  if (group[key] !== undefined && group[key] !== null) return group[key]
  if (key === 'debit') return group.totalDebit
  if (key === 'credit') return group.totalCredit
  if (key === 'balance' || key === 'endingBalance') return group.endingBalance
  return undefined
}

/** Options whose groups are single records (one line per batch or org unit), not sections of detail. */
function isGroupAsRow(result: GlTransactionResult): boolean {
  return result.option === 'unbalanced-org-units' || (result.option === 'batch-transactions' && result.subtype === 'II')
}

function groupLabel(group: Row): string {
  if (typeof group.title === 'string' && group.title) return group.title
  if (typeof group.accountNumber === 'string') {
    const banks = Array.isArray(group.bankAccounts)
      ? group.bankAccounts
          .map((bank: Row) => [bank.bankName, bank.branch, bank.accountNumber].filter(Boolean).join(' '))
          .join(', ')
      : ''
    return [`${group.accountNumber} ${group.accountName ?? ''}`.trim(), banks].filter(Boolean).join(' — ')
  }
  if (group.batchNumber !== undefined) {
    const number = group.batchNumber || '(no batch number)'
    return [`Batch ${number}`, group.batchDate].filter(Boolean).join(' — ')
  }
  if (group.date !== undefined) return `Date ${group.date}`
  return String(group.orgUnit ?? '')
}

/** Totals for a group's total row, by column key. */
function totalOf(group: Row, key: string): unknown {
  if (key === 'debit') return group.totalDebit
  if (key === 'credit') return group.totalCredit
  if (key === 'balance' || key === 'endingBalance') return group.endingBalance
  if (key === 'difference') return group.difference
  return undefined
}

/**
 * Builds the printable report for a GL transactions result: one section per
 * group (account, batch, date, or unbalanced batch) with its detail rows and a
 * total row, or one flat section when each group is itself a record.
 */
export function glTransactionReport(
  result: GlTransactionResult,
  options: GlTransactionReportOptions,
): { report: EmbeddedReport; warnings: string[] } {
  const decimals = Number.isInteger(result.decimals) ? result.decimals : 2
  const columns = result.columns
  const groups = result.groups ?? []
  const weight = (key: string) => (amountKeys.has(key) ? amountWeight : textWeights[key] ?? defaultTextWeight)
  const weightSum = columns.reduce((sum, key) => sum + weight(key), 0) || 1
  const reportColumns: ReportColumn[] = columns.map((key) => ({
    key,
    title: titles[key] ?? key,
    width: Math.round((weight(key) / weightSum) * 10000) / 100,
    ...(amountKeys.has(key) ? { alignment: 'right' as const } : {}),
  }))
  const labelIndex = Math.max(0, columns.indexOf('description'))
  const balanceKey = columns.includes('balance') ? 'balance' : columns.includes('endingBalance') ? 'endingBalance' : undefined
  const sections: ReportSection[] = []

  if (isGroupAsRow(result)) {
    if (groups.length) {
      sections.push({
        title: '',
        hideHeading: true,
        rows: groups.map((group) => columns.map((key) => cell(key, valueOf(group, group, key), decimals))),
      })
      sections.push({
        title: '',
        hideHeading: true,
        total: true,
        rows: [
          columns.map((key, index) => {
            if (index === 0) return 'Total'
            if (!amountKeys.has(key)) return ''
            const sum = groups.reduce((acc: bigint, group) => {
              const value = valueOf(group, group, key)
              return value === undefined || value === null ? acc : acc + micros(String(value))
            }, 0n)
            return money(sum, decimals)
          }),
        ],
      })
    }
  } else {
    for (const group of groups) {
      const detail: Row[] = Array.isArray(group.rows) ? group.rows : []
      const hasOpening = balanceKey !== undefined && group.openingBalance !== undefined && group.openingBalance !== null
      // Accounts with no activity in the period and no opening balance add nothing to print.
      if (!detail.length && !hasOpening) continue
      const rows: string[][] = []
      if (hasOpening) {
        rows.push(
          columns.map((key, index) => {
            if (key === balanceKey) return cell(key, group.openingBalance, decimals)
            if (index === labelIndex) return 'Opening balance'
            return ''
          }),
        )
      }
      for (const row of detail) rows.push(columns.map((key) => cell(key, valueOf(row, group, key), decimals)))
      sections.push({ title: groupLabel(group), rows })
      const totals = columns.map((key, index) => (index === 0 ? 'Total' : cell(key, totalOf(group, key), decimals)))
      if (totals.some((value, index) => index > 0 && value !== '')) {
        sections.push({ title: '', hideHeading: true, total: true, rows: [totals] })
      }
    }
  }

  const warnings: string[] = []
  if (!sections.length) warnings.push('No posted G/L transactions match these filters.')

  const subtitle = [
    options.subtitle,
    `Period ${result.startDate} to ${result.endDate}`,
    `Amounts in ${result.currencyCode}`,
    ...options.filters,
  ]
    .filter(Boolean)
    .join(' · ')

  return {
    report: {
      id: 'gl-transactions',
      title: options.title.toUpperCase(),
      companyName: result.companyName,
      subtitle,
      generatedAt: formatReportTimestamp(result.generatedAt, options.unitTimeZone || 'UTC'),
      columns: reportColumns,
      sections,
      landscape: true,
    },
    warnings,
  }
}
