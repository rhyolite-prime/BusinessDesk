import type { FinancialSnapshot } from './financial-reports'
import { formatReportDate } from './report-timestamp'
import { buildStandardTrialBalance } from './standard-trial-balance'

/**
 * Prior Period Trial Balance, built to `report-templates/prior-period.pdf`:
 * a closing Debit/Credit trial balance as of the selected accounting
 * period's end date ("Trial Balance for the Period Ending: ... (Closed
 * Period)"), using subtype-I closing-balance rows from Standard Trial
 * Balance (accounts with a non-zero closing balance through the period end).
 * The heading always marks a Prior Period report as a Closed Period.
 *
 * The selected period bounds the optional "without transactions" scope:
 * when enabled, only accounts with a non-zero closing balance and no posted
 * transactions dated inside the selected period are included. Amounts come
 * from the posted-ledger snapshot (through the period end) and, like the
 * other trial-balance reports, default to G/L transactions only
 * (transaction_source `gl`, `general_journal`, or `general`).
 */
export interface PriorPeriodTrialBalanceOptions {
  beginDate: string
  endDate: string
  accountId?: string
  accountLabel?: string
  /** Cost-center (OU) filter; 'unassigned' means lines with no cost center. */
  costCenterId?: string
  costCenterName?: string
  /**
   * G/L transaction-source filter. Defaults to true (this report has no
   * G/L checkbox); set false to include all posted transaction sources.
   */
  gl?: boolean
  withoutTransactions?: boolean
}

export function buildPriorPeriodTrialBalance(
  snapshot: FinancialSnapshot,
  options: PriorPeriodTrialBalanceOptions,
): { report: ReturnType<typeof buildStandardTrialBalance>['report']; warnings: string[] } {
  const periodState = 'Closed Period'
  const result = buildStandardTrialBalance(snapshot, {
    subtype: 'I',
    startDate: options.beginDate,
    endDate: options.endDate,
    accountId: options.accountId,
    accountLabel: options.accountLabel,
    scope: options.withoutTransactions ? 'without-transactions' : 'all',
    costCenterId: options.costCenterId,
    costCenterName: options.costCenterName,
    ledgerFilters: { revalue: false, gl: options.gl ?? true, ar: false, ap: false },
    periodState,
  })

  result.report.id = 'prior-period-trial-balance'
  result.report.title = 'PRIOR PERIOD TRIAL BALANCE'
  result.report.landscape = false

  // Keep the unit/currency prefix and any cost-center/account/scope suffix
  // produced by the Standard builder, but use the sample's single ending
  // date instead of a start-to-end range.
  const marker = ' · Trial Balance for the Period '
  const markerIndex = result.report.subtitle.indexOf(marker)
  if (markerIndex >= 0) {
    const closeIndex = result.report.subtitle.indexOf(')', markerIndex)
    const suffix = closeIndex >= 0 ? result.report.subtitle.slice(closeIndex + 1) : ''
    result.report.subtitle =
      `${result.report.subtitle.slice(0, markerIndex)}${marker}Ending: ${formatReportDate(options.endDate, 'UTC')} (${periodState})${suffix}`
  }

  // The legacy sample has an empty body and a blank Grand Total when no
  // accounts have closing balances. Match that body; scope warnings are
  // still returned for the page to display above the report.
  const hasAccountRows = result.report.sections.some(
    (section) => section.title !== 'Grand total' && section.title !== 'Report notes' && section.rows.length > 0,
  )
  if (!hasAccountRows) {
    result.report.sections = [
      {
        title: 'Grand total',
        hideHeading: true,
        emphasized: true,
        rows: [['', 'GRAND TOTAL', '', '']],
      },
    ]
  }

  return result
}
