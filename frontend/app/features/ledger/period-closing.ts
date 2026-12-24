import { formatLedgerAmount, parseLedgerAmount } from './money.ts'
import type {
  CloseCheck,
  ClosePolicy,
  PeriodCloseRun,
} from './period-closing-types.ts'

export { formatLedgerAmount, parseLedgerAmount }
export type {
  CloseCheck,
  CloseCheckStatus,
  CloseExecuteInput,
  ClosePolicy,
  CloseRunStatus,
  ClosingPreviewLine,
  PeriodCloseRun,
  TrialBalanceByType,
  TrialBalanceSnapshot,
} from './period-closing-types.ts'

/** The 3 user-facing wizard steps; every other PDF stage runs behind them. */
export const CLOSE_WIZARD_STEPS = [
  {
    key: 'prepare',
    title: 'Prepare & validate',
    subtitle: 'Cut-off, posting completion and reconciliations',
  },
  {
    key: 'review',
    title: 'Review & closing entries',
    subtitle: 'Trial balance and nominal-account policy',
  },
  {
    key: 'close',
    title: 'Approve & close',
    subtitle: 'Lock the period and record the evidence',
  },
] as const

export type CloseWizardStepKey =
  (typeof CLOSE_WIZARD_STEPS)[number]['key']

export interface CheckCounts {
  pass: number
  blocker: number
  warning: number
  total: number
}

export function checkCounts(checks: CloseCheck[] | null | undefined): CheckCounts {
  const counts: CheckCounts = { pass: 0, blocker: 0, warning: 0, total: 0 }
  for (const check of checks || []) {
    counts.total++
    if (check.status === 'blocker') counts.blocker++
    else if (check.status === 'warning') counts.warning++
    else counts.pass++
  }
  return counts
}

export function warningKeys(checks: CloseCheck[] | null | undefined): string[] {
  return (checks || [])
    .filter((check) => check.status === 'warning')
    .map((check) => check.key)
}

const MONTHS = [
  'January',
  'February',
  'March',
  'April',
  'May',
  'June',
  'July',
  'August',
  'September',
  'October',
  'November',
  'December',
]

/** 202611 -> "November 2026"; anything else falls back to the raw code. */
export function periodLabel(period: number | null | undefined): string {
  if (period == null || !Number.isInteger(period)) return '—'
  const year = Math.floor(period / 100)
  const month = period % 100
  if (year < 1900 || year > 2999 || month < 1 || month > 12)
    return String(period)
  return `${MONTHS[month - 1]} ${year}`
}

/** Signed variant: ledger amounts are unsigned, SQL nets may be negative. */
export function parseSignedLedgerAmount(
  value: string | null | undefined,
): bigint | null {
  if (value == null) return BigInt(0)
  const text = String(value).trim()
  if (text === '' || text === '0') return BigInt(0)
  const negative = text.startsWith('-')
  const magnitude = parseLedgerAmount(
    negative || text.startsWith('+') ? text.slice(1) : text,
    true,
  )
  if (magnitude === null) return null
  return negative ? -magnitude : magnitude
}

/**
 * Exact decimal-string formatting with thousands separators, via the ledger
 * BigInt scale so large balances never pass through float.
 */
export function formatMoney(value: string | null | undefined): string {
  if (value == null || value === '') return '0.00'
  const units = parseSignedLedgerAmount(String(value))
  if (units === null) return String(value)
  // Round half-up to cents in BigInt micro-units (1 cent = 10,000 micro).
  const negative = units < BigInt(0)
  const magnitude = negative ? -units : units
  const cents = (magnitude + BigInt(5000)) / BigInt(10000)
  const whole = (cents / BigInt(100)).toString().replace(/\B(?=(\d{3})+(?!\d))/g, ',')
  const fraction = (cents % BigInt(100)).toString().padStart(2, '0')
  return `${negative && cents !== BigInt(0) ? '-' : ''}${whole}.${fraction}`
}

/** Sign-aware summary for net results: profit green handled by the caller. */
export function netResultLabel(netResult: string | null | undefined): {
  amount: string
  kind: 'profit' | 'loss' | 'zero'
} {
  const units = parseSignedLedgerAmount(netResult || '0')
  if (units === null || units === BigInt(0))
    return { amount: formatMoney(netResult), kind: 'zero' }
  return units > BigInt(0)
    ? { amount: formatMoney(netResult), kind: 'profit' }
    : { amount: formatMoney(netResult), kind: 'loss' }
}

export interface WizardProgressFacts {
  stepIndex: number
  checksLoaded: boolean
  hasBlockers: boolean
  cutoffConfirmed: boolean
  policyChosen: boolean
  reviewLoaded: boolean
  warningsAcknowledged: boolean
  hasWarnings: boolean
  reasonValid: boolean
  finalConfirmed: boolean
  executing: boolean
  completed: boolean
}

/**
 * Progressive completion percentage for the wizard header. Each of the 3
 * steps contributes one third; within a step only server-truth facts move
 * the bar (checks actually returned, policy actually previewed, ...).
 */
export function wizardProgressPercent(facts: WizardProgressFacts): number {
  if (facts.completed) return 100
  const step = Math.min(2, Math.max(0, facts.stepIndex))
  let fraction = 0
  if (step === 0) {
    if (facts.checksLoaded) fraction += 0.4
    if (facts.checksLoaded && !facts.hasBlockers) fraction += 0.3
    if (facts.cutoffConfirmed) fraction += 0.3
  } else if (step === 1) {
    if (facts.policyChosen) fraction += 0.4
    if (facts.reviewLoaded) fraction += 0.4
    if (!facts.hasWarnings || facts.warningsAcknowledged) fraction += 0.2
  } else {
    if (facts.reasonValid) fraction += 0.45
    if (facts.finalConfirmed) fraction += 0.45
    if (facts.executing) fraction = Math.max(fraction, 0.95)
  }
  fraction = Math.min(1, Math.max(0, fraction))
  return Math.round(((step + fraction) / 3) * 100)
}

/** Resume position for an existing run (re-entering the wizard later). */
export function stepIndexForRun(
  run: Pick<PeriodCloseRun, 'status' | 'policy'> | null | undefined,
): number {
  if (!run) return 0
  if (run.status === 'closed') return 2
  if (run.status === 'ready' && run.policy) return 2
  if (run.policy) return 1
  return 0
}

export interface StepGateFacts {
  checksLoaded: boolean
  hasBlockers: boolean
  cutoffConfirmed: boolean
  policy: ClosePolicy | null
  reviewLoaded: boolean
  hasWarnings: boolean
  warningsAcknowledged: boolean
}

/** Step 1 -> 2 gate: fresh checks with no blockers, plus cut-off attestation. */
export function canLeavePrepare(facts: StepGateFacts): boolean {
  return facts.checksLoaded && !facts.hasBlockers && facts.cutoffConfirmed
}

/** Step 2 -> 3 gate: policy previewed by the server, warnings acknowledged. */
export function canLeaveReview(facts: StepGateFacts): boolean {
  return (
    facts.policy != null &&
    facts.reviewLoaded &&
    !facts.hasBlockers &&
    (!facts.hasWarnings || facts.warningsAcknowledged)
  )
}

/** Behind-the-scenes stages shown while the atomic execute call is in flight. */
export const EXECUTE_STAGES = [
  'Re-running pre-close validations',
  'Posting closing entries (if required by policy)',
  'Locking the period',
  'Verifying carry-forward balances',
  'Recording the close evidence',
] as const
