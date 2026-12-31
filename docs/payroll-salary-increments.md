# Payroll salary increments

The three **Salary changes** screens implement the legacy TopazERP
`SalaryIncrease` module (`templates/IncreaseAcrossBoard.cshtml`,
`templates/IncreaseByCategory.cshtml`, `templates/IncreaseByGradeNotch.cshtml`,
`templates/salary-increase/*.js`, `templates/SalaryIncrementHistory.cs`) against
the live payroll API:

| Page | Mode | Legacy scope endpoint |
| --- | --- | --- |
| `/payroll/salary-increase/increase-across-board` | `across-board` | `GetEmployeeBySalaryType` |
| `/payroll/salary-increase/increase-by-category` | `by-category` | `GetEmployeeByCategory` |
| `/payroll/salary-increase/increase-by-grade-notch` | `by-grade-notch` | `GetEmployeeBySalaryGrade` |

All three are now live screens backed by PostgreSQL (no local demo preview).

## Deployment

Apply migrations in order: `059`, `060`, `065`, then
`066_payroll_salary_increments.sql`. Migration 066 creates
`pay_salary_increment_batches` and `pay_salary_increment_history` (tenant and
accounting-unit scoped, soft deletable, versioned) and registers both in
`core_tenant_reset_registry` in the `payroll` reset group. Rebuild
`BusinessDeskApi` and redeploy the frontend.

## Flow

1. Choose **Salary Type** (`Salaried` or `Hourly`) and, for the category or
   grade/notch screens, the corresponding setup filter. Grade/notch options
   come from the nested `salary-grades` list. Employee candidates are loaded
   from `pay_employee_salary_info` joined to `hr_employee_biodata` (matching
   either the salary info or biodata classification).
2. Choose **Fixed Amount?** or **% of Basic?**, enter the amount/percentage,
   tick the employees to change, and press **Set Increment** to preview
   `previousSalary`, `incrementAmount` and new `monthlySalary` per employee
   plus batch totals.
3. **Post** opens a confirmation, then submits the preview in one atomic
   transaction. The server recalculates every increment from the authoritative
   live salary (rejecting stale previews with HTTP 409), verifies each employee
   is still in the selected scope, updates
   `pay_employee_salary_info.previous_salary` and `monthly_salary`, inserts a
   batch row and one `pay_salary_increment_history` row per employee, and
   reloads the **Increment history** tab.

Employees classified before migration 063 carry only the stored biodata name
columns (`category_name`, `salary_grade_name`, `salary_notch_name`) with NULL
uuid references, and the biodata screen still displays them under those names
via its `catalogName` fallback. Scope matching on the increment screens
therefore accepts the setup UUID **or** the stored biodata name — in the
candidate query and again in the posting transaction — so every employee the
user sees in a category/grade/notch is listed and postable there.

Unlike the legacy percentage scripts (which used `previousSalary * pct / 100`
to increase `monthlySalary` but recorded `newSalary * pct / 100` as
`incrementAmount`), the new implementation always records the actual change:
`incrementAmount = round2(previousSalary * percentage / 100)` and
`monthlySalary = previousSalary + incrementAmount`, both client-side and
server-side. Both sides round the stored salary to cents *before* deriving the
increment, so the previewed amount always matches the posted one even for
`numeric(18,4)` salaries carrying sub-cent digits, and the history CHECK
`current_salary = previous_salary + increment_amount` holds exactly.

## API

Every call is same-origin through the Nuxt BFF under `/api/payroll/*`, requires
a signed-in session and a valid `accountingUnitId` UUID, and forwards the
tenant Bearer token to `/api/v1/payroll/*`.

| Method and path | Purpose |
| --- | --- |
| `GET /api/payroll/salary-increment-candidates?mode=&salaryType=&categoryId=&salaryGradeId=&salaryNotchId=` | Employees in the increment preview scope with current salaries. |
| `GET /api/payroll/salary-increment-batches` | Posted increment batches (newest first). |
| `GET /api/payroll/salary-increment-history?batchId=&employeeId=&mode=` | Per-employee increment history snapshots. |
| `POST /api/payroll/salary-increments` | Process and post an increment batch. |

`POST /api/payroll/salary-increments` body:

```json
{
  "mode": "across-board",
  "salaryType": "Salaried",
  "isFixedAmount": false,
  "amount": 0,
  "percentage": 7.5,
  "categoryId": "",
  "salaryGradeId": "",
  "salaryNotchId": "",
  "salaryData": [
    {
      "id": "<salary-info-uuid>",
      "employeeId": "<employee-uuid>",
      "previousSalary": 2500.00,
      "incrementAmount": 187.50,
      "monthlySalary": 2687.50
    }
  ]
}
```

Returns `{ batchId, processedCount, totalIncrement, data: [history rows] }` in
`result`. A maximum of 500 employees can be processed in one batch. History
rows retain `employeeIdentifier` and `employeeName` snapshots so past
increments remain readable even if employee biodata is later renamed.

## Verification

```sh
node --test test/payroll/salary-increments.test.mjs
cd frontend && npm run typecheck && npm run build
```

The node suite covers mode mapping, fixed/percentage previews (including the
legacy percentage bug), the migration 066 contract, the query filters the
controller forwards for candidates/history, and the BFF/service wiring for all
four resources. `PayrollSalaryIncrements.cc` and `PayrollController.cc` were
additionally compiled with `g++ -std=c++20 -Wall -Wextra -Wpedantic
-fsyntax-only` against mock Drogon/JsonCpp headers (the sandbox has no full
Drogon toolchain; CI builds the real target with `BUILD_TESTING=OFF`).
