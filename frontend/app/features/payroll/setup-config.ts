// Configuration that drives the payroll setup screens. Each entry mirrors the
// columns and behaviour of the legacy PayrollSetups grid (templates/setups-js).

export interface SetupField {
  key: string
  label: string
  type: 'text' | 'number' | 'boolean' | 'select'
  required?: boolean
  min?: number
  max?: number
  step?: string
  placeholder?: string
  options?: Array<{ value: string | number; label: string }>
  optionsKey?: 'employeeCategories' | 'accountDetails' | 'allowanceTypes'
  // Legacy grids tie the percentage/maximum fields to the fixed-amount flag.
  disabledWhenFixed?: boolean
}

export interface SetupColumn {
  key: string
  label: string
  align?: 'left' | 'right' | 'center'
  type?: 'text' | 'number' | 'boolean'
}

export interface SetupChildConfig {
  resource: string
  parentKey: string
  listKey: string
  fields: SetupField[]
  columns: SetupColumn[]
  inherit?: Record<string, string>
}

export interface SetupConfig {
  id: string
  title: string
  description: string
  mode: 'simple' | 'compound' | 'nested' | 'singleton' | 'history'
  resource: string
  listKey?: string
  fields: SetupField[]
  columns: SetupColumn[]
  child?: SetupChildConfig
  history?: boolean
  messages: { created: string; updated: string; deleted: string }
}

const monthOptions = Array.from({ length: 12 }, (_, index) => ({
  value: index + 1,
  label: new Date(2000, index, 1).toLocaleString('en-GB', { month: 'long' }),
}))

const nameField: SetupField = {
  key: 'name',
  label: 'Name',
  type: 'text',
  required: true,
  placeholder: 'Name',
}

const employeeCategoryField = (required = false): SetupField => ({
  key: 'employeeCategoryId',
  label: 'Employee category',
  type: 'select',
  required,
  optionsKey: 'employeeCategories',
})

const accountField = (key: string, label: string): SetupField => ({
  key,
  label,
  type: 'select',
  optionsKey: 'accountDetails',
})

const rateFields = (extra: SetupField[] = []): SetupField[] => [
  employeeCategoryField(),
  { key: 'fixedAmount', label: 'Fixed amount', type: 'boolean' },
  { key: 'amount', label: 'Amount', type: 'number', min: 0, step: '0.01' },
  {
    key: 'percentageBasic',
    label: '% of basic',
    type: 'number',
    min: 0,
    step: '0.01',
    disabledWhenFixed: true,
  },
  {
    key: 'maximumAmount',
    label: 'Maximum amount',
    type: 'number',
    min: 0,
    step: '0.01',
    disabledWhenFixed: true,
  },
  ...extra,
]

const rateColumns: SetupColumn[] = [
  { key: 'employeeCategoryName', label: 'Employee category' },
  { key: 'fixedAmount', label: 'Fixed amount', align: 'center', type: 'boolean' },
  { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
  {
    key: 'percentageBasic',
    label: '% of basic',
    align: 'right',
    type: 'number',
  },
  {
    key: 'maximumAmount',
    label: 'Maximum amount',
    align: 'right',
    type: 'number',
  },
]

export const payrollSetupConfigs: Record<string, SetupConfig> = {
  'setup-employee-categories': {
    id: 'setup-employee-categories',
    title: 'Employee Categories',
    description:
      'Classify employees for payroll rates and reporting. Names must be unique.',
    mode: 'simple',
    resource: 'employee-categories',
    fields: [{ ...nameField, label: 'Employee category' }],
    columns: [{ key: 'name', label: 'Employee category' }],
    messages: {
      created: 'Employee category saved.',
      updated: 'Employee category updated.',
      deleted: 'Employee category deleted.',
    },
  },
  'setup-employee-ranks': {
    id: 'setup-employee-ranks',
    title: 'Employee Ranks',
    description: 'Maintain the rank labels used across employee records.',
    mode: 'simple',
    resource: 'employee-ranks',
    fields: [{ ...nameField, label: 'Employee rank' }],
    columns: [{ key: 'name', label: 'Employee rank' }],
    messages: {
      created: 'Employee rank saved.',
      updated: 'Employee rank updated.',
      deleted: 'Employee rank deleted.',
    },
  },
  'setup-employee-status': {
    id: 'setup-employee-status',
    title: 'Employee Status',
    description:
      'Define employment statuses. Only one status can be the default at a time.',
    mode: 'simple',
    resource: 'employee-statuses',
    fields: [
      { ...nameField, label: 'Employee status' },
      { key: 'isDefault', label: 'Is default?', type: 'boolean' },
    ],
    columns: [
      { key: 'name', label: 'Employee status' },
      { key: 'isDefault', label: 'Default', align: 'center', type: 'boolean' },
    ],
    messages: {
      created: 'Employee status saved.',
      updated: 'Employee status updated.',
      deleted: 'Employee status deleted.',
    },
  },
  'setup-loan-types': {
    id: 'setup-loan-types',
    title: 'Loan Types',
    description: 'Define the loan products offered to employees.',
    mode: 'simple',
    resource: 'loan-types',
    fields: [
      { ...nameField, label: 'Loan type' },
      { key: 'chargeInterest', label: 'Charge interest?', type: 'boolean' },
    ],
    columns: [
      { key: 'name', label: 'Loan type' },
      {
        key: 'chargeInterest',
        label: 'Charge interest',
        align: 'center',
        type: 'boolean',
      },
    ],
    messages: {
      created: 'Loan type saved.',
      updated: 'Loan type updated.',
      deleted: 'Loan type deleted.',
    },
  },
  'setup-gratuity': {
    id: 'setup-gratuity',
    title: 'Gratuity',
    description:
      'Configure the years-of-service bands and factors used to compute gratuity.',
    mode: 'simple',
    resource: 'gratuities',
    fields: [
      { key: 'minYears', label: 'Minimum years', type: 'number', required: true, min: 0, max: 100, step: '0.01' },
      { key: 'maxYears', label: 'Maximum years', type: 'number', required: true, min: 0, max: 100, step: '0.01' },
      { key: 'factor', label: 'Factor', type: 'number', required: true, min: 0, max: 100000, step: '0.01' },
    ],
    columns: [
      { key: 'minYears', label: 'Minimum years', align: 'right', type: 'number' },
      { key: 'maxYears', label: 'Maximum years', align: 'right', type: 'number' },
      { key: 'factor', label: 'Factor', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'Gratuity saved.',
      updated: 'Gratuity updated.',
      deleted: 'Gratuity deleted.',
    },
  },
  'setup-tax-reliefs': {
    id: 'setup-tax-reliefs',
    title: 'Tax Reliefs',
    description: 'Maintain the tax reliefs employees can claim.',
    mode: 'simple',
    resource: 'tax-reliefs',
    fields: [
      { ...nameField, label: 'Tax relief' },
      { key: 'amount', label: 'Amount', type: 'number', required: true, min: 0, step: '0.01' },
    ],
    columns: [
      { key: 'name', label: 'Tax relief' },
      { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
    ],
    messages: {
      created: 'Tax relief saved.',
      updated: 'Tax relief updated.',
      deleted: 'Tax relief deleted.',
    },
  },
  'setup-tax-table': {
    id: 'setup-tax-table',
    title: 'Tax Table',
    description:
      'Maintain the PAYE bands. Save a snapshot to history before replacing the live table.',
    mode: 'simple',
    resource: 'tax-tables',
    fields: [
      { key: 'rate', label: 'Rate (%)', type: 'number', required: true, min: 0, max: 100, step: '0.01' },
      { key: 'upperLimitOfAmount', label: 'Upper limit of amount', type: 'number', required: true, min: 0, step: '0.01' },
    ],
    columns: [
      { key: 'rate', label: 'Rate (%)', align: 'right', type: 'number' },
      {
        key: 'upperLimitOfAmount',
        label: 'Upper limit of amount',
        align: 'right',
        type: 'number',
      },
    ],
    history: true,
    messages: {
      created: 'Tax table saved.',
      updated: 'Tax table updated.',
      deleted: 'Tax table deleted.',
    },
  },
  'setup-allowance-types-rates': {
    id: 'setup-allowance-types-rates',
    title: 'Allowances Types & Rates',
    description:
      'Define allowance types and the per-category rates that apply to each one.',
    mode: 'compound',
    resource: 'allowance-types',
    listKey: 'allowanceTypes',
    fields: [
      { ...nameField, label: 'Allowance type' },
      { key: 'allowanceDays', label: 'Allowance days', type: 'number', min: 0, step: '1' },
      accountField('expenseAccountId', 'Expense GL'),
      { key: 'taxable', label: 'Taxable?', type: 'boolean' },
    ],
    columns: [
      { key: 'name', label: 'Allowance type' },
      { key: 'expenseAccountName', label: 'Expense GL' },
      { key: 'allowanceDays', label: 'Allowance days', align: 'right', type: 'number' },
      { key: 'taxable', label: 'Taxable?', align: 'center', type: 'boolean' },
    ],
    child: {
      resource: 'allowance-rates',
      parentKey: 'allowanceTypeId',
      listKey: 'allowanceRates',
      fields: rateFields([
        { key: 'prorate', label: 'Prorate', type: 'boolean' },
        { key: 'applyBackpay', label: 'Apply backpay', type: 'boolean' },
      ]),
      columns: [
        ...rateColumns,
        { key: 'prorate', label: 'Prorate', align: 'center', type: 'boolean' },
        { key: 'applyBackpay', label: 'Apply backpay', align: 'center', type: 'boolean' },
      ],
    },
    messages: {
      created: 'Allowance type saved.',
      updated: 'Allowance type updated.',
      deleted: 'Allowance type deleted.',
    },
  },
  'setup-deduction-types-rates': {
    id: 'setup-deduction-types-rates',
    title: 'Deduction Types & Rates',
    description: 'Define deduction types and the rates applied per employee category.',
    mode: 'compound',
    resource: 'deduction-types',
    listKey: 'deductionTypes',
    fields: [
      { ...nameField, label: 'Deduction type' },
      accountField('accountId', 'GL account'),
    ],
    columns: [
      { key: 'name', label: 'Deduction type' },
      { key: 'accountName', label: 'GL account' },
    ],
    child: {
      resource: 'deduction-rates',
      parentKey: 'deductionTypeId',
      listKey: 'rates',
      fields: rateFields([
        { key: 'prorate', label: 'Prorate', type: 'boolean' },
      ]),
      columns: [
        ...rateColumns,
        { key: 'prorate', label: 'Prorate', align: 'center', type: 'boolean' },
      ],
    },
    messages: {
      created: 'Deduction type saved.',
      updated: 'Deduction type updated.',
      deleted: 'Deduction type deleted.',
    },
  },
  'setup-overtime-types-rates': {
    id: 'setup-overtime-types-rates',
    title: 'Overtime Types & Rates',
    description: 'Configure overtime types and their calculation rates.',
    mode: 'compound',
    resource: 'overtime-types',
    listKey: 'overtimeTypes',
    fields: [
      { ...nameField, label: 'Overtime type' },
      { key: 'taxable', label: 'Taxable?', type: 'boolean' },
    ],
    columns: [
      { key: 'name', label: 'Overtime type' },
      { key: 'taxable', label: 'Taxable?', align: 'center', type: 'boolean' },
    ],
    child: {
      resource: 'overtime-rates',
      parentKey: 'overtimeTypeId',
      listKey: 'rates',
      fields: [
        employeeCategoryField(),
        { key: 'fixedAmount', label: 'Fixed amount', type: 'boolean' },
        { key: 'amount', label: 'Amount', type: 'number', min: 0, step: '0.01' },
        { key: 'percentageBasic', label: '% of basic', type: 'number', min: 0, max: 100, step: '0.01', disabledWhenFixed: true },
        { key: 'percentageLimitOfBasic', label: '% limit of basic', type: 'number', min: 0, max: 100, step: '0.01' },
        { key: 'maximumAmount', label: 'Maximum amount', type: 'number', min: 0, step: '0.01', disabledWhenFixed: true },
        { key: 'annualHours', label: 'Annual hours', type: 'number', min: 0, step: '0.01' },
        { key: 'isFactor', label: 'Is factor', type: 'boolean' },
        { key: 'factor', label: 'Factor', type: 'number', min: 0, step: '0.01' },
        { key: 'prorate', label: 'Prorate', type: 'boolean' },
      ],
      columns: [
        { key: 'employeeCategoryName', label: 'Employee category' },
        { key: 'fixedAmount', label: 'Fixed amount', align: 'center', type: 'boolean' },
        { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
        { key: 'percentageBasic', label: '% of basic', align: 'right', type: 'number' },
        { key: 'percentageLimitOfBasic', label: '% limit of basic', align: 'right', type: 'number' },
        { key: 'maximumAmount', label: 'Maximum amount', align: 'right', type: 'number' },
        { key: 'annualHours', label: 'Annual hours', align: 'right', type: 'number' },
        { key: 'isFactor', label: 'Is factor', align: 'center', type: 'boolean' },
        { key: 'factor', label: 'Factor', align: 'right', type: 'number' },
        { key: 'prorate', label: 'Prorate', align: 'center', type: 'boolean' },
      ],
    },
    messages: {
      created: 'Overtime type saved.',
      updated: 'Overtime type updated.',
      deleted: 'Overtime type deleted.',
    },
  },
  'setup-bik-types-rates': {
    id: 'setup-bik-types-rates',
    title: 'Benefits in Kind Types & Rates',
    description: 'Define benefits in kind and the rates applied per employee category.',
    mode: 'compound',
    resource: 'bik-types',
    listKey: 'bikTypes',
    fields: [
      { ...nameField, label: 'Benefit in kind type' },
      accountField('expenseAccountId', 'Expense GL'),
      { key: 'taxable', label: 'Taxable?', type: 'boolean' },
    ],
    columns: [
      { key: 'name', label: 'Benefit in kind type' },
      { key: 'expenseAccountName', label: 'Expense GL' },
      { key: 'taxable', label: 'Taxable?', align: 'center', type: 'boolean' },
    ],
    child: {
      resource: 'bik-rates',
      parentKey: 'bikTypeId',
      listKey: 'bikRates',
      fields: [
        employeeCategoryField(),
        {
          key: 'allowanceTypeId',
          label: 'Allowance type',
          type: 'select',
          optionsKey: 'allowanceTypes',
        },
        { key: 'fixedAmount', label: 'Fixed amount', type: 'boolean' },
        { key: 'amount', label: 'Amount', type: 'number', min: 0, step: '0.01' },
        { key: 'percentageBasic', label: '% of basic', type: 'number', min: 0, step: '0.01', disabledWhenFixed: true },
        { key: 'maximumAmount', label: 'Maximum amount', type: 'number', min: 0, step: '0.01', disabledWhenFixed: true },
      ],
      columns: [
        { key: 'employeeCategoryName', label: 'Employee category' },
        { key: 'allowanceTypeName', label: 'Allowance type' },
        { key: 'fixedAmount', label: 'Fixed amount', align: 'center', type: 'boolean' },
        { key: 'amount', label: 'Amount', align: 'right', type: 'number' },
        { key: 'percentageBasic', label: '% of basic', align: 'right', type: 'number' },
        { key: 'maximumAmount', label: 'Maximum amount', align: 'right', type: 'number' },
      ],
    },
    messages: {
      created: 'Benefits in kind type saved.',
      updated: 'Benefits in kind type updated.',
      deleted: 'Benefits in kind type deleted.',
    },
  },
  'setup-salary-grades-notches': {
    id: 'setup-salary-grades-notches',
    title: 'Salary Grade & Notches',
    description: 'Define salary grades and the notches (steps) within each grade.',
    mode: 'nested',
    resource: 'salary-grades',
    fields: [
      { ...nameField, label: 'Salary grade' },
      { key: 'numericalOrder', label: 'Numerical order', type: 'number', min: 0, step: '1' },
    ],
    columns: [
      { key: 'name', label: 'Salary grade' },
      { key: 'numericalOrder', label: 'Numerical order', align: 'right', type: 'number' },
    ],
    child: {
      resource: 'salary-notches',
      parentKey: 'salaryGradeId',
      listKey: 'salaryNotches',
      fields: [
        { key: 'notch', label: 'Notch', type: 'text', required: true, placeholder: 'N1' },
        { key: 'salary', label: 'Salary', type: 'number', min: 0, step: '0.01' },
        { key: 'numericalOrder', label: 'Numerical order', type: 'number', min: 0, step: '1' },
      ],
      columns: [
        { key: 'notch', label: 'Notch' },
        { key: 'salary', label: 'Salary', align: 'right', type: 'number' },
        { key: 'numericalOrder', label: 'Numerical order', align: 'right', type: 'number' },
      ],
    },
    messages: {
      created: 'Salary grade saved.',
      updated: 'Salary grade updated.',
      deleted: 'Salary grade deleted.',
    },
  },
  'setup-pay-calendar': {
    id: 'setup-pay-calendar',
    title: 'Pay Calendar',
    description: 'Define the working days for each month of a payroll year.',
    mode: 'nested',
    resource: 'pay-calendars',
    fields: [
      { key: 'year', label: 'Year', type: 'number', required: true, min: 1900, max: 2999, step: '1' },
    ],
    columns: [{ key: 'year', label: 'Year', align: 'right', type: 'number' }],
    child: {
      resource: 'pay-calendar-details',
      parentKey: 'payCalendarId',
      listKey: 'payCalendarDetails',
      inherit: { year: 'year' },
      fields: [
        { key: 'month', label: 'Month', type: 'select', required: true, options: monthOptions },
        { key: 'days', label: 'Days', type: 'number', min: 0, step: '1' },
      ],
      columns: [
        { key: 'monthName', label: 'Month' },
        { key: 'days', label: 'Days', align: 'right', type: 'number' },
      ],
    },
    messages: {
      created: 'Pay calendar saved.',
      updated: 'Pay calendar updated.',
      deleted: 'Pay calendar deleted.',
    },
  },
  'setup-irs-signature': {
    id: 'setup-irs-signature',
    title: 'IRS Signature',
    description: 'Set the name and title printed on IRS payroll submissions.',
    mode: 'singleton',
    resource: 'irs-signature',
    fields: [
      { key: 'name', label: 'Name', type: 'text', placeholder: 'Name' },
      { key: 'title', label: 'Title', type: 'text', placeholder: 'Title' },
    ],
    columns: [],
    messages: { created: 'IRS Signature created.', updated: 'IRS Signature created.', deleted: '' },
  },
  'setup-initialize-pay-month': {
    id: 'setup-initialize-pay-month',
    title: 'Initialize Pay Month',
    description: 'Set the month and year used for the next payroll run.',
    mode: 'singleton',
    resource: 'pay-month',
    fields: [
      { key: 'month', label: 'Month', type: 'select', required: true, options: monthOptions },
      { key: 'year', label: 'Year', type: 'number', required: true, min: 1900, max: 2999, step: '1' },
    ],
    columns: [],
    messages: { created: 'Pay month Initialized.', updated: 'Pay month Initialized.', deleted: '' },
  },
  'setup-historical-tax-table': {
    id: 'setup-historical-tax-table',
    title: 'Historical Tax Table',
    description:
      'Pick a saved tax table snapshot to inspect, restore it as the live table, or delete it.',
    mode: 'history',
    resource: 'tax-table-history',
    fields: [],
    columns: [
      { key: 'rate', label: 'Rate (%)', align: 'right', type: 'number' },
      {
        key: 'upperLimitOfAmount',
        label: 'Upper limit of amount',
        align: 'right',
        type: 'number',
      },
    ],
    messages: {
      created: '',
      updated: '',
      deleted: 'Tax table history deleted.',
    },
  },
}

export function getPayrollSetupConfig(pageId: string): SetupConfig | undefined {
  return payrollSetupConfigs[pageId]
}
