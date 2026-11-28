import { parseLedgerAmount } from './money'
import type { LedgerVoucher } from './voucher-data'

/**
 * Statutory withholding components a saved voucher can carry. Each one posts a
 * credit to its own payable GL, so the registers that monitor them are separate.
 */
export type VoucherWithholdingComponent = 'income' | 'vat'

export interface WithholdingDefinition {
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

/** Component behind a register slug, e.g. "vat-withholding" → "vat". */
export function withholdingComponentFromSlug(
  slug: unknown,
): VoucherWithholdingComponent | null {
  const match = (
    Object.entries(withholdingDefinitions) as Array<
      [VoucherWithholdingComponent, WithholdingDefinition]
    >
  ).find(([, definition]) => definition.slug === slug)
  return match ? match[0] : null
}

/** Statutory withholding GL saved with the voucher, when the voucher has one. */
export function voucherWithholdingAccountId(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
): string {
  return voucher.taxes?.[withholdingDefinitions[component].taxKey]?.accountId ?? ''
}

/** Rate saved with the voucher, e.g. "7" for a 7% VAT withholding. */
export function voucherWithholdingRate(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
): string {
  return voucher.taxes?.[withholdingDefinitions[component].taxKey]?.rate ?? ''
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

export interface WithholdingView {
  component: VoucherWithholdingComponent
  paid: boolean
}

/** A reversed or voided voucher never settles anything. */
export function voucherIsCancelled(voucher: LedgerVoucher): boolean {
  return voucher.status === 'Reversed' || voucher.status === 'Voided'
}

/**
 * True when this voucher is the payment of the source voucher's withholding. The
 * payment is an ordinary supplier payment voucher whose single allocation line
 * debits that statutory withholding GL; the bank leg is the credit.
 */
export function isWithholdingPaymentVoucher(
  voucher: LedgerVoucher,
  source: LedgerVoucher,
  component: VoucherWithholdingComponent,
): boolean {
  const accountId = voucherWithholdingAccountId(source, component)
  if (!accountId || voucher.type !== 'supplier-payment') return false
  const debits = voucher.lines.filter((line) => line.accountId === accountId)
  if (debits.length !== 1 || voucher.lines.length !== 1) return false
  const amount = parseLedgerAmount(debits[0]!.localAmount, true) ?? BigInt(0)
  if (amount <= BigInt(0)) return false
  // A reversal or void never settles anything, but a draft still in the workflow
  // does: the payment has been captured and only its approval is outstanding.
  return !voucherIsCancelled(voucher)
}

export function withholdingPaymentVoucher(
  source: LedgerVoucher,
  candidates: readonly LedgerVoucher[],
  component: VoucherWithholdingComponent,
): LedgerVoucher | null {
  const matches = candidates.filter(
    (voucher) =>
      voucher.id !== source.id &&
      isWithholdingPaymentVoucher(voucher, source, component),
  )
  // A settled source keeps its oldest payment as the settled reference.
  return matches[0] ?? null
}

/**
 * A withholding row is settled once a withholding payment voucher has been
 * posted to the General Ledger; drafts and unapproved payments leave it unpaid.
 */
export function withholdingIsPaid(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
  candidates: readonly LedgerVoucher[] = [],
): boolean {
  return withholdingPaymentVoucher(voucher, candidates, component)?.status === 'Posted'
}

export function matchesWithholdingView(
  voucher: LedgerVoucher,
  view: WithholdingView,
  candidates: readonly LedgerVoucher[] = [],
): boolean {
  return (
    !voucherIsCancelled(voucher) &&
    voucherHasWithholding(voucher, view.component) &&
    withholdingIsPaid(voucher, view.component, candidates) === view.paid
  )
}

/** e.g. "Unpaid Withholding" or "Paid VAT Withholding". */
export function withholdingViewTitle(view: WithholdingView): string {
  return `${view.paid ? 'Paid' : 'Unpaid'} ${withholdingDefinitions[view.component].label}`
}

export function withholdingViewDescription(view: WithholdingView): string {
  const component = withholdingDefinitions[view.component].description
  return view.paid
    ? `Vouchers whose ${component} has been remitted with a posted payment voucher.`
    : `Vouchers whose ${component} has been deducted but not yet remitted.`
}

/** Descriptive form for sentences, e.g. "income withholding". */
export function withholdingDescription(
  component: VoucherWithholdingComponent,
): string {
  return withholdingDefinitions[component].description
}

/** Short label of a component, e.g. "Withholding" or "VAT Withholding". */
export function withholdingLabel(component: VoucherWithholdingComponent): string {
  return withholdingDefinitions[component].label
}

/** Page title of the payment voucher raised for a register row. */
export function withholdingPaymentTitle(
  component: VoucherWithholdingComponent,
): string {
  return `Payment Voucher (${withholdingLabel(component)})`
}

/**
 * Whether a row offers the Pay action. It appears only on the unpaid registers,
 * for vouchers that withhold this component, are approved (or already paid to the
 * supplier, since remitting the withholding is a separate step), and have not been
 * settled by a posted withholding payment voucher. Drafts and vouchers awaiting
 * approval cannot raise a payment until their own workflow completes.
 */
export function canPayWithholdingVoucher(
  voucher: LedgerVoucher,
  view: WithholdingView,
  candidates: readonly LedgerVoucher[] = [],
): boolean {
  return (
    !view.paid &&
    (voucher.status === 'Approved' || voucher.status === 'Posted') &&
    voucherHasWithholding(voucher, view.component) &&
    !withholdingIsPaid(voucher, view.component, candidates)
  )
}

/**
 * Route of the payment voucher entry page. The component is the path segment so
 * that it never collides with the /ledger/vouchers/new/[type] editor. Without a
 * source voucher the page offers the approved vouchers whose withholding it can
 * remit. e.g. "/ledger/vouchers/withholding-payment/vat?withholding=<id>".
 */
export function withholdingPaymentRoute(
  component: VoucherWithholdingComponent,
  sourceVoucherId = '',
): string {
  const path = `/ledger/vouchers/withholding-payment/${withholdingDefinitions[component].slug}`
  return sourceVoucherId
    ? `${path}?withholding=${encodeURIComponent(sourceVoucherId)}`
    : path
}

/** Stable file/route suffix, e.g. "unpaid-vat-withholding". */
export function withholdingViewSlug(view: WithholdingView): string {
  return `${view.paid ? 'paid' : 'unpaid'}-${withholdingDefinitions[view.component].slug}`
}
