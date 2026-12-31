# Accounting Units

## Multi-business context (audit-firm model)

A tenant represents one firm; each accounting unit represents one client
business with independent books. The workspace keeps a single shared
`ledger-accounting-unit` state key, so every module (ledger, vouchers,
inventory, supply chain, documents, fleet, notifications) reads the same
active business:

- `SharedTopbar` renders a global **business switcher** listing the tenant's
  active units. It loads the catalog on mount (auto-selecting the first active
  unit), re-reads it each time the menu opens, and resets when the signed-in
  identity changes.
- The composable `useActiveBusiness()` (`frontend/app/composables/`) owns the
  shared state plus `loadBusinesses`/`ensureBusiness`/`selectBusiness`. The
  selected unit is cached in browser local storage under a key scoped to the
  signed-in tenant/user (`businessdesk.ledger-accounting-unit:<accountId>:<user>`),
  so a page reload restores the user's preferred unit. On load,
  `ensureBusiness` revalidates the cached id against the user's allowed,
  active catalog and falls back to the first allowed unit (rewriting the
  cache) when it is missing, inactive, or no longer permitted.
- Backend, `unit_guard::activeUnitOwned` (`domain_services/shared/AccountingUnitGuard.*`)
  resolves an `accountingUnitId` to a live, active unit of the JWT tenant.
  Every module API that accepts a unit must run it through this guard before
  using the value — document management and the reconciliation journal
  preview/job start enforce it; the GL services already performed equivalent
  checks inline. The guard is covered by `test/users/unit_guard_test.cc` and
  `test/dm/service_test.cc` (unknown and foreign-tenant units return 404).

The standalone **Accounting Units** sidebar entry opens `/ledger/accounting-units`.
The page uses live backend data (no demo fallback), with search, pagination, create,
detail loading for edit, activation/deactivation, and confirmed soft deletion.
Account Heads links to this page when no active units are available.

## Per-business schema promotion (Phase 2)

Three migrations split tenant-shared sequences and history along business lines
while leaving company profile and administration tenant-wide:

- **`048_multi_business_system_numbers.sql`** — `core_unit_system_counters`
  holds one counter per (tenant, business, system-number definition).
  Definitions (format, prefix, suffix, padding) stay tenant-wide so
  administration and template sync remain single-place; allocation no longer
  reads `core_system_numbers.last_no` directly for the journal/voucher keys.
  Existing businesses are backfilled from the definition's high-water mark so
  numbers issued before the migration are never reissued, and allocation keeps
  refreshing that mark for the admin screen. Keys on counters:
  `journal-batch-id`, `gl-voucher-batch-id`, `gl-receipt-voucher-id`
  (`JournalService` previews with `peekUnitNumber` and commits with the unit
  row locked; `SupplierVoucherService` reserves atomically). Counters are
  deliberately absent from `core_tenant_reset_registry` — per-business
  reset/archive (Phase 3) decides their fate. `supplier-account-id` stays on
  the tenant counter because suppliers are tenant-shared master data.
- **`049_multi_business_customer_numbers.sql`** — `uq_customer_number`
  becomes `(tenant_id, accounting_unit_id, lower(btrim(account_number)))`, so
  each business issues its own `C-0001`. The index keeps its original name.
- **`050_multi_business_reconciliation_history.sql`** — saved activities gain
  a nullable `accounting_unit_id`, backfilled from stored payloads that carry
  journal metadata, plus a list index. No foreign key: history is immutable
  audit data. `ReconciliationHistoryService::save` validates the stamp through
  the unit guard; `list` filters by the active business while keeping legacy
  unstamped rows visible in every business view.

Still tenant-shared by design (unit-anchored where it matters): suppliers and
their defaults, supplier/customer groups, cost centers, and the inventory
catalog. Their transactions are unit-scoped through vouchers, journal lines
and warehouses; per-business catalogs remain a possible later promotion.

## Business provisioning, archive and unit reset (Phase 3)

Provisioning, archive and per-business reset complete the multi-business
rollout. The company profile deliberately stays tenant-wide (see the
multi-business context section): creating, archiving or resetting a business
never touches `core_company_profiles`.

### Provisioning wizard

`POST /api/v1/ledger/accounting-units/provision` creates the unit and seeds it
in **one transaction** — any failure rolls the whole operation back, so no
half-built business exists. The body is the standard unit object plus an
optional `seed`:

```json
{
  "code": "CLIENT-01",
  "name": "Kwame Trading Ltd",
  "baseCurrencyId": "a0000000-0000-4000-8000-000000000002",
  "timeZone": "Africa/Accra",
  "fiscalYearStartMonth": 1,
  "isActive": true,
  "seed": { "sourceUnitId": "", "chart": "starter", "fiscalYears": [2026] }
}
```

- `chart` is `starter`, `clone` or `none`; the default is `clone` when
  `sourceUnitId` is given and `starter` otherwise. `clone` without a source is
  a validation error.
- `sourceUnitId` must be a live unit of the same tenant and never the new unit
  itself.
- `fiscalYears` is 1–5 integers between 2000 and 2100; omitted means the
  current calendar year.
- Success returns 201 with `result.seed`: chart counts, created period count
  and `systemNumbers` (`ready` or `missing`).

**Starter chart** (`BusinessProvisioningService::starterChart`) mirrors
`frontend/app/features/ledger/setup-data.ts`: 8 groups (5 roots + 3
branches), 11 controls (8 top level plus Cash on hand, Bank accounts and Tax
payables nested under their parents) and 8 posting accounts (1000, 1010, 1100,
2000, 3000, 4000, 5000, 5100) denominated in the unit's base currency with
`allow_manual_posting=true`.

**Clone chart** copies groups, controls, accounts, bank accounts and imprest
categories through a transaction-scoped TEMP table `provision_clone_map`
(`ON COMMIT DROP`); every reference remaps through the map and references that
no longer resolve become NULL rather than leaking across businesses.
`gl_default_accounts` is copied once per unit with all 37 reference columns
remapped (plus `vat_rate`). Balances are never copied — a cloned business
starts at zero.

**Periods**: 12 monthly rows per requested fiscal year aligned to the unit's
`fiscal_year_start_month`, guarded by `NOT EXISTS`, status `open`; every new
period also gets a `created`/`open` event with reason "Provisioned with
business setup".

**System numbers** are reported, not created: unless the tenant has all three
live keys (`journal-batch-id`, `gl-voucher-batch-id`,
`gl-receipt-voucher-id`), the seed returns `systemNumbers: "missing"` and the
wizard shows a warning — number templates remain a host-admin sync.

The wizard UI is `frontend/app/pages/ledger/accounting-units/provision.vue`
(four steps: details, chart, periods, review) reached from the "Provision
business" button on the Accounting Units page. The BFF route is
`server/api/ledger/accounting-units/provision.post.ts`, validated by
`validateProvisionBody`.

### Archive

`POST /api/v1/ledger/accounting-units/{id}/archive` freezes a business for
audit: every open period is closed (`close_reason='Business archived'`,
`version+1`, stamped `closed_by`), each closure writes a `closed` period
event, and `core_accounting_units.is_active` becomes false — all in one
transaction. History and reports stay readable; resuming is deliberate
(reactivate the unit, then reopen periods). The row action appears only for
active units.

### Unit-scoped reset

`POST /api/v1/preferences/unit-reset/preview` and
`POST /api/v1/preferences/unit-reset/execute` (admin only, same-origin, same
bcrypt reauthentication and 5-attempts/15-minute rate limit as the tenant
reset) wipe one business while firm-shared data survives:

- Exact field sets: preview takes `{accountingUnitId}`; execute takes
  `{accountingUnitId, password, confirmation, reason}`. The confirmation is
  the typed **unit code**, not the id.
- Scope is every `core_tenant_reset_registry` table that carries
  `accounting_unit_id`, ordered by FK dependency depth computed from
  `pg_constraint` (self-references excluded, cycle-guarded), deleted with
  `DELETE FROM ONLY` after an identifier re-check.
- `core_unit_system_counters` and `gl_supplier_voucher_sequences` are cleared
  explicitly: they are unit-scoped but deliberately outside the registry.
- The reset is **blocked** when a unit-scoped table exists that the registry
  does not know (the unit row itself and the two explicit tables are exempt),
  reported as a 409 with the offending table names.
- Failed attempts log `{"scope":"unit"}` details to
  `core_tenant_reset_events`; completion logs `deletedRows`, per-table counts,
  counter and sequence totals.

The UI is the "Reset one business" card on the Preferences page: pick a
business, preview the table list and row counts, then confirm with the unit
code, password and a reason.

## Unit-level user permissions (Phase 4)

Optional per-business access control, modelled directly on the cost-center
permission feature (migration 044 + `isCostCenterAllowed`): a business may
carry an allow-list of users, and the same rule applies everywhere.

**Rule.** A business with no rows in `user_accounting_units` is
**unrestricted** — every tenant user may work in it (today's behaviour, so the
feature is opt-in). A business with one or more rows is **restricted to
exactly those users**; an empty user id is denied on a restricted business.
The pure rule lives in `frontend/app/features/ledger/unit-permissions.ts`
(`isBusinessAllowed`), a line-for-line sibling of `isCostCenterAllowed`.

**Schema — migration `051_multi_business_unit_permissions.sql`:**
`user_accounting_units (tenant_id, accounting_unit_id, user_id,
created_by_user_id, created_at)` with PK `(tenant_id, accounting_unit_id,
user_id)`, composite FK to `core_accounting_units (tenant_id, id)`, FK to
`users (id)` and a `(tenant_id, user_id)` index. The table is inserted into
`core_tenant_reset_registry`, so the per-business reset picks it up
automatically (it carries `accounting_unit_id`) and the tenant reset FK
closure covers it; the down migration unregisters and drops it.

**Managing grants.** `AccountingUnitService` gains three operations behind the
existing controller:

| Method | Path after `/api/v1/ledger` | Result |
| --- | --- | --- |
| GET | `/accounting-units/users` | Tenant user catalogue for the picker |
| GET | `/accounting-units/{id}/permissions` | `{unitId,unitCode,unitName,allowedUserIds,users}` |
| PUT/POST | `/accounting-units/{id}/permissions` | Replaces the allow-list (200) |

`set_permissions` accepts exactly `{allowedUserIds: uuid[]}` (deduplicated),
verifies every id is a live user of the tenant, then deletes and re-inserts
the rows in the caller's transaction. The read-only operations run outside the
write transaction and take no `FOR UPDATE` lock. The Nuxt routes are
`server/api/ledger/accounting-units/users.get.ts` and
`[id]/permissions.get.{get,put}.ts` with `validatePermissionsBody`. The
Accounting Units screen shows a shield action per row, a "N users" badge on
restricted businesses, and a search/select-all dialog mirroring the cost-center
permissions modal; an empty selection means the business stays open.

**Enforcement.**

- *Guard:* `unit_guard::activeUnitOwned` gained a four-argument overload that
  chains `unitPermittedFor` (one `EXISTS`/`EXISTS` round trip). All four Phase
  1 call sites (DM, reconciliation history/job, reconciliation controller)
  now pass the signed-in user, so module APIs reject a restricted business.
- *Transaction writes:* `JournalService` and `SupplierVoucherService` run
  `unitPermittedFor` right after their existing active-unit check and fail
  with `forbidden` → HTTP 403: "You do not have permission to post to this
  business." — the exact cost-center denial pattern.
- *Switcher:* `useActiveBusiness` stores the raw catalogue and exposes
  `businesses` as a computed list filtered by `isBusinessAllowed` and the
  current user; `ensureBusiness` re-selects an allowed business when the
  active one becomes restricted and `selectBusiness` refuses restricted ids.
  The unit list API attaches `allowedUserIds` per row (`GlService`).
- *Pages:* the journal editor and voucher editor filter their business
  selectors through `isBusinessAllowed`, validate the active business in
  their issue/validation lists (save is blocked with the same message), and
  reject a restricted deep-linked unit.

Unit permissions never touch the company profile, roles or tenant-level
module permissions (`gl.accounting_units.manage` still gates management UIs);
they only narrow which businesses a user can select and post to.

## Authentication and transport

All routes below are registered by `AccountingUnitController` and protected by
`TenantJwtAuthFilter`. Tenant and audit actor come only from verified JWT identity.
Requests must include `Authorization: Bearer <tenant access token>` when calling
Drogon directly. Caller-supplied tenant/audit properties are rejected.

The browser calls same-origin `/api/ledger/...` Nuxt routes. Nuxt verifies the
HttpOnly session and forwards the bearer token to the corresponding backend
`/api/v1/ledger/...` route. Mutations enforce the existing same-origin check;
responses are `no-store`, and database details are not exposed. Configure
`NUXT_LEDGER_API_BASE_URL`, or use the existing `NUXT_AUTH_API_BASE_URL` fallback.

## Backend endpoints

| Method | Path after `/api/v1/ledger` | Result |
| --- | --- | --- |
| GET | `/accounting-unit-currencies` | Active, nondeleted currency catalog: `{id,code,name}[]` |
| GET | `/accounting-units` | `{data,totalCount,pageNo,pageSize,totalPages,...}` |
| GET | `/accounting-units/{id}` | Single tenant-owned, nondeleted unit |
| POST | `/accounting-units` | Created unit (201) |
| PUT | `/accounting-units/{id}` | Updated unit |
| DELETE | `/accounting-units/{id}` | `{id,deleted:true}` |
| POST | `/accounting-units/provision` | Create + seed unit in one transaction (201, `seed` in result) |
| POST | `/accounting-units/{id}/archive` | Close open periods and deactivate the unit |
| GET | `/accounting-units/users` | Tenant users for the business-permissions picker |
| GET | `/accounting-units/{id}/permissions` | `{unitId,unitCode,unitName,allowedUserIds,users}` |
| PUT | `/accounting-units/{id}/permissions` | Replace the business' user allow-list |

Backend responses use the standard `{success,result,error}` envelope; Nuxt unwraps
`result`. Lists accept `pageNo` (default 1), `pageSize` (default 20, maximum 200),
and `query` (code/name search). Inactive units remain visible for management;
soft-deleted units are excluded from lists, reads, edits, and deletes.

POST and PUT require the same full editable object:

```json
{
  "code": "HQ",
  "name": "Head office",
  "baseCurrencyId": "a0000000-0000-4000-8000-000000000002",
  "timeZone": "Africa/Accra",
  "fiscalYearStartMonth": 1,
  "isActive": true
}
```

Replace the example currency UUID with an actual active currency catalog ID.
Code/name/time zone are trimmed; backend length limits are 40/160/80 bytes.
Currency must be active and nondeleted. Fiscal month must be an integer 1–12,
active status a boolean, and time zone recognized by PostgreSQL's time-zone
catalog. Nuxt also checks the time zone with `Intl.DateTimeFormat`.

Unit codes are unique within a tenant. The existing database constraint retains
code reservations even after soft deletion. No schema migration is needed.

Writes execute inside a transaction and await commit before reporting success.
Updates/deletes lock the selected tenant-owned live unit. Create/update/delete
stamp audit identity. Delete sets both `isDeleted=true` and `isActive=false`.
Live account heads, controls, accounts, accounting periods, bank accounts, and
any account balances block deletion; the same dependencies prevent base-currency
changes. Deactivation is allowed without deleting existing ledger data and removes
the unit from the active choices for Account Heads. Existing legacy GL writers do
not all acquire this unit lock; these tests do not prove cross-writer concurrency.

Validation returns 400, unauthenticated access 401, unavailable tenant-owned live
records 404, duplicate/dependency conflicts 409, and unavailable database/failed
commit 503. The Nuxt UI displays sanitized errors.

Unit reset lives under `/api/v1/preferences/unit-reset/preview|execute`
(preferences prefix, not the ledger prefix) and follows the same status-code
mapping, plus 404 for an unknown business and 429 for rate limiting.

## Verification

- `npm --prefix frontend run typecheck`
- `npm --prefix frontend run build`
- `node test/ledger/account_heads_http_test.mjs` covers both Account Heads and
  Accounting Units through built Nuxt with a strict mock upstream, including
  bearer forwarding on all six unit routes, validation, and origin protection.
- `JSONCPP_SOURCE_DIR=... OPENSSL_SOURCE_DIR=... bash test/users/run.sh` includes
  `accounting_unit_service_test.cc`: CRUD, tenant isolation, live-record filters,
  audit stamping, dependency guards, validation, sanitized failures, and commit
  failure. This uses the ORM seam and real crypto, not live PostgreSQL.
- `node test/system_numbers/unit_numbering_sql_test.mjs` checks the Phase 2
  migrations (atomicity, counter constraints/backfill, customer index,
  history stamp) and that `JournalService`, `SupplierVoucherService`,
  `SystemNumberService` and the reconciliation history service/controller
  consume the new structures.
- `node test/ledger/provision_reset_test.mjs` reads the Phase 3 sources and
  UI: clone/starter/period/system-number SQL shape (including placeholder
  counts per starter statement), provision/archive branches and routes,
  unit-reset validation, depth ordering and explicit counter/sequence clears,
  wizard/BFF/preferences wiring, and starter-chart parity with
  `setup-data.ts`.
- `JSONCPP_SOURCE_DIR=... OPENSSL_SOURCE_DIR=... bash test/users/run.sh` now
  links `BusinessProvisioningService.cc` alongside the unit service (969
  checks).
- `node test/ledger/unit_permissions_test.mjs` covers Phase 4: the
  `isBusinessAllowed` rule, migration 051 (table, keys, registry, down), the
  guard overloads and all four call sites passing the user, journal/voucher
  denials, the three permission operations, controller/BFF routes and
  validation, switcher filtering, journal/voucher page enforcement, the
  Accounting Units permissions dialog, and the guard harness cases.
- Changed backend sources were syntax-checked against Drogon 1.9.5 headers;
  the Phase 2 sources were additionally syntax-checked against Drogon 1.9.14.

A running PostgreSQL/Drogon deployment has not been exercised by these tests.
