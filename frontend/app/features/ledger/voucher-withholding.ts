import { parseLedgerAmount } from './money'
import type { LedgerVoucher } from './voucher-data'

/**
 * Statutory withholding components a saved voucher can carry. Each one posts a
 * credit to its own payable GL, so the registers that monitor them are separate.
 */
export type VoucherWithholdingComponent = 'income' | 'vat'

interface WithholdingDefinition {
  taxKey: 'incomeWithholding' | 'vatWithholding'
  /** Short label used in page titles and menu items. */
  label: string
  /** Descriptive label used in sentences. */
  description: string
  slug: string
  /** Legacy snapshot totals stored by earlier releases of the voucher service. */
  legacyTotal: 'totalWithheld' | 'totalVatWithheld'
}

const withholdingDefinitions: Record<
  VoucherWithholdingComponent,
  WithholdingDefinition
> = {
  income: {
    taxKey: 'incomeWithholding',
    label: 'Withholding',
    description: 'income withholding',
    slug: 'withholding',
    legacyTotal: 'totalWithheld',
  },
  vat: {
    taxKey: 'vatWithholding',
    label: 'VAT Withholding',
    description: 'VAT withholding',
    slug: 'vat-withholding',
    legacyTotal: 'totalVatWithheld',
  },
}

type LegacyTaxTotals = Partial<Record<WithholdingDefinition['legacyTotal'], string>>

/**
 * Withholding amount saved with the voucher, in base currency. The calculation
 * snapshot is authoritative; older records without one fall back to the
 * denormalised totals written by the voucher service.
 */
export function voucherWithholdingAmount(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
): string {
  const definition = withholdingDefinitions[component]
  return (
    voucher.taxSummary?.[definition.taxKey] ??
    (voucher as LedgerVoucher & LegacyTaxTotals)[definition.legacyTotal] ??
    '0.000000'
  )
}

/**
 * True when the voucher actually withholds this component. A saved snapshot is
 * authoritative, so a zero-deducted voucher is not reported as withholding even
 * if its form flags were once enabled; the enabled flags only cover records
 * whose calculation summary is unavailable.
 */
export function voucherHasWithholding(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
): boolean {
  const amount =
    parseLedgerAmount(voucherWithholdingAmount(voucher, component), true) ??
    BigInt(0)
  if (amount > BigInt(0)) return true
  if (voucher.taxSummary) return false
  return voucher.taxes?.[withholdingDefinitions[component].taxKey]?.enabled === true
}

/**
 * A voucher counts as paid once its payment has been posted to the General
 * Ledger; drafts, vouchers awaiting approval and approved-but-unposted vouchers
 * are unpaid. Withholding remittance itself is not tracked separately.
 */
export function voucherIsPaid(voucher: LedgerVoucher): boolean {
  return voucher.status === 'Posted'
}

export interface WithholdingView {
  component: VoucherWithholdingComponent
  paid: boolean
}

export function matchesWithholdingView(
  voucher: LedgerVoucher,
  view: WithholdingView,
): boolean {
  return (
    voucherIsPaid(voucher) === view.paid &&
    voucherHasWithholding(voucher, view.component)
  )
}

/** e.g. "Unpaid Withholding" or "Paid VAT Withholding". */
export function withholdingViewTitle(view: WithholdingView): string {
  return `${view.paid ? 'Paid' : 'Unpaid'} ${withholdingDefinitions[view.component].label}`
}

export function withholdingViewDescription(view: WithholdingView): string {
  const component = withholdingDefinitions[view.component].description
  return view.paid
    ? `Vouchers that carry a ${component} component and have been paid and posted to the General Ledger.`
    : `Vouchers that carry a ${component} component and have not yet been paid.`
}

/**
 * Whether a row offers the Pay action. It appears only on the unpaid registers,
 * for vouchers that actually withhold this component and are approved: paying
 * completes the payment by posting it to the General Ledger, which is what moves
 * the voucher to the paid register. Drafts and vouchers awaiting approval have
 * no payment to complete yet and must finish their workflow first, and a posted
 * voucher is already paid.
 */
export function canPayWithholdingVoucher(
  voucher: LedgerVoucher,
  view: WithholdingView,
): boolean {
  return (
    !view.paid &&
    voucher.status === 'Approved' &&
    voucherHasWithholding(voucher, view.component)
  )
}

/** Stable file/route suffix, e.g. "unpaid-vat-withholding". */
export function withholdingViewSlug(view: WithholdingView): string {
  return `${view.paid ? 'paid' : 'unpaid'}-${withholdingDefinitions[view.component].slug}`
}
