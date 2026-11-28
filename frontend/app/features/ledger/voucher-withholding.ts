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
  const fromTaxes = voucher.taxes?.[withholdingDefinitions[component].taxKey]?.accountId ?? ''
  if (fromTaxes) return fromTaxes
  const legacy = voucher as LedgerVoucher & {
    withholdingAccountId?: string | null
    vatWithholdingAccountId?: string | null
  }
  return (component === 'vat' ? legacy.vatWithholdingAccountId : legacy.withholdingAccountId) ?? ''
}

function trimNumericRate(value: unknown): string {
  if (value === null || value === undefined) return ''
  const raw = String(value).trim()
  if (!raw) return ''
  if (!/^\d+(?:\.\d+)?$/.test(raw)) return raw
  return raw.includes('.') ? raw.replace(/\.?0+$/, '') : raw
}

/** Rate saved with the voucher, e.g. "7" for a 7% VAT withholding. */
export function voucherWithholdingRate(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
): string {
  const tax = voucher.taxes?.[withholdingDefinitions[component].taxKey]
  const fromTaxes = tax?.rate?.trim() ?? ''
  if (fromTaxes && (tax?.enabled !== false || Number(fromTaxes) > 0)) return trimNumericRate(fromTaxes)
  const legacy = voucher as LedgerVoucher & {
    withholdingRate?: string | number | null
    withholdingVatPercentage?: string | number | null
  }
  const fallback = trimNumericRate(
    component === 'vat' ? legacy.withholdingVatPercentage : legacy.withholdingRate,
  )
  return fallback || trimNumericRate(fromTaxes)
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

/** Canonical amount key so "490.654206" and "490.6542060" compare equal. */
function amountKey(value: string): string {
  const units = parseLedgerAmount(value, true)
  return units === null ? '' : units.toString()
}

function lineKey(accountId: string, amount: string): string {
  return `${accountId}\u0000${amountKey(amount)}`
}

/**
 * Payment links of one voucher list, built once per list so the registers stay
 * linear: the service caps a list at 1000 vouchers, and a per-row scan would make
 * every render quadratic.
 */
interface WithholdingIndex {
  /** Payment voucher id → id of the voucher whose withholding it remits. */
  paymentSources: Map<string, string>
  /** Source voucher id → the payment vouchers that remit its withholding. */
  paymentsOf: Map<string, LedgerVoucher[]>
}

const indexCache = new WeakMap<
  readonly LedgerVoucher[],
  Map<VoucherWithholdingComponent, WithholdingIndex>
>()

/**
 * The voucher whose withholding a payment voucher remits: an ordinary supplier
 * payment with a single positive line on a withholding GL for exactly the amount
 * that voucher withheld, which names it — in the line reference (the payment page
 * default) or, when the user edited the reference, in the line description. Those
 * are editable labels, so a payment naming no loaded voucher is attributed by payee
 * and amount only when that identifies one voucher; an ambiguous payment settles
 * nothing rather than the wrong row.
 */
function buildWithholdingIndex(
  candidates: readonly LedgerVoucher[],
  component: VoucherWithholdingComponent,
): WithholdingIndex {
  const sources = candidates.filter(
    (voucher) =>
      !voucherIsCancelled(voucher) &&
      voucherWithholdingAccountId(voucher, component) !== '' &&
      voucherHasWithholding(voucher, component),
  )
  const buckets = new Map<string, LedgerVoucher[]>()
  for (const source of sources) {
    const key = lineKey(
      voucherWithholdingAccountId(source, component),
      voucherWithholdingAmount(source, component),
    )
    const bucket = buckets.get(key)
    if (bucket) bucket.push(source)
    else buckets.set(key, [source])
  }

  const paymentSources = new Map<string, string>()
  const paymentsOf = new Map<string, LedgerVoucher[]>()
  const sourcesById = new Map<string, LedgerVoucher>()
  for (const source of sources) sourcesById.set(source.id, source)

  for (const voucher of candidates) {
    if (voucher.id === undefined || voucherIsCancelled(voucher)) continue
    if (voucher.type !== 'supplier-payment' || voucher.lines.length !== 1) continue
    // A voucher that withholds the component is a source, never its own remittance.
    if (voucherHasWithholding(voucher, component)) continue
    const line = voucher.lines[0]!
    const amount = parseLedgerAmount(line.localAmount, true)
    if (amount === null || amount <= BigInt(0)) continue

    let source: LedgerVoucher | undefined
    if (voucher.sourceVoucherId) {
      const taxType = (voucher.taxType ?? '').trim()
      const wrongComponent =
        (component === 'income' &&
          (taxType === 'vat' || taxType === 'vat-withholding' || taxType === 'vatWithholding')) ||
        (component === 'vat' &&
          (taxType === 'income' || taxType === 'withholding' || taxType === 'incomeWithholding'))
      if (wrongComponent) continue
      const candidate = sourcesById.get(voucher.sourceVoucherId)
      if (candidate && candidate.id !== voucher.id) {
        const expectedAccount = voucherWithholdingAccountId(candidate, component)
        const expectedAmount = amountKey(voucherWithholdingAmount(candidate, component))
        if (
          expectedAccount === line.accountId &&
          expectedAmount !== '' &&
          expectedAmount === amountKey(line.localAmount)
        ) {
          source = candidate
        }
      }
    }

    if (!source && !voucher.sourceVoucherId) {
      const bucket = buckets.get(lineKey(line.accountId, line.localAmount))
      if (!bucket?.length) continue
      const reference = (line.referenceNumber ?? '').trim()
      source =
        bucket.find((candidate) => candidate.voucherNumber === reference) ??
        bucket.find((candidate) =>
          (line.description ?? '').includes(candidate.voucherNumber),
        ) ??
        (() => {
          // The reference was edited away from the source's number, or left blank.
          const payee = voucher.payeeId || voucher.payeeName || ''
          if (!payee) return undefined
          const samePayee = bucket.filter(
            (candidate) => (candidate.payeeId || candidate.payeeName || '') === payee,
          )
          return samePayee.length === 1 ? samePayee[0] : undefined
        })()
    }
    if (!source || source.id === voucher.id) continue
    paymentSources.set(voucher.id, source.id)
    const payments = paymentsOf.get(source.id)
    if (payments) payments.push(voucher)
    else paymentsOf.set(source.id, [voucher])
  }
  return { paymentSources, paymentsOf }
}

function withholdingIndex(
  candidates: readonly LedgerVoucher[],
  component: VoucherWithholdingComponent,
): WithholdingIndex {
  let byComponent = indexCache.get(candidates)
  if (!byComponent) {
    byComponent = new Map()
    indexCache.set(candidates, byComponent)
  }
  let index = byComponent.get(component)
  if (!index) {
    index = buildWithholdingIndex(candidates, component)
    byComponent.set(component, index)
  }
  return index
}

/**
 * True when the voucher pays the withholding of `source`: it has the payment's
 * shape, and either the reference it carries (the page default) or its description
 * names the source voucher.
 */
export function isWithholdingPaymentVoucher(
  voucher: LedgerVoucher,
  source: LedgerVoucher,
  component: VoucherWithholdingComponent,
): boolean {
  if (voucher.id === undefined) return false
  return withholdingPaymentSourceId(voucher, component, [source, voucher]) === source.id
}

/**
 * The voucher whose withholding this payment remits, or an empty string when it
 * cannot be attributed to a loaded voucher.
 */
export function withholdingPaymentSourceId(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
  candidates: readonly LedgerVoucher[],
): string {
  if (voucher.id === undefined) return ''
  return withholdingIndex(candidates, component).paymentSources.get(voucher.id) ?? ''
}

/** The payment vouchers that remit the source's withholding, oldest first. */
export function withholdingPaymentVouchers(
  source: LedgerVoucher,
  candidates: readonly LedgerVoucher[],
  component: VoucherWithholdingComponent,
): LedgerVoucher[] {
  if (source.id === undefined) return []
  const index = withholdingIndex(
    candidates.some((candidate) => candidate.id === source.id)
      ? candidates
      : [source, ...candidates],
    component,
  )
  return index.paymentsOf.get(source.id) ?? []
}

/**
 * The payment that remitted the source's withholding: a posted one always wins over
 * a payment still in the workflow, so a superseded draft can never hide the
 * remittance that was actually made, and the oldest posted payment is credited.
 */
export function withholdingPaymentVoucher(
  source: LedgerVoucher,
  candidates: readonly LedgerVoucher[],
  component: VoucherWithholdingComponent,
): LedgerVoucher | null {
  const matches = withholdingPaymentVouchers(source, candidates, component)
  return matches.find((voucher) => voucher.status === 'Posted') ?? matches[0] ?? null
}

/**
 * A withholding row is settled once the parent voucher's withholding state is
 * marked paid (updated atomically when its remittance payment voucher posts) or
 * once a linked posted withholding payment voucher is present in the register.
 */
export function withholdingIsPaid(
  voucher: LedgerVoucher,
  component: VoucherWithholdingComponent,
  candidates: readonly LedgerVoucher[] = [],
): boolean {
  if (component === 'income' && voucher.isWithholdingPaid === true)
    return true
  if (component === 'vat' && voucher.isVatWithholdingPaid === true)
    return true
  return withholdingPaymentVouchers(voucher, candidates, component).some(
    (payment) => payment.status === 'Posted',
  )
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
