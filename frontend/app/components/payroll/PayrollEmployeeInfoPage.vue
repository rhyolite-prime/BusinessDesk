<script setup lang="ts">
import { Save } from '@lucide/vue'

// Per-employee singleton record screens: Employee Salary Info and Employee
// SSNIT. Both legacy pages pick one employee, load that employee's single
// record (if any) and save it back — modelled here as one form per employee
// with create-or-update semantics.

const props = defineProps<{ variant: 'salary-info' | 'ssnit' }>()
const isSalaryInfo = computed(() => props.variant === 'salary-info')
const title = computed(() =>
  isSalaryInfo.value ? 'Employee Salary Info' : 'Employee SSNIT',
)
const description = computed(() =>
  isSalaryInfo.value
    ? 'Payroll identity for an employee: salary type, pay type, bank account and currency.'
    : 'Social security, provident fund and superannuation contributions for an employee.',
)
const resource = computed(() =>
  isSalaryInfo.value ? 'employee-salary-info' : 'employee-ssnit',
)

type Row = Record<string, any>

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()

function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string }; message?: string })?.data
    ?.statusMessage ||
  (e as { message?: string })?.message ||
  'Request failed. Please retry.'

const loading = ref(false)
const busy = ref(false)
const error = ref('')
const notice = ref('')
const employeeId = ref('')
const employees = ref<Array<{ id: string; name: string }>>([])
const existing = ref<Row | null>(null)
const derivedSummary = ref('')

const banks = ref<Array<{ id: string; name: string }>>([])
const branches = ref<Array<{ id: string; name: string }>>([])
const currencies = ref<Array<{ id: string; code: string; name: string }>>([])

const salaryForm = reactive<Row>({
  salaryType: 'Salaried',
  payType: 'Cheque',
  bankId: '',
  bankBranchId: '',
  accountNumber: '',
  previousSalary: null,
  monthlySalary: null,
  currentHourlyRate: null,
  dailyHours: 8,
  vacationDaysPaid: null,
  currencyId: '',
  paysGraduatedTax: true,
  paysWithHoldingTax: false,
  withHoldingTaxRate: null,
})

const ssnitForm = reactive<Row>({
  socialSecurityNo: '',
  paySocialSecurityFund: false,
  socialSecurityFundEmployerContribution: null,
  socialSecurityFundEmployeeContribution: null,
  payProvidentFund: false,
  providentFundEmployeeContribution: null,
  providentFundEmployerContribution: null,
  paySecondProvidentFund: false,
  secondProvidentFundEmployeeContribution: null,
  secondProvidentFundEmployerContribution: null,
  paySuperAnnuation: false,
  superAnnuationEmployeeContribution: null,
  superAnnuationEmployerContribution: null,
})

const form = computed(() => (isSalaryInfo.value ? salaryForm : ssnitForm))

function resetForm() {
  Object.assign(salaryForm, {
    salaryType: 'Salaried',
    payType: 'Cheque',
    bankId: '',
    bankBranchId: '',
    accountNumber: '',
    previousSalary: null,
    monthlySalary: null,
    currentHourlyRate: null,
    dailyHours: 8,
    vacationDaysPaid: null,
    currencyId:
      currencies.value.find((c) => c.code === 'GHS')?.id ||
      currencies.value[0]?.id ||
      '',
    paysGraduatedTax: true,
    paysWithHoldingTax: false,
    withHoldingTaxRate: null,
  })
  Object.assign(ssnitForm, {
    socialSecurityNo: '',
    paySocialSecurityFund: false,
    socialSecurityFundEmployerContribution: null,
    socialSecurityFundEmployeeContribution: null,
    payProvidentFund: false,
    providentFundEmployeeContribution: null,
    providentFundEmployerContribution: null,
    paySecondProvidentFund: false,
    secondProvidentFundEmployeeContribution: null,
    secondProvidentFundEmployerContribution: null,
    paySuperAnnuation: false,
    superAnnuationEmployeeContribution: null,
    superAnnuationEmployerContribution: null,
  })
}

async function loadEmployees(unit: string) {
  const all: Array<{ id: string; name: string }> = []
  let page = 1
  for (;;) {
    const data = (await request('/api/shared/employees/options', {
      query: { pageNo: page, pageSize: 100, query: '', accountingUnitId: unit },
    })) as { data?: Row[]; totalCount?: number }
    const batch = data?.data || []
    for (const row of batch)
      all.push({
        id: String(row.id),
        name: `${row.name || ''} · ${row.employeeIdentifier || ''}`.trim(),
      })
    if (!batch.length || all.length >= Number(data?.totalCount || all.length) || page >= 50)
      break
    page++
  }
  return all
}

async function loadCatalogues(unit: string) {
  if (!isSalaryInfo.value) return
  const [bankData, currencyData] = await Promise.all([
    request('/api/shared/banks', {
      query: { pageNo: 1, pageSize: 200, query: '', accountingUnitId: unit },
    }) as Promise<Row>,
    request('/api/shared/currencies', {
      query: { pageNo: 1, pageSize: 200 },
    }) as Promise<Row>,
  ])
  banks.value = ((bankData?.data as Row[]) || []).map((r) => ({
    id: String(r.id),
    name: String(r.name || ''),
  }))
  currencies.value = ((currencyData?.data as Row[]) || []).map((r) => ({
    id: String(r.id),
    code: String(r.code || ''),
    name: String(r.name || ''),
  }))
}

async function loadBranches(bankId: string) {
  branches.value = []
  if (!bankId) return
  try {
    const data = (await request(`/api/shared/banks/${bankId}/branches`, {
      query: { pageNo: 1, pageSize: 200, query: '', accountingUnitId: businessId.value },
    })) as Row
    branches.value = ((data?.data as Row[]) || []).map((r) => ({
      id: String(r.id),
      name: String(r.name || ''),
    }))
  } catch {
    branches.value = []
  }
}

function onBankChange(value: unknown) {
  salaryForm.bankId = value as string
  salaryForm.bankBranchId = ''
  void loadBranches(String(value || ''))
}

async function loadRecord() {
  existing.value = null
  derivedSummary.value = ''
  resetForm()
  branches.value = []
  if (!employeeId.value) return
  loading.value = true
  error.value = ''
  const unit = businessId.value
  try {
    const data = (await scopedRequest(
      `/api/payroll/${resource.value}?employeeId=${encodeURIComponent(employeeId.value)}`,
    )) as Row
    if (unit !== businessId.value) return
    const row = (data?.data as Row[])?.[0] || null
    existing.value = row
    if (!row) return
    if (isSalaryInfo.value) {
      Object.assign(salaryForm, {
        salaryType: row.salaryType || 'Salaried',
        payType: row.payType || 'Cheque',
        bankId: row.bankId || '',
        bankBranchId: row.bankBranchId || '',
        accountNumber: row.accountNumber || '',
        previousSalary: row.previousSalary ?? null,
        monthlySalary: row.monthlySalary ?? null,
        currentHourlyRate: row.currentHourlyRate ?? null,
        dailyHours: row.dailyHours ?? 8,
        vacationDaysPaid: row.vacationDaysPaid ?? null,
        currencyId: row.currencyId || '',
        paysGraduatedTax: Boolean(row.paysGraduatedTax),
        paysWithHoldingTax: Boolean(row.paysWithHoldingTax),
        withHoldingTaxRate: row.withHoldingTaxRate ?? null,
      })
      void loadBranches(String(row.bankId || ''))
      const bits = [
        row.employeeCategoryName || '',
        [row.salaryGradeName, row.salaryNotchName].filter(Boolean).join(' / '),
      ].filter(Boolean)
      derivedSummary.value = bits.join(' · ')
    } else {
      Object.assign(ssnitForm, row)
    }
  } catch (e) {
    if (unit === businessId.value) error.value = message(e)
  } finally {
    if (unit === businessId.value) loading.value = false
  }
}

const numberOrZero = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n) ? n : 0
}
const uuidOrNull = (value: unknown) => {
  const text = String(value ?? '').trim()
  return text ? text : null
}

async function save() {
  if (busy.value) return
  error.value = ''
  if (!employeeId.value) {
    error.value = 'Select an employee first.'
    return
  }
  busy.value = true
  try {
    let body: Row
    if (isSalaryInfo.value) {
      if (!Number(salaryForm.monthlySalary))
        throw new Error('Monthly salary is required.')
      if (!String(salaryForm.accountNumber || '').trim())
        throw new Error('Account number is required.')
      if (!salaryForm.currencyId)
        throw new Error('Pay currency is required.')
      // Category/grade/notch classification follows the employee biodata,
      // as in the legacy form (they are not edited here).
      let categoryId: unknown = null
      let gradeId: unknown = null
      let notchId: unknown = null
      try {
        const employee = (await request(`/api/shared/employees/${employeeId.value}`, {
          query: { accountingUnitId: businessId.value },
        })) as Row
        categoryId = employee.categoryId ?? null
        gradeId = employee.salaryGradeId ?? null
        notchId = employee.salaryNotchId ?? null
      } catch {
        // Keep any existing classification if the lookup is unavailable.
        categoryId = existing.value?.employeeCategoryId ?? null
        gradeId = existing.value?.employeeSalaryGradeId ?? null
        notchId = existing.value?.employeeSalaryNotchId ?? null
      }
      body = {
        employeeId: employeeId.value,
        employeeCategoryId: uuidOrNull(categoryId),
        employeeSalaryGradeId: uuidOrNull(gradeId),
        employeeSalaryNotchId: uuidOrNull(notchId),
        salaryType: salaryForm.salaryType,
        payType: salaryForm.payType,
        bankId: uuidOrNull(salaryForm.bankId),
        bankBranchId: uuidOrNull(salaryForm.bankBranchId),
        currencyId: uuidOrNull(salaryForm.currencyId),
        accountNumber: String(salaryForm.accountNumber || '').trim(),
        previousSalary: numberOrZero(salaryForm.previousSalary),
        monthlySalary: Number(salaryForm.monthlySalary),
        currentHourlyRate: numberOrZero(salaryForm.currentHourlyRate),
        dailyHours: numberOrZero(salaryForm.dailyHours),
        vacationDaysPaid: numberOrZero(salaryForm.vacationDaysPaid),
        paysGraduatedTax: Boolean(salaryForm.paysGraduatedTax),
        paysWithHoldingTax: Boolean(salaryForm.paysWithHoldingTax),
        withHoldingTaxRate: numberOrZero(salaryForm.withHoldingTaxRate),
      }
    } else {
      if (!String(ssnitForm.socialSecurityNo || '').trim())
        throw new Error('Social security number is required.')
      body = {
        employeeId: employeeId.value,
        socialSecurityNo: String(ssnitForm.socialSecurityNo || '').trim(),
        socialSecurityFundEmployerContribution: numberOrZero(
          ssnitForm.socialSecurityFundEmployerContribution,
        ),
        socialSecurityFundEmployeeContribution: numberOrZero(
          ssnitForm.socialSecurityFundEmployeeContribution,
        ),
        superAnnuationEmployerContribution: numberOrZero(
          ssnitForm.superAnnuationEmployerContribution,
        ),
        superAnnuationEmployeeContribution: numberOrZero(
          ssnitForm.superAnnuationEmployeeContribution,
        ),
        providentFundEmployeeContribution: numberOrZero(
          ssnitForm.providentFundEmployeeContribution,
        ),
        providentFundEmployerContribution: numberOrZero(
          ssnitForm.providentFundEmployerContribution,
        ),
        secondProvidentFundEmployeeContribution: numberOrZero(
          ssnitForm.secondProvidentFundEmployeeContribution,
        ),
        secondProvidentFundEmployerContribution: numberOrZero(
          ssnitForm.secondProvidentFundEmployerContribution,
        ),
        paySocialSecurityFund: Boolean(ssnitForm.paySocialSecurityFund),
        payProvidentFund: Boolean(ssnitForm.payProvidentFund),
        paySecondProvidentFund: Boolean(ssnitForm.paySecondProvidentFund),
        paySuperAnnuation: Boolean(ssnitForm.paySuperAnnuation),
      }
    }
    if (existing.value) {
      body.version = existing.value.version
      await scopedRequest(`/api/payroll/${resource.value}/${existing.value.id}`, {
        method: 'PUT',
        body,
      })
      notice.value = `${title.value} updated.`
    } else {
      await scopedRequest(`/api/payroll/${resource.value}`, { method: 'POST', body })
      notice.value = `${title.value} saved.`
    }
    await loadRecord()
  } catch (e) {
    error.value = message(e)
  } finally {
    busy.value = false
  }
}

watch(employeeId, () => {
  void loadRecord()
})
watch(businessId, () => {
  void (async () => {
    await ensureBusiness()
    if (!businessId.value) return
    try {
      employees.value = await loadEmployees(businessId.value)
      await loadCatalogues(businessId.value)
    } catch (e) {
      error.value = message(e)
    }
    void loadRecord()
  })()
})

onMounted(async () => {
  await ensureBusiness()
  if (!businessId.value) return
  try {
    employees.value = await loadEmployees(businessId.value)
    await loadCatalogues(businessId.value)
  } catch (e) {
    error.value = message(e)
  }
  resetForm()
})
</script>

<template>
  <div class="mx-auto max-w-[1320px] space-y-6">
    <header>
      <p class="text-xs text-ink-faint">Payroll / Employee Records</p>
      <h1 class="mt-2 text-3xl font-semibold text-ink">{{ title }}</h1>
      <p class="mt-2 text-sm text-ink-faint">{{ description }}</p>
    </header>

    <p
      v-if="notice"
      role="status"
      class="rounded-lg border border-emerald-200 bg-emerald-50 p-3 text-xs text-emerald-800 dark:bg-emerald-950/30 dark:text-emerald-200"
    >
      {{ notice }}
    </p>
    <p
      v-if="error"
      role="alert"
      class="rounded-lg border border-rose-200 bg-rose-50 p-3 text-xs text-rose-700 dark:bg-rose-950/30 dark:text-rose-300"
    >
      {{ error }}
    </p>

    <section class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
      <FormField label="Employee" required>
        <div class="max-w-md">
          <SelectInput
            v-model="employeeId"
            :options="employees.map((o) => ({ value: o.id, label: o.name }))"
            placeholder="Select an employee…"
          />
        </div>
        <p v-if="derivedSummary" class="mt-2 text-xs text-ink-faint">
          Classification from biodata: <span class="font-medium text-ink">{{ derivedSummary }}</span>
        </p>
        <p v-else-if="employeeId && !loading" class="mt-2 text-xs text-ink-faint">
          {{ existing ? 'Existing record loaded.' : 'No record yet — completing the form below will create one.' }}
        </p>
      </FormField>

      <form class="mt-6" @submit.prevent="save">
        <fieldset :disabled="!employeeId || loading || busy">
          <!-- Salary info -->
          <template v-if="isSalaryInfo">
            <div class="grid gap-4 sm:grid-cols-2">
              <FormField label="Salary type" required>
                <SelectInput
                  v-model="salaryForm.salaryType"
                  :options="[
                    { value: 'Salaried', label: 'Salaried' },
                    { value: 'Hourly', label: 'Hourly' },
                  ]"
                />
              </FormField>
              <FormField label="Pay type" required>
                <SelectInput
                  v-model="salaryForm.payType"
                  :options="[
                    { value: 'Cheque', label: 'Cheque' },
                    { value: 'Cash', label: 'Cash' },
                    { value: 'Direct Deposit', label: 'Direct Deposit' },
                    { value: 'Mobile Wallet', label: 'Mobile Wallet' },
                  ]"
                />
              </FormField>
              <FormField label="Monthly salary" required>
                <TextInput v-model="salaryForm.monthlySalary" type="number" min="0" step="0.01" placeholder="0.00" />
              </FormField>
              <FormField label="Pay currency" required>
                <SelectInput
                  v-model="salaryForm.currencyId"
                  :options="currencies.map((c) => ({ value: c.id, label: `${c.name} (${c.code})` }))"
                  placeholder="Select currency…"
                />
              </FormField>
              <FormField label="Previous salary">
                <TextInput v-model="salaryForm.previousSalary" type="number" min="0" step="0.01" placeholder="0.00" />
              </FormField>
              <FormField label="Current hourly rate">
                <TextInput v-model="salaryForm.currentHourlyRate" type="number" min="0" step="0.01" placeholder="0.00" />
              </FormField>
              <FormField label="Daily hours" :hint="salaryForm.salaryType !== 'Hourly' ? 'Applies to hourly-paid staff.' : undefined">
                <TextInput
                  v-model="salaryForm.dailyHours"
                  type="number"
                  min="0"
                  step="0.01"
                  :disabled="salaryForm.salaryType !== 'Hourly'"
                />
              </FormField>
              <FormField label="Vacation days paid">
                <TextInput v-model="salaryForm.vacationDaysPaid" type="number" min="0" step="0.01" placeholder="0" />
              </FormField>
              <FormField label="Bank">
                <SelectInput
                  v-model="salaryForm.bankId"
                  :options="banks.map((b) => ({ value: b.id, label: b.name }))"
                  placeholder="Select bank…"
                />
              </FormField>
              <FormField label="Bank branch">
                <SelectInput
                  v-model="salaryForm.bankBranchId"
                  :options="branches.map((b) => ({ value: b.id, label: b.name }))"
                  placeholder="Select branch…"
                  :disabled="!salaryForm.bankId"
                />
              </FormField>
              <FormField label="Account number" required>
                <TextInput v-model="salaryForm.accountNumber" type="text" placeholder="Account No" />
              </FormField>
            </div>
            <div class="mt-5 flex flex-wrap gap-6">
              <label class="flex items-center gap-2 text-sm text-ink-soft">
                <input v-model="salaryForm.paysGraduatedTax" type="checkbox" class="h-4 w-4 rounded border-line" />
                Pays graduated tax?
              </label>
              <label class="flex items-center gap-2 text-sm text-ink-soft">
                <input v-model="salaryForm.paysWithHoldingTax" type="checkbox" class="h-4 w-4 rounded border-line" />
                Pays withholding tax?
              </label>
              <FormField v-if="salaryForm.paysWithHoldingTax" label="Withholding tax rate">
                <div class="w-44">
                  <TextInput v-model="salaryForm.withHoldingTaxRate" type="number" min="0" step="0.01" placeholder="0" />
                </div>
              </FormField>
            </div>
          </template>

          <!-- SSNIT -->
          <template v-else>
            <FormField label="Social security no" required>
              <div class="max-w-md">
                <TextInput v-model="ssnitForm.socialSecurityNo" type="text" placeholder="SSNIT number" />
              </div>
            </FormField>

            <section class="mt-6 rounded-xl border border-line p-4">
              <div class="flex flex-wrap items-center justify-between gap-3">
                <h2 class="text-sm font-semibold text-ink">Social Security Fund</h2>
                <label class="flex items-center gap-2 text-sm text-ink-soft">
                  <input v-model="ssnitForm.paySocialSecurityFund" type="checkbox" class="h-4 w-4 rounded border-line" />
                  Pay Social Security Fund?
                </label>
              </div>
              <div class="mt-4 grid gap-4 sm:grid-cols-2">
                <FormField label="Employer contribution (%)">
                  <TextInput v-model="ssnitForm.socialSecurityFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
                <FormField label="Employee contribution (%)">
                  <TextInput v-model="ssnitForm.socialSecurityFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
              </div>
            </section>

            <section class="mt-4 rounded-xl border border-line p-4">
              <div class="flex flex-wrap items-center justify-between gap-3">
                <h2 class="text-sm font-semibold text-ink">Provident Fund</h2>
                <label class="flex items-center gap-2 text-sm text-ink-soft">
                  <input v-model="ssnitForm.payProvidentFund" type="checkbox" class="h-4 w-4 rounded border-line" />
                  Pay Provident Fund?
                </label>
              </div>
              <div class="mt-4 grid gap-4 sm:grid-cols-2">
                <FormField label="Employer contribution (%)">
                  <TextInput v-model="ssnitForm.providentFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
                <FormField label="Employee contribution (%)">
                  <TextInput v-model="ssnitForm.providentFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
              </div>
            </section>

            <section class="mt-4 rounded-xl border border-line p-4">
              <div class="flex flex-wrap items-center justify-between gap-3">
                <h2 class="text-sm font-semibold text-ink">Second Provident Fund</h2>
                <label class="flex items-center gap-2 text-sm text-ink-soft">
                  <input v-model="ssnitForm.paySecondProvidentFund" type="checkbox" class="h-4 w-4 rounded border-line" />
                  Pay Second Provident Fund?
                </label>
              </div>
              <div class="mt-4 grid gap-4 sm:grid-cols-2">
                <FormField label="Employer contribution (%)">
                  <TextInput v-model="ssnitForm.secondProvidentFundEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
                <FormField label="Employee contribution (%)">
                  <TextInput v-model="ssnitForm.secondProvidentFundEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
              </div>
            </section>

            <section class="mt-4 rounded-xl border border-line p-4">
              <div class="flex flex-wrap items-center justify-between gap-3">
                <h2 class="text-sm font-semibold text-ink">Superannuation</h2>
                <label class="flex items-center gap-2 text-sm text-ink-soft">
                  <input v-model="ssnitForm.paySuperAnnuation" type="checkbox" class="h-4 w-4 rounded border-line" />
                  Pay Superannuation?
                </label>
              </div>
              <div class="mt-4 grid gap-4 sm:grid-cols-2">
                <FormField label="Employer contribution (%)">
                  <TextInput v-model="ssnitForm.superAnnuationEmployerContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
                <FormField label="Employee contribution (%)">
                  <TextInput v-model="ssnitForm.superAnnuationEmployeeContribution" type="number" min="0" step="0.01" placeholder="0.00" />
                </FormField>
              </div>
            </section>
          </template>
        </fieldset>

        <div class="mt-6 flex justify-end border-t border-line pt-4">
          <BaseButton type="submit" :disabled="busy || loading || !employeeId">
            <Save :size="15" /> {{ busy ? 'Saving…' : existing ? 'Save changes' : 'Save' }}
          </BaseButton>
        </div>
      </form>
    </section>
  </div>
</template>
