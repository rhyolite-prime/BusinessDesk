/**
 * Withholding classification is deliberately separate from `taxType`, which is
 * used by withholding-payment vouchers to identify the component being settled.
 *
 * The option values are the exact labels shown by the editor. Keeping the label
 * as the persisted value also makes old and new API responses unambiguous; an
 * unknown value is treated as a user-specified "Other" classification.
 */
export const withholdingTaxTypeOptions = [
  { value: 'Goods (3%)', label: 'Goods (3%)', name: 'Goods', rate: '3' },
  { value: 'Works (5%)', label: 'Works (5%)', name: 'Works', rate: '5' },
  {
    value: 'General services (7.5%)',
    label: 'General services (7.5%)',
    name: 'General services',
    rate: '7.5',
  },
  { value: 'Other (Specify)', label: 'Other (Specify)', name: 'Other', rate: '' },
] as const

export type WithholdingTaxTypeOption = (typeof withholdingTaxTypeOptions)[number]
export const otherWithholdingTaxType = 'Other (Specify)' as const

export function findWithholdingTaxTypeOption(
  value: unknown,
): WithholdingTaxTypeOption | undefined {
  const text = String(value ?? '').trim()
  if (!text) return undefined
  return withholdingTaxTypeOptions.find(
    (option) =>
      option.value === text || option.label === text || option.name === text,
  )
}

/** Canonical value to store for a known option, or the custom text for Other. */
export function normalizeWithholdingTaxType(value: unknown): string {
  const text = String(value ?? '').trim()
  if (!text) return ''
  const option = findWithholdingTaxTypeOption(text)
  if (option && option.value !== otherWithholdingTaxType) return option.value
  return text
}

/** Value for the select control; custom classifications select Other. */
export function withholdingTaxTypeSelection(value: unknown): string {
  const text = String(value ?? '').trim()
  if (!text) return ''
  const option = findWithholdingTaxTypeOption(text)
  return option ? option.value : otherWithholdingTaxType
}

/** Text for the additional input shown when Other (Specify) is selected. */
export function withholdingTaxTypeCustomValue(value: unknown): string {
  const text = String(value ?? '').trim()
  if (!text) return ''
  const option = findWithholdingTaxTypeOption(text)
  if (option && option.value !== otherWithholdingTaxType) return ''
  return text === otherWithholdingTaxType ? '' : text
}

/** Rate suggested by a known classification; Other remains manually specified. */
export function withholdingTaxTypeRate(value: unknown): string {
  const option = findWithholdingTaxTypeOption(value)
  return option && option.value !== otherWithholdingTaxType ? option.rate : ''
}
