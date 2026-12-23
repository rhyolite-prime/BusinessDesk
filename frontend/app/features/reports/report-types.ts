/** Code-defined ERP reports only. No executable templates or designer uploads. */
export interface ReportColumn { key: string; title: string; width: number; alignment?: 'left' | 'right' }
export interface ReportSection {
  title: string
  path?: string[]
  rows: string[][]
  emphasized?: boolean
  hideHeading?: boolean
  fullWidth?: boolean
  /** Row indentation level; defaults to the depth of the heading path. */
  indent?: number
  /** Subtotal/total rows: the label spans the text columns and amounts are underlined. */
  total?: boolean
}
export interface EmbeddedReport {
  id: string
  title: string
  companyName: string
  subtitle: string
  generatedAt: string
  columns: ReportColumn[]
  sections: ReportSection[]
  landscape?: boolean
  /** Financial statement styling: ruled column header and underlined top-level headings. */
  statement?: boolean
}
export const embeddedReports = {
  'chart-of-accounts': { title: 'CHART OF ACCOUNTS', route: '/ledger/reports' },
} as const

export type ReportColorMode = 'color' | 'monochrome'
