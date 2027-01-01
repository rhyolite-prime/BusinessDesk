import type { BalanceSheetChart } from './balance-sheet'
import { micros, type BalanceSnapshot, type ReportAccount } from './financial-reports'
import { formatReportDate } from './report-timestamp'

/**
 * Annual Report & Financial Statements engine.
 *
 * A host-owned template (one per industry classification) describes the report:
 * a cover, performance highlights, narrative sections, the statement of
 * financial position, the statement of profit or loss, the statement of cash
 * flows, notes and the approval block. Statement lines bind ledger amounts by
 * account classification, by GL account number or by a derived metric; narrative
 * and note bodies carry `{{placeholder}}` tokens. Nothing here knows about a
 * specific industry: the classification supplies the wording and the layout.
 *
 * Amounts come from two posted-total snapshots (through this fiscal year end and
 * through the prior year end) plus one earlier snapshot for the comparative
 * movement, so every figure is added up by PostgreSQL and read exactly as micros.
 */

export type AccountCategory =
  | 'cash'
  | 'current_asset'
  | 'noncurrent_asset'
  | 'current_liability'
  | 'noncurrent_liability'
  | 'equity'
  | 'revenue'
  | 'other_income'
  | 'cost_of_sales'
  | 'operating_expense'
  | 'depreciation'
  | 'finance_cost'
  | 'income_tax'

export const ACCOUNT_CATEGORIES: { key: AccountCategory; label: string }[] = [
  { key: 'cash', label: 'Cash and cash equivalents' },
  { key: 'current_asset', label: 'Other current assets' },
  { key: 'noncurrent_asset', label: 'Non-current assets' },
  { key: 'current_liability', label: 'Current liabilities' },
  { key: 'noncurrent_liability', label: 'Non-current liabilities' },
  { key: 'equity', label: 'Equity' },
  { key: 'revenue', label: 'Revenue' },
  { key: 'other_income', label: 'Other income' },
  { key: 'cost_of_sales', label: 'Cost of sales' },
  { key: 'operating_expense', label: 'Operating expenses' },
  { key: 'depreciation', label: 'Depreciation and amortisation' },
  { key: 'finance_cost', label: 'Finance costs' },
  { key: 'income_tax', label: 'Income tax expense' },
]

export const METRIC_KEYS = [
  'revenue',
  'otherIncome',
  'costOfSales',
  'grossProfit',
  'operatingExpenses',
  'depreciation',
  'operatingProfit',
  'financeCosts',
  'profitBeforeTax',
  'incomeTax',
  'profitForYear',
  'otherComprehensiveIncome',
  'totalComprehensiveIncome',
  'totalAssets',
  'currentAssets',
  'noncurrentAssets',
  'cash',
  'currentLiabilities',
  'noncurrentLiabilities',
  'totalLiabilities',
  'equity',
  'retainedEarnings',
  'totalEquity',
  'totalEquityAndLiabilities',
  'netCurrentAssets',
  'currentRatio',
  'grossMargin',
  'netMargin',
  'cashFlowOperating',
  'cashFlowInvesting',
  'cashFlowFinancing',
  'netCashChange',
  'openingCash',
  'closingCash',
] as const
export type AnnualReportMetricKey = (typeof METRIC_KEYS)[number]

export interface AnnualReportTemplateFact {
  label: string
  value: string
}
export interface AnnualReportTemplateHighlight {
  label: string
  metric: AnnualReportMetricKey
  format?: 'currency' | 'ratio'
}
export type StatementLineSource = 'heading' | 'category' | 'account' | 'metric' | 'blank'
export interface AnnualReportStatementLine {
  label: string
  source: StatementLineSource
  keys?: string[]
  indent?: number
  style?: 'normal' | 'subtotal' | 'total' | 'heading'
  noteRef?: string
}
export interface AnnualReportNarrativeSection {
  key: string
  type: 'narrative'
  title: string
  subtitle?: string
  body: string[]
}
export interface AnnualReportStatementSection {
  key: string
  type: 'statement'
  title: string
  subtitle?: string
  lines: AnnualReportStatementLine[]
}
export interface AnnualReportCashFlowLabels {
  operating: string
  investing: string
  financing: string
  netChange: string
  opening: string
  closing: string
}
export interface AnnualReportCashFlowSection {
  key: string
  type: 'cash-flow'
  title: string
  subtitle?: string
  labels: AnnualReportCashFlowLabels
  detail?: boolean
}
export interface AnnualReportNotesSection {
  key: string
  type: 'notes'
  title: string
  subtitle?: string
  notes: { number: string; title: string; body: string[] }[]
}
export interface AnnualReportSignatureSection {
  key: string
  type: 'signature'
  title: string
  subtitle?: string
  body: string[]
  lines?: { label: string; value?: string }[]
}
export type AnnualReportTemplateSection =
  | AnnualReportNarrativeSection
  | AnnualReportStatementSection
  | AnnualReportCashFlowSection
  | AnnualReportNotesSection
  | AnnualReportSignatureSection

/**
 * The smallest document the host schema accepts, used when a classification has
 * no published generic template yet. The host can then add sections, wording and
 * highlights in the editor and publish version 1.
 */
export function starterAnnualReportTemplate(code: string, name: string, accentColor = '#176B53'): AnnualReportTemplate {
  return {
    schemaVersion: 1,
    classification: code,
    title: 'Annual Report & Financial Statements',
    subtitle: 'For the financial year ended {{period.endLong}}',
    accentColor,
    cover: {
      kicker: 'Annual Report {{period.year}}',
      tagline: name,
      summary: '{{company.name}} annual report and financial statements for the financial year ended {{period.endLong}}.',
      facts: [
        { label: 'Financial year', value: '{{period.label}}' },
        { label: 'Reporting currency', value: '{{unit.currencyCode}}' },
        { label: 'Industry classification', value: '{{classification.name}}' },
      ],
    },
    performanceHighlights: [
      { label: 'Revenue', metric: 'revenue' },
      { label: 'Profit for the year', metric: 'profitForYear' },
      { label: 'Total assets', metric: 'totalAssets' },
      { label: 'Total equity', metric: 'totalEquity' },
    ],
    sections: [
      {
        key: 'directors-report',
        type: 'narrative',
        title: "Directors' Report",
        body: [
          'The directors present their annual report and the financial statements of {{company.name}} for the financial year from {{period.startLong}} to {{period.endLong}}. The company operates in the {{classification.name}} industry classification.',
          'The financial statements are presented in {{unit.currencyCode}}.',
        ],
      },
      {
        key: 'statement-of-financial-position',
        type: 'statement',
        title: 'Statement of Financial Position',
        subtitle: 'As at {{period.endLong}}',
        lines: [
          { label: 'Assets', source: 'heading', style: 'heading' },
          { label: 'Cash and cash equivalents', source: 'category', keys: ['cash'], indent: 1 },
          { label: 'Current assets', source: 'metric', keys: ['currentAssets'], style: 'subtotal' },
          { label: 'Non-current assets', source: 'metric', keys: ['noncurrentAssets'], style: 'subtotal' },
          { label: 'Total assets', source: 'metric', keys: ['totalAssets'], style: 'total' },
          { label: 'Liabilities', source: 'heading', style: 'heading' },
          { label: 'Current liabilities', source: 'metric', keys: ['currentLiabilities'], style: 'subtotal' },
          { label: 'Non-current liabilities', source: 'metric', keys: ['noncurrentLiabilities'], style: 'subtotal' },
          { label: 'Total liabilities', source: 'metric', keys: ['totalLiabilities'], style: 'total' },
          { label: 'Equity', source: 'heading', style: 'heading' },
          { label: 'Total equity', source: 'metric', keys: ['totalEquity'], style: 'total' },
        ],
      },
      {
        key: 'statement-of-profit-or-loss',
        type: 'statement',
        title: 'Statement of Profit or Loss',
        subtitle: 'For the financial year ended {{period.endLong}}',
        lines: [
          { label: 'Revenue', source: 'metric', keys: ['revenue'] },
          { label: 'Cost of sales', source: 'category', keys: ['cost_of_sales'], indent: 1 },
          { label: 'Gross profit', source: 'metric', keys: ['grossProfit'], style: 'subtotal' },
          { label: 'Operating expenses', source: 'category', keys: ['operating_expense'], indent: 1 },
          { label: 'Depreciation', source: 'category', keys: ['depreciation'], indent: 1 },
          { label: 'Operating profit', source: 'metric', keys: ['operatingProfit'], style: 'subtotal' },
          { label: 'Finance costs', source: 'category', keys: ['finance_cost'], indent: 1 },
          { label: 'Profit before tax', source: 'metric', keys: ['profitBeforeTax'], style: 'subtotal' },
          { label: 'Income tax', source: 'category', keys: ['income_tax'], indent: 1 },
          { label: 'Profit for the year', source: 'metric', keys: ['profitForYear'], style: 'total' },
        ],
      },
      {
        key: 'statement-of-cash-flows',
        type: 'cash-flow',
        title: 'Statement of Cash Flows',
        subtitle: 'For the financial year ended {{period.endLong}}',
        detail: true,
        labels: {
          operating: 'Net cash from operating activities',
          investing: 'Net cash used in investing activities',
          financing: 'Net cash from financing activities',
          netChange: 'Net increase/(decrease) in cash',
          opening: 'Cash at the beginning of the year',
          closing: 'Cash at the end of the year',
        },
      },
      {
        key: 'notes',
        type: 'notes',
        title: 'Notes to the Financial Statements',
        notes: [
          {
            number: '1',
            title: 'Reporting entity',
            body: [
              '{{company.name}} is a company operating in the {{classification.name}} industry classification. Its registered office is {{company.address}}, {{company.city}}, {{company.country}}.',
            ],
          },
          {
            number: '2',
            title: 'Basis of preparation',
            body: [
              'The financial statements are prepared from the accounting records maintained in BusinessDesk and are presented in {{unit.currencyCode}}.',
            ],
          },
        ],
      },
      {
        key: 'approval',
        type: 'signature',
        title: 'Approval of the Financial Statements',
        body: ['The financial statements were approved by the board of directors on {{generated.date}}.'],
        lines: [
          { label: 'Director', value: '' },
          { label: 'Director', value: '' },
          { label: 'Company secretary', value: '' },
        ],
      },
    ],
  }
}

export interface AnnualReportTemplate {
  schemaVersion: 1
  classification?: string
  title: string
  subtitle: string
  accentColor: string
  cover?: { kicker?: string; tagline?: string; summary?: string; facts?: AnnualReportTemplateFact[] }
  performanceHighlights?: AnnualReportTemplateHighlight[]
  sections: AnnualReportTemplateSection[]
}

export interface AnnualReportIndustryClassification {
  id: string
  code: string
  name: string
}
export interface AnnualReportCompany {
  name: string
  address: string
  city: string
  country: string
  phone: string
  email: string
  tin: string
  logoUrl: string
  decimals: number
  fiscalMonth: number
}
export interface AnnualReportCustomTemplate {
  id: string
  name: string
  description: string
  templateVersion: number
  industryClassificationId: string
  basedOnTemplateId?: string
  isActive: boolean
  lastModifiedAt?: string
}
export interface AnnualReportHostTemplate {
  id: string
  code: string
  name: string
  description: string
  templateVersion: number
  industryClassificationId: string
  lastModifiedAt?: string
  structure: AnnualReportTemplate
}
export interface AnnualReportContext {
  unit: {
    id: string
    code: string
    name: string
    fiscalYearStartMonth: number
    timeZone: string
    currencyCode: string
    industryClassificationId: string
  }
  company: AnnualReportCompany
  industryClassification: AnnualReportIndustryClassification
  hostTemplate: AnnualReportHostTemplate | null
  customTemplates: AnnualReportCustomTemplate[]
}
export interface AnnualReportWindow {
  fiscalYear: number
  firstMonth: number
  start: string
  end: string
  priorStart: string
  priorEnd: string
}
export interface AnnualReportSource {
  context: AnnualReportContext
  window: AnnualReportWindow
  chart: BalanceSheetChart
  current: BalanceSnapshot
  prior: BalanceSnapshot
  earlier: BalanceSnapshot
  currentFiscalYear: number
}

export type MetricKind = 'money' | 'ratio' | 'percent'
export interface MetricValue {
  current: bigint
  prior: bigint
  kind: MetricKind
}
export type AnnualReportMetrics = Record<AnnualReportMetricKey, MetricValue>

export interface ResolvedStatementRow {
  label: string
  indent: number
  style: 'normal' | 'subtotal' | 'total' | 'heading'
  current: bigint
  prior: bigint
  noteRef?: string
}
export type ResolvedAnnualReportSection =
  | { key: string; kind: 'narrative'; title: string; subtitle?: string; paragraphs: string[] }
  | { key: string; kind: 'statement'; title: string; subtitle?: string; rows: ResolvedStatementRow[] }
  | {
      key: string
      kind: 'cash-flow'
      title: string
      subtitle?: string
      rows: ResolvedStatementRow[]
    }
  | { key: string; kind: 'notes'; title: string; notes: { number: string; title: string; paragraphs: string[] }[] }
  | { key: string; kind: 'signature'; title: string; paragraphs: string[]; lines: { label: string; value: string }[] }

export interface AnnualReportDocument {
  /** Template identity, so a printed report says which template produced it. */
  templateName: string
  templateSource: 'host' | 'custom'
  templateVersion: number
  classificationCode: string
  classificationName: string
  title: string
  subtitle: string
  accentColor: string
  companyName: string
  unitName: string
  currencyCode: string
  decimals: number
  periodLabel: string
  periodStart: string
  periodEnd: string
  generatedAt: string
  cover: { kicker: string; tagline: string; summary: string; facts: AnnualReportTemplateFact[] }
  highlights: { label: string; value: string; prior: string }[]
  sections: ResolvedAnnualReportSection[]
  metrics: AnnualReportMetrics
  warnings: string[]
  generatedFrom: {
    currentThrough: string
    priorThrough: string
    earlierThrough: string
    accountCount: number
    classifiedAccounts: number
  }
}

const ZERO = 0n
const sum = (values: bigint[]) => values.reduce((total, value) => total + value, ZERO)

/** Money text: grouped, fixed decimals and parentheses for negatives. */
export function moneyText(value: bigint, decimals = 2): string {
  const digits = Math.max(0, Math.min(6, decimals))
  const negative = value < 0n
  const magnitude = negative ? -value : value
  const formatter = new Intl.NumberFormat('en-GH', { minimumFractionDigits: digits, maximumFractionDigits: digits })
  const text = (formatter.format as unknown as (decimal: string) => string)(
    `${magnitude / 1_000_000n}.${String(magnitude % 1_000_000n).padStart(6, '0')}`,
  )
  return negative ? `(${text})` : text
}

/** Ratio text (two decimals) and percentage text (one decimal) from micros. */
export function ratioText(value: bigint, kind: MetricKind = 'ratio'): string {
  const digits = kind === 'percent' ? 1 : 2
  const negative = value < 0n
  const magnitude = negative ? -value : value
  const whole = magnitude / 1_000_000n
  const fraction = String(magnitude % 1_000_000n).padStart(6, '0').slice(0, digits)
  return `${negative ? '-' : ''}${whole}.${fraction}${kind === 'percent' ? '%' : 'x'}`
}

export function formatMetric(value: bigint, kind: MetricKind, decimals: number): string {
  return kind === 'money' ? moneyText(value, decimals) : ratioText(value, kind)
}

const ratio = (numerator: bigint, denominator: bigint) =>
  denominator === 0n ? ZERO : (numerator * 1_000_000n) / denominator

const longDate = (iso: string) => formatReportDate(iso, 'long')

const accountType = (value: number) => (Number.isInteger(value) && value >= 0 && value <= 4 ? value : -1)

interface ClassifiedAccount {
  id: string
  number: string
  name: string
  type: number
  category: AccountCategory | null
  path: string
}

/**
 * Chart path for an account: head names from the root down to the control that
 * covers it. Headings decide current vs non-current and, with the account name,
 * the operating classification used by the template lines.
 */
function headingPath(account: ReportAccount & { accountHeaderId: string | null; accountGroupId: string | null }, chart: BalanceSheetChart): string {
  const headNames = new Map(chart.heads.map((head) => [head.id, head]))
  const headIds = new Map(chart.heads.map((head) => [head.name, head.id]))
  const control = chart.controls.find((item) => item.id === account.accountHeaderId)
  const names: string[] = []
  let current = control?.parentAccountHeaderId || ''
  let guard = 0
  while (current && guard++ < 12) {
    const head = headNames.get(current)
    if (!head) break
    names.unshift(head.name)
    current = head.parentId || ''
  }
  if (!names.length) {
    // Fall back to the closest head whose control covers this account.
    const covering = chart.controls.find((item) => item.id === account.accountHeaderId)
    if (covering) names.push(covering.accountHeaderName)
  }
  const tail = control?.accountHeaderName || ''
  if (tail && names[names.length - 1] !== tail) names.push(tail)
  // Some charts keep the root head name in both places; keep the path readable.
  void headIds
  return names.join(' / ')
}

export function classifyAccount(
  account: ReportAccount & { accountHeaderId: string | null; accountGroupId: string | null },
  chart: BalanceSheetChart,
): AccountCategory | null {
  const type = accountType(account.type)
  if (type === -1) return null
  const path = headingPath(account, chart)
  const text = `${path} ${account.name}`
  const noncurrent = /non[-\s]?current|long[-\s]?term|fixed asset/i.test(text)
  if (type === 0) {
    if (/cash|bank|overdraft|petty/i.test(account.name) || /cash and cash equivalents/i.test(path)) return 'cash'
    return noncurrent ? 'noncurrent_asset' : 'current_asset'
  }
  if (type === 1) return noncurrent ? 'noncurrent_liability' : 'current_liability'
  if (type === 2) return 'equity'
  if (type === 3) return /other income|interest income|gain|discount received|sundry|commission received/i.test(text) ? 'other_income' : 'revenue'
  if (/depreciation|amorti[sz]ation/i.test(text)) return 'depreciation'
  if (/finance cost|finance charge|interest (expense|paid|on)|bank charge/i.test(text)) return 'finance_cost'
  if (/\bincome tax\b|\btaxation\b|company tax|corporate tax/i.test(text)) return 'income_tax'
  if (/cost of (sales|goods|revenue)|direct cost|production|manufactur|purchases|work in progress|inventory write/i.test(text)) return 'cost_of_sales'
  return 'operating_expense'
}

/** Every live account and every posted-but-removed account, classified. */
export function classifyChart(snapshot: BalanceSnapshot, chart: BalanceSheetChart) {
  const accounts = new Map<string, ClassifiedAccount>()
  for (const account of snapshot.accounts) {
    accounts.set(account.id, {
      id: account.id,
      number: account.number,
      name: account.name,
      type: accountType(account.type),
      category: classifyAccount(account, chart),
      path: headingPath(account, chart),
    })
  }
  for (const balance of snapshot.balances) {
    if (accounts.has(balance.accountId)) continue
    const historical = snapshot.postedAccounts.find((item) => item.id === balance.accountId)
    const synthetic = {
      id: balance.accountId,
      number: '[historical]',
      name: historical?.name || 'Unavailable account',
      type: accountType(historical?.type ?? balance.type),
      accountHeaderId: null,
      accountGroupId: null,
    }
    accounts.set(synthetic.id, {
      id: synthetic.id,
      number: synthetic.number,
      name: synthetic.name,
      type: synthetic.type,
      category: classifyAccount(synthetic as any, chart),
      path: '',
    })
  }
  return accounts
}

/** Debit-positive net balance per account, cumulative through the snapshot date. */
function signedBalances(snapshot: BalanceSnapshot) {
  const balances = new Map<string, bigint>()
  for (const balance of snapshot.balances) {
    const net = micros(balance.debit) - micros(balance.credit)
    balances.set(balance.accountId, (balances.get(balance.accountId) ?? ZERO) + net)
  }
  return balances
}

const DEBIT_POSITIVE: AccountCategory[] = ['cash', 'current_asset', 'noncurrent_asset', 'operating_expense', 'depreciation', 'cost_of_sales', 'finance_cost', 'income_tax']

/**
 * Category totals, presented the way a statement reads them: assets and
 * expenses debit-positive, liabilities, equity and revenue credit-positive.
 */
export function categoryTotals(
  snapshot: BalanceSnapshot,
  accounts: Map<string, ClassifiedAccount>,
): Record<AccountCategory, bigint> {
  const totals = Object.fromEntries(ACCOUNT_CATEGORIES.map(({ key }) => [key, ZERO])) as Record<AccountCategory, bigint>
  for (const [accountId, net] of signedBalances(snapshot)) {
    const category = accounts.get(accountId)?.category
    if (!category) continue
    totals[category] += DEBIT_POSITIVE.includes(category) ? net : -net
  }
  return totals
}

function movement(current: Record<AccountCategory, bigint>, prior: Record<AccountCategory, bigint>) {
  const result = {} as Record<AccountCategory, bigint>
  for (const { key } of ACCOUNT_CATEGORIES) result[key] = current[key] - prior[key]
  return result
}

type CategoryTotals = Record<AccountCategory, bigint>

/** Revenue less every expense category for one fiscal year of movements. */
const profitFrom = (year: CategoryTotals) =>
  year.revenue + year.other_income - year.cost_of_sales - year.operating_expense - year.depreciation - year.finance_cost - year.income_tax
const grossFrom = (year: CategoryTotals) => year.revenue + year.other_income - year.cost_of_sales

export interface AnnualReportCashFlowRow {
  label: string
  indent: number
  style: 'normal' | 'subtotal' | 'total'
  current: bigint
  prior: bigint
}
/**
 * Statement of cash flows, indirect method, from the declared account
 * classifications: profit adjusted for depreciation and working capital,
 * non-current assets as investing and long-term borrowings plus capital as
 * financing. Any difference to the movement in cash accounts is printed and
 * reported as a warning instead of being plugged.
 */
export function buildCashFlowRows(
  source: AnnualReportSource,
  accounts: Map<string, ClassifiedAccount>,
  labels: AnnualReportCashFlowLabels,
): { rows: AnnualReportCashFlowRow[]; difference: bigint } {
  const now = categoryTotals(source.current, accounts)
  const before = categoryTotals(source.prior, accounts)
  const earlier = categoryTotals(source.earlier, accounts)
  const year = (end: CategoryTotals, start: CategoryTotals) => {
    const profit = profitFrom(end) - profitFrom(start)
    const depreciation = end.depreciation - start.depreciation
    const receivables = end.current_asset - start.current_asset
    const payables = end.current_liability - start.current_liability
    const noncurrentAssets = end.noncurrent_asset - start.noncurrent_asset
    const noncurrentLiabilities = end.noncurrent_liability - start.noncurrent_liability
    const capital = end.equity - start.equity
    const operating = profit + depreciation - receivables + payables
    const investing = -noncurrentAssets
    const financing = noncurrentLiabilities + capital
    return { profit, depreciation, receivables, payables, noncurrentAssets, noncurrentLiabilities, capital, operating, investing, financing, net: operating + investing + financing, cash: end.cash - start.cash, openingCash: start.cash, closingCash: end.cash }
  }
  const currentYear = year(now, before)
  const priorYear = year(before, earlier)
  const rows: AnnualReportCashFlowRow[] = [
    { label: 'Profit for the year', indent: 1, style: 'normal', current: currentYear.profit, prior: priorYear.profit },
    { label: 'Depreciation and amortisation', indent: 1, style: 'normal', current: currentYear.depreciation, prior: priorYear.depreciation },
    { label: '(Increase) / decrease in receivables and inventories', indent: 1, style: 'normal', current: -currentYear.receivables, prior: -priorYear.receivables },
    { label: 'Increase / (decrease) in payables', indent: 1, style: 'normal', current: currentYear.payables, prior: priorYear.payables },
    { label: labels.operating, indent: 0, style: 'subtotal', current: currentYear.operating, prior: priorYear.operating },
    { label: 'Purchase of property, plant and equipment and other non-current assets', indent: 1, style: 'normal', current: -currentYear.noncurrentAssets, prior: -priorYear.noncurrentAssets },
    { label: labels.investing, indent: 0, style: 'subtotal', current: currentYear.investing, prior: priorYear.investing },
    { label: 'Net movement in long-term borrowings and capital', indent: 1, style: 'normal', current: currentYear.noncurrentLiabilities + currentYear.capital, prior: priorYear.noncurrentLiabilities + priorYear.capital },
    { label: labels.financing, indent: 0, style: 'subtotal', current: currentYear.financing, prior: priorYear.financing },
    { label: labels.netChange, indent: 0, style: 'subtotal', current: currentYear.net, prior: priorYear.net },
    { label: labels.opening, indent: 0, style: 'normal', current: currentYear.openingCash, prior: priorYear.openingCash },
    { label: labels.closing, indent: 0, style: 'total', current: currentYear.closingCash, prior: priorYear.closingCash },
  ]
  const difference = currentYear.net - currentYear.cash
  return { rows, difference }
}

const money = (value: bigint): MetricValue => ({ current: value, prior: ZERO, kind: 'money' })

/** All metrics for this and the prior fiscal year from the three snapshots. */
export function buildMetrics(source: AnnualReportSource, accounts: Map<string, ClassifiedAccount>): AnnualReportMetrics {
  const current = categoryTotals(source.current, accounts)
  const prior = categoryTotals(source.prior, accounts)
  const earlier = categoryTotals(source.earlier, accounts)
  const currentYear = movement(current, prior)
  const priorYear = movement(prior, earlier)
  const metrics = {} as AnnualReportMetrics
  const set = (key: AnnualReportMetricKey, now: bigint, before: bigint, kind: MetricKind = 'money') => {
    metrics[key] = { current: now, prior: before, kind }
  }
  const profit = profitFrom
  const grossProfit = grossFrom
  set('revenue', currentYear.revenue, priorYear.revenue)
  set('otherIncome', currentYear.other_income, priorYear.other_income)
  set('costOfSales', currentYear.cost_of_sales, priorYear.cost_of_sales)
  set('grossProfit', grossProfit(currentYear), grossProfit(priorYear))
  set('operatingExpenses', currentYear.operating_expense + currentYear.depreciation, priorYear.operating_expense + priorYear.depreciation)
  set('depreciation', currentYear.depreciation, priorYear.depreciation)
  set('operatingProfit', grossProfit(currentYear) - currentYear.operating_expense - currentYear.depreciation, grossProfit(priorYear) - priorYear.operating_expense - priorYear.depreciation)
  set('financeCosts', currentYear.finance_cost, priorYear.finance_cost)
  set('profitBeforeTax', grossProfit(currentYear) - currentYear.operating_expense - currentYear.depreciation - currentYear.finance_cost, grossProfit(priorYear) - priorYear.operating_expense - priorYear.depreciation - priorYear.finance_cost)
  set('incomeTax', currentYear.income_tax, priorYear.income_tax)
  set('profitForYear', profit(currentYear), profit(priorYear))
  set('otherComprehensiveIncome', ZERO, ZERO)
  set('totalComprehensiveIncome', profit(currentYear), profit(priorYear))
  set('totalAssets', current.cash + current.current_asset + current.noncurrent_asset, prior.cash + prior.current_asset + prior.noncurrent_asset)
  set('currentAssets', current.cash + current.current_asset, prior.cash + prior.current_asset)
  set('noncurrentAssets', current.noncurrent_asset, prior.noncurrent_asset)
  set('cash', current.cash, prior.cash)
  set('currentLiabilities', current.current_liability, prior.current_liability)
  set('noncurrentLiabilities', current.noncurrent_liability, prior.noncurrent_liability)
  set('totalLiabilities', current.current_liability + current.noncurrent_liability, prior.current_liability + prior.noncurrent_liability)
  set('equity', current.equity, prior.equity)
  // Unclosed revenue less expense is equity, as in the balance sheet reports.
  set('retainedEarnings', profit(current), profit(prior))
  set('totalEquity', current.equity + profit(current), prior.equity + profit(prior))
  set('totalEquityAndLiabilities', current.equity + profit(current) + current.current_liability + current.noncurrent_liability, prior.equity + profit(prior) + prior.current_liability + prior.noncurrent_liability)
  set('netCurrentAssets', current.cash + current.current_asset - current.current_liability, prior.cash + prior.current_asset - prior.current_liability)
  set('currentRatio', ratio(current.cash + current.current_asset, current.current_liability), ratio(prior.cash + prior.current_asset, prior.current_liability), 'ratio')
  set('grossMargin', ratio(grossProfit(currentYear), currentYear.revenue), ratio(grossProfit(priorYear), priorYear.revenue), 'percent')
  set('netMargin', ratio(profit(currentYear), currentYear.revenue), ratio(profit(priorYear), priorYear.revenue), 'percent')
  // Statement of cash flows: the indirect method from the declared categories.
  const cashFlow = (year: Record<AccountCategory, bigint>, before: Record<AccountCategory, bigint>, yearProfit: bigint, yearDepreciation: bigint) => {
    const delta = movement(year, before)
    const operating = yearProfit + yearDepreciation - delta.current_asset + delta.current_liability
    const investing = -delta.noncurrent_asset
    const financing = delta.noncurrent_liability + delta.equity
    return { operating, investing, financing, net: operating + investing + financing, cashDelta: delta.cash }
  }
  const now = cashFlow(current, prior, profit(currentYear), currentYear.depreciation)
  const before = cashFlow(prior, earlier, profit(priorYear), priorYear.depreciation)
  set('cashFlowOperating', now.operating, before.operating)
  set('cashFlowInvesting', now.investing, before.investing)
  set('cashFlowFinancing', now.financing, before.financing)
  set('netCashChange', now.net, before.net)
  set('openingCash', prior.cash, earlier.cash)
  set('closingCash', current.cash, prior.cash)
  return metrics
}

interface PlaceholderScope {
  context: AnnualReportContext
  window: AnnualReportWindow
  metrics: AnnualReportMetrics
  decimals: number
  generatedAt: string
}

/** Replaces `{{token}}` placeholders; unknown tokens are reported, never guessed. */
export function resolvePlaceholders(text: string, scope: PlaceholderScope, unknown: Set<string>): string {
  return text.replace(/\{\{\s*([a-zA-Z][a-zA-Z0-9_.]*)\s*\}\}/g, (match, token: string) => {
    const { context, window, metrics } = scope
    const unit = context.unit
    const company = context.company
    const classification = context.industryClassification
    switch (token) {
      case 'company.name': return company.name || unit.name
      case 'company.address': return company.address
      case 'company.city': return company.city
      case 'company.country': return company.country
      case 'company.phone': return company.phone
      case 'company.email': return company.email
      case 'company.tin': return company.tin
      case 'unit.name': return unit.name
      case 'unit.code': return unit.code
      case 'unit.currencyCode': return unit.currencyCode
      case 'classification.name': return classification.name
      case 'classification.code': return classification.code
      case 'period.label': return `${longDate(window.start)} to ${longDate(window.end)}`
      case 'period.year': return String(window.fiscalYear)
      case 'period.start': return window.start
      case 'period.end': return window.end
      case 'period.startLong': return longDate(window.start)
      case 'period.endLong': return longDate(window.end)
      case 'period.priorEndLong': return longDate(window.priorEnd)
      case 'generated.date': return scope.generatedAt
      default: break
    }
    const metricMatch = /^metrics\.([a-zA-Z]+)(\.prior)?$/.exec(token)
    if (metricMatch) {
      const key = metricMatch[1] as AnnualReportMetricKey
      const value = metrics[key]
      if (value) return formatMetric(metricMatch[2] ? value.prior : value.current, value.kind, scope.decimals)
    }
    unknown.add(token)
    return match
  })
}

function statementLineValue(
  line: AnnualReportStatementLine,
  accounts: Map<string, ClassifiedAccount>,
  source: AnnualReportSource,
  metrics: AnnualReportMetrics,
  which: 'current' | 'prior',
): bigint {
  if (line.source === 'blank' || line.source === 'heading') return ZERO
  if (line.source === 'metric') {
    const key = (line.keys?.[0] || '') as AnnualReportMetricKey
    return metrics[key] ? metrics[key][which] : ZERO
  }
  const snapshot = which === 'current' ? source.current : source.prior
  const totals = categoryTotals(snapshot, accounts)
  if (line.source === 'category') return sum((line.keys ?? []).map((key) => totals[key as AccountCategory] ?? ZERO))
  // Explicit GL accounts: posted net, presented on the statement's natural side.
  const wanted = new Set((line.keys ?? []).map((key) => key.trim().toLowerCase()))
  let total = ZERO
  for (const [accountId, net] of signedBalances(snapshot)) {
    const account = accounts.get(accountId)
    if (!account || !wanted.has(account.number.toLowerCase())) continue
    total += account.type === 1 || account.type === 2 || account.type === 3 ? -net : net
  }
  return total
}

/**
 * Binds a template to the ledger: every section is resolved into the text and
 * amounts a printer needs, with the current and prior fiscal year side by side.
 */
export function buildAnnualReport(input: {
  template: AnnualReportTemplate
  templateName: string
  templateSource: 'host' | 'custom'
  templateVersion: number
  source: AnnualReportSource
  generatedAt?: string
}): AnnualReportDocument {
  const { template, source } = input
  const { context, window } = source
  const decimals = Number.isFinite(context.company.decimals) ? Math.max(0, Math.min(6, context.company.decimals)) : 2
  const accounts = classifyChart(source.current, source.chart)
  for (const account of classifyChart(source.prior, source.chart).values()) if (!accounts.has(account.id)) accounts.set(account.id, account)
  const metrics = buildMetrics(source, accounts)
  const generatedAt = input.generatedAt || new Date().toISOString()
  const scope: PlaceholderScope = { context, window, metrics, decimals, generatedAt }
  const unknown = new Set<string>()
  const resolve = (text: string) => resolvePlaceholders(text, scope, unknown)
  const warnings: string[] = []
  if (!context.company.name) warnings.push('Company profile is not configured; the report prints the business name instead.')
  if (!context.hostTemplate && input.templateSource === 'host') warnings.push('The host has not published a generic template for this classification.')
  const unclassified = [...accounts.values()].filter((account) => !account.category)
  if (unclassified.length)
    warnings.push(`${unclassified.length} account${unclassified.length === 1 ? '' : 's'} have no standard account type and are excluded from the statements.`)

  const sections: ResolvedAnnualReportSection[] = template.sections.map((section) => {
    if (section.type === 'narrative')
      return { key: section.key, kind: 'narrative', title: resolve(section.title), ...(section.subtitle ? { subtitle: resolve(section.subtitle) } : {}), paragraphs: section.body.map(resolve) }
    if (section.type === 'statement') {
      const rows = section.lines.map((line): ResolvedStatementRow => ({
        label: resolve(line.label),
        indent: Math.max(0, Math.min(4, line.indent ?? 0)),
        style: line.style || (line.source === 'heading' ? 'heading' : 'normal'),
        current: statementLineValue(line, accounts, source, metrics, 'current'),
        prior: statementLineValue(line, accounts, source, metrics, 'prior'),
        ...(line.noteRef ? { noteRef: line.noteRef } : {}),
      }))
      return { key: section.key, kind: 'statement', title: resolve(section.title), ...(section.subtitle ? { subtitle: resolve(section.subtitle) } : {}), rows }
    }
    if (section.type === 'cash-flow') {
      const { rows: cashRows, difference } = buildCashFlowRows(source, accounts, section.labels)
      const rows: ResolvedStatementRow[] = cashRows.map((row) => ({ ...row }))
      if (difference !== ZERO) {
        rows.push({ label: 'Difference to the movement in cash and cash equivalents', indent: 1, style: 'normal', current: difference, prior: ZERO })
        warnings.push(`The indirect cash-flow statement does not fully reconcile to the movement in cash and cash equivalents: ${moneyText(difference, decimals)}. Non-cash movements or unclassified accounts explain the difference.`)
      }
      return { key: section.key, kind: 'cash-flow', title: resolve(section.title), ...(section.subtitle ? { subtitle: resolve(section.subtitle) } : {}), rows }
    }
    if (section.type === 'notes')
      return { key: section.key, kind: 'notes', title: resolve(section.title), notes: section.notes.map((note) => ({ number: resolve(note.number), title: resolve(note.title), paragraphs: note.body.map(resolve) })) }
    return {
      key: section.key,
      kind: 'signature',
      title: resolve(section.title),
      paragraphs: section.body.map(resolve),
      lines: (section.lines || []).map((line) => ({ label: resolve(line.label), value: resolve(line.value || '') })),
    }
  })

  if (unknown.size) warnings.push(`Unrecognised placeholders in the template: ${[...unknown].join(', ')}.`)
  for (const metric of ['totalAssets', 'totalEquityAndLiabilities'] as const) {
    const difference = metrics[metric].current - (metric === 'totalAssets' ? metrics.totalEquityAndLiabilities.current : metrics.totalAssets.current)
    if (difference !== ZERO) warnings.push(`Check the statement of financial position: ${metric} differs from the other side by ${moneyText(difference, decimals)}.`)
  }

  const cover = template.cover || {}
  const highlights = (template.performanceHighlights || []).map((highlight) => {
    const value = metrics[highlight.metric]
    const kind = highlight.format === 'ratio' ? 'ratio' : value?.kind || 'money'
    return {
      label: resolve(highlight.label),
      value: value ? formatMetric(value.current, kind, decimals) : '—',
      prior: value ? formatMetric(value.prior, kind, decimals) : '—',
    }
  })
  return {
    templateName: input.templateName,
    templateSource: input.templateSource,
    templateVersion: input.templateVersion,
    classificationCode: context.industryClassification.code,
    classificationName: context.industryClassification.name,
    title: resolve(template.title),
    subtitle: resolve(template.subtitle),
    accentColor: template.accentColor,
    companyName: context.company.name || context.unit.name,
    unitName: context.unit.name,
    currencyCode: context.unit.currencyCode,
    decimals,
    periodLabel: `${longDate(window.start)} to ${longDate(window.end)}`,
    periodStart: window.start,
    periodEnd: window.end,
    generatedAt,
    cover: {
      kicker: resolve(cover.kicker || 'Annual Report {{period.year}}'),
      tagline: resolve(cover.tagline || context.industryClassification.name),
      summary: resolve(cover.summary || ''),
      facts: (cover.facts || []).map((fact) => ({ label: resolve(fact.label), value: resolve(fact.value) })),
    },
    highlights,
    sections,
    metrics,
    warnings,
    generatedFrom: {
      currentThrough: source.current.through,
      priorThrough: source.prior.through,
      earlierThrough: source.earlier.through,
      accountCount: accounts.size,
      classifiedAccounts: [...accounts.values()].filter((account) => account.category).length,
    },
  }
}
