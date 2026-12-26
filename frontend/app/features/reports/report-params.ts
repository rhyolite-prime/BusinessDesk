export type TrialBalanceAccountScope = 'all' | 'without-transactions' | 'with-transactions'
export type BalanceSheetAccountScope = TrialBalanceAccountScope

/**
 * Every report parameter rendered by ReportParamsForm. The same flat state
 * shape backs both the inline Report Selection card and the Results FAB
 * modal (the modal edits a cloned draft and only commits on submit).
 */
export interface ReportParamsState {
  startDate: string
  endDate: string
  accountId: string
  /** '' = all cost centers, 'unassigned' = lines with no center, else a center UUID. */
  costCenterId: string
  selectedPeriodId: string
  trialBalanceAccountScope: TrialBalanceAccountScope
  tbRevalue: boolean
  tbGl: boolean
  tbAr: boolean
  tbAp: boolean
  priorWithoutTransactions: boolean
  bsGl: boolean
  bsAr: boolean
  bsAp: boolean
  /** Comparative Balance Sheet months, as YYYY-MM. */
  bsFirstMonth: string
  bsSecondMonth: string
  bsAccountScope: BalanceSheetAccountScope
  /** Operating Statement include checkboxes (Basic and Cross Tab). */
  osGl: boolean
  osAr: boolean
  osAp: boolean
  /** Operating Statement "Accounts without transactions" (Basic, Budget, Prior period, Cross Tab). */
  osWithoutTransactions: boolean
  /** Comparative Operating Statement months, as YYYY-MM. */
  osFirstMonth: string
  osSecondMonth: string
  /** GL Transactions: batch number filter ('' = all batches). */
  batchNo: string
  /** GL Transactions: include local-currency and foreign-currency lines. */
  glLocalTransactions: boolean
  glForeignTransactions: boolean
}

export function createReportParams(todayIso: string): ReportParamsState {
  return {
    startDate: `${todayIso.slice(0, 7)}-01`,
    endDate: todayIso,
    accountId: '',
    costCenterId: '',
    selectedPeriodId: '',
    trialBalanceAccountScope: 'all',
    tbRevalue: false,
    // Reports are based on G/L transactions by default, so G/L starts checked.
    tbGl: true,
    tbAr: false,
    tbAp: false,
    priorWithoutTransactions: false,
    bsGl: true,
    bsAr: false,
    bsAp: false,
    // Same month last year against this month.
    bsFirstMonth: `${Number(todayIso.slice(0, 4)) - 1}${todayIso.slice(4, 7)}`,
    bsSecondMonth: todayIso.slice(0, 7),
    bsAccountScope: 'all',
    // Operating Statement: G/L is posted-ledger default, like the trial balance.
    osGl: true,
    osAr: false,
    osAp: false,
    osWithoutTransactions: false,
    // Comparative Operating Statement: same month last year against this month.
    osFirstMonth: `${Number(todayIso.slice(0, 4)) - 1}${todayIso.slice(4, 7)}`,
    osSecondMonth: todayIso.slice(0, 7),
    batchNo: '',
    glLocalTransactions: true,
    glForeignTransactions: true,
  }
}
