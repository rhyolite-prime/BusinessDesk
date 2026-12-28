export type PayrollPageSection =
  | 'resources'
  | 'setup'
  | 'people'
  | 'process'
  | 'salary-increase'
  | 'import'
  | 'enquiries'
  | 'reports/monthly'
  | 'reports/historical'

export type PayrollPageKind = 'resource' | 'setup' | 'entry' | 'process' | 'salary-increase' | 'import' | 'enquiry' | 'report'

export interface PayrollPageDefinition {
  id: string
  title: string
  section: PayrollPageSection
  kind: PayrollPageKind
  path: string
  icon: string
  description: string
  source: string
}

export interface PayrollNavigationLink {
  label: string
  to?: string
  icon: string
  comingSoon?: boolean
  children?: PayrollNavigationLink[]
}

export interface PayrollNavigationGroup {
  title: string
  icon: string
  links: PayrollNavigationLink[]
}

export const payrollPages: PayrollPageDefinition[] = [
  {"id": "enquiries-employees-directory", "title": "Employee Directory", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employees-directory", "icon": "magnifying-glass", "description": "Filter and review employee directory without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeesDirectory.cshtml"},
  {"id": "enquiries-employee-salary-info", "title": "Employee Salary Info", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-salary-info", "icon": "magnifying-glass", "description": "Filter and review employee salary info without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeSalaryInfo.cshtml"},
  {"id": "enquiries-payroll-transactions", "title": "Payroll Transactions", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/payroll-transactions", "icon": "magnifying-glass", "description": "Filter and review payroll transactions without changing source records.", "source": "cs-template/PayrollEnquiries/PayrollTransactions.cshtml"},
  {"id": "enquiries-salary-increment-history", "title": "Salary Increment History", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/salary-increment-history", "icon": "magnifying-glass", "description": "Filter and review salary increment history without changing source records.", "source": "cs-template/PayrollEnquiries/SalaryIncrementHistory.cshtml"},
  {"id": "enquiries-employee-allowances", "title": "Employee Allowances", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-allowances", "icon": "magnifying-glass", "description": "Filter and review employee allowances without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeAllowances.cshtml"},
  {"id": "enquiries-employee-deductions", "title": "Employee Deductions", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-deductions", "icon": "magnifying-glass", "description": "Filter and review employee deductions without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeDeductions.cshtml"},
  {"id": "enquiries-employee-onetime-deductions", "title": "Employee One-time Deductions", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-onetime-deductions", "icon": "magnifying-glass", "description": "Filter and review employee onetime deductions without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeOnetimeDeductions.cshtml"},
  {"id": "enquiries-employee-benefits-in-kind", "title": "Employee Benefits In Kind", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-benefits-in-kind", "icon": "magnifying-glass", "description": "Filter and review employee benefits in kind without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeBenefitsInKind.cshtml"},
  {"id": "enquiries-employee-tax-reliefs", "title": "Employee Tax Reliefs", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-tax-reliefs", "icon": "magnifying-glass", "description": "Filter and review employee tax reliefs without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeTaxReliefs.cshtml"},
  {"id": "enquiries-outstanding-loans", "title": "Outstanding Loans", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/outstanding-loans", "icon": "magnifying-glass", "description": "Filter and review outstanding loans without changing source records.", "source": "cs-template/PayrollEnquiries/OutstandingLoans.cshtml"},
  {"id": "enquiries-past-loans", "title": "Past Loans", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/past-loans", "icon": "magnifying-glass", "description": "Filter and review past loans without changing source records.", "source": "cs-template/PayrollEnquiries/PastLoans.cshtml"},
  {"id": "enquiries-employee-salary-advance", "title": "Salary Advance", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-salary-advance", "icon": "magnifying-glass", "description": "Filter and review salary advance without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeSalaryAdvance.cshtml"},
  {"id": "enquiries-employee-provident-fund", "title": "Employee Provident Fund", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/employee-provident-fund", "icon": "magnifying-glass", "description": "Filter and review employee provident fund without changing source records.", "source": "cs-template/PayrollEnquiries/EmployeeProvidentFund.cshtml"},
  {"id": "enquiries-ssf-contributions", "title": "SSF Contributions", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/ssf-contributions", "icon": "magnifying-glass", "description": "Filter and review ssf contributions without changing source records.", "source": "cs-template/PayrollEnquiries/SsfContributions.cshtml"},
  {"id": "enquiries-past-ssf-contributions", "title": "Past SSF Contributions", "section": "enquiries", "kind": "enquiry", "path": "/payroll/enquiries/past-ssf-contributions", "icon": "magnifying-glass", "description": "Filter and review past ssf contributions without changing source records.", "source": "cs-template/PayrollEnquiries/PastSsfContributions.cshtml"},
  {"id": "import-employees", "title": "Employees", "section": "import", "kind": "import", "path": "/payroll/import/employees", "icon": "arrow-path", "description": "Import employees using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/Employees.cshtml"},
  {"id": "import-employee-categories", "title": "Employee Categories", "section": "import", "kind": "import", "path": "/payroll/import/employee-categories", "icon": "arrow-path", "description": "Import employee categories using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/EmployeeCategories.cshtml"},
  {"id": "import-salary-info", "title": "Salary Info", "section": "import", "kind": "import", "path": "/payroll/import/salary-info", "icon": "arrow-path", "description": "Import salary info using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/SalaryInfo.cshtml"},
  {"id": "import-ssnit", "title": "Employee SSNIT", "section": "import", "kind": "import", "path": "/payroll/import/ssnit", "icon": "arrow-path", "description": "Import employee ssnit using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/Ssnit.cshtml"},
  {"id": "import-allowances-types", "title": "Allowance Types", "section": "import", "kind": "import", "path": "/payroll/import/allowances-types", "icon": "arrow-path", "description": "Import allowances types using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/AllowancesTypes.cshtml"},
  {"id": "import-benefits-in-kind-types", "title": "Benefits In Kind Types", "section": "import", "kind": "import", "path": "/payroll/import/benefits-in-kind-types", "icon": "arrow-path", "description": "Import benefits in kind types using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/BenefitsInKindTypes.cshtml"},
  {"id": "import-deduction-types", "title": "Deduction Types", "section": "import", "kind": "import", "path": "/payroll/import/deduction-types", "icon": "arrow-path", "description": "Import deductions types using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/DeductionTypes.cshtml"},
  {"id": "import-employee-allowances", "title": "Employee Allowances", "section": "import", "kind": "import", "path": "/payroll/import/employee-allowances", "icon": "arrow-path", "description": "Import employee allowances using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/EmployeeAllowances.cshtml"},
  {"id": "import-employee-deductions", "title": "Employee Deductions", "section": "import", "kind": "import", "path": "/payroll/import/employee-deductions", "icon": "arrow-path", "description": "Import employee deductions using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/EmployeeDeductions.cshtml"},
  {"id": "import-employee-benefits-in-kind", "title": "Employee Benefits In Kind", "section": "import", "kind": "import", "path": "/payroll/import/employee-benefits-in-kind", "icon": "arrow-path", "description": "Import employee benefits in kind using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/EmployeeBenefitsInKind.cshtml"},
  {"id": "import-employee-loans", "title": "Employee Loans", "section": "import", "kind": "import", "path": "/payroll/import/employee-loans", "icon": "arrow-path", "description": "Import employee loans using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/EmployeeLoans.cshtml"},
  {"id": "import-loan-types", "title": "Loan Types", "section": "import", "kind": "import", "path": "/payroll/import/loan-types", "icon": "arrow-path", "description": "Import loan types using a validated file preview before updating demo records.", "source": "cs-template/PayrollImportData/LoanTypes.cshtml"},
  {"id": "people-employee-bio-data", "title": "Employee Bio Data", "section": "people", "kind": "entry", "path": "/payroll/people/employee-bio-data", "icon": "identification", "description": "Create, update and review employee bio data records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeBioData.cshtml"},
  {"id": "people-employee-salary-info", "title": "Employee Salary Info", "section": "people", "kind": "entry", "path": "/payroll/people/employee-salary-info", "icon": "identification", "description": "Create, update and review employee salary info records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeSalaryInfo.cshtml"},
  {"id": "people-employee-days-worked", "title": "Employee Days Worked", "section": "people", "kind": "entry", "path": "/payroll/people/employee-days-worked", "icon": "identification", "description": "Create, update and review employee days worked records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeDaysWorked.cshtml"},
  {"id": "people-employee-allowances", "title": "Employee Allowances", "section": "people", "kind": "entry", "path": "/payroll/people/employee-allowances", "icon": "identification", "description": "Create, update and review employee allowances records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeAllowances.cshtml"},
  {"id": "people-employee-deductions", "title": "Employee Deductions", "section": "people", "kind": "entry", "path": "/payroll/people/employee-deductions", "icon": "identification", "description": "Create, update and review employee deductions records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeDeductions.cshtml"},
  {"id": "people-employee-benefits-in-kind", "title": "Employee Benefits In Kind", "section": "people", "kind": "entry", "path": "/payroll/people/employee-benefits-in-kind", "icon": "identification", "description": "Create, update and review employee benefits in kind records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeBenefitsInKind.cshtml"},
  {"id": "people-employee-ssnit", "title": "Employee SSNIT", "section": "people", "kind": "entry", "path": "/payroll/people/employee-ssnit", "icon": "identification", "description": "Create, update and review employee ssnit records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeSsnit.cshtml"},
  {"id": "people-employee-overtime", "title": "Employee Overtime", "section": "people", "kind": "entry", "path": "/payroll/people/employee-overtime", "icon": "identification", "description": "Create, update and review employee overtime records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeOvertime.cshtml"},
  {"id": "people-employee-reliefs", "title": "Employee Reliefs", "section": "people", "kind": "entry", "path": "/payroll/people/employee-reliefs", "icon": "identification", "description": "Create, update and review employee reliefs records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeReliefs.cshtml"},
  {"id": "people-employee-loans", "title": "Employee Loans", "section": "people", "kind": "entry", "path": "/payroll/people/employee-loans", "icon": "identification", "description": "Create, update and review employee loans records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeLoans.cshtml"},
  {"id": "people-employee-loan-approvals", "title": "Employee Loan Approvals", "section": "people", "kind": "entry", "path": "/payroll/people/employee-loan-approvals", "icon": "identification", "description": "Create, update and review employee loan approvals records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeLoanApprovals.cshtml"},
  {"id": "people-employee-salary-advance", "title": "Employee Salary Advance", "section": "people", "kind": "entry", "path": "/payroll/people/employee-salary-advance", "icon": "identification", "description": "Create, update and review employee salary advance records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EmployeeSalaryAdvance.cshtml"},
  {"id": "people-salary-advance-approvals", "title": "Salary Advance Approvals", "section": "people", "kind": "entry", "path": "/payroll/people/salary-advance-approvals", "icon": "identification", "description": "Create, update and review salary advance approvals records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/SalaryAdvanceApprovals.cshtml"},
  {"id": "people-loan-amortization", "title": "Loan Amortization", "section": "people", "kind": "entry", "path": "/payroll/people/loan-amortization", "icon": "identification", "description": "Create, update and review loan amortization records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/LoanAmortization.cshtml"},
  {"id": "people-bonus-onetime-allowance", "title": "Bonus & One-time Allowance", "section": "people", "kind": "entry", "path": "/payroll/people/bonus-one-time-allowance", "icon": "identification", "description": "Create, update and review bonus & onetime allowance records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/BonusOnetimeAllowance.cshtml"},
  {"id": "people-onetime-deduction", "title": "One-time Deduction", "section": "people", "kind": "entry", "path": "/payroll/people/onetime-deduction", "icon": "identification", "description": "Create, update and review onetime deduction records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/OnetimeDeduction.cshtml"},
  {"id": "people-update-employee-status", "title": "Update Employee Status", "section": "people", "kind": "entry", "path": "/payroll/people/update-employee-status", "icon": "identification", "description": "Create, update and review update employee status records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/UpdateEmployeeStatus.cshtml"},
  {"id": "people-update-employee-loans", "title": "Update Employee Loans", "section": "people", "kind": "entry", "path": "/payroll/people/update-employee-loans", "icon": "identification", "description": "Create, update and review update employee loans records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/UpdateEmployeeLoans.cshtml"},
  {"id": "people-edit-salary-advance", "title": "Edit Salary Advance", "section": "people", "kind": "entry", "path": "/payroll/people/edit-salary-advance", "icon": "identification", "description": "Create, update and review edit salary advance records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EditSalaryAdvance.cshtml"},
  {"id": "people-edit-unpaid-loan", "title": "Edit Unpaid Loan", "section": "people", "kind": "entry", "path": "/payroll/people/edit-unpaid-loan", "icon": "identification", "description": "Create, update and review edit unpaid loan records for the selected payroll period.", "source": "cs-template/PayrollDataEntry/EditUnpaidLoan.cshtml"},
  {"id": "process-run-payroll", "title": "Process Pay", "section": "process", "kind": "process", "path": "/payroll/process/run-payroll", "icon": "check-circle", "description": "Coordinate process pay in the payroll cycle with preview, checks and audit history.", "source": "cs-template/ProcessPay/Index.cshtml"},
  {"id": "process-special-earnings", "title": "Special Earnings", "section": "process", "kind": "process", "path": "/payroll/process/special-earnings", "icon": "check-circle", "description": "Coordinate process pay in the payroll cycle with preview, checks and audit history.", "source": "cs-template/ProcessPay/SpecialEarnings.cshtml"},
  {"id": "process-post-payroll", "title": "Post Payroll", "section": "process", "kind": "process", "path": "/payroll/process/post-payroll", "icon": "check-circle", "description": "Coordinate post payroll in the payroll cycle with preview, checks and audit history.", "source": "cs-template/ProcessPay/PostPayroll.cshtml"},
  {"id": "process-email-payslips", "title": "Email Payslips", "section": "process", "kind": "process", "path": "/payroll/process/email-payslips", "icon": "check-circle", "description": "Coordinate email payslips in the payroll cycle with preview, checks and audit history.", "source": "cs-template/ProcessPay/EmailPayslips.cshtml"},
  {"id": "process-payslip-email-template", "title": "Payslip Email Template", "section": "process", "kind": "process", "path": "/payroll/process/payslip-email-template", "icon": "check-circle", "description": "Coordinate payslip email template in the payroll cycle with preview, checks and audit history.", "source": "cs-template/ProcessPay/PayslipEmailTemplate.cshtml"},
  {"id": "reports-historical-pay-register", "title": "Pay Register", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/pay-register", "icon": "clock", "description": "Generate a historical pay register report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrPayRegister.cshtml"},
  {"id": "reports-historical-payslip", "title": "Payslip", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/payslip", "icon": "clock", "description": "Generate a historical payslip report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrPayslip.cshtml"},
  {"id": "reports-historical-bank-payout", "title": "Bank Payments", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/bank-payout", "icon": "clock", "description": "Generate a historical bank payments report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrBankPayout.cshtml"},
  {"id": "reports-historical-cash-payment", "title": "Cash Payment", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/cash-payment", "icon": "clock", "description": "Generate a historical cash payment report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrCashPayment.cshtml"},
  {"id": "reports-historical-days-worked", "title": "Days Worked", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/days-worked", "icon": "clock", "description": "Generate a historical days worked report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrDaysWorked.cshtml"},
  {"id": "reports-historical-allowances", "title": "Allowances", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/allowances", "icon": "clock", "description": "Generate a historical allowances report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrAllowances.cshtml"},
  {"id": "reports-historical-deductions", "title": "Deductions", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/deductions", "icon": "clock", "description": "Generate a historical deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrDeductions.cshtml"},
  {"id": "reports-historical-loan-deductions", "title": "Loan Deductions", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/loan-deductions", "icon": "clock", "description": "Generate a historical loan deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrLoanDeductions.cshtml"},
  {"id": "reports-historical-monthly-loan-payout", "title": "Monthly Loan Payout", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/monthly-loan-payout", "icon": "clock", "description": "Generate a historical monthly loan payout report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrMonthlyLoanPayout.cshtml"},
  {"id": "reports-historical-employee-out-standing-loans", "title": "Employee Outstanding Loans", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/employee-out-standing-loans", "icon": "clock", "description": "Generate a historical employee outstanding loans report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrEmployeeOutStandingLoans.cshtml"},
  {"id": "reports-historical-salary-advance", "title": "Salary Advance", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/salary-advance", "icon": "clock", "description": "Generate a historical salary advance report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrSalaryAdvance.cshtml"},
  {"id": "reports-historical-pension-scheme", "title": "Pension Scheme", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/pension-scheme", "icon": "clock", "description": "Generate a historical pension scheme report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrPensionScheme.cshtml"},
  {"id": "reports-historical-pension-deductions", "title": "Pension Deductions", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/pension-deductions", "icon": "clock", "description": "Generate a historical pension deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrPensionDeductions.cshtml"},
  {"id": "reports-historical-paye-returns", "title": "Payee Returns", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/paye-returns", "icon": "clock", "description": "Generate a historical payee returns report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrPayeReturns.cshtml"},
  {"id": "reports-historical-provident-fund", "title": "Provident Fund", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/provident-fund", "icon": "clock", "description": "Generate a historical provident fund report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrProvidentFund.cshtml"},
  {"id": "reports-historical-second-provident-fund", "title": "Second Provident Fund", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/second-provident-fund", "icon": "clock", "description": "Generate a historical second provident fund report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrSecondProvidentFund.cshtml"},
  {"id": "reports-historical-super-annuation", "title": "Superannuation", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/superannuation", "icon": "clock", "description": "Generate a historical superannuation report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrSuperAnnuation.cshtml"},
  {"id": "reports-historical-tax-relief", "title": "Tax Relief", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/tax-relief", "icon": "clock", "description": "Generate a historical tax relief report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrTaxRelief.cshtml"},
  {"id": "reports-historical-unpaid-salaries", "title": "Unpaid Salaries", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/unpaid-salaries", "icon": "clock", "description": "Generate a historical unpaid salaries report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrUnpaidSalaries.cshtml"},
  {"id": "reports-historical-salary-list", "title": "Salary List", "section": "reports/historical", "kind": "report", "path": "/payroll/reports/historical/salary-list", "icon": "clock", "description": "Generate a historical salary list report using period, department and employee filters.", "source": "cs-template/PayrollReports/HrSalaryList.cshtml"},
  {"id": "reports-monthly-pay-register", "title": "Pay Register", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/pay-register", "icon": "chart-bar-square", "description": "Generate a monthly pay register report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrPayRegister.cshtml"},
  {"id": "reports-monthly-payslip", "title": "Payslip", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/payslip", "icon": "chart-bar-square", "description": "Generate a monthly payslip report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrPayslip.cshtml"},
  {"id": "reports-monthly-bank-payout", "title": "Bank Payments", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/bank-payout", "icon": "chart-bar-square", "description": "Generate a monthly bank payments report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrBankPayout.cshtml"},
  {"id": "reports-monthly-cash-payment", "title": "Cash Payments", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/cash-payment", "icon": "chart-bar-square", "description": "Generate a monthly cash payments report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrCashPayment.cshtml"},
  {"id": "reports-monthly-days-worked", "title": "Days Worked", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/days-worked", "icon": "chart-bar-square", "description": "Generate a monthly days worked report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrDaysWorked.cshtml"},
  {"id": "reports-monthly-allowances", "title": "Allowances", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/allowances", "icon": "chart-bar-square", "description": "Generate a monthly allowances report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrAllowances.cshtml"},
  {"id": "reports-monthly-deductions", "title": "Deductions", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/deductions", "icon": "chart-bar-square", "description": "Generate a monthly deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrDeductions.cshtml"},
  {"id": "reports-monthly-loan-deductions", "title": "Loan Deductions", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/loan-deductions", "icon": "chart-bar-square", "description": "Generate a monthly loan deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrLoanDeductions.cshtml"},
  {"id": "reports-monthly-monthly-loan-payout", "title": "Monthly Loan Payout", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/monthly-loan-payout", "icon": "chart-bar-square", "description": "Generate a monthly monthly loan payout report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrMonthlyLoanPayout.cshtml"},
  {"id": "reports-monthly-employee-loans", "title": "Employee Loans", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/employee-loans", "icon": "chart-bar-square", "description": "Generate a monthly employee loans report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrEmployeeLoans.cshtml"},
  {"id": "reports-monthly-employee-out-standing-loans", "title": "Employee Outstanding Loans", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/employee-out-standing-loans", "icon": "chart-bar-square", "description": "Generate a monthly employee outstanding loans report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrEmployeeOutStandingLoans.cshtml"},
  {"id": "reports-monthly-salary-advance", "title": "Salary Advance", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/salary-advance", "icon": "chart-bar-square", "description": "Generate a monthly salary advance report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrSalaryAdvance.cshtml"},
  {"id": "reports-monthly-pension-scheme", "title": "Pension Scheme", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/pension-scheme", "icon": "chart-bar-square", "description": "Generate a monthly pension scheme report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrPensionScheme.cshtml"},
  {"id": "reports-monthly-pension-deduction", "title": "Pension Deductions", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/pension-deduction", "icon": "chart-bar-square", "description": "Generate a monthly pension deductions report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrPensionDeduction.cshtml"},
  {"id": "reports-monthly-pension-scheme-paye-returns", "title": "PAYE Returns", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/pension-scheme-paye-returns", "icon": "chart-bar-square", "description": "Generate a monthly paye returns report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrPensionSchemePayeReturns.cshtml"},
  {"id": "reports-monthly-provident-fund", "title": "Provident Fund", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/provident-fund", "icon": "chart-bar-square", "description": "Generate a monthly provident fund report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrProvidentFund.cshtml"},
  {"id": "reports-monthly-second-provident-fund", "title": "Second Provident Fund", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/second-provident-fund", "icon": "chart-bar-square", "description": "Generate a monthly second provident fund report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrSecondProvidentFund.cshtml"},
  {"id": "reports-monthly-super-annuation", "title": "Superannuation", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/superannuation", "icon": "chart-bar-square", "description": "Generate a monthly super annuation report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrSuperAnnuation.cshtml"},
  {"id": "reports-monthly-tax-relief", "title": "Tax Relief", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/tax-relief", "icon": "chart-bar-square", "description": "Generate a monthly tax relief report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrTaxRelief.cshtml"},
  {"id": "reports-monthly-unpaid-salaries", "title": "Unpaid Salaries", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/unpaid-salaries", "icon": "chart-bar-square", "description": "Generate a monthly unpaid salaries report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrUnpaidSalaries.cshtml"},
  {"id": "reports-monthly-salary-list", "title": "Salary List", "section": "reports/monthly", "kind": "report", "path": "/payroll/reports/monthly/salary-list", "icon": "chart-bar-square", "description": "Generate a monthly salary list report using period, department and employee filters.", "source": "cs-template/PayrollReports/MrSalaryList.cshtml"},
  {"id": "resources-company-profile", "title": "Company Profile", "section": "resources", "kind": "resource", "path": "/payroll/resources/company-profile", "icon": "building-office", "description": "Maintain company profile used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/CompanyProfile.cshtml"},
  {"id": "resources-departments", "title": "Departments", "section": "resources", "kind": "resource", "path": "/payroll/resources/departments", "icon": "building-office", "description": "Maintain departments used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/Departments.cshtml"},
  {"id": "resources-currencies", "title": "Currencies & Rates", "section": "resources", "kind": "resource", "path": "/payroll/resources/currencies", "icon": "building-office", "description": "Maintain currencies & rates used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/Currencies.cshtml"},
  {"id": "resources-banks-branches", "title": "Banks & Branches", "section": "resources", "kind": "resource", "path": "/payroll/resources/banks-branches", "icon": "building-office", "description": "Maintain banks & branches used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/BanksBranches.cshtml"},
  {"id": "resources-cost-centers", "title": "Cost Centers", "section": "resources", "kind": "resource", "path": "/payroll/resources/cost-centers", "icon": "building-office", "description": "Maintain cost centers used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/CostCenters.cshtml"},
  {"id": "resources-system-numbers", "title": "System Numbers", "section": "resources", "kind": "resource", "path": "/payroll/resources/system-numbers", "icon": "building-office", "description": "Maintain system numbers used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/SystemNumbers.cshtml"},
  {"id": "resources-customer-groups", "title": "Customer Groups", "section": "resources", "kind": "resource", "path": "/payroll/resources/customer-groups", "icon": "building-office", "description": "Maintain customer groups used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/CustomerGroups.cshtml"},
  {"id": "resources-customers", "title": "Customers", "section": "resources", "kind": "resource", "path": "/payroll/resources/customers", "icon": "building-office", "description": "Maintain customers used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/Customers.cshtml"},
  {"id": "resources-supplier-groups", "title": "Supplier Groups", "section": "resources", "kind": "resource", "path": "/payroll/resources/supplier-groups", "icon": "building-office", "description": "Maintain supplier groups used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/SupplierGroups.cshtml"},
  {"id": "resources-suppliers", "title": "Suppliers", "section": "resources", "kind": "resource", "path": "/payroll/resources/suppliers", "icon": "building-office", "description": "Maintain suppliers used by payroll and employee administration.", "source": "cs-template/PayrollSharedResource/Suppliers.cshtml"},
  {"id": "salary-increase-increase-across-board", "title": "Increase Across Board", "section": "salary-increase", "kind": "salary-increase", "path": "/payroll/salary-increase/increase-across-board", "icon": "arrow-trending-up", "description": "Prepare increase across board changes, preview affected employees and review before applying.", "source": "cs-template/SalaryIncrease/IncreaseAcrossBoard.cshtml"},
  {"id": "salary-increase-increase-by-category", "title": "Increase By Category", "section": "salary-increase", "kind": "salary-increase", "path": "/payroll/salary-increase/increase-by-category", "icon": "arrow-trending-up", "description": "Prepare increase by category changes, preview affected employees and review before applying.", "source": "cs-template/SalaryIncrease/IncreaseByCategory.cshtml"},
  {"id": "salary-increase-increase-by-grade-notch", "title": "Increase By Grade & Notch", "section": "salary-increase", "kind": "salary-increase", "path": "/payroll/salary-increase/increase-by-grade-notch", "icon": "arrow-trending-up", "description": "Prepare increase by grade & notch changes, preview affected employees and review before applying.", "source": "cs-template/SalaryIncrease/IncreaseByGradeNotch.cshtml"},
  {"id": "setup-initialize-pay-month", "title": "Initialize Pay Month", "section": "setup", "kind": "setup", "path": "/payroll/setup/initialize-pay-month", "icon": "cog-6-tooth", "description": "Configure initialize pay month rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/InitializePayMonth.cshtml"},
  {"id": "setup-pay-calendar", "title": "Pay Calendar", "section": "setup", "kind": "setup", "path": "/payroll/setup/pay-calendar", "icon": "cog-6-tooth", "description": "Configure pay calendar rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/PayCalendar.cshtml"},
  {"id": "setup-employee-categories", "title": "Employee Categories", "section": "setup", "kind": "setup", "path": "/payroll/setup/employee-categories", "icon": "cog-6-tooth", "description": "Configure employee categories rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/EmployeeCategories.cshtml"},
  {"id": "setup-employee-status", "title": "Employee Status", "section": "setup", "kind": "setup", "path": "/payroll/setup/employee-status", "icon": "cog-6-tooth", "description": "Configure employee status rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/EmployeeStatus.cshtml"},
  {"id": "setup-employee-ranks", "title": "Employee Ranks", "section": "setup", "kind": "setup", "path": "/payroll/setup/employee-ranks", "icon": "cog-6-tooth", "description": "Configure employee ranks rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/EmployeeRanks.cshtml"},
  {"id": "setup-salary-grades-notches", "title": "Salary Grade & Notches", "section": "setup", "kind": "setup", "path": "/payroll/setup/salary-grades-notches", "icon": "cog-6-tooth", "description": "Configure salary grade & notches rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/SalaryGradesNotches.cshtml"},
  {"id": "setup-loan-types", "title": "Loan Types", "section": "setup", "kind": "setup", "path": "/payroll/setup/loan-types", "icon": "cog-6-tooth", "description": "Configure loan types rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/LoanTypes.cshtml"},
  {"id": "setup-allowance-types-rates", "title": "Allowances Types & Rates", "section": "setup", "kind": "setup", "path": "/payroll/setup/allowance-types-rates", "icon": "cog-6-tooth", "description": "Configure allowances types & rates rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/AllowanceTypesRates.cshtml"},
  {"id": "setup-bik-types-rates", "title": "Benefits in Kind Types & Rates", "section": "setup", "kind": "setup", "path": "/payroll/setup/bik-types-rates", "icon": "cog-6-tooth", "description": "Configure benefits in kind types & rates rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/BikTypesRates.cshtml"},
  {"id": "setup-deduction-types-rates", "title": "Deduction Types & Rates", "section": "setup", "kind": "setup", "path": "/payroll/setup/deduction-types-rates", "icon": "cog-6-tooth", "description": "Configure deduction types & rates rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/DeductionTypesRates.cshtml"},
  {"id": "setup-overtime-types-rates", "title": "Overtime Types & Rates", "section": "setup", "kind": "setup", "path": "/payroll/setup/overtime-types-rates", "icon": "cog-6-tooth", "description": "Configure overtime types & rates rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/OvertimeTypesRates.cshtml"},
  {"id": "setup-gratuity", "title": "Gratuity", "section": "setup", "kind": "setup", "path": "/payroll/setup/gratuity", "icon": "cog-6-tooth", "description": "Configure gratuity rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/Gratuity.cshtml"},
  {"id": "setup-tax-table", "title": "Tax Table", "section": "setup", "kind": "setup", "path": "/payroll/setup/tax-table", "icon": "cog-6-tooth", "description": "Configure tax table rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/TaxTable.cshtml"},
  {"id": "setup-historical-tax-table", "title": "Historical Tax Table", "section": "setup", "kind": "setup", "path": "/payroll/setup/historical-tax-table", "icon": "cog-6-tooth", "description": "Configure historical tax table rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/HistoricalTaxTable.cshtml"},
  {"id": "setup-tax-reliefs", "title": "Tax Reliefs", "section": "setup", "kind": "setup", "path": "/payroll/setup/tax-reliefs", "icon": "cog-6-tooth", "description": "Configure tax reliefs rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/TaxReliefs.cshtml"},
  {"id": "setup-irs-signature", "title": "IRS Signature", "section": "setup", "kind": "setup", "path": "/payroll/setup/irs-signature", "icon": "cog-6-tooth", "description": "Configure irs signature rules and reference values for accurate payroll calculations.", "source": "cs-template/PayrollSetups/IrsSignature.cshtml"},
]

function linksForSection(section: PayrollPageSection): PayrollNavigationLink[] {
  return payrollPages
    .filter((page) => page.section === section)
    .map((page) => ({ label: page.title, to: page.path, icon: page.icon }))
}

function menuGroup(label: string, icon: string, section: PayrollPageSection): PayrollNavigationLink {
  return { label, icon, children: linksForSection(section) }
}

export const payrollNavigationGroups: PayrollNavigationGroup[] = [
  {
    title: 'Company & configuration',
    icon: 'cog-6-tooth',
    links: [
      menuGroup('Shared resources', 'building-office', 'resources'),
      menuGroup('Payroll setup', 'cog-6-tooth', 'setup'),
    ],
  },
  {
    title: 'People administration',
    icon: 'users',
    links: [
      menuGroup('Employee data entry', 'identification', 'people'),
      menuGroup('Import data', 'arrow-path', 'import'),
      menuGroup('Enquiries', 'magnifying-glass', 'enquiries'),
    ],
  },
  {
    title: 'Payroll operations',
    icon: 'banknotes',
    links: [
      menuGroup('Process pay', 'check-circle', 'process'),
      menuGroup('Salary changes', 'arrow-trending-up', 'salary-increase'),
    ],
  },
  {
    title: 'Reports',
    icon: 'chart-bar-square',
    links: [
      menuGroup('Monthly reports', 'chart-bar-square', 'reports/monthly'),
      menuGroup('Historical reports', 'clock', 'reports/historical'),
    ],
  },
]

export const payrollQuickLinks = [
  { label: 'Payroll dashboard', detail: 'Payroll cycle overview and workforce indicators', to: '/payroll' },
  ...payrollPages.map((page) => ({ label: page.title, detail: `${sectionLabel(page.section)} · ${page.description}`, to: page.path })),
]

export function getPayrollPageByPath(path: string) {
  return payrollPages.find((page) => page.path === path)
}

export function sectionLabel(section: PayrollPageSection) {
  const labels: Record<PayrollPageSection, string> = {
    resources: 'Shared resources',
    setup: 'Payroll setup',
    people: 'Employee data entry',
    process: 'Payroll operations',
    'salary-increase': 'Salary changes',
    import: 'Import data',
    enquiries: 'Enquiries',
    'reports/monthly': 'Monthly reports',
    'reports/historical': 'Historical reports',
  }
  return labels[section]
}
