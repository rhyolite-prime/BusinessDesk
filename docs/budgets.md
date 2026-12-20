# Budget management and approval

## Deployment and scope

The `/ledger/budgets` page uses persisted `gl_budgets` and `gl_budget_details`,
not local/demo state. Apply **`database/migrations/011_budgets.sql` after the prior
migrations**, including `007_cost_centers.sql`, plus
`database/migrations/048_budget_approval.sql`,
`database/migrations/049_budgets_cost_center.sql` and
`database/migrations/050_budget_schedule_index.sql`, then rebuild/restart both
apps.
Use the existing ledger/auth upstream configuration; browser calls are relative.

Migration 011 adds soft-delete/modification/deletion audit columns to monthly
details, a live period unique index, a live header unique index and a tenant-scoped
cost-center foreign key. Migration 049 renames the header's
`organization_unit_name` to `cost_center_name` and drops `organization_unit_id`:
budgets are cost-center scoped only. PostgreSQL drops any index containing a
dropped column, so 049 also removes the `uq_gl_budgets_live_schedule` index;
migration 050 recreates it on the remaining dimensions and must be applied
after 049 — budget routes stay `schema_not_ready` until it is. The header key
is account + cost center + exact begin/end dates within the tenant/accounting
unit. Null dimensions compare equal. Legacy live duplicates fail migration transactionally: resolve
explicitly; no history is silently deleted or merged. Overlapping, nonidentical
ranges remain allowed; prior-year source selection rejects ambiguity.

The cost-center FK is `NOT VALID` for legacy compatibility; it enforces new/changed
references. Inspect/repair legacy references and validate separately. The down
migration fails safely if deleted/recreated historical detail periods violate the
old unconditional uniqueness; it never discards history to force rollback.

## Troubleshooting: budget migrations not ready

This is a database/code version mismatch, not a Nuxt URL or token problem.
Migration 001 creates details without soft-delete/audit fields; migration 011
adds those fields **and** the indexes needed for Budget writes. The backend does
not automatically apply SQL migrations when it starts. Pulling code, rebuilding
or refreshing the page does not upgrade the database.

Using a migration-capable database role, apply the complete migrations against
the **same database and schema/search path as the running backend**. For example,
with your database connection configured locally (do not commit credentials):

```sh
psql "$DATABASE_URL" -X -v ON_ERROR_STOP=1 \
  -f database/migrations/011_budgets.sql \
  -f database/migrations/048_budget_approval.sql \
  -f database/migrations/049_budgets_cost_center.sql \
  -f database/migrations/050_budget_schedule_index.sql
```

Prior migrations, including the cost-center catalog, must already exist. Do not
rerun migration 001 on an existing database. If migration 011 was already applied,
do not rerun it; apply only 048, 049 and 050. If a migration fails, its transaction rolls
back all changes; resolve the reported issue and apply the missing migration.
Do not add only `is_deleted`, remove the soft-delete predicate, or reset tables:
those workarounds omit required auditing/uniqueness or lose data.

To see exactly which schema elements a database is missing, run this against the
**same** connection the backend uses (it resolves names through `search_path`):

```sql
SELECT
  EXISTS (SELECT 1 FROM pg_attribute WHERE attrelid=to_regclass('gl_budget_details')
          AND NOT attisdropped AND attname='is_deleted') AS ok_011_details,
  EXISTS (SELECT 1 FROM pg_class WHERE relname='uq_gl_budgets_live_schedule'
          AND relkind='i') AS ok_schedule_index,
  EXISTS (SELECT 1 FROM pg_constraint WHERE conrelid=to_regclass('gl_approval_events')
          AND conname='gl_approval_events_action_check'
          AND position('closed' in pg_get_constraintdef(oid))>0) AS ok_048,
  EXISTS (SELECT 1 FROM pg_attribute WHERE attrelid=to_regclass('gl_budgets')
          AND NOT attisdropped AND attname='cost_center_name') AS ok_049;
```

`false` in any column names the migration whose effects are absent. Applying the
migrations to a different database or schema than the backend connects to is the
usual reason a "already applied" migration still reports `schema_not_ready`.

Budget routes check migration readiness before querying domain tables and return
503 with code `schema_not_ready` and the required migrations when schema elements
are absent. The frontend displays a safe, actionable upgrade message and blocks
writes. This avoids the missing-column query and its secondary PostgreSQL
pipeline-abort errors; it does **not** silently migrate production or bypass
soft-deletion. Readiness is not cached, so the next request after a successful
migration works without restarting. A backend/frontend rebuild is needed only
to deploy this diagnostic patch itself.

Verification covers CRUD operations before migration 011, workflow readiness before
migrations 048, 049 and 050 (including the schedule index that 049's column drop
removes), successful CRUD and approval transitions after upgrade in the same
process, missing audit columns/indexes and header columns, and BFF/browser
rendering of the upgrade instruction. No deployment against your remote/local
backend database is performed by the repository tests.

## Authenticated API

Every backend route uses `TenantJwtAuthFilter`, including its live tenant/user
checks. Tenant and audit actor come from JWT identity, never request fields.
Active, nondeleted accounting units must belong to that tenant. Records cannot
be moved between tenants/units. Submit is available to live tenant users; approve,
reject and close require a live tenant administrator. The preparer cannot approve
their own submission.

| Method | Backend route | Request / result |
| --- | --- | --- |
| GET | `/api/v1/ledger/budgets` | Query `accountingUnitId`; `{data,totalCount}` including complete monthly details |
| GET | `/api/v1/ledger/budgets/options` | Same query; `{accounts,costCenters}` |
| GET | `/api/v1/ledger/budgets/{id}` | Same query; single header and monthly details |
| POST | `/api/v1/ledger/budgets` | Body `accountingUnitId`; create a draft (201) |
| PUT | `/api/v1/ledger/budgets/{id}` | Body `accountingUnitId`; partial header merge / replacement monthly set (200) |
| DELETE | `/api/v1/ledger/budgets/{id}` | Query `accountingUnitId`; soft delete header and live details (200) |
| POST | `/api/v1/ledger/budgets/{id}/submit` | Query `accountingUnitId`; draft → submitted |
| POST | `/api/v1/ledger/budgets/{id}/approve` | Query `accountingUnitId`; submitted → approved; tenant admin, not preparer |
| POST | `/api/v1/ledger/budgets/{id}/reject` | Query `accountingUnitId`, body `{reason}`; submitted → draft |
| POST | `/api/v1/ledger/budgets/{id}/close` | Query `accountingUnitId`; approved → closed |

The Nuxt BFF mirrors these under `/api/ledger/budgets`, unwraps `{success,result,error}`
and returns successful results as 200. It forwards the session bearer on **every**
CRUD/lookup call, keeps the token server-side, sets `Cache-Control: no-store`, checks
mutation origins, disables retries and sanitizes error messages. Backend codes:
validation=400, unauthorized=401, forbidden=403, not found/out-of-scope/deleted or
inactive unit=404, duplicate/non-draft/composite-reference conflict=409,
database/commit failure=503. Query/body scope mismatches are rejected.

```json
{
  "accountingUnitId": "30000000-0000-4000-8000-000000000001",
  "accountId": "50000000-0000-4000-8000-000000000001",
  "costCenterId": null,
  "beginDate": "2026-01-01",
  "endDate": "2026-02-01",
  "details": [
    { "year": 2026, "month": 1, "budgetAmount": "1200.123456", "revisedAmount": "0" },
    { "year": 2026, "month": 2, "budgetAmount": "1200.123456", "revisedAmount": "50.000001" }
  ]
}
```

Migration 048 extends the shared approval-event action constraint to include
`closed`. Its down migration will fail transactionally if budget close events have
already been recorded; retain the migration or archive the associated event
history before attempting that rollback.

### Contract and safety

- `accountId` must be a live, active GL in this tenant/unit. `accountName` is a
  verified server-derived snapshot; account number comes from the live GL.
- Optional `costCenterId` must be live and in this tenant. Cost centers are
  tenant-wide, not unit-owned. Null, empty string or Guid.Empty clears it.
  Existing cost-center CRUD already protects live budget references. The header
  stores a server-derived `cost_center_name` snapshot written from the live
  catalog on every create/update (cleared with the cost center); reads prefer the
  live catalog name and fall back to the stored snapshot if the catalog entry is
  unavailable. `costCenterName` is never client-editable. There is no
  organizational-unit dimension: `organizationUnitId` was dropped by migration
  049 and any such request field is rejected as unexpected.
- Dates are monthly bounds `YYYY-MM-01`, not arbitrary daily bounds. Both bound
  months are included; years 1900–2999; 1–60 periods. A supplied `details` array
  must contain exactly one entry for every month, no duplicates/extras/gaps.
  Month/year must be JSON integers. Both amounts are required on every line.
- Amounts are **decimal strings**, not JSON numbers: nonnegative, up to 14 integer
  and 6 fractional digits (`numeric(20,6)`). No exponent, sign, whitespace or
  leading-zero coercions. Maximum `99999999999999.999999`; SQL returns exact
  six-decimal strings. UI allocation, totals and percentages use BigInt-scaled
  micro-units, never Number-based monetary math. Equal allocation distributes
  residual micro-units without negative periods or changing the total. Percentage
  conversion rounds half up once at 6 decimals and rejects overflow.
- PUT may omit unchanged headers/details. Supplied details replace the **live**
  period set. If dates change, the resulting set must cover the new bounds.
  Retained period IDs/creation audit remain stable; removed periods are audited
  soft deletes. Re-added periods receive new IDs, never restore deleted rows.
- Header and all detail changes commit together; response follows the awaited
  commit callback. Validation, SQL and non-SQL failures explicitly roll back.
  Unit/header/selected GL/cost-center locks protect reference checks and writes.
  Scope-level unit locking serializes cooperating ledger mutations; there is no
  optimistic version token (concurrent edits are serialized, last writer wins).
- Budget workflow is `draft → submitted → approved → closed`. Preparers can
  submit drafts; tenant administrators approve or close them. The submitter cannot
  approve their own budget. Administrators may reject a submitted schedule only
  with a reason; rejection returns it to editable draft so it can be revised and
  resubmitted. Every transition (including rejection reason, actor and timestamp)
  is recorded in `gl_approval_events` and shown in the expanded schedule history.
  Submitted, approved and closed schedules are read-only. A live composite
  referencing a draft blocks edit and deletion. Client-supplied status is rejected;
  workflow actions are separate API operations. Approval requires
  `database/migrations/048_budget_approval.sql`.
- Client tenant IDs, header/detail UUIDs, display names, audit, role and deletion
  fields are rejected. Detail response IDs are read-only and must be omitted
  from writes. Reads filter both the live scoped parent and `details.is_deleted=false`;
  writes never manipulate previously deleted history.

The page includes unit selection, search/status/year filters, monthly expansion,
create/edit/copy/delete, exact allocations to either budget/revised amounts,
individual period entry and approved/closed prior-year copying with a percentage.
To apply prior-year amounts, choose the target GL account, cost center, begin/end
months, percentage and Budget/Revised allocation target, then click **Apply prior
year**. It copies the same month from the previous calendar year. A source must be
approved or closed and match the account and cost center in the selected
accounting unit; each target month must have exactly one source detail.
Draft/submitted budgets are ineligible; use the approval workflow above to
approve a source schedule. Missing and overlapping source months
are reported explicitly; reduce overlapping schedules or adjust the target
months/dimensions. Loading, mutation errors, cancellation, mobile scrolling and
readonly states are handled; no fake records or lookup fallbacks remain.

## Verification

- `npm --prefix frontend run typecheck`
- `npm --prefix frontend run build`
- `node --experimental-strip-types test/ledger/budget_amounts_test.mjs`
- `BUDGET_TEST_DATABASE_URL='...' JSONCPP_SOURCE_DIR='...' LIBPQ_LIB_DIR='...' bash test/budgets/run_pg.sh`
  (optional `BUDGET_TEST_SANITIZERS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'`).
  Requires a **disposable PostgreSQL database**; creates/drops `budget_test` schema.
  Runs actual migrations and production Budget/CostCenter services through the
  synchronous coroutine/libpq transport seam, including a real competing NOWAIT
  connection, rollback injection, exact precision and clean/history-conflict
  migration rollback checks.
- `BANK_BROWSER_DEPS='path-to-playwright-core-and-@sparticuz/chromium' node test/ledger/budgets_http_test.mjs`
  after a frontend build (platform Chromium libraries may need `LD_LIBRARY_PATH`).
  BFF/session/bearer/scope/error tests and optional real Chromium page CRUD use a
  strict mock upstream, **not a live Drogon/JWT deployment**.

The C++ service/controller also pass syntax checks against real Drogon 1.9.5,
Trantor and JsonCpp headers. These checks do not constitute a full backend link
or a deployed end-to-end smoke test.
