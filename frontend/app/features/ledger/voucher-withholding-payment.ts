import { formatLedgerAmount, parseLedgerAmount } from './money'
import type {
  CreateLedgerVoucherInput,
  LedgerVoucher,
  LedgerVoucherLineInput,
} from './voucher-data'
import { defaultVoucherTaxes, taxKeys, type VoucherTaxes } from './voucher-tax'
import {
  voucherWithholdingAccountId,
  withholdingLabel,
  type VoucherWithholdingComponent,
} from './voucher-withholding'

/**
 * Header/prefill of a withholding payment voucher. The payment clears the
 * statutory withholding that the source voucher credited to its withholding GL,
 * so it is a regular supplier payment voucher whose single allocation line
 * debits that GL. The bank GL chosen in the header is the credit leg.
 */
export interface WithholdingPaymentSource {
  component: VoucherWithholdingComponent
  /** Source voucher whose withholding is being remitted. */
  voucher: LedgerVoucher
  /** Statutory withholding GL credited by the source voucher. */
  accountId: string
  /** Withheld amount in base currency, fixed by the source voucher. */
  amount: string
  /** Rate applied by the source voucher, e.g. "7". */
  rate: string
}

export function withholdingPaymentSource(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
  amount: string,
): WithholdingPaymentSource {
  return {
    component,
    voucher,
    accountId: voucherWithholdingAccountId(voucher, component),
    amount,
    rate: voucher.taxes?.[component === 'income' ? 'incomeWithholding' : 'vatWithholding']?.rate ?? '',
  }
}

export function withholdingPaymentReference(source: WithholdingPaymentSource) {
  return source.voucher.voucherNumber
}

/**
 * The fields of the single withholding line the user may edit: the invoice and
 * reference numbers, both pure voucher labels, and the payee named in its
 * description when a different supplier is selected.
 */
export interface WithholdingPaymentLineFields {
  invoiceNumber?: string
  referenceNumber?: string
  payeeName?: string
}

/** Editable line values, prefilled from the source voucher. */
export function withholdingPaymentLineDefaults(
  source: WithholdingPaymentSource,
): Required<Pick<WithholdingPaymentLineFields, 'invoiceNumber' | 'referenceNumber'>> {
  return {
    invoiceNumber: '0',
    referenceNumber: withholdingPaymentReference(source),
  }
}

function lineText(value: string | undefined, maximum: number) {
  return (value ?? '').trim().slice(0, maximum)
}

/**
 * The single allocation line describing the withholding being remitted. Its GL,
 * amount and organization are fixed by the source voucher; the invoice and
 * reference numbers stay editable, and the description mirrors the legacy
 * voucher: "7% VAT Withholding · SPV-…".
 */
export function withholdingPaymentLine(
  source: WithholdingPaymentSource,
  fields: WithholdingPaymentLineFields = {},
): LedgerVoucherLineInput & { key: string } {
  const rate = source.rate.trim()
  const label = withholdingLabel(source.component)
  const payee = (fields.payeeName ?? source.voucher.payeeName ?? '').trim()
  return {
    key: `withholding-payment-${source.voucher.id}`,
    invoiceNumber: lineText(
      fields.invoiceNumber ?? withholdingPaymentLineDefaults(source).invoiceNumber,
      80,
    ),
    referenceNumber: lineText(
      fields.referenceNumber ?? withholdingPaymentReference(source),
      40,
    ),
    accountId: source.accountId,
    description: `${rate ? `${rate}% ` : ''}${label} · ${payee || 'Vendor'}`.slice(0, 300),
    organizationUnitId: source.voucher.lines[0]?.organizationUnitId ?? '',
    localAmount: amountText(source.amount),
    foreignAmount: '0',
    isWithhold: false,
  }
}

function amountText(value: string) {
  const units = parseLedgerAmount(value, true)
  return units === null ? '0' : formatLedgerAmount(units)
}

/**
 * Withholding payments never carry other statutory components: the payroll-type
 * taxes were applied on the source voucher and are not recalculated here.
 */
export function withholdingPaymentTaxes(): VoucherTaxes {
  const taxes = defaultVoucherTaxes()
  for (const key of taxKeys) {
    taxes[key] = { ...taxes[key], enabled: false, rate: '0' }
  }
  return taxes
}

export interface WithholdingPaymentHeader {
  /** Supplier / payee; defaults to the source voucher's payee. */
  payeeId?: string
  /** Editable invoice number of the withholding line. */
  invoiceNumber?: string
  /** Editable reference number of the withholding line. */
  referenceNumber?: string
  bankGlAccountId: string
  bankGlAccountName: string
  bankAccountId: string
  bankAccountName: string
  mode: CreateLedgerVoucherInput['mode']
  chequeNumber: string
  entryDate: string
  paymentDate: string
}

/** Complete create payload for the payment voucher entry page. */
export function withholdingPaymentInput(
  source: WithholdingPaymentSource,
  header: WithholdingPaymentHeader,
  context: {
    requestId: string
    periodId: string
    accountingUnitId: string
    currencyCode: string
    description: string
    /** Name of the selected payee, used in the line description. */
    payeeName?: string
  },
): CreateLedgerVoucherInput {
  return {
    requestId: context.requestId,
    periodId: context.periodId,
    sourceVoucherId: source.voucher.id,
    taxType: source.component === 'income' ? 'withholding' : 'vat-withholding',
    taxes: withholdingPaymentTaxes(),
    accountingUnitId: context.accountingUnitId,
    type: 'supplier-payment',
    payeeId: header.payeeId || source.voucher.payeeId,
    entryDate: header.entryDate,
    paymentDate: header.paymentDate,
    bankAccountId: header.bankAccountId,
    bankAccountName: header.bankAccountName,
    bankGlAccountId: header.bankGlAccountId,
    bankGlAccountName: header.bankGlAccountName,
    mode: header.mode,
    currencyCode: context.currencyCode,
    exchangeRate: '1.0000000000',
    multiCurrency: false,
    chequeNumber: header.chequeNumber.trim(),
    description: context.description.trim(),
    lines: [
      withholdingPaymentLine(source, {
        invoiceNumber: header.invoiceNumber,
        referenceNumber: header.referenceNumber,
        payeeName: context.payeeName,
      }),
    ],
    retentions: [],
  }
}

/**
 * Proposed journal of the payment voucher, as the voucher service will build it:
 * the withholding GL is debited and the selected bank GL credited for the
 * withheld amount. Returns null while the amount or the bank GL is unknown.
 */
export function withholdingPaymentJournal(
  source: WithholdingPaymentSource,
  bankGlAccountName: string,
  description = withholdingPaymentLine(source).description,
): Array<{ accountId: string; account: string; description: string; debit: string; credit: string }> | null {
  const units = parseLedgerAmount(source.amount, true)
  if (units === null || units <= BigInt(0) || !bankGlAccountName) return null
  const amount = formatLedgerAmount(units)
  const saved = source.voucher.taxes?.[
    source.component === 'income' ? 'incomeWithholding' : 'vatWithholding'
  ] as { accountNumber?: string; accountName?: string } | undefined
  const label = [saved?.accountNumber, saved?.accountName].filter(Boolean).join(' — ')
  return [
    {
      accountId: source.accountId,
      account: label || source.accountId,
      description,
      debit: amount,
      credit: '0.000000',
    },
    {
      accountId: '',
      account: bankGlAccountName,
      description: 'Net payment from bank / cash',
      debit: '0.000000',
      credit: amount,
    },
  ]
}
