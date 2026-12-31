# Employee biodata

## Install

Employee biodata uses the shared business and payroll-setup schema. Apply the
existing migrations through `062_payroll_grade_notch_drop_numerical_order.sql`,
then apply `063_employee_biodata_payroll_setup.sql` and
`064_employee_biodata_optional_classifications.sql`:

```sh
psql "$DATABASE_URL" -v ON_ERROR_STOP=1 -f database/migrations/063_employee_biodata_payroll_setup.sql
psql "$DATABASE_URL" -v ON_ERROR_STOP=1 -f database/migrations/064_employee_biodata_optional_classifications.sql
psql "$DATABASE_URL" -v ON_ERROR_STOP=1 -f database/seeds/002_employee_biodata_demo.sql
```

These scripts are **not automatically executed against your application
database**. Migration 019 created the original employee table; migration 063
adapts it to the shared departments and payroll setup catalogs, and migration
064 makes the classification references optional. The matching down migrations
reverse those adaptations in reverse order.

The optional seed inserts **five synthetic employees** only for tenant
`c6988bed-87d6-4058-ab95-5a833c27d513`. That tenant, an active accounting unit,
and an active tenant user must already exist; otherwise the seed fails and rolls
back. It does not create tenants/users, reset passwords, enable subscriptions,
or overwrite existing employees. Reruns preserve edits and do not resurrect
deleted fixture records.
Demo identifiers are `DEMO-EMP-001` through `DEMO-EMP-005`. New demo employees
intentionally have no payroll status; assign one from the tenant's payroll
status catalog. Government, insurance and licence IDs/medical issues are
intentionally not fabricated. API mutations always stamp the authenticated
actor.

## Schema and adaptations

`hr_employee_biodata` retains its UUID primary key, tenant scope, audit fields,
soft deletion and optimistic `version`. The internal nullable `user_id` link is
retained for HR/auth integration and is not an editable or public API field.
Linked users must be non-deleted, non-host users of the current tenant, and the
same tenant user can have only one live employee record.

Migration 063 removes these eight public identity/licence columns:

- `tax_identification_no`
- `national_identification_no`
- `national_health_insurance_no`
- `driver_license_no`
- `driver_license_issue_date`
- `driver_license_expiry_date`
- `identity_type`
- `identity_no`

Their corresponding camelCase fields are also absent from the editable API
whitelist and frontend form. The internal `user_id` column is deliberately not
one of the removed fields.

Departments, categories, salary grades, salary notches, ranks and employee
statuses are now references to the shared setup tables. The selected reference
must belong to both the authenticated tenant and the selected accounting unit.
A salary notch must additionally belong to the selected salary grade when a
notch is selected; the UI filters notches by grade and the service enforces the
relationship again on write. Department/category/grade/notch/rank are optional
for new and changed records and can be left unassigned. Migration 064 removes
the required-classification checks. Existing legacy rows can remain readable
with unmapped references; the reference foreign keys remain `NOT VALID` so
migration does not invent mappings for historical data.

`status` is now a **nullable payroll-setup UUID**, not an integer enum. Legacy
integer values are copied to `hr_employee_status_archive` before the column is
converted, and legacy employee rows receive `NULL` rather than guessing a payroll
status. A status name is derived from the scoped setup row when one is assigned.
The archive is retained for rollback/audit; it is not a second public status
API.

Date-only employee dates use PostgreSQL `date` / ISO `YYYY-MM-DD` (1900–2999).
Birth cannot be in the future and appointment cannot precede birth. Height and
weight are exact decimal strings (three fractional digits, 0–3 metres and
0–1000 kg). Medical limit is an exact non-negative `numeric(20,6)` string, not a
JavaScript floating-point amount. Leave entitlement is an integer 0–366.
Languages, interests and health issues are JSONB string arrays: maximum 50
items, each 1–200 characters. The form accepts one item per line.

Provided text lengths are enforced, including 20-character identifiers and
100-character emails. A photo stores a relative path or HTTPS URL (350
characters), **not an upload**. The directory never loads third-party employee
images.

Employee identifiers are case-insensitively unique within a tenant and accounting
unit and remain reserved after ordinary soft deletion. Confirmed tenant
initialization/reset can remove employee business rows through the existing
reviewed registry.

New/changed voucher and imprest employee links have tenant-scoped foreign keys
and a live-employee check with row locking. Constraints are `NOT VALID` for
existing legacy links: historical rows are not rewritten. A live voucher/imprest
prevents normal employee deletion or identifier change. Existing voucher posting
is unchanged; **employee payment voucher posting is not implemented by this
task**.

## Employee ID numbering

Tenant System numbers contains one live `employee-id` definition in the
`HumanResource` module (`module_id=9`). Its prefix, suffix, padding and
`{PREFIX}{NO}{SUFFIX}` format remain administrator-configurable. Migration 063
adds a neutral host definition only when none exists, then copies it to tenants
without a live definition; existing administrator formats are not overwritten.
An archived copy of the same host template is revived rather than hidden by the
copy uniqueness index, and its custom format is preserved. Rollback restores the
copy's prior archived state and audit timestamps.

`GET /api/v1/shared/employees/next-number?accountingUnitId=...` previews the next
identifier without inserting or incrementing a counter. The create form displays
this value as a read-only preview. On save, the form sends a blank identifier so
the service allocates in the employee create transaction. The per-business
counter is initialized once from the tenant definition high-water mark, then
incremented atomically. A failed employee insert or commit rolls back the
allocation. Manual identifiers from older API clients remain supported, but the
read-only directory form does not use them.

The numbering migration tracks only definitions it inserted, plus the prior
state of any archived copy it revived. Its down migration removes only inserted
definitions and their counters, restores revived copies to their archived state,
and preserves pre-existing administrator definitions and counters. Rolling back
also restores
archived legacy integer statuses; UUID statuses assigned after migration 063
cannot be mapped back to an integer and become the legacy default `0`.

## API and access

All C++ routes use `TenantJwtAuthFilter`, live tenant/user checks and no-store
responses. Tenant/user/audit scope never comes from JSON. Host identities are not
accepted. These shared records do not require buying a second HR subscription
when used by Ledger or Payroll; their normal workspace gates remain unchanged.

| Method | C++ route | Purpose |
| --- | --- | --- |
| GET | `/api/v1/shared/employees` | Search/paginated minimal directory |
| GET | `/api/v1/shared/employees/{id}` | Full editable biodata and audit stamps |
| POST | `/api/v1/shared/employees` | Create |
| PUT | `/api/v1/shared/employees/{id}` | Full replacement with `version` |
| DELETE | `/api/v1/shared/employees/{id}` | Soft delete, JSON `{ "version": n }` |
| GET | `/api/v1/shared/employees/options` | Minimal payee identities for vouchers |
| GET | `/api/v1/shared/employees/next-number` | Non-consuming Employee ID preview |

List/options query: `pageNo` (1–1,000,000), `pageSize` (1–100, default 20),
`query` (max 200 characters, literal case-insensitive identifier/name/department
search), and the required `accountingUnitId`. List responses return
`{ data, totalCount }`; directory also returns `capabilities.canWrite`. Stable
order is last name, first name, UUID. Options contain employee UUID, identifier,
name, nullable UUID status/status name and accounting-unit scope only.

Full CRUD is restricted to **tenant administrators** or current role grants:
`employees.read` grants directory/detail, `employees.write` grants read/write,
and `employees.manage` / `*` grant both. Previewing an Employee ID requires write
permission. UI hides create/edit/delete for read-only roles; the backend
independently rechecks. Ordinary live tenant users can access **options only**.
No birth date, contact, tax, national ID, medical/health or internal user-link
data is exposed there. Directory responses also omit personal/medical fields;
restricted detail responses contain the full record.

Create/update JSON uses camelCase (`employeeIdentifier`, `firstName`, etc.; see
`EmployeeFields.h` / frontend `fields.ts`). First/last name, birth and appointment
dates and the required setup references are required. Optional fields default to
empty text, null UUIDs, empty arrays and zero numeric values. PUT is a
**replacement**, not PATCH: submit every editable field to preserve it. Unknown
or server-owned fields are rejected, including client `tenantId`, `id`, audit
fields, `userId` and arbitrary version on create. PUT/DELETE require a valid
current version; conflicts return 409. Audit timestamps/actors and versions are
updated atomically, and successful mutations are reported only after commit
confirmation. Other errors are 400 validation, 401 sign-in, 403 permission, 404
unavailable/cross-tenant/deleted, and 503 infrastructure/configuration. Raw
database errors/PII are not returned by the employee service.

Nuxt BFF mirrors these at `/api/shared/employees`, including
`/api/shared/employees/next-number`, forwarding the tenant bearer from the
httpOnly session cookie on **every request**, including DELETE bodies. Writes
enforce same-origin checks; automatic retries/caching are disabled.

## Frontend

- Ledger → Shared config → **Employees**:
  `/ledger/shared-config/employees`.
- Payroll → People → **Employee Bio Data**:
  `/payroll/people/employee-bio-data` (uses the same connected directory).

Both use the same connected directory, search/pagination, three-step
create/view/edit form, delete confirmation, busy/error/empty states and
design-system controls. Employee ID is read-only in create, view and edit modes;
create shows a non-consuming preview and save performs the transactional
allocation. Private form state is cleared on close, unmount or identity change;
stale async responses cannot populate a different tenant's session. No demo
employee fallback is used by these screens.

## Verification

```sh
EMPLOYEE_TEST_DATABASE_URL='postgresql://…/disposable_test_db' \
EMPLOYEE_TEST_DEPS=/path/to/test-deps \
JSONCPP_SOURCE_DIR=/path/to/amalgamated-jsoncpp \
LIBPQ_LIB_DIR=/path/to/libpq \
EMPLOYEE_TEST_SANITIZERS='-fsanitize=address,undefined -fno-omit-frame-pointer -g' \
 bash test/employees/run_pg.sh
npm --prefix frontend run typecheck
npm --prefix frontend run build
EMPLOYEE_TEST_DEPS=/path/to/test-deps node --experimental-strip-types test/employees/browser_test.mjs
node test/vouchers/employee_options_test.mjs
```

The PostgreSQL suite uses actual migrations/SQL/transactions with the existing
synchronous Drogon transport seam; role ORM fixtures exercise the production
permission resolver. It covers migration up/down/up, legacy status archiving,
scoped references, notch/grade validation, internal-link preservation, CRUD,
permissions and numbering rollback. Browser tests use actual Chromium + built
Nuxt/BFF with a controlled authenticated upstream, **not a deployed C++ HTTP
server**. Browser dependencies are `playwright-core` and
`@sparticuz/chromium`; PostgreSQL setup needs `pg`. Keep test dependencies and
artifacts outside Git. Tests create/drop an `employees_test` schema: use a
disposable database only.
