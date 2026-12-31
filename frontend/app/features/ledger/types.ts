export type JournalStatusCode = 'draft' | 'pending_approval' | 'approved' | 'posted' | 'rejected' | 'voided' | 'reversed'

export interface DashboardFilters {
  accountingUnitId: string
  dateFrom: string
  dateTo: string
  costCenterId: string
  includeChildCostCenters: boolean
  source: string
  currencyId: string
  /** Activity only; financial indicators always use posted entries. */
  status: JournalStatusCode | ''
}

export interface DashboardOptions {
  accountingUnits: { id: string; name: string; code: string; baseCurrency: string; fiscalYearStartMonth: number }[]
  costCenters: { id: string; name: string; parentId: string | null }[]
  currencies: { id: string; name: string; code: string }[]
  sources: string[]
}

export interface LedgerMetric {
  key: string
  label: string
  amount: string
  currency: string
  note: string
}

export interface ModuleApprovalItem {
  module: 'journal' | 'voucher' | 'budget' | 'imprest' | 'petty_cash' | 'reconciliation'
  id: string
  number: string
  title: string
  date: string
  status: string
  amount: string
  currency: string
  route: string
}

export interface ModuleInsights {
  budget: {
    budget: string
    actual: string
    variance: string
    scheduleCount: number
    pendingApprovalCount: number
    draftCount: number
    rows: Array<{ accountId: string; accountNumber: string; accountName: string; budget: string; actual: string; variance: string }>
  }
  vouchers: {
    count: number
    postedCount: number
    pendingApprovalCount: number
    draftCount: number
    postedValue: string
    pendingValue: string
    byType: Array<{ type: string; label: string; count: number; postedValue: string }>
    recent: Array<{ id: string; number: string; type: string; payee: string; date: string; status: string; amount: string }>
  }
  imprest: {
    openCount: number
    overdueCount: number
    pendingApprovalCount: number
    draftCount: number
    byCurrency: Array<{ currency: string; balance: string; count: number }>
    rows: Array<{ id: string; number: string; employee: string; category: string; expectedDate: string; daysOverdue: number; balance: string; currency: string; status: string }>
  }
  pettyCash: {
    spend: string
    batchCount: number
    postedBatchCount: number
    draftCount: number
    pendingApprovalCount: number
    approvedCount: number
    byAccount: Array<{ accountId: string; accountNumber: string; accountName: string; amount: string }>
  }
  reconciliation: {
    source: 'bank'
    statements: number
    reconciled: number
    pendingApprovalCount: number
    lines: number
    matched: number
    unmatched: number
    suggested: number
    ignored: number
    latest: { id: string; name: string; status: string; endDate: string; matched: number; unmatched: number; suggested: number } | null
  }
  reconciliationHistory: {
    count: number
    differenceCount: number
    latest: {
      id: string
      name: string
      createdAt: string
      mode: string
      matched: number
      leftOnly: number
      rightOnly: number
      ambiguous: number
    } | null
  }
  approvalCount: number
  approvalItems: ModuleApprovalItem[]
  monthlyTrend: Array<{ month: string; revenue: string; expenditure: string; net: string; budget: string }>
}

export interface DashboardResponse {
  accountingUnit: { id: string; name: string; code: string; baseCurrency: string }
  asOf: string
  filters: DashboardFilters
  metrics: LedgerMetric[]
  cashPosition: { label: string; amount: string; currency: string }[]
  postedLineCount: number
  unclassifiedLineCount: number
  reclassifiedLineCount: number
  journalCount: number
  pendingApprovalCount: number
  journalStatuses: { status: JournalStatusCode; label: string; count: number }[]
  pendingJournals: JournalSummary[]
  recentJournals: JournalSummary[]
  /** Added by the live service; optional keeps older API fixtures compatible. */
  moduleInsights?: ModuleInsights
}

export interface LedgerAccount {
  id: string
  accountNumber: string
  name: string
  group: string
  accountType: string
  currency: string
  accountHeaderId?: string
  balance: string
  status: 'Active' | 'Inactive'
}

export interface JournalLineSummary {
  id?: string
  accountId: string
  accountNumber?: string
  accountName?: string
  referenceNumber?: string
  description: string
  organizationUnitId?: string
  organizationUnitName?: string
  transactionDate?: string
  chequeNumber?: string
  currencyCode?: string
  currencyName?: string
  exchangeRate?: string
  foreignDebit?: string
  foreignCredit?: string
  debit: string
  credit: string
}

export interface JournalSummary {
  id: string
  batchNumber: string
  description: string
  date: string
  source: string
  debit: string
  credit: string
  status: 'Draft' | 'Pending approval' | 'Approved' | 'Posted' | 'Rejected' | 'Voided' | 'Reversed'
  preparer: string
  organizationUnitName?: string
  isMultiCurrency?: boolean
  lineCount?: number
  lines?: JournalLineSummary[]
}

export interface CreateAccountInput {
  accountNumber: string
  name: string
  group: string
  accountType: string
  currency: string
  accountHeaderId?: string
  status?: 'Active' | 'Inactive'
}

export interface AccountsResponse {
  items: LedgerAccount[]
  total: number
}
