# Payroll processing, scheduling and the float account

Migration `067_payroll_processing_float_scheduling.sql` adds the run-time half of
the payroll module. It is guided by the legacy TopazERP `ProcessPayManager.cs`
(`ProcessPayroll`, `InitPayroll`, `PostPayroll`) and adds three capabilities the
legacy module did not have: a gated pre-payroll checklist, scheduled processing
and a funded float account that pays net salaries.

| Area | Backend | Pages |
| --- | --- | --- |
| Pre-payroll checklist → run → journal | `PayrollProcessingService` | `/payroll/process/run-payroll` |
| Scheduling (one-off dates + recurrences) | `PayrollSchedules` | `/payroll/process/payroll-schedule` |
| Float funding, host fee, salary payout | `PayrollFloatAccountService` | `/payroll/process/payroll-float` |
| Host fee rate | `PayrollFloatAccountService::hostFee` | `/host/payroll-float-fee` |

## Deployment

1. Apply `067_payroll_processing_float_scheduling.sql` (after `059`, `060`,
   `063`, `065`, `066`). It creates `pay_process_runs`, `pay_monthly_results`,
   `pay_posting_accounts`, `pay_process_schedules`, `pay_float_accounts`,
   `pay_float_transactions` and the host singleton
   `core_payroll_float_fee_settings` (seeded at **3.5000%**), and registers the
   new tables in `core_tenant_reset_registry`.
2. Apply `068_payroll_monthly_ledger.sql`. It creates `pay_monthly_ledger`
   (the itemised rows the legacy `ProcessPayManager` wrote into its
   `Monthly*` tables) plus the `paymaster` and `pay_monthly_*` compatibility
   views, backfills line data for existing live runs, and registers the table
   in `core_tenant_reset_registry`. See `docs/payroll-monthly-ledger.md`.
3. Rebuild `BusinessDeskApi` (the new files are already in `CMakeLists.txt`) and
   the frontend.
4. Set `QuartzSchedulerApi.WebhookSecret` (or the
   `PAYROLL_SCHEDULER_SECRET` environment variable) to a shared secret and give
   the same value to the scheduler. Until it is set,
   `POST /api/v1/run-scheduled-activity` answers `503 not_configured` instead of
   trusting an unauthenticated caller.
5. Map the payroll posting accounts per business (**Posting accounts** on the
   Process Pay screen, or the dedicated **Payroll Posting Accounts** page at
   `/payroll/process/posting-accounts`). They must be live, active,
   manually-postable, non-control GL accounts in the business base currency.

## 1. Pre-payroll checklist (the wizard)

`GET /api/v1/payroll-processing/checklist?month=&year=&accountingUnitId=`
evaluates every dependency and returns six ordered steps:

| Step | Blocks processing when |
| --- | --- |
| `period` | The pay month is not initialised to the selected period, or no pay calendar defines the period's days |
| `workforce` | No default employee status, no eligible employees, or employees without bank details (warning) |
| `statutory` | No PAYE tax bands, or SSNIT setup missing for employees who pay it |
| `entries` | Pending loan/advance approvals exist (warning) and no days-worked entry exists for the period |
| `funding` | The float does not cover the projected net pay (warning: processing is allowed, paying is not) |
| `review` | Posting accounts are unmapped, or a previous attempt for the month failed |

Each check carries `status` (`pass` | `warning` | `blocked`), a human `detail`
and an `actionPath` back to the screen that fixes it. `canProcess` is false while
any check is `blocked`; `POST /api/v1/payroll-processing/runs` re-evaluates the
checklist server-side and refuses the run, so the gate is not client-side only.

The frontend renders the six steps as a stepper
(`frontend/app/components/payroll/PayrollProcessWizard.vue`). The first blocked
step is the frontier: later steps cannot be opened until it is resolved.

## 2. Processing, and re-processing a month

`POST /api/v1/payroll-processing/runs` with `{ month, year, notes }`:

1. Re-runs the checklist and refuses blockers.
2. Inserts a new `pay_process_runs` row (`status='processing'`, `attempt = max+1`,
   `previous_run_id` pointing at the latest attempt for that month).
3. **Soft-deletes every live `pay_monthly_results` row for that month**
   (`is_deleted=true`, `deleted_at=now()`) — and every live `pay_monthly_ledger`
   row with it — then recalculates from current employee data, the
   `InitPayroll()` behaviour of the legacy module. Payroll can be run
   as many times as needed; earlier attempts stay as history.
4. Writes one `pay_monthly_results` row per employee plus its itemised
   `pay_monthly_ledger` lines, and marks the run `status='processed'`.

Re-processing is refused once any live pay line for the month is `paid`: those
rows carry the float transaction that settled them, so the payout has to be
reversed in the ledger first.

Calculation notes (deliberate corrections to the legacy engine, listed in the
file header of `PayrollProcessingService.cc`):

* PAYE is graduated across the configured `pay_tax_tables` bands.
* Overtime is paid at the employee's hourly rate × the configured
  `pay_overtime_rates.factor` for their category (capped by `maximum_amount`)
  and taxed once inside taxable income, instead of the legacy separate
  5%/10% overtime tax.
* Basic salary is prorated by the days worked and the pay-calendar days.
* Employee SSNIT, tier-2/tier-3 PF and superannuation reduce taxable income;
  employer contributions are cost only.
* Loans/advances are capped by the outstanding balance, and all deductions are
  scaled so net pay never goes negative (statutory deductions first, other
  deductions last).

## 3. Posting to the ledger

`GET /api/v1/payroll-processing/runs/{id}/posting` returns the proposed journal:
one debit line per expense account and one credit line per payable, in the
business base currency, with `balanced`/`canPost` flags and any
`missingAccounts`.

`POST /api/v1/payroll-processing/runs/{id}/post` creates and posts one journal
batch through `JournalService::createAndPost`, stores the snapshot
(`posting_snapshot`, totals, `journal_batch_id`, `posted_at/by`) on the run, and
marks it `status='posted'`. In the same transaction the posted run's rows are
archived into `pay_monthly_results_hist` / `pay_monthly_ledger_hist` (the
legacy `PaymasterHist` / `Monthly*Hist` posting archive; see
`docs/payroll-monthly-ledger.md`). A second post is refused with `409`.
Re-processing a month after posting does not reverse the journal — reverse it
in the ledger and re-process, which produces a new attempt.

## 4. Scheduling

`pay_process_schedules` stores either one-off run dates (`mode='onetime'`,
`run_dates` jsonb, up to 24 dates) or a recurrence (`weekly` | `monthly` |
`quarterly` | `annually` with `interval_count` 1–24, `day_of_month` 1–28 or
`weekday` 0–6, `run_time`, `starts_on`/`ends_on`).

`period_offset` decides *which* pay month a run date calculates: `-1` on
25 November processes October, `0` processes November.

Endpoints:

| Method | Path | Purpose |
| --- | --- | --- |
| GET | `/api/v1/payroll-processing/schedules` | list (active first, then by next run) |
| POST | `/api/v1/payroll-processing/schedules` | create |
| PUT | `/api/v1/payroll-processing/schedules/{id}` | update (also pauses/resumes via `status`) |
| DELETE | `/api/v1/payroll-processing/schedules/{id}` | soft delete |
| POST | `/api/v1/payroll-processing/schedules/{id}/run-now` | fire immediately |

Each schedule keeps `next_run_at` (UTC) as the source of truth. Creating or
updating one registers two Quartz jobs via `QuartzSchedulerApi`:
`payroll-schedule-<id>` for the schedule itself and the shared
`payroll-schedules-tick` poller (every 15 minutes) that calls
`runDue()` — so one-off dates also fire when the external scheduler is not
configured per date.

`POST /api/v1/run-scheduled-activity` is the callback. It requires
`X-Scheduler-Key`, resolves tenant/business/actor from the stored schedule row
(the scheduler has no session), and accepts either
`customData.uniqueId = "payroll-schedule:<id>"` or
`"payroll-schedules-tick"`.

Triggering a schedule runs the same `payroll_internal::processRun` engine as the
interactive screen, advances `next_run_at`, records `last_run_*`, and sets
`status='completed'` once no future occurrence remains. With `auto_payout` on, it
posts the payroll journal and then pays the run from the float — in that order,
because salaries can only settle a liability the journal has created.

## 5. The float account and the host fee

`pay_float_accounts` holds one account per business (`balance`, `total_funded`,
`total_fees`, `total_paid`, `low_balance_threshold`, `status`), created on first
use with the business base currency.

**Funding.** `POST /api/v1/payroll-float/fund` with
`{ amount, channel, payerName, payerAccount, externalReference, narration }`:

* The float is credited **`amount`**.
* The tenant is charged **`amount + fee`**, where
  `fee = round2(amount × host_fee_percentage / 100)`, clamped by the host's
  minimum fee and maximum fee (`0` = no cap).
* `pay_float_transactions` stores `amount`, `fee_percentage`, `fee_amount` and
  `total_charged` with `CHECK (total_charged = amount + fee_amount)`.

The fee rate is a **host platform setting**, not a tenant setting:
`core_payroll_float_fee_settings` is a singleton (seeded 3.5%) that only a host
administrator can read or change:
`GET`/`PUT /api/v1/host/payroll-float-fee`
(`{ feePercentage, minimumFee, maximumFee, notes }`). The page lives at
`/host/payroll-float-fee`. Every funding request re-reads the rate inside the
transaction, so a rate change applies to the next top-up.

**Payout.** `POST /api/v1/payroll-float/payout` with `{ processRunId }` pays every
`payment_status='pending'` line of a **posted** run in one transaction:

1. Lock the float account (`FOR UPDATE`), require `status='active'` and
   `balance >= net pay`.
2. Post the settlement journal: debit *net pay payable*, credit *float clearing*.
3. Deduct the total from the float, insert a `payroll_payout` transaction
   (`PAY-YYYYMMDD-XXXXXXXX`) and mark the pay lines `paid` with
   `float_transaction_id`.

Either everything commits or the rollback leaves the float untouched.
`GET /api/v1/payroll-float/account` returns the balance, host fee terms, runs
still awaiting payment and recent movements; the page also computes the
shortfall and offers a top-up that covers it (fee shown separately).

## 6. Frontend wiring

Browser calls go through the Nitro BFF, which allow-lists every upstream path,
requires an authenticated tenant session, checks the request origin on writes and
requires a valid `accountingUnitId`:

* `frontend/server/utils/payroll-processing-api.ts`
* `frontend/server/api/payroll-processing/**` and `payroll-float/**`
* `frontend/server/api/host/payroll-float-fee.{get,put}.ts`

Note the Nitro shadowing gotcha in `frontend/server/api/payroll/`: the static
`tax-table-history/` directory takes precedence over the `[resource]/`
catch-all for its whole subtree, so every tax-table-history operation (list,
save, get, delete, restore) needs its own handler file inside that directory —
a bare directory with only `restore.post.ts` leaves the other operations
without any handler (they fall through to the auth redirect instead of
reaching the payroll API).

Shared, framework-free helpers (fee maths, checklist progress, schedule
summaries, cron previews, draft validation) live in
`frontend/app/features/payroll/processing.ts` and are covered by
`node --test test/payroll/processing.test.mjs`.

## 6b. Special earnings

Named special earnings with Excel-like formulas (`basic salary*2`) are a
special type of payroll processing: `/payroll/process/special-earnings` manages
definitions, and processing a period writes the computed per-employee values
into `pay_bonus_onetime_allowances`, where the regular Process Pay run
calculates, taxes and posts them (migration 069; see
`docs/payroll-special-earnings.md`). Employees can be exempted by employee
category, salary grade/notch or manual selection; with no exemptions every
eligible employee is included. The engine lives in
`domain_services/payroll/PayrollSpecialEarnings.cc`, dispatched from
`PayrollProcessingService::execute`, with BFF wrappers under
`frontend/server/api/payroll-processing/special-earnings/`.

## 7. Known operational notes

* The float balance is a ledger-side record of money the platform holds; it is
  not a bank feed. Top-ups are registered with their reference so they can be
  reconciled against the actual transfer.
* Posting accounts must agree on one currency, and that currency must be the
  business base currency (JournalService rejects foreign-currency local
  journals).
* A payroll journal and the run's `posted` flag are written in two steps. If the
  second step fails the API returns a message saying the journal exists, and the
  run shows no `journal_batch_id`; re-posting is refused, so reconcile the
  ledger before retrying.
