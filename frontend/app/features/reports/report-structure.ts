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
  | 'fx-revaluations'
  | 'balance-sheet'
  | 'balance-sheet-prior-period'
  | 'comparative-balance-sheet'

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

/** Sub-types whose display label is simply their stable Roman-numeral value. */
const romanSubtypes = (values: readonly string[]): readonly ReportSubtypeDef[] =>
  values.map((value) => ({ value, label: value }))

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
      {
        id: 'fx-revaluations',
        label: 'Fx Revaluations',
        description: 'Foreign-exchange revaluation for a start and end date.',
        subtypes: romanSubtypes(['I', 'II']),
        params: 'fx-revaluations',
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
        label: 'Balance Sheet',
        description: 'Balance sheet as of an end date.',
        subtypes: romanSubtypes(['I', 'II', 'III']),
        params: 'balance-sheet',
      },
      {
        id: 'prior-period',
        label: 'Prior Period',
        description: 'Balance sheet for a prior accounting period.',
        subtypes: romanSubtypes(['I', 'II']),
        params: 'balance-sheet-prior-period',
      },
      {
        id: 'comparative-balance-sheet',
        label: 'Comparative Balance Sheet',
        description: 'Comparative balance sheet as of an end date.',
        // Sub-types not specified yet; treated as none pending confirmation.
        subtypes: [],
        params: 'comparative-balance-sheet',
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
