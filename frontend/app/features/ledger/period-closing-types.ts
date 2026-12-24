/** Guided period-close run shapes returned by the backend close-run API. */

export type CloseRunStatus =
  | 'preparing'
  | 'ready'
  | 'closed'
  | 'failed'
  | 'cancelled'

export type ClosePolicy = 'retain' | 'transfer'

export type CloseCheckStatus = 'pass' | 'blocker' | 'warning'

export interface CloseCheck {
  key: string
  label: string
  status: CloseCheckStatus
  detail: string
  count?: number
  amount?: string
  totalDebit?: string
  totalCredit?: string
}

export interface TrialBalanceByType {
  type: number
  label: string
  debit: string
  credit: string
}

export interface TrialBalanceSnapshot {
  throughDate: string
  totalDebit: string
  totalCredit: string
  balanced: boolean
  difference: string
  byType: TrialBalanceByType[]
  periodActivity: {
    revenueNetCredit: string
    expenseNetDebit: string
    netResult: string
    postedBatchCount: number
    postedLineCount: number
  }
}

export interface ClosingPreviewLine {
  accountId: string
  accountNumber: string
  accountName: string
  accountType: number
  costCenterId: string | null
  costCenterName: string | null
  kind: 'nominal' | 'retained_earnings'
  debit: string
  credit: string
}

export interface PeriodCloseRun {
  id: string
  accountingUnitId: string
  periodId: string
  period: number
  beginDate: string
  endDate: string
  periodStatus: string
  periodVersion: number
  status: CloseRunStatus
  policy: ClosePolicy | null
  checks: CloseCheck[]
  trialBalance: TrialBalanceSnapshot
  closingPreview: ClosingPreviewLine[]
  closingJournalBatchId: string | null
  closingJournalBatchNumber: string | null
  nextPeriodId: string | null
  nextPeriod: number | null
  nextPeriodStatus: string | null
  carryForwardVerified: boolean
  cutoffConfirmed: boolean
  warningsAcknowledged: boolean
  acknowledgedWarningKeys: string[]
  reason: string
  startedAt: string
  startedByUserId: string
  startedByName: string | null
  completedAt: string | null
  completedByUserId: string | null
  completedByName: string | null
  version: number
  createdAt: string
  lastModifiedAt: string | null
}

export interface CloseExecuteInput {
  periodVersion: number
  reason: string
  cutoffConfirmed: boolean
  warningsAcknowledged: boolean
}
