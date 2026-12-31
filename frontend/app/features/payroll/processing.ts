// Shared contract + pure helpers for payroll processing, scheduling and the
// payroll float account. Kept framework-free so node --test can cover the maths
// that decides how much money leaves a tenant's bank account.

export type CheckStatus = 'pass' | 'warning' | 'blocked'
export type StepState = 'ready' | 'attention' | 'blocked'

export interface ChecklistCheck {
  key: string
  label: string
  status: CheckStatus
  detail?: string
  actionPath?: string
  actionLabel?: string
}

export interface ChecklistStep {
  key: string
  title: string
  description?: string
  icon?: string
  checks: ChecklistCheck[]
}

export interface PayrollChecklist {
  period: {
    month: number
    year: number
    label: string
    daysInPeriod: number
    payMonth: string
  }
  totals: {
    employees: number
    skipped: number
    blockers: number
    warnings: number
    passed: number
    checks: number
    mappedPostingAccounts: number
  }
  projection: { gross: number; net: number }
  float: {
    balance: number
    currencyCode: string
    exists: boolean
    covered: boolean
  }
  previousRun?: Record<string, unknown> | null
  canProcess: boolean
  steps: ChecklistStep[]
}

export interface PayrollRun {
  id: string
  month: number
  year: number
  /** Server-rendered period label, e.g. "March 2026". */
  period: string
  attempt: number
  status: 'processing' | 'processed' | 'posted' | 'failed' | string
  employeeCount: number
  grossTotal: number
  netTotal: number
  taxTotal: number
  deductionsTotal: number
  employerCostTotal: number
  triggerSource?: string
  failureReason?: string
  notes?: string
  completedAt?: string
  postedAt?: string
  postingDate?: string
  journalBatchId?: string
  journalNumber?: string
  createdAt?: string
  version?: number
}

export interface PayrollRunLine {
  id: string
  employeeId: string
  employeeIdentifier?: string
  employeeName: string
  categoryName?: string
  departmentName?: string
  basicSalary: number
  taxableAllowances: number
  nonTaxableAllowances: number
  overtimeAmount: number
  grossPay: number
  incomeTax: number
  ssnitEmployee: number
  providentFundEmployee: number
  loanDeduction: number
  salaryAdvanceDeduction: number
  otherDeductions: number
  totalDeductions: number
  netPay: number
  employerCost: number
  paymentStatus?: 'pending' | 'paid' | string
  paidAt?: string
  bankName?: string
  accountNumber?: string
}

export interface PayrollRunDetail {
  run: PayrollRun
  employees: PayrollRunLine[]
}

export interface PostingLine {
  key: string
  label: string
  description: string
  accountId: string
  accountNumber?: string
  accountName?: string
  debit: number
  credit: number
}

export interface PostingPreview {
  run: PayrollRun
  lines: PostingLine[]
  requiredAccounts: Array<{ key: string; label: string; accountId: string; mapped: boolean }>
  missingAccounts: string[]
  postingDate: string
  debitTotal: number
  creditTotal: number
  balanced: boolean
  canPost: boolean
  message?: string
}

export interface PayrollSchedule {
  id: string
  name: string
  mode: 'once' | 'recurring' | string
  runDates: string[]
  frequency: 'weekly' | 'monthly' | 'quarterly' | 'annually' | string
  intervalCount: number
  dayOfMonth?: number | null
  weekday?: number | null
  runTime: string
  startsOn?: string
  endsOn?: string
  periodOffset: number
  requireChecklist: boolean
  autoPayout: boolean
  notifyEmail?: string
  status: 'active' | 'paused' | 'cancelled' | 'completed' | string
  nextRunAt?: string
  lastRunAt?: string
  lastRunStatus?: string
  lastRunId?: string
  lastRunMessage?: string
  quartzSchedule?: string
  schedulerJobId?: string
  createdAt?: string
  version?: number
}

export interface FloatAccount {
  id: string
  currencyCode: string
  currencyId?: string
  balance: number
  status: 'active' | 'frozen' | string
  lowBalanceThreshold: number
  totalFunded: number
  totalFees: number
  totalPaid: number
  lowBalance?: boolean
  lastFundedAt?: string
  lastPayoutAt?: string
  /** False when the business has not funded the float yet. */
  exists?: boolean
}

export interface FloatFee {
  feePercentage: number
  minimumFee: number
  maximumFee: number
  notes?: string
  updatedAt?: string
}

export interface FloatTransaction {
  id: string
  kind: 'funding' | 'payroll_payout' | 'adjustment' | string
  status: string
  channel?: string
  amount: number
  feePercentage: number
  feeAmount: number
  totalCharged: number
  balanceAfter: number
  reference: string
  narration?: string
  processRunId?: string
  payerName?: string
  externalReference?: string
  payoutEmployeeCount?: number
  createdAt: string
  completedAt?: string
}

export interface FloatPayableRun {
  id: string
  month: number
  year: number
  attempt: number
  status: string
  postedAt?: string
  unpaidCount: number
  unpaidTotal: number
}

export interface FloatOverview {
  account: FloatAccount | null
  fee: FloatFee
  runs: FloatPayableRun[]
  transactions: FloatTransaction[]
  /** Net pay still owed across the listed runs (excludes the funding fee). */
  suggestedFunding: number
}

/** Fee rate used only when the host has not configured one yet. */
export const DEFAULT_FLOAT_FEE_PERCENTAGE = 3.5

export const WEEKDAY_LABELS = [
  'Sunday',
  'Monday',
  'Tuesday',
  'Wednesday',
  'Thursday',
  'Friday',
  'Saturday',
]

export const PERIOD_OFFSET_OPTIONS = [
  { value: '-2', label: 'Two months before the run date' },
  { value: '-1', label: 'One month before the run date' },
  { value: '0', label: 'The run date month' },
  { value: '1', label: 'One month after the run date' },
]

function round2(value: number): number {
  return Math.round((Number(value) + Number.EPSILON) * 100) / 100
}

function finite(value: unknown, fallback = 0): number {
  const parsed = typeof value === 'string' ? Number(value) : Number(value)
  return Number.isFinite(parsed) ? parsed : fallback
}

/**
 * Split a float top-up into the amount that lands in the float and the host's
 * transaction fee. The tenant is debited `total`; the float is credited
 * `amount` only, so a 1,000 top-up at 3.5% costs 1,035 and leaves 1,000
 * available for salaries. Mirrors PayrollFloatAccountService::fund.
 */
export function computeFloatFee(
  amountInput: number | string,
  percentageInput: number | string,
  minimumFee = 0,
  maximumFee = 0,
) {
  const amount = Math.max(0, round2(finite(amountInput)))
  const percentage = Math.max(0, finite(percentageInput, DEFAULT_FLOAT_FEE_PERCENTAGE))
  let fee = round2((amount * percentage) / 100)
  if (minimumFee > 0 && fee < minimumFee) fee = round2(minimumFee)
  // A zero (or absent) maximum means "no cap".
  if (maximumFee > 0 && fee > maximumFee) fee = round2(maximumFee)
  return {
    amount,
    percentage,
    fee,
    total: round2(amount + fee),
    effectiveRate: amount > 0 ? round2((fee / amount) * 100) : 0,
  }
}

/** Validate a top-up before it reaches the API. Returns a message or ''. */
export function validateFunding(
  amountInput: number | string,
  percentageInput: number | string,
): string {
  const raw = typeof amountInput === 'string' ? Number(amountInput.trim()) : Number(amountInput)
  if (!Number.isFinite(raw) || raw <= 0) return 'Enter an amount greater than zero.'
  if (raw > 50_000_000) return 'A single top-up cannot exceed 50,000,000.'
  if (round2(raw) !== raw) return 'Top-ups cannot have more than two decimal places.'
  const pct = finite(percentageInput, DEFAULT_FLOAT_FEE_PERCENTAGE)
  if (pct < 0 || pct > 100) return 'The host fee rate must be between 0% and 100%.'
  return ''
}

export function stepState(step: ChecklistStep): StepState {
  if (step.checks.some(check => check.status === 'blocked')) return 'blocked'
  if (step.checks.some(check => check.status === 'warning')) return 'attention'
  return 'ready'
}

export interface ChecklistProgress {
  steps: number
  ready: number
  attention: number
  blocked: number
  /** Steps a user may enter: the first blocked step is the frontier. */
  firstBlockedIndex: number
  percent: number
  resolved: number
  total: number
  blockers: ChecklistCheck[]
  warnings: ChecklistCheck[]
}

export function checklistProgress(
  checklist: PayrollChecklist | null | undefined,
): ChecklistProgress {
  const steps = checklist?.steps ?? []
  let ready = 0
  let attention = 0
  let blocked = 0
  let firstBlockedIndex = -1
  const blockers: ChecklistCheck[] = []
  const warnings: ChecklistCheck[] = []
  steps.forEach((step, index) => {
    const state = stepState(step)
    if (state === 'blocked') {
      blocked += 1
      if (firstBlockedIndex === -1) firstBlockedIndex = index
    } else if (state === 'attention') attention += 1
    else ready += 1
    for (const check of step.checks) {
      if (check.status === 'blocked') blockers.push(check)
      else if (check.status === 'warning') warnings.push(check)
    }
  })
  const total = checklist?.totals.checks ?? steps.reduce((sum, step) => sum + step.checks.length, 0)
  const resolved = checklist?.totals.passed ?? 0
  return {
    steps: steps.length,
    ready,
    attention,
    blocked,
    firstBlockedIndex,
    percent: total > 0 ? Math.round((resolved / total) * 100) : 0,
    resolved,
    total,
    blockers,
    warnings,
  }
}

export function runStatusTone(status: string): 'green' | 'amber' | 'red' | 'blue' | 'gray' | 'purple' {
  switch (status) {
    case 'posted':
      return 'green'
    case 'processed':
      return 'blue'
    case 'processing':
      return 'amber'
    case 'failed':
      return 'red'
    default:
      return 'gray'
  }
}

export function runStatusLabel(status: string): string {
  switch (status) {
    case 'posted':
      return 'Posted to ledger'
    case 'processed':
      return 'Processed'
    case 'processing':
      return 'Processing'
    case 'failed':
      return 'Failed'
    default:
      return status || 'Draft'
  }
}

export function formatMoney(value: unknown, currencyCode = 'GHS'): string {
  const amount = finite(value)
  const formatted = new Intl.NumberFormat('en-GH', {
    minimumFractionDigits: 2,
    maximumFractionDigits: 2,
  }).format(amount)
  return `${currencyCode} ${formatted}`
}

export function formatDateTime(value?: string | null): string {
  if (!value) return '—'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return String(value)
  return new Intl.DateTimeFormat('en-GB', {
    dateStyle: 'medium',
    timeStyle: 'short',
    timeZone: 'UTC',
  }).format(date)
}

/** Normalise `HH:MM` / `HH:MM:SS` into the value the API expects. */
export function normalizeRunTime(value: string): string {
  const match = /^(\d{1,2}):(\d{2})/.exec(String(value ?? '').trim())
  if (!match) return ''
  const hour = Number(match[1])
  const minute = Number(match[2])
  if (hour > 23 || minute > 59) return ''
  return `${String(hour).padStart(2, '0')}:${String(minute).padStart(2, '0')}`
}

/**
 * Quartz cron for a recurring schedule. Mirrors quartzCron() in
 * PayrollSchedules.cc so the UI previews exactly what gets registered.
 */
export function quartzCronPreview(input: {
  mode?: string
  frequency?: string
  intervalCount?: number
  dayOfMonth?: number | null
  weekday?: number | null
  runTime?: string
}): string {
  if (input.mode === 'once') return ''
  const [hour, minute] = (normalizeRunTime(input.runTime || '08:00') || '08:00').split(':')
  // Quartz order is second minute hour.
  const time = `${Number(minute)} ${Number(hour)}`
  const frequency = input.frequency || 'monthly'
  if (frequency === 'weekly') {
    const weekday = (Number.isInteger(input.weekday) && (input.weekday as number) >= 0
      ? (input.weekday as number)
      : 1) + 1
    return `0 ${time} ? * ${weekday}`
  }
  const day = Math.max(1, Number(input.dayOfMonth) || 1)
  if (frequency === 'quarterly') return `0 ${time} ${day} 1/3 ?`
  if (frequency === 'annually') return `0 ${time} ${day} 1 ? *`
  const interval = Math.max(1, Number(input.intervalCount) || 1)
  return `0 ${time} ${day} 1/${interval} ?`
}

export function scheduleSummary(schedule: PayrollSchedule): string {
  const time = normalizeRunTime(schedule.runTime) || '08:00'
  if (schedule.mode === 'once') {
    const dates = (schedule.runDates || []).filter(Boolean)
    if (!dates.length) return 'One-off · no date picked yet'
    return dates.length === 1
      ? `Once on ${dates[0]} at ${time}`
      : `${dates.length} one-off runs: ${dates.join(', ')} at ${time}`
  }
  const interval = Math.max(1, Number(schedule.intervalCount) || 1)
  const every = interval === 1 ? 'Every' : `Every ${interval}`
  if (schedule.frequency === 'weekly') {
    const weekday = WEEKDAY_LABELS[schedule.weekday ?? 1] || 'Monday'
    return interval === 1
      ? `Weekly on ${weekday} at ${time}`
      : `${every} weeks on ${weekday} at ${time}`
  }
  const day = Number(schedule.dayOfMonth) || 1
  const ordinal = day === 1 ? '1st' : day === 2 ? '2nd' : day === 3 ? '3rd' : `${day}th`
  if (schedule.frequency === 'quarterly')
    return interval === 1
      ? `Quarterly on the ${ordinal} at ${time}`
      : `${every} quarters on the ${ordinal} at ${time}`
  if (schedule.frequency === 'annually')
    return interval === 1
      ? `Annually on the ${ordinal} at ${time}`
      : `${every} years on the ${ordinal} at ${time}`
  return interval === 1
    ? `Monthly on the ${ordinal} at ${time}`
    : `${every} months on the ${ordinal} of the month at ${time}`
}

/** Which payroll period a run date pays, using the schedule's offset. */
export function payablePeriodLabel(
  runDate: string | Date,
  periodOffset: number,
): string {
  const date = runDate instanceof Date ? runDate : new Date(`${String(runDate).slice(0, 10)}T00:00:00Z`)
  if (Number.isNaN(date.getTime())) return ''
  const shifted = new Date(
    Date.UTC(date.getUTCFullYear(), date.getUTCMonth() + Number(periodOffset || 0), 1),
  )
  return new Intl.DateTimeFormat('en-GH', {
    month: 'long',
    year: 'numeric',
    timeZone: 'UTC',
  }).format(shifted)
}

export interface ScheduleDraft {
  name: string
  mode: 'once' | 'recurring'
  runDates: string[]
  frequency: 'weekly' | 'monthly' | 'quarterly' | 'annually'
  intervalCount: number
  dayOfMonth: number
  weekday: number
  runTime: string
  startsOn: string
  endsOn: string
  periodOffset: number
  requireChecklist: boolean
  autoPayout: boolean
  notifyEmail: string
}

export function emptyScheduleDraft(today = new Date()): ScheduleDraft {
  const iso = today.toISOString().slice(0, 10)
  const nextPayDay = Math.min(28, Math.max(1, today.getUTCDate()))
  return {
    name: '',
    mode: 'recurring',
    runDates: [iso],
    frequency: 'monthly',
    intervalCount: 1,
    dayOfMonth: nextPayDay,
    weekday: today.getUTCDay(),
    runTime: '08:00',
    startsOn: iso,
    endsOn: '',
    periodOffset: 0,
    requireChecklist: true,
    autoPayout: false,
    notifyEmail: '',
  }
}

/** Client-side guard mirroring parseInput() in PayrollSchedules.cc. */
export function validateScheduleDraft(draft: ScheduleDraft): string {
  if (!draft.name.trim()) return 'Give the schedule a name.'
  if (draft.name.trim().length > 120) return 'Keep the schedule name under 120 characters.'
  if (!normalizeRunTime(draft.runTime)) return 'Pick a run time between 00:00 and 23:59.'
  if (draft.mode === 'once') {
    const dates = draft.runDates.filter(date => /^\d{4}-\d{2}-\d{2}$/.test(date))
    if (!dates.length) return 'Pick at least one run date.'
    if (dates.length > 20) return 'A one-off schedule can carry at most 20 dates.'
  } else {
    if (!/^\d{4}-\d{2}-\d{2}$/.test(draft.startsOn)) return 'Pick a start date.'
    if (draft.endsOn && draft.endsOn < draft.startsOn)
      return 'The end date cannot be before the start date.'
    const day = Number(draft.dayOfMonth)
    const weekday = Number(draft.weekday)
    const interval = Number(draft.intervalCount)
    if (draft.frequency !== 'weekly' && (!Number.isInteger(day) || day < 1 || day > 28))
      return 'Use a day between 1 and 28 so every month has that day.'
    if (draft.frequency === 'weekly' && (!Number.isInteger(weekday) || weekday < 0 || weekday > 6))
      return 'Pick a weekday.'
    if (!Number.isInteger(interval) || interval < 1 || interval > 24)
      return 'Interval must be between 1 and 24.'
  }
  if (![-2, -1, 0, 1].includes(Number(draft.periodOffset))) return 'Pick a payroll period offset.'
  if (draft.notifyEmail && !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(draft.notifyEmail))
    return 'Enter a valid notification email address.'
  return ''
}

export function scheduleDraftFrom(schedule: PayrollSchedule): ScheduleDraft {
  return {
    name: schedule.name ?? '',
    mode: schedule.mode === 'once' ? 'once' : 'recurring',
    runDates: schedule.runDates?.length ? [...schedule.runDates] : [],
    frequency: (schedule.frequency as ScheduleDraft['frequency']) || 'monthly',
    intervalCount: schedule.intervalCount || 1,
    dayOfMonth: schedule.dayOfMonth || 1,
    weekday: schedule.weekday ?? 1,
    runTime: normalizeRunTime(schedule.runTime) || '08:00',
    startsOn: (schedule.startsOn || '').slice(0, 10),
    endsOn: (schedule.endsOn || '').slice(0, 10),
    periodOffset: schedule.periodOffset ?? 0,
    requireChecklist: schedule.requireChecklist !== false,
    autoPayout: schedule.autoPayout === true,
    notifyEmail: schedule.notifyEmail || '',
  }
}

export function schedulePayload(draft: ScheduleDraft) {
  return {
    name: draft.name.trim(),
    mode: draft.mode,
    runDates: draft.mode === 'once' ? draft.runDates.filter(Boolean) : [],
    frequency: draft.frequency,
    // Select inputs hand back strings; the API expects JSON numbers.
    intervalCount: Number(draft.intervalCount) || 1,
    dayOfMonth: Number(draft.dayOfMonth) || 1,
    weekday: Number(draft.weekday),
    runTime: normalizeRunTime(draft.runTime),
    // The API validates startsOn even for one-off schedules, so fall back to
    // the first run date there.
    startsOn: draft.mode === 'recurring' ? draft.startsOn : draft.runDates[0] || draft.startsOn,
    endsOn: draft.mode === 'recurring' ? draft.endsOn : '',
    periodOffset: Number(draft.periodOffset),
    requireChecklist: draft.requireChecklist,
    autoPayout: draft.autoPayout,
    notifyEmail: draft.notifyEmail.trim(),
  }
}

export function floatHealth(account: FloatAccount | null, suggested: number) {
  if (!account) return { tone: 'amber' as const, label: 'Not opened', detail: 'Fund the float to pay salaries.' }
  if (account.status !== 'active')
    return { tone: 'red' as const, label: 'Frozen', detail: 'Unfreeze the float before paying salaries.' }
  if (suggested > 0 && account.balance < suggested)
    return {
      tone: 'amber' as const,
      label: 'Top-up needed',
      detail: `Short by ${formatMoney(suggested - account.balance, account.currencyCode)}.`,
    }
  if (account.lowBalanceThreshold > 0 && account.balance < account.lowBalanceThreshold)
    return { tone: 'amber' as const, label: 'Low balance', detail: 'Below the configured low-balance threshold.' }
  return { tone: 'green' as const, label: 'Healthy', detail: 'Covered for the next payroll run.' }
}
