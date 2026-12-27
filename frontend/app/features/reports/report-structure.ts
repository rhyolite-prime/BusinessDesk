/**
 * Report catalogue structure for the General Ledger reports page.
 *
 * Selection flow: Report Type -> Report Option -> Sub-type (if any) ->
 * Report Params -> Generate.
 *
 * Add new report types / options here; the page renders whatever this
 * structure declares. Params are rendered per `params` key on the page.
 */
export type ReportParamsKey =
  | 'none'
  | 'trial-balance'
  | 'prior-period'
  | 'balance-sheet'
  | 'balance-sheet-prior-period'
  | 'comparative-balance-sheet'
  | 'operating-basic'
  | 'operating-budget'
  | 'operating-prior-period'
  | 'operating-expenditure'
  | 'operating-comparative'
  | 'operating-revenue'
  | 'operating-crosstab'
  | 'gl-account-ledger'
  | 'gl-batch'
  | 'gl-org-unit-date'
  | 'gl-date'

export interface ReportSubtypeDef {
  /** Stable value sent in the POST body (e.g. `I`, `II`, `III`). */
  value: string
  /** User-facing name shown in dropdowns and selection summaries. */
  label: string
}

export interface ReportOptionDef {
  id: string
  label: string
  description: string
  /** Sub-types of this option; empty means the option has none. */
  subtypes: readonly ReportSubtypeDef[]
  params: ReportParamsKey
}

export interface ReportTypeDef {
  id: string
  label: string
  description: string
  options: readonly ReportOptionDef[]
}

export const REPORT_STRUCTURE: readonly ReportTypeDef[] = [
  {
    id: 'chart-of-accounts',
    label: 'Chart of Accounts',
    description: 'Chart of accounts reports.',
    options: [
      {
        id: 'chart-of-accounts',
        label: 'Chart of Accounts',
        description: 'List of accounts in the chart of accounts.',
        subtypes: [],
        params: 'none',
      },
    ],
  },
  {
    id: 'trial-balance',
    label: 'Trial Balance',
    description: 'Trial balance reports.',
    options: [
      {
        id: 'trial-balance',
        label: 'Standard Trial Balance',
        description: 'Standard trial balance for a start and end date.',
        subtypes: [
          { value: 'I', label: 'Closing Balances Only' },
          { value: 'II', label: 'Activity Detail — Accounts with Transactions' },
          { value: 'III', label: 'Full Account Listing — All Accounts' },
        ],
        params: 'trial-balance',
      },
      {
        id: 'prior-period',
        label: 'Prior Period',
        description: 'Trial balance for a prior accounting period.',
        subtypes: [],
        params: 'prior-period',
      },
    ],
  },
  {
    id: 'balance-sheet',
    label: 'Balance Sheet',
    description: 'Balance sheet reports.',
    options: [
      {
        id: 'balance-sheet',
        label: 'Standard Balance Sheet',
        description: 'Standard balance sheet as of an end date.',
        subtypes: [
          { value: 'I', label: 'Account Detail — With Subtotals' },
          { value: 'II', label: 'Summary — Main Headings Only' },
          { value: 'III', label: 'Expanded Summary — All Headings' },
        ],
        params: 'balance-sheet',
      },
      {
        id: 'prior-period',
        label: 'Prior Period',
        description: 'Balance sheet for a prior accounting period.',
        subtypes: [
          { value: 'I', label: 'Account Detail — With Subtotals' },
          { value: 'II', label: 'Summary — Main Headings Only' },
        ],
        params: 'balance-sheet-prior-period',
      },
      {
        id: 'comparative-balance-sheet',
        label: 'Comparative Balance Sheet',
        description: 'Balances as of the end of two months, side by side.',
        subtypes: [],
        params: 'comparative-balance-sheet',
      },
    ],
  },
  {
    id: 'operating-statement',
    label: 'Operating Statement',
    description: 'Operating statement reports built to the samples in report-templates/.',
    options: [
      {
        id: 'basic',
        label: 'Basic Operating Statement',
        description:
          'Income and expenditure as at an end date: current month against the fiscal year to date.',
        subtypes: [],
        params: 'operating-basic',
      },
      {
        id: 'budget',
        label: 'Budget',
        description:
          'Operating statement for the year ending: cumulative and month actual, budget and variance.',
        subtypes: [],
        params: 'operating-budget',
      },
      {
        id: 'prior-period',
        label: 'Prior period',
        description: 'Operating statement for a selected prior accounting period.',
        subtypes: [],
        params: 'operating-prior-period',
      },
      {
        id: 'expenditure-returns',
        label: 'Expenditure Returns',
        description:
          'Budget-execution return per classification: approved estimate, expenditure to date and balance.',
        subtypes: [],
        params: 'operating-expenditure',
      },
      {
        id: 'comparative',
        label: 'Comparative Operating Statement',
        description: 'Income and expenditure for two selected months, side by side.',
        subtypes: [],
        params: 'operating-comparative',
      },
      {
        id: 'revenue',
        label: 'Revenue',
        description: 'Revenue sources against the approved budget for the year to date.',
        subtypes: [],
        params: 'operating-revenue',
      },
      {
        id: 'cross-tab',
        label: 'Cross Tab',
        description: 'Income and expenditure across the months or quarters of the year.',
        subtypes: [
          { value: 'cumulative', label: 'Cumulative' },
          { value: 'q1', label: 'Quarter 1' },
          { value: 'q2', label: 'Quarter 2' },
          { value: 'q3', label: 'Quarter 3' },
          { value: 'q4', label: 'Quarter 4' },
        ],
        params: 'operating-crosstab',
      },
    ],
  },
  {
    id: 'gl-transactions',
    label: 'GL Transactions',
    description: 'Journal-level transaction listings, batch checks and bank register reports.',
    options: [
      {
        id: 'account-ledger',
        label: 'Account Ledger',
        description: 'Every posted transaction for an account in the period, with a running balance.',
        subtypes: [
          { value: 'I', label: 'Period Ledger — Debit | Credit, Running Balance' },
          { value: 'II', label: 'Full History by Year — Credit | Debit, With Org. Unit' },
          { value: 'III', label: 'Full History by Year — Credit | Debit' },
          { value: 'IV', label: 'Monthly Summary — Debit, Credit & Balance per Month' },
        ],
        params: 'gl-account-ledger',
      },
      {
        id: 'account-ledger-prior',
        label: 'Prior Year Account Ledger',
        description: 'The account ledger for the prior year, with opening and ending balances.',
        subtypes: [
          { value: 'I', label: 'Prior Year Ledger — With Org. Unit' },
          { value: 'II', label: 'Prior Year Ledger — Credit | Debit, Ending Balance' },
        ],
        params: 'gl-account-ledger',
      },
      {
        id: 'account-ledger-all',
        label: 'All Accounts Ledger',
        description: 'Ledgers for all accounts in the period, with opening and ending balances.',
        subtypes: [
          { value: 'I', label: 'All Accounts — Opening & Ending Balances, With Org. Unit' },
          { value: 'II', label: 'All Accounts — Ending Balance Column' },
        ],
        params: 'gl-account-ledger',
      },
      {
        id: 'account-ledger-no-balance',
        label: 'Account Ledger Without Balances',
        description: 'Posted transactions per account for the period, without opening or ending balances.',
        subtypes: [],
        params: 'gl-account-ledger',
      },
      {
        id: 'batch-transactions',
        label: 'Batch Transactions',
        description: 'Transactions grouped by batch number for the period.',
        subtypes: [
          { value: 'I', label: 'Batch Lines by G/L Account' },
          { value: 'II', label: 'Batch Totals & Differences' },
        ],
        params: 'gl-batch',
      },
      {
        id: 'daily-journal',
        label: 'Daily Transaction Journal',
        description: 'Transactions for each day of the period, with batch number, G/L account and org. unit.',
        subtypes: [],
        params: 'gl-org-unit-date',
      },
      {
        id: 'transactions-without-batch',
        label: 'Transactions Without Batch Numbers',
        description: 'Posted transactions that have no batch number.',
        subtypes: [],
        params: 'gl-date',
      },
      {
        id: 'unmatched-org-units',
        label: 'Transactions With Unmatched Org. Units',
        description: 'Batches whose transactions carry an org. unit that does not match the batch.',
        subtypes: [],
        params: 'gl-date',
      },
      {
        id: 'unbalanced-org-units',
        label: 'Org. Units Out of Balance',
        description: 'Org. units whose debits and credits do not balance for the period.',
        subtypes: [],
        params: 'gl-date',
      },
      {
        id: 'unbalanced-batches',
        label: 'Unbalanced Batches',
        description: 'Batches whose debits and credits do not balance.',
        subtypes: [
          { value: 'I', label: 'Out-of-Balance Batches — Debit − Credit' },
          { value: 'II', label: 'Batch Differences by Month' },
        ],
        params: 'gl-date',
      },
      {
        id: 'bank-register',
        label: 'Bank Account Register',
        description: 'Bank account withdrawals and deposits with cheque numbers and running balance.',
        subtypes: [],
        params: 'gl-org-unit-date',
      },
    ],
  },
]

export function findReportType(id: string): ReportTypeDef | undefined {
  return REPORT_STRUCTURE.find((type) => type.id === id)
}

export function findReportOption(
  type: ReportTypeDef,
  id: string | undefined,
): ReportOptionDef | undefined {
  return id ? type.options.find((option) => option.id === id) : undefined
}

export function findReportSubtype(
  option: ReportOptionDef,
  value: string | undefined,
): ReportSubtypeDef | undefined {
  return value ? option.subtypes.find((subtype) => subtype.value === value) : undefined
}

/** Display name for a selected sub-type value; falls back to the raw value. */
export function reportSubtypeLabel(option: ReportOptionDef, value: string | undefined): string {
  if (!value) return ''
  return findReportSubtype(option, value)?.label || value
}
