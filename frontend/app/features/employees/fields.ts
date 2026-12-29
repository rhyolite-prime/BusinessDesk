// Editable employee fields shared by the payroll, ledger and HR directory.
// Derived catalog names and the internal HR user link are server-owned and are
// intentionally absent from this public, client-editable contract.
export const employeeOptionLists = {
  titles: ['Mr', 'Mrs', 'Ms', 'Miss', 'Dr', 'Prof', 'Mx', 'Manager', 'Director'],
  genders: ['Female', 'Male', 'Other', 'Non-binary', 'Prefer not to say'],
  maritalStatuses: [
    'Single',
    'Married',
    'Divorced',
    'Widowed',
    'Separated',
    'Cohabiting',
    'Prefer not to say',
  ],
  religions: [
    'Christian',
    'Islam',
    'Traditional',
    'Hindu',
    'None',
    'Other',
    'Prefer not to say',
  ],
  nationalities: [
    'Ghanaian',
    'Nigerian',
    'British',
    'American',
    'Canadian',
    'Indian',
    'Chinese',
    'German',
    'French',
    'Other',
  ],
} as const

export type EmployeeStaticOptionsKey = keyof typeof employeeOptionLists
export type EmployeeDynamicOptionsKey =
  | 'departments'
  | 'categories'
  | 'statuses'
  | 'salaryGrades'
  | 'salaryNotches'
  | 'ranks'
export type EmployeeOptionsKey = EmployeeStaticOptionsKey | EmployeeDynamicOptionsKey
export interface EmployeeOption {
  value: string
  label: string
}

export const employeeFields = [
  {
    key: 'employeeIdentifier',
    label: 'Employee ID',
    group: 'Employment',
    kind: 'text',
    max: 20,
    required: true,
    nullable: false,
  },
  {
    key: 'firstName',
    label: 'First name',
    group: 'Employment',
    kind: 'text',
    max: 100,
    required: true,
    nullable: false,
  },
  {
    key: 'otherName',
    label: 'Other names',
    group: 'Employment',
    kind: 'text',
    max: 100,
    required: false,
    nullable: false,
  },
  {
    key: 'lastName',
    label: 'Last name',
    group: 'Employment',
    kind: 'text',
    max: 100,
    required: true,
    nullable: false,
  },
  {
    key: 'employeePhoto',
    label: 'Employee photo path / URL',
    group: 'Employment',
    kind: 'text',
    max: 350,
    required: false,
    nullable: false,
  },
  {
    key: 'title',
    label: 'Title',
    group: 'Employment',
    kind: 'select',
    max: 50,
    required: false,
    nullable: false,
    optionsKey: 'titles',
  },
  {
    key: 'gender',
    label: 'Gender',
    group: 'Personal',
    kind: 'select',
    max: 10,
    required: false,
    nullable: false,
    optionsKey: 'genders',
  },
  {
    key: 'status',
    label: 'Employee status',
    group: 'Employment',
    kind: 'select',
    max: 0,
    required: false,
    nullable: true,
    optionsKey: 'statuses',
  },
  {
    key: 'cityOrLocation',
    label: 'City / location',
    group: 'Contact',
    kind: 'text',
    max: 100,
    required: false,
    nullable: false,
  },
  {
    key: 'residenceAddress',
    label: 'Residence address',
    group: 'Contact',
    kind: 'text',
    max: 150,
    required: false,
    nullable: false,
  },
  {
    key: 'departmentId',
    label: 'Department',
    group: 'Classifications',
    kind: 'select',
    max: 0,
    required: true,
    nullable: false,
    optionsKey: 'departments',
  },
  {
    key: 'categoryId',
    label: 'Category',
    group: 'Classifications',
    kind: 'select',
    max: 0,
    required: true,
    nullable: false,
    optionsKey: 'categories',
  },
  {
    key: 'dateAppointed',
    label: 'Date appointed',
    group: 'Employment',
    kind: 'date',
    max: 0,
    required: true,
    nullable: false,
  },
  {
    key: 'salaryGradeId',
    label: 'Salary grade',
    group: 'Classifications',
    kind: 'select',
    max: 0,
    required: true,
    nullable: false,
    optionsKey: 'salaryGrades',
  },
  {
    key: 'salaryNotchId',
    label: 'Salary grade / notch',
    group: 'Classifications',
    kind: 'select',
    max: 0,
    required: true,
    nullable: false,
    optionsKey: 'salaryNotches',
  },
  {
    key: 'rankId',
    label: 'Rank',
    group: 'Classifications',
    kind: 'select',
    max: 0,
    required: true,
    nullable: false,
    optionsKey: 'ranks',
  },
  {
    key: 'dateOfBirth',
    label: 'Date of birth',
    group: 'Personal',
    kind: 'date',
    max: 0,
    required: true,
    nullable: false,
  },
  {
    key: 'personalEmail',
    label: 'Personal email',
    group: 'Contact',
    kind: 'text',
    max: 100,
    required: false,
    nullable: false,
  },
  {
    key: 'maritalStatus',
    label: 'Marital status',
    group: 'Personal',
    kind: 'select',
    max: 20,
    required: false,
    nullable: false,
    optionsKey: 'maritalStatuses',
  },
  {
    key: 'religion',
    label: 'Religion',
    group: 'Personal',
    kind: 'select',
    max: 100,
    required: false,
    nullable: false,
    optionsKey: 'religions',
  },
  {
    key: 'nationality',
    label: 'Nationality',
    group: 'Personal',
    kind: 'select',
    max: 100,
    required: false,
    nullable: false,
    optionsKey: 'nationalities',
  },
  {
    key: 'hometown',
    label: 'Hometown',
    group: 'Personal',
    kind: 'text',
    max: 100,
    required: false,
    nullable: false,
  },
  {
    key: 'primaryPhoneNumber',
    label: 'Primary phone number',
    group: 'Contact',
    kind: 'text',
    max: 20,
    required: false,
    nullable: false,
  },
  {
    key: 'secondaryPhoneNumber',
    label: 'Secondary phone number',
    group: 'Contact',
    kind: 'text',
    max: 20,
    required: false,
    nullable: false,
  },
  {
    key: 'companyEmail',
    label: 'Company email',
    group: 'Contact',
    kind: 'text',
    max: 100,
    required: false,
    nullable: false,
  },
  {
    key: 'height',
    label: 'Height (metres)',
    group: 'Health & benefits',
    kind: 'decimal',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'weight',
    label: 'Weight (kg)',
    group: 'Health & benefits',
    kind: 'decimal',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'languages',
    label: 'Languages',
    group: 'Personal',
    kind: 'array',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'interests',
    label: 'Interests',
    group: 'Personal',
    kind: 'array',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'healthIssues',
    label: 'Health issues',
    group: 'Health & benefits',
    kind: 'array',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'leaveDaysEntitled',
    label: 'Leave days entitled',
    group: 'Health & benefits',
    kind: 'int',
    max: 0,
    required: false,
    nullable: false,
  },
  {
    key: 'medicalExpensesLimit',
    label: 'Medical expenses limit',
    group: 'Health & benefits',
    kind: 'decimal',
    max: 0,
    required: false,
    nullable: false,
  },
] as const

export type EmployeeField = (typeof employeeFields)[number]
export type EmployeeKey = EmployeeField['key']
export type EmployeeValue = string | number | string[] | null
export type EmployeeForm = Record<EmployeeKey, EmployeeValue>

export interface EmployeeSummary {
  id: string
  version: number
  employeeIdentifier: string
  firstName: string
  otherName: string
  lastName: string
  departmentName: string
  categoryName: string
  status: string | null
  statusName: string
}

export type EmployeeRecord = EmployeeForm &
  EmployeeSummary & {
    createdAt: string
    createdByUserId?: string | null
    lastModifiedAt: string | null
    lastModifiedByUserId?: string | null
    salaryGradeName: string
    salaryNotchName: string
    rankName: string
  }

export function blankEmployee(): EmployeeForm {
  return Object.fromEntries(
    employeeFields.map((field) => [
      field.key,
      field.kind === 'array'
        ? []
        : field.kind === 'int'
          ? 0
          : field.kind === 'decimal'
            ? '0'
            : field.nullable
              ? null
              : '',
    ]),
  ) as unknown as EmployeeForm
}

export function employeePayload(
  form: EmployeeForm,
  arrays: Record<string, string>,
  version?: number,
) {
  const result: Record<string, unknown> = {}
  for (const field of employeeFields) {
    const value = form[field.key]
    if (field.kind === 'array') {
      result[field.key] = (arrays[field.key] || '')
        .split('\n')
        .map((item) => item.trim())
        .filter(Boolean)
    } else if (field.kind === 'int') {
      result[field.key] =
        value === null || !String(value).trim() ? null : Number(value)
    } else if (field.kind === 'select' && field.nullable && !value) {
      result[field.key] = null
    } else {
      result[field.key] = value
    }
  }
  if (version !== undefined) result.version = version
  return result
}

export const employeeName = (employee: EmployeeSummary) =>
  [employee.firstName, employee.otherName, employee.lastName]
    .filter(Boolean)
    .join(' ')
