export type ReconciliationMode = 'excel-excel' | 'excel-journal'
export type DatasetSide = 'left' | 'right'
export type DatasetKind = 'excel' | 'journal'

export const matchAlgorithmValues = [
  'exact',
  'startsWith',
  'endsWith',
  'contains',
  'doesNotContain',
  'equalsIgnoreCase',
  'normalized',
  'tokenBased',
  'wordSimilarity',
] as const

export type MatchAlgorithm = (typeof matchAlgorithmValues)[number]

export interface PreviewRecord {
  rowNumber: number
  values: Record<string, string>
}

export interface ReconciliationDataset {
  side: DatasetSide
  kind: DatasetKind
  file?: File
  fileName: string
  sheetName: string
  headers: string[]
  records: PreviewRecord[]
  totalRows: number
}

export interface FieldPair {
  id: string
  left: string
  right: string
  algorithm: MatchAlgorithm
  /** Reverse the operands without changing which dataset owns each field. */
  reversed?: boolean
}

export interface JournalAccount {
  id: string
  accountNumber: string
  accountName: string
  status?: string
}

export interface ReconciliationJob {
  jobId: string
  status: 'queued' | 'processing' | 'completed' | 'failed'
  progress: number
  message: string
  result?: ReconciliationResult
  error?: { code?: string; message?: string } | string
}

export interface ReconciliationRecordPayload {
  rowNumber: number
  [field: string]: string | number
}

export interface ReconciliationRule {
  left: string
  right: string
  algorithm: MatchAlgorithm
  reversed?: boolean
}

export interface ReconciliationMatch {
  leftRow: number
  rightRow: number
  score: number
  left: ReconciliationRecordPayload
  right: ReconciliationRecordPayload
}

export interface ReconciliationDifference {
  type: 'left_only' | 'right_only' | 'ambiguous'
  reason: string
  left?: ReconciliationRecordPayload
  right?: ReconciliationRecordPayload
}

export interface ReconciliationResult {
  jobId: string
  mode: ReconciliationMode
  status: 'completed'
  createdAt: string
  completedAt: string
  summary: {
    leftRecords: number
    rightRecords: number
    matched: number
    leftOnly: number
    rightOnly: number
    ambiguous: number
  }
  pairs: ReconciliationRule[]
  matches: ReconciliationMatch[]
  differences: ReconciliationDifference[]
  truncated: boolean
  /** Preferred labels for the two sources, entered on the Run & monitor step. */
  leftDatasetName?: string
  rightDatasetName?: string
}

export interface ReconciliationHistoryItem {
  id: string
  name: string
  mode: ReconciliationMode
  createdAt: string
  summary: ReconciliationResult['summary']
  /** Business the activity was run for; empty for legacy snapshots. */
  accountingUnitId?: string
  /** Preferred Dataset A/B labels saved with the activity; empty for legacy snapshots. */
  leftDatasetName?: string
  rightDatasetName?: string
  /** Full snapshot is returned by the detail endpoint, not list endpoints. */
  result?: ReconciliationResult
}

export interface ReconciliationHistoryPage {
  items: ReconciliationHistoryItem[]
  total: number
  pageNo: number
  pageSize: number
  totalPages: number
}

export interface ReconciliationHistorySaveInput {
  name: string
  result: ReconciliationResult
  /** Active business the snapshot belongs to (multi-business workspace). */
  accountingUnitId?: string
}

export const journalFields = [
  'batchNumber',
  'batchDate',
  'transactionDate',
  'referenceNumber',
  'chequeNumber',
  'description',
  'accountNumber',
  'accountName',
  'debit',
  'credit',
  'baseDebit',
  'baseCredit',
  'currencyCode',
  'costCenterName',
  'status',
] as const

export const journalFieldLabels: Record<string, string> = {
  batchNumber: 'Batch number',
  batchDate: 'Batch date',
  transactionDate: 'Transaction date',
  referenceNumber: 'Reference number',
  chequeNumber: 'Cheque number',
  description: 'Description',
  accountNumber: 'Account number',
  accountName: 'Account name',
  debit: 'Debit',
  credit: 'Credit',
  baseDebit: 'Base debit',
  baseCredit: 'Base credit',
  currencyCode: 'Currency',
  costCenterName: 'Cost center',
  status: 'Journal status',
}

export function emptyDataset(side: DatasetSide, kind: DatasetKind): ReconciliationDataset {
  return {
    side,
    kind,
    fileName: '',
    sheetName: '',
    headers: [],
    records: [],
    totalRows: 0,
  }
}
