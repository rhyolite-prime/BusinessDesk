# Accounting period management

## Deploy

Apply the normal schema prerequisites in order, including journal migration 012,
then apply **`database/migrations/013_accounting_period_management.sql`** to the
backend's database/schema/search path, and rebuild/restart backend and frontend:

```sh
psql "$DATABASE_URL" -X -v ON_ERROR_STOP=1 -f database/migrations/013_accounting_period_management.sql
```

Migration 013 adds an integer period version (existing rows start at 1) and
`gl_accounting_period_events`. It does **not** close existing periods, change
period dates, rewrite postings/balances or fabricate historical events. Period
management reports `schema_not_ready` / 503 with migration instructions until
it is installed. No runtime DDL or automatic migrations are performed.

The guided period-close wizard additionally requires
**`database/migrations/054_gl_period_closing_runs.sql`** (apply after 053):

```sh
psql "$DATABASE_URL" -X -v ON_ERROR_STOP=1 -f database/migrations/054_gl_period_closing_runs.sql
```

Migration 054 adds `gl_period_close_runs` — the auditable record of one
closing attempt (validation outcomes, reviewed trial-balance snapshot,
closing policy/preview, closing journal link and carry-forward verdict). It
does not change period statuses by itself; the final step still locks the
period through the `closed` event from 013. The close-run API reports
`schema_not_ready` / 503 until it is installed.

Both `.down.sql` files are **destructive rollbacks**. Back up first; stop
application writes and deploy a compatible application version if rolling
back. Do not run down scripts to fix a missing upgrade.

## Operator workflow

1. Open **Ledger → Journal → Accounting Periods** (`/ledger/accounting-periods`).
2. Select an active accounting unit and code year. The year filter uses the
   period code, not the range's calendar year, and has no hidden page limit.
3. Choose a month/code (`YYYYMM`, 190001–299912), then review the inclusive start
   and end dates. Defaults cover that calendar month. Real dates from 1900–2999
   can be customized for fiscal calendars; the start must not follow the end.
4. Create the period. New periods are **closed** and cannot accept postings.
5. **Open** it with a nonblank reason (maximum 500 UTF-8 bytes).
6. Return to Journal History, choose a draft's posting action and select an
   eligible open period. The batch date and all line dates must be in range.
7. **Close** with a reason when ready. Existing postings and balances are
   unchanged; unposted drafts stay drafts and cannot post into the closed period.
   Reopening is possible with a fresh version and reason. Reopening does not
   reverse any journal or erase the previous closure information.

## Guided period close (3-step wizard)

**Close period** on an open period opens `/ledger/accounting-periods/close`,
a progressive 3-step wizard (with a percentage progress bar) built around
`report-templates/GL_Period_Closing_Procedures.pdf`. The user only makes
three decisions — confirm cut-off, choose the nominal-account policy, and
approve with a reason. Everything else (PDF §§1–8) runs behind the scenes in
a server-side *close run*:

| Wizard step | User confirms | Behind the scenes (server) |
| --- | --- | --- |
| 1. Prepare & validate | Transaction cut-off is complete (§2, checklist item 2) | Validation engine: unposted journals, imbalanced batches, trial balance through period end, bank reconciliations, inventory close alignment, suspense/clearing balances, next-period readiness (§§3–5, §7, checklist items 1–11) |
| 2. Review & closing entries | Policy: retain year-to-date balances (monthly, §8.2) **or** transfer nominal accounts to retained earnings (year-end, §8.1); acknowledge warnings as exceptions | Adjusted trial-balance snapshot by account type, in-period revenue/expense/net result, and a balanced closing-journal preview per account/cost-centre |
| 3. Approve & close | Close reason (1–500 bytes) and final confirmation | One transaction: re-run all blockers; post the closing journal if the transfer policy applies (system batch `period_close`, dated the period end, balances and history updated like a posting); verify nominal accounts read zero and the trial balance still balances (carry-forward, §10); lock the period as `closed` with its 013 event; complete the run with the full evidence snapshot |

Semantics worth knowing:

- **Runs are resumable and single-instance.** Starting a run for a period
  resumes its live `preparing`/`ready` run; leaving the wizard keeps your
  place. A closed period re-opens the completed run's evidence page instead
  of starting a new run. Cancelling a run frees the slot.
- **Blockers vs warnings.** Blockers (period not open, unposted journals,
  imbalanced posted batches, unbalanced trial balance, and — for a transfer
  — a missing/ineligible retained-earnings account or dead nominal accounts)
  stop the wizard and are re-checked at execution. Warnings (rejected
  journals, incomplete bank reconciliations, an open inventory close,
  suspense/clearing balances, no next period configured) are recorded as
  acknowledged exceptions on the run.
- **No shortcut state.** The period stays `open` until execution commits, so
  the existing posting guards keep working throughout the wizard. Execution
  holds the same accounting-unit lock as journal posting and period status
  changes, then re-validates inside the transaction: a committed close
  prevents the next post, and a failed validation posts nothing.
- **Year-end transfer details.** Revenue/expense balances are computed
  cumulatively through the period end from posted lines (base currency),
  per account and cost-centre, and reversed into the Default GL numbers
  retained-earnings account (falling back to current-earnings), shown as one
  balanced journal (the PDF's Income Summary step collapsed into a single
  traceable batch). Balance-sheet accounts are never touched. A transfer
  with no remaining nominal balances closes without a journal. The wizard
  never posts a balancing figure (PDF §4): corrections belong in journals.
- **Carry-forward is verification, not copying.** Balances are cumulative
  posted totals, so after a transfer the zeroed nominal accounts and cleared
  balance-sheet balances simply continue. The run records
  `carryForwardVerified`, the next configured period and its status; it does
  not auto-create or auto-open the next period — that stays an explicit
  calendar decision, opened with a reason as before (PDF §10).
- **Segregation of duties** follows the existing period endpoints: the JWT
  tenant user who can close a period prepares and approves the run; roles
  §12 can be layered on later without changing the run record, which already
  stores starter/completer, timestamps, checks, warnings and reason.

The direct `POST /{id}/close` endpoint above remains available for API
clients; the UI always closes through the wizard so the evidence exists.

Codes are unique per tenant/unit (including codes reserved by soft-deleted
legacy records). Date ranges cannot overlap another live period, whether open,
closed or locked. Two adjacent periods must not share an inclusive boundary
date. The page intentionally offers no date/code editing, deletion, locking,
unlocking or automatic period generation. Locked legacy periods are read-only
here. Existing legacy overlaps are not repaired by this migration.

Status, audits, tenant identity and user identity are server-owned. Actions use
JWT-authenticated tenant scope, consistent with the journal endpoints; no new
role/permission scheme or approval workflow is introduced. Existing journal
approval policies still block direct final posting when applicable.

## HTTP contract

All backend routes require `TenantJwtAuthFilter` and the authenticated tenant's
live, active accounting unit. Frontend `/api/ledger/...` proxies validate the
session and forward its bearer token on **every** request; writes also enforce
same-origin checks. Responses are `Cache-Control: no-store`.

| Method | Backend route | Input |
| --- | --- | --- |
| GET | `/api/v1/ledger/accounting-periods` | Query `accountingUnitId`, optional integer `year` (default server current year) |
| POST | `/api/v1/ledger/accounting-periods` | `{accountingUnitId, period: 202611, beginDate: "2026-11-01", endDate: "2026-11-30"}` |
| POST | `/api/v1/ledger/accounting-periods/{id}/open` | `{accountingUnitId, version, reason}` |
| POST | `/api/v1/ledger/accounting-periods/{id}/close` | `{accountingUnitId, version, reason}` |
| GET | `/api/v1/ledger/accounting-periods/{id}/history` | Query `accountingUnitId` |
| POST | `/api/v1/ledger/accounting-periods/{id}/close-runs` | `{accountingUnitId}` — start or resume the live run (201) |
| GET | `/api/v1/ledger/accounting-periods/{id}/close-runs` | Query `accountingUnitId` — runs newest first |
| GET | `/api/v1/ledger/accounting-periods/{id}/close-runs/{runId}` | Query `accountingUnitId` |
| POST | `/api/v1/ledger/accounting-periods/{id}/close-runs/{runId}/review` | `{accountingUnitId, policy?}` — refresh checks; with `policy` (`retain`/`transfer`) also preview closing entries and mark the run ready |
| POST | `/api/v1/ledger/accounting-periods/{id}/close-runs/{runId}/execute` | `{accountingUnitId, periodVersion, reason, cutoffConfirmed:true, warningsAcknowledged}` — atomic close (409 `blocked`/`confirmation_required` when re-validation or acknowledgements fail) |
| POST | `/api/v1/ledger/accounting-periods/{id}/close-runs/{runId}/cancel` | `{accountingUnitId}` |

List/history return `{items: [...]}` inside the backend's `BaseApiResponse.result`;
create/open/close return the saved period. Nuxt proxies unwrap `result`. Create
returns 201; reads/status changes return 200. Invalid inputs are 400,
unauthenticated access 401, unavailable/out-of-scope records 404, overlap/code or
stale/locked conflicts 409, and migration/database/commit failures 503. Raw SQL
errors are never sent to the client. Unknown write fields (including supplied
status, tenant, actor and audit fields) and query/body unit mismatches fail.

Period responses include `id`, `accountingUnitId`, `period`, `beginDate`,
`endDate`, `status`, `version`, creation/modification audits and last-close
metadata. History is newest version first and records action, old/new status,
version, reason, actor and timestamp. Actor identity is displayed as
**full name · email**, resolved from the live user in the same tenant; missing,
deleted or out-of-scope users show “Unavailable user” rather than their UUID.
The actor UUID remains in the audit record for traceability. No-op transitions with the current version
return the existing record without incrementing the version or inventing a new
event. A stale version fails even if the requested status already matches.
Pre-migration rows have no synthetic creation event; their history begins with
the first transition performed after this upgrade.

## Posting consistency

Creation and transitions acquire the accounting-unit row `FOR UPDATE` before
checking overlaps or locking the period. Journal posting takes that same first
lock. Consequently overlapping creates serialize, and closing versus posting
has a definite order: a committed close prevents the next post, or an already
in-progress post commits before the close. A failed transaction rolls back both
period changes and its event; an unconfirmed commit never reports success.

Journal posting remains atomic across balances, posted status and history,
uses exact local amounts, validates live references and dates again inside the
transaction, and is idempotent for an already-posted journal—even if its period
has since closed. Closing never edits historical financial values.

See [journal verification](journals.md#verification) for PostgreSQL and browser
suite commands and their transport-seam/mock-upstream boundaries.
