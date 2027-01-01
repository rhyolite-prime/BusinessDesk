# Special earnings — named earnings with Excel-like formulas

Special earnings are a special type of payroll processing. A tenant user creates
a **named special earning** with a formula for arriving at the final value — for
example `{name: "13th Month", formula: "basic salary*2"}` — and then processes it
for a pay period. Processing mirrors Process Pay: choose the earning and period,
review the employees, exempt by employee category, salary grade/notch or manual
selection (every employee is **included by default**), preview the per-employee
computed values, and apply.

## Behavioural reference

`templates/ProcessPayManager.cs` — `Process13thMonth(defaultStatusId,
earningTypeId)` (line ~2454): for every active employee it derives a value and
writes a `MonthlyBonus` row with `IsSpecialEarning = true`; the row then flows
into the monthly payroll (`SpecialEarning = employeebonusList.Sum()` on
`Paymaster`) and posts with the run. Our engine already loads
`pay_bonus_onetime_allowances` for the period, taxes them through taxable
income and posts them under the *Allowances & overtime expense* account
(ledger entry type `bonus`, `is_special_earning = true` since migration 068).

This feature keeps that pipeline and adds what legacy lacked:

1. The value comes from a tenant-authored formula instead of hard-coded logic.
2. Employees can be exempted (legacy processed everyone unconditionally).
3. Re-processing a period replaces the previously generated rows for that
   earning instead of duplicating them.

## Data model (migration 069)

- **`pay_special_earnings`** — one definition per business/unit:
  `name` (unique per unit while live), `description`, `formula` (≤2000 chars,
  never empty), `earning_type_id` → `pay_allowance_types` (the earning type the
  generated rows use, like the legacy `earningTypeId` argument),
  `is_taxable`/`is_ssf`/`is_pf` flags, `is_active`, `last_processed_month/year/at`,
  standard audit columns + `version`, `UNIQUE (tenant_id, id)`.
- **`pay_special_earning_exemptions`** — child rows: `scope` ∈
  `category | grade | notch | employee`, `reference_id` (uuid of the category /
  grade / notch / employee), `reference_name` (display + legacy name matching),
  FK to the definition (`ON DELETE CASCADE` — definitions soft-delete in
  normal use, so generated pay rows are never cascaded away).
- **`pay_bonus_onetime_allowances`** gains `is_special_earning boolean` and
  `special_earning_id uuid REFERENCES pay_special_earnings(id) ON DELETE SET NULL`
  plus a partial index for period lookups. Generated rows are ordinary bonus
  rows, so the monthly run, ledger, Hist archive and posting need no changes.

## Formula language

Excel-like, evaluated per employee. Grammar:
`+ - * / ^`, parentheses, postfix `%` (percent), comparisons
`> < >= <= = <>` inside `IF`, number literals, and **variable tokens** written
as lower-case words with spaces (e.g. `basic salary`). Functions:
`MIN(a,b,...)`, `MAX(a,b,...)`, `ROUND(x, digits?)`, `ABS(x)`,
`IF(cond, a, b)`.

Token registry (served by the API so the UI's suggestive search always matches
the engine — the single source of truth lives in
`domain_services/payroll/PayrollSpecialEarnings.cc`):

| Token | Meaning |
|---|---|
| `basic salary` | Current monthly basic salary |
| `previous salary` | Salary before the last increment (`previous_salary`) |
| `basic salary earned` | Basic prorated by days worked, exactly like a run |
| `days worked` | Effective days worked (days + hours converted; calendar days when no record) |
| `days in month` | Pay calendar days for the period |
| `daily rate` | `basic salary / days in month` |
| `hourly rate` | Current hourly rate from salary info |
| `hours worked` | Recorded hours + minutes/60 for the period |
| `taxable allowances` | Monthly taxable allowances, resolved with the same rate logic as the run |
| `non taxable allowances` | Monthly non-taxable allowances |
| `total allowances` | Sum of both |
| `overtime amount` | Approved overtime for the period (rate factor + cap, like the run) |
| `benefits in kind` | Monthly taxable benefits in kind |
| `tax reliefs` | Monthly tax reliefs |

Unknown tokens, mismatched parentheses and malformed expressions are rejected
at save time with the offending position in the message. Division by zero
yields a per-employee error at preview/process time, not a crash.

## Exemptions

Default state: **no exemption rows → every eligible employee is included**.
An employee is excluded when any live exemption row matches:

- `category`: employee's category uuid (salary info or biodata) — or the stored
  biodata `category_name` equal to the exemption's `reference_name`, matching
  the pre-migration-063 name-fallback used by salary increments;
- `grade` / `notch`: salary info grade/notch uuid (or biodata name fallback);
- `employee`: the employee's uuid.

Eligibility mirrors Process Pay: employees with the business's default status
and `monthly_salary > 0`. The process wizard edits a **draft** exemption set
(seed from the stored rows), previews the effect (each excluded employee shows
a reason), and processing persists the draft back to the definition so the
exemptions survive to the next run. Toggling an individual employee in the
preview adds/removes an `employee`-scope exemption — manual selection is the
same mechanism.

## Processing

`POST /special-earnings/{id}/process` with `{month, year, exemptions}`:

1. Reload the definition and the period scenario inside the request.
2. Evaluate the formula per included employee, `round2` the value.
3. In one transaction: soft-delete the earning's previously generated rows for
   `(tenant, unit, earning, month, year)`; insert one
   `pay_bonus_onetime_allowances` row per included employee with a positive
   value (`is_fixed_amount=true`, the definition's earning type and tax flags,
   `is_special_earning=true`, `special_earning_id`); stamp
   `last_processed_*` on the definition.
4. The rows are picked up by Process Pay for that period (gross, taxable
   income, PAYE/SSNIT/PF, net pay) and posted under the existing posting
   accounts — one journal, no double posting.

## API surface

Upstream (C++, `PayrollProcessingController`):

| Route | Action |
|---|---|
| `GET /api/v1/payroll-processing/special-earnings` | list definitions + token/function registry |
| `POST /api/v1/payroll-processing/special-earnings` | create |
| `GET/PUT/DELETE /api/v1/payroll-processing/special-earnings/{id}` | get / update / soft delete |
| `POST /api/v1/payroll-processing/special-earnings/{id}/preview` | compute without persisting |
| `POST /api/v1/payroll-processing/special-earnings/{id}/process` | compute + persist |

BFF: `frontend/server/api/payroll-processing/special-earnings/…` thin wrappers
through `payrollProcessingRequest` (new allow-listed routes; the action guard
now accepts `preview`/`process` beside `run-now`).

Frontend: the catalog's `process-special-earnings` page
(`/payroll/process/special-earnings`) becomes a real page:
definition cards with formula + exemption summary, an editor with the
searchable token sidebar (suggestive search inserts tokens at the cursor), and
the process wizard (period → exemptions → preview → apply).
