import type { LedgerRevaluation } from './financial-reports'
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
 * user checks "Revalue", the report service returns the foreign currencies
 * on the journal lines inside the report scope, each with its current rate
 * (the one on its latest line). The user enters new rates, and the service
 * restates every in-scope foreign line at its currency's new rate, rounded
 * line by line as journal posting does; a currency without a new rate keeps
 * its current one. The difference against the recorded base amounts is the
 * unrealized gain/loss; the signed sum is booked to an "Other Income" FX
 * gain/loss account so the revalued trial balance still balances.
 *
 * All arithmetic here is BigInt at ledger scales (6-decimal amounts,
 * 10-decimal rates). No floating point, no rate is ever assumed for a
 * positive amount without a valid rate.
 */

/** Largest rate the journal API accepts: 10 whole + 10 fractional digits. */
const MAX_RATE_UNITS = 10n ** 20n - 1n

export interface FxRevaluationPlan {
  /** Net gain/loss per foreign account, signed base amounts (6 dp). */
  accountDeltas: { accountId: string; currencyCode: string; delta: string }[]
  /** Signed base total of all account deltas (6 dp). */
  total: string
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

/** Gain/loss per account and in total, from the restated less recorded amounts. */
export function fxRevaluationPlan({ changes }: LedgerRevaluation): FxRevaluationPlan {
  let total = 0n
  const accountDeltas = changes.map(({ accountId, currencyCode, debit, credit }) => {
    const delta = micros(debit) - micros(credit)
    total += delta
    return { accountId, currencyCode, delta: formatLedgerAmount(delta) }
  })
  return { accountDeltas, total: formatLedgerAmount(total) }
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
