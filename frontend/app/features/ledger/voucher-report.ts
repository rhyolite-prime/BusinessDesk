import type { LedgerVoucher } from './voucher-data'
import type { EmbeddedReport } from '../reports/report-types'

export interface VoucherReportCell { text: string; span?: number; bold?: boolean; align?: 'left' | 'center' | 'right' }

export interface VoucherCompanyProfile {
  companyName?: string
  companyLogoUrl?: string
  address?: string
  phoneNo?: string
}

export interface VoucherReceiptData {
  receiptNo: string
  date: string
  batchNo: string
  rv: string
  regNo?: string
  receivedFrom: string
  theSumOf: string
  being: string
  chequeNo: string
  amountPaid: string
  currency: string
  admin: string
  printedOn: string
}

export interface VoucherReportRow {
  cells: VoucherReportCell[]
  header?: boolean
  /** Marks the beginning of the proposed journal entry table. */
  journalSection?: boolean
}

export interface VoucherReport extends EmbeddedReport {
  voucherRows: VoucherReportRow[]
  voucherType?: LedgerVoucher['type']
  companyLogoUrl?: string
  companyAddress?: string
  companyPhone?: string
  receiptData?: VoucherReceiptData
}

const amount = (value: string | undefined) => {
  if (!value || !/^\d+(\.\d+)?$/.test(value)) return '—'
  return (new Intl.NumberFormat('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 }).format as unknown as (v: string) => string)(value)
}
const foreignAmount = (value: string | undefined) => {
  if (!value || !/^\d+(\.\d+)?$/.test(value)) return '—'
  return (new Intl.NumberFormat('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 6 }).format as unknown as (v: string) => string)(value)
}
const ones = ['Zero','One','Two','Three','Four','Five','Six','Seven','Eight','Nine','Ten','Eleven','Twelve','Thirteen','Fourteen','Fifteen','Sixteen','Seventeen','Eighteen','Nineteen']
const tens = ['', '', 'Twenty','Thirty','Forty','Fifty','Sixty','Seventy','Eighty','Ninety']
function underThousand(n: number): string {
  const h = Math.floor(n / 100), rest = n % 100
  return [h ? `${ones[h]} Hundred` : '', rest < 20 ? (rest ? ones[rest] : '') : `${tens[Math.floor(rest / 10)]}${rest % 10 ? `-${ones[rest % 10]}` : ''}`].filter(Boolean).join(' ')
}
// Currency records currently expose no minor-unit name. Keep explicit names for
// common currencies and retain an unambiguous fraction for unknown currencies.
const currencyUnits: Record<string, { major: string; minor: string; plural: string }> = {
  GHS: { major: 'Ghana Cedi', minor: 'Pesewa', plural: 'Pesewas' },
  USD: { major: 'US Dollar', minor: 'Cent', plural: 'Cents' },
  EUR: { major: 'Euro', minor: 'Cent', plural: 'Cents' },
  GBP: { major: 'British Pound', minor: 'Penny', plural: 'Pence' },
  NGN: { major: 'Nigerian Naira', minor: 'Kobo', plural: 'Kobo' },
  CAD: { major: 'Canadian Dollar', minor: 'Cent', plural: 'Cents' },
  AUD: { major: 'Australian Dollar', minor: 'Cent', plural: 'Cents' },
  ZAR: { major: 'South African Rand', minor: 'Cent', plural: 'Cents' },
  KES: { major: 'Kenyan Shilling', minor: 'Cent', plural: 'Cents' },
}
function currencyUnit(code: string) {
  const key = code.toUpperCase()
  if (currencyUnits[key]) return currencyUnits[key]
  let major = key
  try {
    const name = new Intl.DisplayNames(['en'], { type: 'currency' }).of(key)
    if (name) major = name.replace(/\b[a-z]/g, letter => letter.toUpperCase())
  } catch { /* An unrecognized currency code remains visible as-is. */ }
  return { major, minor: '', plural: '' }
}
export function voucherAmountInWords(value: string, currency: string): string {
  if (!/^\d+(?:\.\d{1,6})?$/.test(value)) return '—'
  const [whole = '0', fraction = ''] = value.split('.')
  let cents = BigInt(whole) * 100n + BigInt((fraction + '00').slice(0, 2))
  if (fraction.length > 2 && Number(fraction[2]) >= 5) cents++
  let integer = cents / 100n
  const groups = ['', 'Thousand', 'Million', 'Billion', 'Trillion', 'Quadrillion']
  const words: string[] = []
  for (let i = 0; integer && i < groups.length; i++, integer /= 1000n) {
    const part = Number(integer % 1000n)
    if (part) words.unshift(`${underThousand(part)}${groups[i] ? ` ${groups[i]}` : ''}`)
  }
  if (integer) return `${currency} ${amount(value)}`
  const minor = cents % 100n
  const unit = currencyUnit(currency)
  const minorText = unit.minor ? `${minor} ${minor === 1n ? unit.minor : unit.plural}` : `${String(minor).padStart(2, '0')}/100`
  return `${words.join(' ') || 'Zero'} ${unit.major}${minor ? ` and ${minorText}` : ''} Only`
}
const cell = (text: string, span = 1, bold = false, align: VoucherReportCell['align'] = 'left'): VoucherReportCell => ({ text, span, bold, align })
const date = (v?: string) => v || '—'

/** Shared by the saved preview and every report exporter. */
export function formatWithholdingTaxLabel(
  rate: unknown,
  withholdingTaxType: unknown,
): string {
  const actualRate = String(rate ?? '').trim()
  const type = String(withholdingTaxType ?? '').trim()
  return `Withholding Tax${actualRate ? ` (${actualRate}%)` : ''}${type ? ` - ${type}` : ''}`
}
// Kept local so this module stays a dependency-free, immutable report builder.
const LEDGER_UNITS = BigInt(1000000)
const ledgerUnits = (value: string | undefined): bigint | null => {
  const text = (value || '').trim()
  if (!/^\d+(\.\d{1,6})?$/.test(text)) return null
  const [whole = '0', fraction = ''] = text.split('.')
  return BigInt(whole) * LEDGER_UNITS + BigInt(fraction.padEnd(6, '0'))
}
const ledgerUnitsText = (units: bigint) =>
  `${units / LEDGER_UNITS}.${String(units % LEDGER_UNITS).padStart(6, '0')}`
const absoluteLedgerAmount = (value: string | undefined) => {
  const units = ledgerUnits(value) ?? BigInt(0)
  return units < BigInt(0) ? -units : units
}
const isZeroAmount = (value: string | undefined) => absoluteLedgerAmount(value) === BigInt(0)
const amountFromUnits = (units: bigint) => amount(ledgerUnitsText(units))

function formatReceiptDate(value: Date | string | undefined, timeZone = 'UTC'): string {
  if (!value) return '—'
  const d = value instanceof Date ? value : new Date(value)
  if (!Number.isFinite(d.getTime())) return String(value)
  try {
    const parts = new Intl.DateTimeFormat('en-GB', { day: '2-digit', month: 'short', year: 'numeric', timeZone }).formatToParts(d)
    const part = (type: string) => parts.find(p => p.type === type)?.value || ''
    return `${part('day')}-${part('month')}-${part('year')}`
  } catch {
    return String(value)
  }
}

export interface VoucherReportAccount {
  id: string
  accountNumber: string
  name: string
}

/**
 * Saved proposed-journal lines only carry an `accountId`. Resolve each one to a
 * readable `number — name` label, preferring the chart-of-accounts catalog and
 * falling back to the voucher's own saved allocation, retention and bank labels
 * so a preview never shows a raw UUID.
 */
function proposedJournalAccountLabels(
  voucher: LedgerVoucher,
  accounts: VoucherReportAccount[],
): Map<string, string> {
  const catalog = new Map<string, string>()
  for (const account of accounts) {
    const label = [account.accountNumber?.trim(), account.name?.trim()]
      .filter(Boolean)
      .join(' — ')
    if (account.id && label) catalog.set(account.id, label)
  }
  const savedLabels = new Map<string, string>()
  const remember = (id: unknown, label: string | undefined) => {
    if (typeof id !== 'string' || !id || !label?.trim()) return
    if (!savedLabels.has(id)) savedLabels.set(id, label.trim())
  }
  // The saved bank label already contains its own account number and name.
  remember(voucher.bankGlAccountId, voucher.bankGlAccountName)
  for (const line of voucher.lines ?? [])
    remember(
      line.accountId,
      [line.accountNumber, line.accountName].filter(Boolean).join(' — '),
    )
  for (const retention of voucher.retentions ?? [])
    remember(
      retention.accountId,
      [retention.accountNumber, retention.accountName].filter(Boolean).join(' — '),
    )
  // Withholding credit accounts are referenced only by the tax configuration.
  const taxAccounts = Object.values(
    (voucher.taxes ?? {}) as Record<
      string,
      { accountId?: string | null; accountNumber?: string; accountName?: string }
    >,
  )
  for (const tax of taxAccounts)
    remember(
      tax?.accountId,
      [tax?.accountNumber, tax?.accountName].filter(Boolean).join(' — '),
    )
  const labels = new Map<string, string>()
  const ids = new Set<string>([
    ...(voucher.proposedJournal?.lines ?? []).map((line) => line.accountId),
    ...savedLabels.keys(),
  ])
  for (const id of ids) {
    const label = catalog.get(id) || savedLabels.get(id)
    if (label) labels.set(id, label)
  }
  return labels
}

/**
 * An immutable report made from the server's saved voucher and calculation
 * snapshot. `accounts` is the chart of accounts for the voucher's accounting
 * unit; when supplied, proposed-journal accounts are shown by name rather than
 * by their stored UUID.
 */
export function voucherReport(voucher: LedgerVoucher, companyInfo: string | VoucherCompanyProfile = '', accounts: VoucherReportAccount[] = []): VoucherReport {
  if (!voucher.taxSummary || !voucher.id || !Array.isArray(voucher.lines)) throw new Error('The saved voucher did not include its calculation snapshot.')
  const profile: VoucherCompanyProfile = typeof companyInfo === 'string' ? { companyName: companyInfo } : (companyInfo || {})
  const companyName = profile.companyName || ''
  const companyLogoUrl = profile.companyLogoUrl || ''
  const companyAddress = profile.address || ''
  const companyPhone = profile.phoneNo || ''
  const currency = voucher.baseCurrencyCode || voucher.currencyCode
  const receipt = voucher.type === 'customer-receipt'
  const title = receipt ? 'RECEIPT VOUCHER' : 'PAYMENT VOUCHER'
  const summary = voucher.taxSummary
  const rows: VoucherReportRow[] = [
    { cells: [cell('Batch No.', 1, true), cell(voucher.batchNumber || '—', 2), cell(title, 2, true, 'center'), cell('Voucher date', 1, true), cell(date(voucher.entryDate))] },
    { cells: [cell(receipt ? 'Received from' : 'Pay to the order of', 2, true), cell(voucher.payeeName || '—', 5)] },
    { cells: [cell('The sum of', 1, true), cell(voucherAmountInWords(summary.net, currency), 4), cell(`${currency} ${amount(summary.net)}`, 2, true, 'right')] },
    { cells: [cell('In settlement of the following:', 7, true)] },
    { header: true, cells: [cell(receipt ? 'Receipt date' : 'Payment date', 1, true), cell('WH?', 1, true), cell('Invoice / Ref.', 1, true), cell('Description', 1, true), cell(receipt ? 'Credit G/L' : 'Debit G/L', 1, true), cell(receipt ? 'Debit G/L' : 'Credit G/L', 1, true), cell(`Amount · ${currency}`, 1, true, 'right')] },
  ]
  voucher.lines.forEach((line, index) => {
    const account = [line.accountNumber, line.accountName].filter(Boolean).join(' — ') || line.accountId || '—'
    rows.push({ cells: [cell(date(receipt ? voucher.receiptDate : voucher.paymentDate)), cell(receipt ? '—' : line.isWithhold ? 'Yes' : 'No'), cell([line.invoiceNumber, line.referenceNumber].filter(Boolean).join(' / ') || '—'), cell(line.description || voucher.description || '—'), cell(account), cell(voucher.bankGlAccountName || '—'), cell(`${amount(summary.lines[index]?.gross || line.localAmount)}${voucher.multiCurrency ? `\n${voucher.currencyCode} ${foreignAmount(line.foreignAmount)}` : ''}`, 1, false, 'right')] })
  })
  const details = [
    ['Cheque No.', voucher.chequeNumber || '—'], ['Bank account', voucher.bankAccountName || '—'],
    ['Payment mode', voucher.mode || '—'], ['Cost centers', [...new Set(voucher.lines.map(line => line.organizationUnitName).filter(Boolean))].join(', ') || '—'],
  ]
  if (voucher.multiCurrency) details.push(['Foreign currency / rate', `${voucher.currencyCode} / ${voucher.exchangeRate}`])
  const taxLabel = (label: string, key: keyof NonNullable<LedgerVoucher['taxes']>) => voucher.taxes?.[key]?.enabled ? `${label} (${voucher.taxes[key].rate}%)` : label
  const incomeWithholdingLabel = voucher.taxes?.incomeWithholding?.enabled
    ? formatWithholdingTaxLabel(
        voucher.taxes.incomeWithholding.rate,
        voucher.withholdingTaxType,
      )
    : 'Withholding Tax'
  const totals: [string, string][] = [['Total invoice amount', summary.gross], [taxLabel('NHIL', 'nhil'), summary.nhil], [taxLabel('GETFund levy', 'getfund'), summary.getfund], [taxLabel('VAT', 'vat'), summary.vat], [taxLabel('CST', 'cst'), summary.cst], [taxLabel('COVID levy', 'covid'), summary.covid], [incomeWithholdingLabel, summary.incomeWithholding], [taxLabel('VAT withheld', 'vatWithholding'), summary.vatWithholding], ['Retention', summary.retained], [receipt ? 'Net received' : 'Net amount paid', summary.net]]
  totals.forEach(([label, value], index) => {
    const detail = details[index]
    rows.push({ cells: [cell(detail ? `${detail[0]}: ${detail[1]}` : '', 4), cell(label, 2, index === totals.length - 1), cell(amount(value), 1, index === totals.length - 1, 'right')] })
  })
  if (voucher.retentions?.length) {
    rows.push({ cells: [cell('Retention details', 7, true)] })
    for (const retention of voucher.retentions) rows.push({ cells: [cell(retention.description || 'Retention', 3), cell(`${retention.isPercentage ? `${retention.value}%` : 'Fixed'} · ${[retention.accountNumber, retention.accountName].filter(Boolean).join(' — ') || '—'}`, 3), cell(amount(retention.amount), 1, false, 'right')] })
  }
  // The saved proposed journal is the reviewed posting snapshot. Print it with
  // resolved account names, never the stored account UUIDs. Customer receipts
  // keep their dedicated official-receipt layout untouched.
  const journalLines = !receipt && Array.isArray(voucher.proposedJournal?.lines)
    ? voucher.proposedJournal.lines
    : []
  if (journalLines.length) {
    const labels = proposedJournalAccountLabels(voucher, accounts)
    rows.push({ journalSection: true, cells: [cell('Proposed journal entry', 7, true)] })
    rows.push({ header: true, cells: [cell('Account', 2, true), cell('Description', 3, true), cell(`Debit · ${currency}`, 1, true, 'right'), cell(`Credit · ${currency}`, 1, true, 'right')] })
    let debitUnits = BigInt(0), creditUnits = BigInt(0)
    for (const line of journalLines) {
      const label = labels.get(line.accountId) || 'Unavailable account'
      debitUnits += absoluteLedgerAmount(line.debit)
      creditUnits += absoluteLedgerAmount(line.credit)
      rows.push({ cells: [cell(label, 2), cell(line.description || '—', 3), cell(isZeroAmount(line.debit) ? '—' : amount(line.debit), 1, false, 'right'), cell(isZeroAmount(line.credit) ? '—' : amount(line.credit), 1, false, 'right')] })
    }
    rows.push({ cells: [cell('Journal totals', 5, true, 'right'), cell(amountFromUnits(debitUnits), 1, true, 'right'), cell(amountFromUnits(creditUnits), 1, true, 'right')] })
  }

  let receiptData: VoucherReceiptData | undefined
  if (receipt) {
    const d = new Date()
    const months = ['January','February','March','April','May','June','July','August','September','October','November','December']
    const printedOn = `${String(d.getUTCDate()).padStart(2, '0')}-${months[d.getUTCMonth()]}-${d.getUTCFullYear()}`
    const sumWords = voucherAmountInWords(summary.net, currency).replace(/ Only$/i, ' ONLY')
    receiptData = {
      // The saved receipt number can differ from the voucher/batch number.
      receiptNo: voucher.receiptNo || voucher.receiptNumber || voucher.voucherNumber || '—',
      date: formatReceiptDate(voucher.receiptDate || voucher.entryDate),
      batchNo: voucher.batchNumber || '—',
      rv: voucher.lines[0]?.referenceNumber || voucher.voucherNumber || '—',
      regNo: voucher.lines[0]?.invoiceNumber || voucher.lines[0]?.referenceNumber || '',
      receivedFrom: voucher.payeeName || '—',
      theSumOf: sumWords,
      being: voucher.description || voucher.lines[0]?.description || 'Customer Receipt',
      chequeNo: voucher.chequeNumber || (voucher.mode?.toLowerCase() === 'cheque' ? '—' : (voucher.mode?.toUpperCase() || '—')),
      amountPaid: `${currency} ${amount(summary.net)}`,
      currency,
      admin: voucher.preparer || 'Admin',
      printedOn,
    }
  }

  return {
    id: `voucher-${voucher.voucherNumber || voucher.id}`.replace(/[^a-zA-Z0-9_-]/g, '-'),
    title,
    companyName: companyName || 'Company profile not available',
    subtitle: [ `Voucher ${voucher.voucherNumber}`, voucher.status?.toLowerCase() === 'draft' ? '' : voucher.status, `Base currency ${currency}` ].filter(Boolean).join(' · '),
    generatedAt: voucher.updatedAt || voucher.createdAt || '',
    columns: [],
    sections: [{ title: '', rows: voucher.lines.map(line => [line.description]) }],
    landscape: !receipt,
    voucherRows: rows,
    voucherType: voucher.type,
    companyLogoUrl,
    companyAddress,
    companyPhone,
    receiptData,
  }
}
