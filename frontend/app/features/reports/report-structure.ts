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
