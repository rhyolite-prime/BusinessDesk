# Payroll monthly ledger — migration 068

Design note and implementation record for the legacy `Paymaster` /
`Monthly*` payroll tables (the entities `templates/ProcessPayManager.cs`
writes). Status: **implemented** in this branch.

---

## 1. Problem

The legacy TopazERP payroll engine (`templates/ProcessPayManager.cs`) is the
behavioural reference for payroll processing. Its persistence model is:

| Legacy entity | Role | Rows per employee per period |
|---|---|---|
| `Paymaster` | one per-employee period result (gross → net roll-up) | 1 |
| `MonthlyAllowance`, `MonthlyDeduction`, `MonthlyBonus`, `MonthlyOvertime`, `MonthlyRelief`, `MonthlyBenefitsInKind`, `MonthlyLoanDeduction`, `MonthlySalaryAdvance`, `MonthlyOnetimeDeduction`, `MonthlyCumulativeDeduction`, `MonthlyIrsTax`, `MonthlySsnitDeduction`, `MonthlyPfDeduction`, `MonthlySecPfDeduction`, `MonthlySuperAnnuation` | one itemised earning / statutory / deduction line each | ≥ 1 each |
| `Monthly*Hist` | same rows after `PostPayroll` archives the period | ≥ 1 each |

Until this change **no migration ever created those tables** — `git log -S
"CREATE TABLE paymaster"` and `-S "CREATE TABLE monthly_allowance"` are empty
over the whole migration history. Migration 067 had collapsed the model into
`pay_monthly_results` (one live row per employee per period) with a `lines`
jsonb bag, and the C++ engine (`PayrollProcessingService.cc`) was written
against that shape. That left two gaps:

1. **Itemisation was lossy.** `pay_monthly_results.lines` only itemises
   allowances; deductions, reliefs, loans, advances, one-time deductions,
   statutory contributions, overtime, bonuses and benefits in kind are stored
   as aggregates. The monthly reports the legacy tables fed (pay register,
   payslip lines, SSNIT/PF returns, loan payout schedules, cumulative
   deduction statements) cannot be rebuilt from a single summary row.
2. **The foundational dependencies were not migration-managed.** Nothing in
   `database/migrations/` materialised the payroll monthly tables the
   processing logic depends on, so a fresh database could not answer the
   queries the legacy-shaped reports (and the legacy entity names) imply.

## 2. Decision

Keep **one** itemised store instead of fifteen near-identical physical tables
(067's stated direction), and make it a real, migration-managed, tenant-reset
table:

- `pay_monthly_ledger` — one typed row per itemised line. The discriminator
  `entry_type` says which legacy table the row belongs to; a shared column
  set (a superset of the legacy fields) carries every variant, including the
  loan schedule/amortisation fields and the allowance day/currency fields the
  067 summary does not model.
- `paymaster` / `pay_paymaster` — **views** over `pay_monthly_results`, not a
  second physical table: `pay_monthly_results` already holds exactly one live
  row per employee per period with the same financial content as the legacy
  `Paymaster`, so duplicating it would only invite drift.
- `pay_monthly_allowances`, `pay_monthly_deductions`, … `pay_monthly_irs_taxes`
  — **views** over `pay_monthly_ledger` filtered by `entry_type`, exposing the
  legacy column names so existing report SQL keeps working.
- **The posted month is archived, never re-derived.** Posting a run
  (`PostPayroll` parity) copies the posted run's live rows into
  `pay_monthly_results_hist` (PaymasterHist) and `pay_monthly_ledger_hist`
  (the `Monthly*Hist` twins) inside the transaction that marks the run
  `posted`. The live tables keep the current state of the period; the Hist
  tables keep the exact rows the journal posted, so a later re-process or
  payout edit can never rewrite the archived month. Archived rows keep the id
  of the live row they were copied from, and the float payout completes the
  archive's `payment_status`, so the archive ends in the same payment state
  as the ledger of record.

Rejected alternatives:

- **Materialise 15+ physical `monthly_*` tables.** Fifteen DDL blocks, fifteen
  reset-registry entries, fifteen soft-delete statements per re-process, and a
  join-fan-out problem for every report that needs both summary and lines —
  for zero reporting benefit over one typed table.
- **Expand `pay_monthly_results.lines` into a full jsonb document of every
  line type.** Keeps one table but gives up typed columns, foreign keys
  (loan/schedule identity), indexes per entry type, and SQL-level
  aggregation across periods for the statutory returns.

## 3. Schema (`database/migrations/068_payroll_monthly_ledger.sql`)

`pay_monthly_ledger` (key columns; full DDL in the migration):

- Identity/scope: `id`, `tenant_id` → `tenants`, `accounting_unit_id`,
  `process_run_id` → `pay_process_runs (tenant_id, id) ON DELETE CASCADE`,
  `employee_id` → `hr_employee_biodata (tenant_id, id)`, `month`, `year`.
- Snapshots frozen at processing time (payslips are historical documents,
  same rule as the 067 summary): `employee_identifier`, `employee_name`,
  `category_name`, `department_name`.
- Line: `entry_type` (15-value CHECK), `entry_type_id` (uuid, the setup-row id
  where one exists: allowance/deduction/bonus/relief/overtime/BIK/loan type),
  `entry_type_name`, `description`, `amount`, `employer_amount`,
  `taxable`, `ssf`, `provident_fund`, `allowance_days`, `is_monthly`,
  `is_special_earning`, `overtime_hours`, `sort_order`.
- Loan/advance detail (the legacy `MonthlyLoanDeduction` /
  `MonthlySalaryAdvance` fields the summary dropped): `loan_period`,
  `opening_balance`, `closing_balance`, `monthly_payment`, `principal_payment`,
  `interest_payment`, `principal_balance`, `interest_plus_principal_balance`,
  `schedule_date`, `employee_loan_id`,
  `employee_loan_repayment_schedule_id`, `loan_type_id`, `loan_date`.
- `currency_id` → `core_currencies` (the legacy per-row currency; runs are
  single-currency so it is carried from the run).
- Standard audit columns + `version` + soft delete, matching every other
  payroll table.
- Indexes: period (`tenant, unit, year DESC, month DESC`), run
  (`tenant, process_run_id`), employee-period, and entry-type-period, all
  partial on `is_deleted = false`.
- Registered in `core_tenant_reset_registry` as
  `('pay_monthly_ledger', 'Payroll', 'payroll-processing')` so tenant resets
  clear it with the rest of the payroll run data.

Compatibility views created by the same migration:

| View | entry_type | Legacy entity |
|---|---|---|
| `pay_monthly_allowances` | `allowance` | `MonthlyAllowance` |
| `pay_monthly_deductions` | `deduction` | `MonthlyDeduction` |
| `pay_monthly_benefits_in_kind` | `benefit_in_kind` | `MonthlyBenefitsInKind` |
| `pay_monthly_bonuses` | `bonus` | `MonthlyBonus` |
| `pay_monthly_reliefs` | `relief` | `MonthlyRelief` |
| `pay_monthly_overtime` | `overtime` | `MonthlyOvertime` |
| `pay_monthly_loan_deductions` | `loan_deduction` | `MonthlyLoanDeduction` |
| `pay_monthly_salary_advances` | `salary_advance` | `MonthlySalaryAdvance` |
| `pay_monthly_onetime_deductions` | `onetime_deduction` | `MonthlyOnetimeDeduction` |
| `pay_monthly_ssnit_deductions` | `ssnit` | `MonthlySsnitDeduction` |
| `pay_monthly_pf_deductions` | `provident_fund` | `MonthlyPfDeduction` |
| `pay_monthly_sec_pf_deductions` | `second_provident_fund` | `MonthlySecPfDeduction` |
| `pay_monthly_super_annuation` | `super_annuation` | `MonthlySuperAnnuation` |
| `pay_monthly_irs_taxes` | `irs_tax` | `MonthlyIrsTax` |
| `pay_monthly_cumulative_deductions` | `cumulative_deduction` | `MonthlyCumulativeDeduction` |
| `pay_paymaster` / `paymaster` | — | `Paymaster` (over `pay_monthly_results`) |

The same migration defines the `_hist` twins of every view
(`pay_monthly_allowances_hist`, …, `paymaster_hist`) over the archive
tables, so legacy `*Hist` report queries keep working unchanged.

`paymaster` columns the 067 summary does not carry (hourly rate, hours
worked, withholding flags, buy/sell rates, voluntary contribution fields) are
exposed as neutral defaults (`0`, `false`, `''`) rather than invented values;
they are listed in §7 as candidate summary columns if a report needs real
data.

### Backfill

Existing runs get their line data reconstructed from the summary:

- Allowances come from the already-itemised `lines.allowances` array (in
  input order).
- Every other entry type becomes one line per non-zero summary column
  (`ssnit_employee`/`ssnit_employer` → one `ssnit` row, etc.), snapshotting
  run totals as they were computed.
- Only live (`is_deleted = false`) summary rows are backfilled, so later
  re-processing cannot create duplicates.
- Runs already in `status='posted'` are additionally copied into the Hist
  tables by the same migration, so the posting archive exists for every
  posted month from day one.

### Hist tables (the posted-month archive)

`pay_monthly_results_hist` and `pay_monthly_ledger_hist` are
`LIKE … INCLUDING ALL` clones of the live tables — same columns, defaults,
checks and indexes — plus the same composite foreign keys and
`pay_process_runs … ON DELETE CASCADE`. Archived rows keep the id of the
live row they were copied from (`UNIQUE (tenant_id, id)` makes a retried
post a no-op), and both tables are registered in `core_tenant_reset_registry`
with the live tables.

## 4. Engine wiring (`domain_services/payroll/PayrollProcessingService.cc`)

`payroll_internal::processRun` now produces and stores the itemised rows in
the same transaction as the summary:

1. **Loaders carry identity.** The allowance, bonus, BIK, relief, deduction,
   one-time-deduction, overtime, loan and advance queries now select the
   setup-row id + name (`allowance_type_id`, `deduction_type_id`, …) and, for
   loans, the due repayment-schedule row (`pay_loan_repayment_schedules` at
   `period = next_deduction`, `LATERAL … LIMIT 1` so schedule duplicates
   cannot fan out).
2. **Per-employee assembly** builds `LedgerEntry` rows for every non-zero
   allowance, bonus, overtime, BIK, relief, loan, advance, deduction,
   one-time deduction, statutory contribution (SSNIT, provident fund, second
   provident fund, superannuation), income tax and the cumulative-deduction
   roll-up, in a stable `sort_order` per employee.
3. **Loan recoveries become per-loan rows.** The legacy engine capped and
   recorded each loan separately (`MIN(monthly_deduction, current_balance)`
   per loan, one `MonthlyLoanDeduction` row each); the 067 engine summed the
   loans first and capped the aggregate. The loader now joins each approved
   loan with its due schedule row and caps per loan, which both matches the
   legacy row shape and gives the ledger its loan identity.
4. **Recovery parity.** When the gross cannot cover recoveries, the engine
   scales loans first, then advances, then other deductions. The ledger rows
   are scaled by the same factors (`loanScale`, `advanceScale`,
   `otherScale`), so the ledger always sums back to the summary columns and
   to the posted journal.
5. **Storage.** One `INSERT INTO pay_monthly_ledger … SELECT … FROM
   jsonb_to_recordset($1::jsonb)` inside the run transaction; the previous
   live ledger rows for the month are soft deleted together with the summary
   rows (statement order asserted by the tests).
6. **Read side.** `runs.get` returns `result.ledger` — every itemised line of
   the run (up to 5000 rows, ordered by employee then `sort_order`) with the
   loan schedule fields included.
7. **Posting archives the month (`PostPayroll` parity).** The `post` action
   copies the run's live summary and itemised ledger rows into
   `pay_monthly_results_hist` / `pay_monthly_ledger_hist` inside the same
   transaction that marks the run `posted` and stores the journal
   (`INSERT … SELECT … ON CONFLICT (tenant_id, id) DO NOTHING`). The archive
   therefore always matches exactly what the journal posted.
8. **Payout completes the archive.** The float payout updates the archive's
   `payment_status` / `paid_at` / `float_transaction_id` alongside the live
   rows (same transaction), because the archive was copied before a payout
   existed. The legacy engine set `PaymasterHist.IsPaid = true` at posting;
   this engine keeps the precise two-step state and converges it at payout.

The engine's header notes the mapping; the deliberate legacy corrections
(graduated PAYE, single overtime tax, soft-delete re-processing) are
unchanged.

## 5. API surface

- `GET …/api/payroll/processing/runs/{id}` now returns `ledger` alongside
  `run` and `employees`. Shape per line: `employeeId`, `entryType`,
  `entryTypeId`, `entryTypeName`, `description`, `amount`, `employerAmount`,
  `taxable`, `ssf`, `providentFund`, `allowanceDays`, `isMonthly`,
  `isSpecialEarning`, `overtimeHours`, `loanPeriod`, `openingBalance`,
  `closingBalance`, `monthlyPayment`, `principalPayment`, `interestPayment`,
  `principalBalance`, `interestPlusPrincipalBalance`, `scheduleDate`,
  `employeeLoanId`, `loanTypeId`, `loanDate`, `sortOrder`.
- Direct SQL consumers can keep querying the legacy names
  (`pay_monthly_allowances`, `paymaster`, …) — they are views, so reports
  written against the legacy TopazERP shape keep working unchanged.
- The frontend does not reference the legacy monthly tables (verified by
  grep across `frontend/app`), so no UI change is required; the run-detail
  payload simply carries richer data for the payslip/register renderers when
  they adopt it.

## 6. Verification

```sh
node --test test/payroll/processing.test.mjs   # includes the 068 contract tests
g++ -std=c++20 -fsyntax-only domain_services/payroll/PayrollProcessingService.cc  # with Drogon headers (CI)
# PostgreSQL apply (CI/staging):
#   psql "$DATABASE_URL" -f database/migrations/068_payroll_monthly_ledger.sql
```

The new tests in `test/payroll/processing.test.mjs` pin: the ledger table +
reset registration, the 15 discriminator values, all compatibility views
(including `paymaster` over the summary), the Hist archive tables + views +
backfill, the posting archive inside the posting transaction
(`PostPayroll` parity), the payout's archive payment sync, the down
migration, the soft-delete-before-insert ordering inside the run
transaction, recovery-scale parity, the `runs.get` ledger payload, the
enriched loader columns, and the contiguity of the migration sequence
through 068.

CI (`.github/workflows/build-businessdesk.yml`) remains the C++ build path
(cmake + Drogon v1.9.14 are not available in the local sandbox; the file was
validated locally against an in-memory Drogon/JsonCpp seam that type-checks
the whole translation unit).

## 7. Follow-ups (non-blocking)

1. **Render the ledger in the UI** — payslip and pay-register components can
   now read `result.ledger` instead of approximating lines from the summary.
2. **Summary column candidates** — if a report needs real values for hourly
   rate, hours worked, withholding flags or per-row buy/sell rates (currently
   neutral defaults on the `paymaster` view), add them to
   `pay_monthly_results` in a later migration and map them through
   `pay_paymaster`.
3. **Type-name backfill** — ledger rows reconstructed from pre-068 runs carry
   generic names ("Allowance", "Loan"); re-processing a month refreshes them
   with real setup names.
4. **Legacy posting side-effects that belong to the payout step.** Legacy
   `PostPayroll` also advanced loan recovery (`next_deduction`, `current_balance`,
   schedule `is_paid`), marked salary advances `is_paid`, and auto-advanced the
   pay month. This engine posts the journal and pays from the float in two
   steps, so advancing recoveries at posting would double-recover whenever a
   posted-but-unpaid month is re-processed; those transitions belong to the
   payout step and are deliberate follow-ups, not omissions.
5. `066` still has no `.down.sql` (pre-existing); add one when next touching
   that migration.
