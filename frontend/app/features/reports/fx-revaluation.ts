import type { FinancialSnapshot, ReportLine } from './financial-reports'
import { micros } from './financial-reports'
import {
  parseLedgerRate,
  convertLedgerAmount,
  convertBaseToTransactionAmount,
  formatLedgerAmount,
} from '../ledger/money'

/**
 * FX revaluation for the Standard Trial Balance reports.
 *
 * The report is always presented in the company-local currency. When the
 * user checks "Revalue", the distinct foreign currencies found on multi
 * -currency journal lines inside the report scope are collected (with their
 * latest in-scope rate as the "current rate"), the user enters new rates,
 * and every in-scope foreign line's local equivalent is recomputed at the
 * entered rate. The per-line difference against the recorded base amount is
 * the unrealized gain/loss; the signed sum is booked to an "Other Income"
 * FX gain/loss account so the revalued trial balance still balances.
 *
 * All arithmetic is BigInt at ledger scales (6-decimal amounts, 10-decimal
 * rates) and mirrors the server's journal rounding: base = round-half-away
 * (transaction x rate, 6). No floating point, no rate is ever assumed for a
 * positive amount without a valid rate.
 */

/** Largest rate the journal API accepts: 10 whole + 10 fractional digits. */
const MAX_RATE_UNITS = 10n ** 20n - 1n

export interface FxLineFilter {
  startDate: string
  endDate: string
  accountId?: string
  costCenterId?: string
}

export interface FxCurrencyOption {
  code: string
  currentRate: string
}

export interface FxRevaluationPlan {
  /** Currency code -> new rate (raw decimal string, validated). */
  rates: Record<string, string>
  /** Restated local (base) amounts per matched foreign journal line. */
  lineAdjustments: Record<string, { debit: string; credit: string }>
  /** Net gain/loss per foreign account, signed base amounts (6 dp). */
  accountDeltas: { accountId: string; currencyCode: string; delta: string }[]
  /** Signed base total of all account deltas (6 dp). */
  total: string
  /** Distinct in-scope foreign currencies with current and new rates. */
  currencies: { code: string; currentRate: string; newRate: string }[]
}

function safeMicros(value: string | undefined | null): bigint {
  if (!value) return 0n
  try {
    return micros(value)
  } catch {
    return 0n
  }
}

function validRate(value: string | undefined | null): string | null {
  if (!value) return null
  const units = parseLedgerRate(value)
  if (units === null || units <= 0n || units > MAX_RATE_UNITS) return null
  return value
}

/** The report's line scope: period, account and cost-center filters (as in the builder). */
function matchedLines(snapshot: FinancialSnapshot, filter: FxLineFilter): ReportLine[] {
  const center = filter.costCenterId || ''
  return snapshot.lines.filter((line) => {
    if (line.date < filter.startDate || line.date > filter.endDate) return false
    if (filter.accountId && line.accountId !== filter.accountId) return false
    if (center && (center === 'unassigned' ? !!line.costCenterId : line.costCenterId !== center)) return false
    return true
  })
}

function isForeignLine(line: ReportLine, baseCode: string): boolean {
  return !!line.currency && line.currency !== baseCode
}

function hasForeignAmount(line: ReportLine): boolean {
  return safeMicros(line.transactionDebit) > 0n || safeMicros(line.transactionCredit) > 0n
}

/**
 * Distinct foreign currencies on multi-currency journal lines inside the
 * report scope, each with its current rate — the rate of the most recent
 * in-scope line for that currency. Sorted by currency code.
 */
export function foreignCurrenciesForReport(
  snapshot: FinancialSnapshot,
  filter: FxLineFilter,
): FxCurrencyOption[] {
  const base = snapshot.currencyCode
  const candidates = matchedLines(snapshot, filter)
    .map((line, index) => ({ line, index }))
    .filter(({ line }) => isForeignLine(line, base) && hasForeignAmount(line) && validRate(line.rate))
    // Latest in-scope line first: newest date, then newest batch date.
    .sort(
      (a, b) =>
        b.line.date.localeCompare(a.line.date) ||
        b.line.batchDate.localeCompare(a.line.batchDate) ||
        b.index - a.index,
    )
  const byCode = new Map<string, FxCurrencyOption>()
  for (const { line } of candidates)
    if (!byCode.has(line.currency)) byCode.set(line.currency, { code: line.currency, currentRate: line.rate })
  return [...byCode.values()].sort((a, b) => a.code.localeCompare(b.code))
}

/**
 * Recompute every in-scope foreign line's local equivalent at the entered
 * rates and accumulate the per-account and total gain/loss. Currencies the
 * caller did not provide a rate for fall back to that currency's current
 * rate (the latest in-scope line's rate — the same "Current Rate" the rates
 * modal shows), so defaulting new rates to current rates restates older
 * pairs consistently and cannot break the report.
 */
export function computeFxRevaluation(
  snapshot: FinancialSnapshot,
  filter: FxLineFilter,
  rates: Record<string, string>,
): FxRevaluationPlan {
  const base = snapshot.currencyCode
  const currentByCurrency = new Map(
    foreignCurrenciesForReport(snapshot, filter).map((option) => [option.code, option.currentRate]),
  )
  const lineAdjustments: Record<string, { debit: string; credit: string }> = {}
  const deltas = new Map<string, bigint>()
  const currencyByAccount = new Map<string, string>()
  const currencyOptions = new Map<string, { code: string; currentRate: string; newRate: string }>()

  for (const line of matchedLines(snapshot, filter)) {
    if (!isForeignLine(line, base)) continue
    const currentRate = currentByCurrency.get(line.currency) || validRate(line.rate) || '1'
    const newRate = validRate(rates[line.currency]) || currentRate
    const rate = parseLedgerRate(newRate)
    if (rate === null || rate <= 0n || rate > MAX_RATE_UNITS)
      throw Error(`Enter a valid exchange rate for ${line.currency}.`)
    if (!currencyOptions.has(line.currency))
      currencyOptions.set(line.currency, { code: line.currency, currentRate, newRate })
    const txnDebit = safeMicros(line.transactionDebit)
    const txnCredit = safeMicros(line.transactionCredit)
    if (txnDebit === 0n && txnCredit === 0n) continue
    const adjDebit = txnDebit > 0n ? convertLedgerAmount(txnDebit, rate) : 0n
    const adjCredit = txnCredit > 0n ? convertLedgerAmount(txnCredit, rate) : 0n
    lineAdjustments[line.id] = { debit: formatLedgerAmount(adjDebit), credit: formatLedgerAmount(adjCredit) }
    const recorded = safeMicros(line.debit) - safeMicros(line.credit)
    const delta = adjDebit - adjCredit - recorded
    if (delta !== 0n) {
      deltas.set(line.accountId, (deltas.get(line.accountId) ?? 0n) + delta)
      currencyByAccount.set(line.accountId, line.currency)
    }
  }

  const accountDeltas = [...deltas.entries()]
    .map(([accountId, delta]) => ({
      accountId,
      currencyCode: currencyByAccount.get(accountId)!,
      delta: formatLedgerAmount(delta),
    }))
    .sort((a, b) => a.accountId.localeCompare(b.accountId))
  let total = 0n
  for (const delta of deltas.values()) total += delta
  return {
    rates: { ...rates },
    lineAdjustments,
    accountDeltas,
    total: formatLedgerAmount(total),
    currencies: [...currencyOptions.values()].sort((a, b) => a.code.localeCompare(b.code)),
  }
}

/** Default on-the-fly account name, reflective of the signed total. */
export function fxAccountDefaultName(total: string): string {
  return safeMicros(total) < 0n
    ? 'Unrealized Foreign Exchange Loss'
    : 'Unrealized Foreign Exchange Gains'
}

export interface FxAccountCandidate {
  id: string
  accountNumber: string
  accountName: string
}

const FX_ACCOUNT_NAME = /unrealized(?:\s+foreign)?\s+exchange\s+(?:gains?|loss(?:es)?)|\bfx[\s/-]+(?:gains?|loss(?:es)?)/i

/** Existing chart accounts that already hold unrealized FX gains/losses, in number order. */
export function findFxAccounts<T extends FxAccountCandidate>(accounts: T[]): T[] {
  return accounts
    .filter((account) => FX_ACCOUNT_NAME.test(account.accountName || ''))
    .sort((a, b) =>
      String(a.accountNumber).localeCompare(String(b.accountNumber), 'en', { numeric: true }) ||
      a.id.localeCompare(b.id),
    )
}

export interface FxJournalProposalLine {
  accountId: string
  accountLabel: string
  currencyId: string
  currencyCode: string
  exchangeRate: string
  debit: string
  credit: string
  description: string
  transactionDate: string
}

export interface FxJournalProposal {
  lines: FxJournalProposalLine[]
  /** Signed base total actually posted (foreign lines after server rounding). */
  posted: string
  hasForeign: boolean
}

/**
 * Build the proposed revaluation journal: one line per foreign account for
 * its net gain/loss (base value converted through the new rate, rounded the
 * way the server rounds) plus one base-currency FX gain/loss line carrying
 * the signed sum so the entry balances exactly. Accounts without a live
 * currency, zero deltas and amounts that would round to a zero transaction
 * value are skipped; the FX line absorbs their dust.
 */
export function buildFxJournalProposal(input: {
  accountDeltas: { accountId: string; currencyCode: string; delta: string }[]
  accounts: { id: string; currencyId: string | null; accountNumber: string; accountName: string }[]
  baseCurrencyId: string
  baseCurrencyCode: string
  fxAccount: { id: string; accountNumber: string; accountName: string }
  rates: Record<string, string>
  date: string
  description?: string
}): FxJournalProposal {
  const byId = new Map(input.accounts.map((account) => [account.id, account]))
  const description = input.description || 'Unrealized FX revaluation adjustment'
  const lines: FxJournalProposalLine[] = []
  let posted = 0n
  let hasForeign = false

  for (const { accountId, currencyCode, delta } of input.accountDeltas) {
    const account = byId.get(accountId)
    if (!account?.currencyId) continue
    const rate = validRate(input.rates[currencyCode])
    if (rate === null) continue
    const deltaUnits = safeMicros(delta)
    if (deltaUnits === 0n) continue
    const magnitude = deltaUnits < 0n ? -deltaUnits : deltaUnits
    const amount = convertBaseToTransactionAmount(magnitude, parseLedgerRate(rate)!)
    if (amount === 0n) continue
    const actual = convertLedgerAmount(amount, parseLedgerRate(rate)!)
    posted += deltaUnits > 0n ? actual : -actual
    hasForeign = true
    lines.push({
      accountId,
      accountLabel: `${account.accountNumber} · ${account.accountName}`,
      currencyId: account.currencyId,
      currencyCode,
      exchangeRate: rate,
      debit: formatLedgerAmount(deltaUnits > 0n ? amount : 0n),
      credit: formatLedgerAmount(deltaUnits < 0n ? amount : 0n),
      description,
      transactionDate: input.date,
    })
  }

  if (hasForeign && posted !== 0n)
    lines.push({
      accountId: input.fxAccount.id,
      accountLabel: `${input.fxAccount.accountNumber} · ${input.fxAccount.accountName}`,
      currencyId: input.baseCurrencyId,
      currencyCode: input.baseCurrencyCode,
      exchangeRate: '1',
      debit: formatLedgerAmount(posted < 0n ? -posted : 0n),
      credit: formatLedgerAmount(posted > 0n ? posted : 0n),
      description,
      transactionDate: input.date,
    })

  return { lines, posted: formatLedgerAmount(posted), hasForeign }
}

/** Everything the post-render revaluation wizard needs (page -> component). */
export interface FxRevalueWizardState {
  /** True when this run created the FX gain/loss account on the fly. */
  firstTimer: boolean
  account: { id: string; number: string; name: string }
  proposal: FxJournalProposal
  /** The report's theoretical signed total (6-decimal string). */
  total: string
  /** Human period label for the wizard subtitle. */
  periodLabel: string
  /** Company-local currency code (the journal's base). */
  baseCode: string
}
