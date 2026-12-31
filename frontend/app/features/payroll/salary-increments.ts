// Pure salary increment rules shared by the three live salary-increase screens.
// Mirrors the server-side calculation in
// domain_services/payroll/PayrollSalaryIncrements.cc: the recorded increment is
// always the actual change in monthly salary. (The legacy percentage scripts
// recorded newSalary * percentage / 100 instead of previousSalary * percentage
// / 100; that inconsistency is deliberately corrected here and server-side.)

export type SalaryIncreaseMode = 'across-board' | 'by-category' | 'by-grade-notch'

export interface IncrementSpec {
  isFixedAmount: boolean
  amount: number
  percentage: number
}

export interface IncrementPreview {
  previousSalary: number
  incrementAmount: number
  monthlySalary: number
}

export const round2 = (value: number): number =>
  Math.round((value + Number.EPSILON) * 100) / 100

export function salaryIncreaseModeForPage(pageId: string): SalaryIncreaseMode {
  if (pageId === 'salary-increase-increase-by-category') return 'by-category'
  if (pageId === 'salary-increase-increase-by-grade-notch')
    return 'by-grade-notch'
  return 'across-board'
}

export function incrementLabel(mode: SalaryIncreaseMode): string {
  if (mode === 'by-category') return 'Increase By Category'
  if (mode === 'by-grade-notch') return 'Increase By Grade & Notch'
  return 'Increase Across Board'
}

export function previewSalaryIncrement(
  currentSalary: number,
  spec: IncrementSpec,
): IncrementPreview {
  const previousSalary = round2(Number(currentSalary) || 0)
  const incrementAmount = spec.isFixedAmount
    ? round2(spec.amount)
    : round2(previousSalary * spec.percentage / 100)
  return {
    previousSalary,
    incrementAmount,
    monthlySalary: round2(previousSalary + incrementAmount),
  }
}
