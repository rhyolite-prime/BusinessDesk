export type TrialBalanceAccountScope = 'all' | 'without-transactions' | 'with-transactions'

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
  fxGl: boolean
  fxAr: boolean
  fxAp: boolean
  bsPriorWithoutTransactions: boolean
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
    fxGl: true,
    fxAr: false,
    fxAp: false,
    bsPriorWithoutTransactions: false,
  }
}
