// Configuration that drives the Employee Records (people) screens. Each entry
// mirrors the columns and behaviour of the legacy PayrollDataEntry grids
// (templates/data-entry/*.js) and the C# models (templates/*.cs). Employee and
// setup-type display names are derived server-side by joins, so columns use
// the derived *Name keys returned by the payroll API.

export type PeopleOptionsKey =
  | 'employees'
  | 'loanTypes'
  | 'allowanceTypes'
  | 'deductionTypes'
  | 'bikTypes'
  | 'overtimeTypes'
  | 'reliefTypes'

export interface PeopleField {
  key: string
  label: string
  type: 'text' | 'number' | 'boolean' | 'select' | 'date'
  required?: boolean
  min?: number
  max?: number
  step?: string
  placeholder?: string
  hint?: string
  options?: Array<{ value: string | number; label: string }>
  optionsKey?: PeopleOptionsKey
  span?: boolean
  // Percentage fields lock while the row is a fixed amount (and vice versa),
  // exactly like the legacy bonus/one-time grids.
  lockedWhenFixed?: boolean
  lockedWhenPercentage?: boolean
  // Computed by the loan form; shown but not directly editable.
  readOnly?: boolean
}

export interface PeopleColumn {
  key: string
  label: string
  align?: 'left' | 'right' | 'center'
  type?: 'text' | 'number' | 'integer' | 'boolean' | 'date' | 'status'
}

export interface PeopleConfig {
  id: string
  title: string
  description: string
  resource: string
  mode: 'employee-grid' | 'period-grid' | 'bulk-period' | 'list' | 'approvals'
  fields: PeopleField[]
  columns: PeopleColumn[]
  // Days-worked style screens can materialise zero rows for every employee.
  initialize?: boolean
  // Bulk-period screens (bonus/one-time): field keys shown in the
  // "apply to all employees" bar, in order.
  bulkFields?: string[]
  messages: { created: string; updated: string; deleted: string }
}

export const peopleMonthOptions = Array.from({ length: 12 }, (_, index) => ({
  value: index + 1,
  label: new Date(2000, index, 1).toLocaleString('en-GB', { month: 'long' }),
}))

const employeeField: PeopleField = {
  key: 'employeeId',
  label: 'Employee',
  type: 'select',
  required: true,
  optionsKey: 'employees',
}

const amountField = (label = 'Amount'): PeopleField => ({
  key: 'amount',
  label,
  type: 'number',
  required: true,
  min: 0,
  step: '0.01',
})

const employeeColumns: PeopleColumn[] = [
  { key: 'employeeIdentifier', label: 'Employee ID' },
  { key: 'employeeName', label: 'Employee name' },
]

const fixedAmountField: PeopleField = {
  key: 'isFixedAmount',
  label: 'Fixed amount',
  type: 'boolean',
}

const percentageField: PeopleField = {
  key: 'percentage',
  label: '% of basic',
  type: 'number',
  min: 0,
  step: '0.01',
  lockedWhenFixed: true,
}

const fixedAmountValueField = (label = 'Amount'): PeopleField => ({
  ...amountField(label),
  required: false,
  lockedWhenPercentage: true,
})

export const payrollPeopleConfigs: Record<string, PeopleConfig> = {
  'people-employee-allowances': {
    id: 'people-employee-allowances',
    title: 'Employee Allowances',
    description:
      'Recurring allowances assigned to an employee. Select an employee to maintain their allowance rows.',
    resource: 'employee-allowances',
    mode: 'employee-grid',
    fields: [
      {
        key: 'allowanceTypeId',
        label: 'Allowance type',
        type: 'select',
        required: true,
        optionsKey: 'allowanceTypes',
      },
      amountField(),
      { key: 'taxable', label: 'Taxable', type: 'boolean' },
      { key: 'isMonthly', label: 'Monthly (not daily)', type: 'boolean' },
      { key: 'ssf', label: 'SSF', type: 'boolean' },
      { key: 'providentFund', label: 'Provident fund', type: 'boolean' },
      {
        key: 'allowanceDays',
        label: 'Allowance days',
        type: 'number',
        min: 0,
        step: '1',
      },
    ],
    columns: [
      { key: 'allowanceTypeName', label: 'Allowance type' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
      { key: 'taxable', label: 'Taxable', align: 'center', type: 'boolean' },
      { key: 'ssf', label: 'SSF', align: 'center', type: 'boolean' },
      {
        key: 'providentFund',
        label: 'Provident fund',
        align: 'center',
        type: 'boolean',
      },
      {
        key: 'isMonthly',
        label: 'Monthly',
        align: 'center',
        type: 'boolean',
      },
      {
        key: 'allowanceDays',
        label: 'Allowance days',
        align: 'right',
        type: 'integer',
      },
    ],
    messages: {
      created: 'Employee allowance saved.',
      updated: 'Employee allowance updated.',
      deleted: 'Employee allowance deleted.',
    },
  },
  'people-employee-deductions': {
    id: 'people-employee-deductions',
    title: 'Employee Deductions',
    description:
      'Recurring deductions assigned to an employee, with the employer share where one applies.',
    resource: 'employee-deductions',
    mode: 'employee-grid',
    fields: [
      {
        key: 'deductionTypeId',
        label: 'Deduction type',
        type: 'select',
        required: true,
        optionsKey: 'deductionTypes',
      },
      amountField(),
      {
        key: 'employerAmount',
        label: 'Employer amount',
        type: 'number',
        min: 0,
        step: '0.01',
      },
    ],
    columns: [
      { key: 'deductionTypeName', label: 'Deduction type' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
      {
        key: 'employerAmount',
        label: 'Employer amount',
        align: 'right',
        type: 'number',
      },
    ],
    messages: {
      created: 'Employee deduction saved.',
      updated: 'Employee deduction updated.',
      deleted: 'Employee deduction deleted.',
    },
  },
  'people-employee-benefits-in-kind': {
    id: 'people-employee-benefits-in-kind',
    title: 'Employee Benefits In Kind',
    description: 'Benefits in kind assigned to an employee for the payroll.',
    resource: 'employee-benefits-in-kind',
    mode: 'employee-grid',
    fields: [
      {
        key: 'benefitInKindTypeId',
        label: 'Benefit in kind type',
        type: 'select',
        required: true,
        optionsKey: 'bikTypes',
      },
      amountField(),
    ],
    columns: [
      { key: 'benefitInKindTypeName', label: 'Benefit in kind type' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'Employee benefit saved.',
      updated: 'Employee benefit updated.',
      deleted: 'Employee benefit deleted.',
    },
  },
  'people-employee-reliefs': {
    id: 'people-employee-reliefs',
    title: 'Employee Reliefs',
    description: 'Tax reliefs claimed by an employee.',
    resource: 'employee-reliefs',
    mode: 'employee-grid',
    fields: [
      {
        key: 'reliefTypeId',
        label: 'Relief type',
        type: 'select',
        required: true,
        optionsKey: 'reliefTypes',
      },
      amountField(),
    ],
    columns: [
      { key: 'reliefTypeName', label: 'Relief type' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'Employee relief saved.',
      updated: 'Employee relief updated.',
      deleted: 'Employee relief deleted.',
    },
  },
  'people-employee-days-worked': {
    id: 'people-employee-days-worked',
    title: 'Employee Days Worked',
    description:
      'Days, hours and minutes worked per employee for a pay period. Initialize a month to create a zero row for every employee, then capture the time.',
    resource: 'employee-days-worked',
    mode: 'period-grid',
    initialize: true,
    fields: [
      { key: 'days', label: 'Days', type: 'number', required: true, min: 0, max: 600, step: '1' },
      { key: 'hours', label: 'Hours', type: 'number', required: true, min: 0, max: 600, step: '0.01' },
      { key: 'minutes', label: 'Minutes', type: 'number', required: true, min: 0, max: 60, step: '0.01' },
    ],
    columns: [
      ...employeeColumns,
      { key: 'days', label: 'Days', align: 'right', type: 'number' },
      { key: 'hours', label: 'Hours', align: 'right', type: 'number' },
      { key: 'minutes', label: 'Minutes', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'Days worked saved.',
      updated: 'Days worked updated.',
      deleted: 'Days worked deleted.',
    },
  },
  'people-employee-overtime': {
    id: 'people-employee-overtime',
    title: 'Employee Overtime',
    description:
      'Overtime timesheets for a pay period: type, hours, minutes and the task performed.',
    resource: 'employee-overtime',
    mode: 'period-grid',
    fields: [
      employeeField,
      {
        key: 'overtimeTypeId',
        label: 'Overtime type',
        type: 'select',
        required: true,
        optionsKey: 'overtimeTypes',
      },
      { key: 'overtimeHours', label: 'Hours', type: 'number', min: 0, step: '0.01' },
      { key: 'overtimeMinutes', label: 'Minutes', type: 'number', min: 0, max: 60, step: '0.01' },
      { key: 'taxable', label: 'Taxable', type: 'boolean' },
      {
        key: 'jobDescription',
        label: 'Task performed',
        type: 'text',
        span: true,
      },
    ],
    columns: [
      ...employeeColumns,
      { key: 'overtimeTypeName', label: 'Overtime type' },
      { key: 'overtimeHours', label: 'Hours', align: 'right', type: 'number' },
      { key: 'overtimeMinutes', label: 'Minutes', align: 'right', type: 'number' },
      { key: 'taxable', label: 'Taxable', align: 'center', type: 'boolean' },
      { key: 'jobDescription', label: 'Task performed' },
    ],
    messages: {
      created: 'Overtime saved.',
      updated: 'Overtime updated.',
      deleted: 'Overtime deleted.',
    },
  },
  'people-bonus-onetime-allowance': {
    id: 'people-bonus-onetime-allowance',
    title: 'Bonus & One-time Allowance',
    description:
      'One-off bonus earnings for a pay period. Use the bar above to apply the same earning to every employee, or add it to individuals below.',
    resource: 'bonus-onetime-allowances',
    mode: 'bulk-period',
    bulkFields: [
      'allowanceTypeId',
      'isFixedAmount',
      'amount',
      'percentage',
      'allowanceDays',
      'isTaxable',
      'isSSF',
      'isPF',
    ],
    fields: [
      employeeField,
      {
        key: 'allowanceTypeId',
        label: 'Earning type',
        type: 'select',
        required: true,
        optionsKey: 'allowanceTypes',
      },
      fixedAmountField,
      fixedAmountValueField(),
      percentageField,
      { key: 'isTaxable', label: 'Taxable', type: 'boolean' },
      { key: 'isSSF', label: 'SSF', type: 'boolean' },
      { key: 'isPF', label: 'PF', type: 'boolean' },
      { key: 'allowanceDays', label: 'Allowance days', type: 'number', min: 0, step: '1' },
    ],
    columns: [
      ...employeeColumns,
      { key: 'allowanceTypeName', label: 'Earning type' },
      { key: 'isFixedAmount', label: 'Fixed amount', align: 'center', type: 'boolean' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
      { key: 'percentage', label: '% of basic', align: 'right', type: 'number' },
      { key: 'isTaxable', label: 'Taxable', align: 'center', type: 'boolean' },
      { key: 'isSSF', label: 'SSF', align: 'center', type: 'boolean' },
      { key: 'isPF', label: 'PF', align: 'center', type: 'boolean' },
      { key: 'allowanceDays', label: 'Allowance days', align: 'right', type: 'integer' },
    ],
    messages: {
      created: 'Bonus allowance saved.',
      updated: 'Bonus allowance updated.',
      deleted: 'Bonus allowance deleted.',
    },
  },
  'people-onetime-deduction': {
    id: 'people-onetime-deduction',
    title: 'One-time Deduction',
    description:
      'One-off deductions for a pay period. Use the bar above to apply the same deduction to every employee, or add it to individuals below.',
    resource: 'onetime-deductions',
    mode: 'bulk-period',
    bulkFields: ['deductionTypeId', 'isFixedAmount', 'amount', 'percentage'],
    fields: [
      employeeField,
      {
        key: 'deductionTypeId',
        label: 'Deduction name',
        type: 'select',
        required: true,
        optionsKey: 'deductionTypes',
      },
      fixedAmountField,
      fixedAmountValueField(),
      percentageField,
    ],
    columns: [
      ...employeeColumns,
      { key: 'deductionTypeName', label: 'Deduction name' },
      { key: 'isFixedAmount', label: 'Fixed amount', align: 'center', type: 'boolean' },
      { key: 'percentage', label: '% of basic', align: 'right', type: 'number' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'One-time deduction saved.',
      updated: 'One-time deduction updated.',
      deleted: 'One-time deduction deleted.',
    },
  },
  'people-employee-loans': {
    id: 'people-employee-loans',
    title: 'Employee Loans',
    description:
      'Staff loans and their terms. New loans start Pending; approving a loan builds its repayment schedule.',
    resource: 'employee-loans',
    mode: 'list',
    fields: [
      employeeField,
      {
        key: 'loanTypeId',
        label: 'Loan type',
        type: 'select',
        required: true,
        optionsKey: 'loanTypes',
      },
      { key: 'loanDate', label: 'Loan date', type: 'date', required: true },
      { key: 'deductionStarts', label: 'Deduction starts', type: 'date', required: true },
      amountField('Loan amount'),
      { key: 'duration', label: 'Duration (months)', type: 'number', required: true, min: 1, step: '1' },
      { key: 'annualInterestRate', label: 'Annual interest rate (%)', type: 'number', min: 0, step: '0.01' },
      {
        key: 'interestType',
        label: 'Interest type',
        type: 'select',
        options: [
          { value: 'No Interest', label: 'No interest' },
          { value: 'Simple Interest', label: 'Simple interest' },
          { value: 'Compound Interest', label: 'Compound interest' },
        ],
      },
      { key: 'interestCharges', label: 'Interest charges', type: 'number', min: 0, step: '0.01', readOnly: true },
      { key: 'monthlyDeduction', label: 'Monthly deduction', type: 'number', min: 0, step: '0.01', readOnly: true },
      { key: 'currentBalance', label: 'Current balance', type: 'number', min: 0, step: '0.01', readOnly: true },
      { key: 'chargeInterest', label: 'Charge interest', type: 'boolean', readOnly: true },
      { key: 'nextDeduction', label: 'Next deduction', type: 'number', min: 0, step: '1' },
    ],
    columns: [
      { key: 'employeeIdentifier', label: 'Employee ID' },
      { key: 'employeeName', label: 'Employee' },
      { key: 'employeeDepartmentName', label: 'Department' },
      { key: 'loanTypeName', label: 'Loan type' },
      { key: 'loanDate', label: 'Loan date', type: 'date' },
      { key: 'deductionStarts', label: "Deduction starts", type: 'date' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
      { key: 'monthlyDeduction', label: 'Monthly deduction', align: 'right', type: 'number' },
      { key: 'currentBalance', label: 'Balance', align: 'right', type: 'number' },
      { key: 'status', label: 'Status', type: 'status' },
    ],
    messages: {
      created: 'Employee loan saved. It is awaiting approval.',
      updated: 'Employee loan updated.',
      deleted: 'Employee loan deleted.',
    },
  },
  'people-employee-loan-approvals': {
    id: 'people-employee-loan-approvals',
    title: 'Employee Loan Approvals',
    description:
      'Pending staff loans awaiting a decision. Select loans, choose Approve or Reject and submit; approving builds the repayment schedule.',
    resource: 'employee-loans',
    mode: 'approvals',
    fields: [],
    columns: [
      { key: 'employeeIdentifier', label: 'Employee ID' },
      { key: 'employeeName', label: 'Employee name' },
      { key: 'loanTypeName', label: 'Loan type' },
      { key: 'loanDate', label: 'Loan date', type: 'date' },
      { key: 'deductionStarts', label: "Deduction starts", type: 'date' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
      { key: 'annualInterestRate', label: 'Rate (%)', align: 'right', type: 'number' },
      { key: 'duration', label: 'Duration (months)', align: 'right', type: 'integer' },
      { key: 'monthlyDeduction', label: 'Monthly deduction', align: 'right', type: 'number' },
      { key: 'status', label: 'Status', type: 'status' },
    ],
    messages: {
      created: 'Loan status updated.',
      updated: 'Loan status updated.',
      deleted: '',
    },
  },
}

export function getPayrollPeopleConfig(pageId: string): PeopleConfig | undefined {
  return payrollPeopleConfigs[pageId]
}
