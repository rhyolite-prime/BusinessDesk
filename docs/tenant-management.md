# Tenant provisioning and bootstrap

## First-install seed

The existing PostgreSQL identity schema (`tenants`, audited `users`, and `roles`)
from which the checked-in models were generated must already be installed. The
ledger-only migration `001_create_ledger_schema.sql` does not create these identity
tables. This seed does not invent or overwrite an existing production schema.

1. Apply `database/migrations/002_tenant_live_uniqueness.sql`. It adds live,
   case-insensitive tenancy-name uniqueness and per-tenant username/email indexes.
   Resolve any existing duplicates first. Existing global uniqueness constraints
   are not silently removed; a global `username` constraint is incompatible with
   every tenant having an `admin` user and must be reviewed by the schema owner.
2. Choose a strong host password. Produce a bcrypt hash with cost 12 or higher,
   e.g. with Python's `bcrypt` package (password is prompted, not stored in code):

   ```sh
   python3 -c 'import bcrypt,getpass; print(bcrypt.hashpw(getpass.getpass("Host password: ").encode(), bcrypt.gensalt(rounds=12)).decode())'
   ```

3. Open `psql -X` against the application database and supply the seed variables:

   ```text
   \prompt 'Host admin email: ' host_admin_email
   \prompt 'Host admin bcrypt hash: ' host_admin_password_hash
   \i database/seeds/001_default_host.sql
   ```
```text

psql -d BusinessDesk \      
     -v host_admin_email="'admin@db720.com'" \  
     -v host_admin_password_hash="'$2a$12$q1xd0d4YT6FLilU874GZ4.pYHXwCFkUOfGuImx3vnMQzF7dECGk0e'" \
     -f 001_default_host.sql
```
   Avoid committing these values or passing a plaintext password in shell arguments.
   This is a **first-install-only** script: three plain inserts and two audit
   updates run inside one transaction. It does not validate the email/hash format;
   supply a valid email and bcrypt hash generated as above. There are no procedural
   checks, advisory locks, or `ON CONFLICT` clauses. A duplicate key (including a
   rerun) fails and rolls back rather than overwriting existing accounts. If run
   through an interactive psql session and an error leaves the transaction aborted,
   issue `ROLLBACK;` before continuing. Required tenant fields are explicit so the
   seed does not depend on subscription-column defaults.

The reserved identities are shared with `constants/TenantConstants.h`:

| Record | UUID |
|---|---|
| Default host tenant (`tenancyName=host`) | `00000000-0000-4000-8000-000000000001` |
| Host admin (`firstName=admin`, `lastName=admin`, `username=admin`) | `00000000-0000-4000-8000-000000000002` |
| Host tenant-management role | `00000000-0000-4000-8000-000000000003` |

Configure a strong `custom_config.JwtBearer.JwtSecurityKey` before starting the
application; the checked-in blank value intentionally prevents token issuance.
Sign in through `POST /api/v1/auth/host-login`:

```json
{"usernameOrEmail":"admin","password":"your-operator-chosen-password"}
```

Do **not** supply `accountId` for host login. The host user belongs to the default
tenant in the database but receives **host-scoped claims**, not tenant claims.
Legacy NULL-tenant host accounts remain supported. The seeded host role grants
`tenants.read`, `tenants.create`, `tenants.update`, `tenants.activate`, and
`tenants.delete`, plus `users.manage` for the host-user API. Existing installations
should apply `003_bootstrap_host_user_management.sql` and sign in again (do not
rerun the first-install seed). Tenant users cannot authenticate as hosts. The default host
tenant cannot be changed, deactivated, or deleted through these endpoints.

## Endpoints

Every endpoint uses `HostJwtAuthFilter` and requires the indicated permission
(or `tenants.manage`). Send `Authorization: Bearer <host-token>`.

| Method | Path | Permission |
|---|---|---|
| GET | `/api/v1/tenants?pageNo=1&pageSize=20&query=Rhyolite` | `tenants.read` |
| GET | `/api/v1/tenants/{id}` | `tenants.read` |
| POST | `/api/v1/tenants` | `tenants.create` |
| POST | `/api/v1/host/tenant-onboarding` | `tenants.create` |
| PUT | `/api/v1/tenants/{id}` | `tenants.update` |
| POST | `/api/v1/tenants/{id}/activate` | `tenants.activate` |
| POST | `/api/v1/tenants/{id}/deactivate` | `tenants.activate` |
| DELETE | `/api/v1/tenants/{id}` | `tenants.delete` |

`OPTIONS` preflights return 204. Pagination is 1-based; page size is capped at 200.
All bodies use the existing `BaseApiResponse` envelope. Successful create returns
201; validation/authorization/missing/conflict failures use 400/403/404/409. Database
or internal failures return 500 without SQL, connection strings or credentials;
a missing account-onboarding schema returns 503 with a migration instruction.

## Company currency prerequisite

Apply existing migration `008_company_profiles.sql` (and its predecessors) before
using host tenant creation. Provisioning now initializes the company profile in
the same atomic statement as the tenant, role, administrator and system-number
copies. There is no new migration and no automatic currency guess/backfill for
existing tenants. Configure existing tenant profiles with an active currency.
The plain-insert first-install host seed is unchanged.

The existing permission-protected host management API is the tenant-creation
flow; the retired self-signup screen does not provision tenants. Select a
`defaultCurrencyId` from the global Shared Config catalog when calling it.
Tenant update does not accept currency changes: use Company Profile settings,
and reconcile existing ledger/unit currency configuration before transacting.

## Create

```json
{
  "tenancyName": "RhyolitePrimeLtd",
  "name": "RhyolitePrimeLtd",
  "adminEmailAddress": "kwabenaimhotep@gmail.com",
  "defaultCurrencyId": "40000000-0000-4000-8000-000000000001",
  "connectionString": null
}
```

`tenancyName` accepts 1–64 ASCII letters, digits, `_` or `-`; `host` is reserved.
`name` is required and at most 128 characters. A valid `adminEmailAddress` is
required and normalized to lowercase. `defaultCurrencyId` is required on creation
and must identify a live active currency in Shared Config (replace the example
UUID with a real catalog ID). Missing, malformed, inactive or deleted currencies
are rejected without provisioning any tenant records. `connectionString` is optional/null or a
string of at most 1024 characters. It is stored as metadata; this endpoint does
not create a separate database or switch the application's shared DB connection.

A single atomic PostgreSQL statement creates:
- An active, live, audited tenant.
- A tenant-specific administrator role populated from the configured
  `custom_config.AdminPermissions` system names (including sub-permissions).
- Its first active, unlocked administrator: first name **admin**, last name
  **admin**, username **admin**, the supplied email, tenant-admin=true and
  host-admin=false. User creation auditing records the host actor.

- A company profile whose `company_name` is the supplied tenant `name`, `email`
  is the normalized `adminEmailAddress`, and `default_currency_id` is the supplied
  `defaultCurrencyId`. Its creation audit records the authenticated host actor.
- Tenant-owned copies of live host system-number templates.

If any insert fails (including company profile creation), the entire statement
rolls back. No orphan tenant or role is retained.
Concurrent duplicate names are protected by the database index and return 409.

The payload deliberately has no password. A cryptographically random 24-character
password is generated, bcrypt-hashed at cost 12, and returned **once** as
`result.temporaryPassword` along with `id`, `tenancyName`, `name`, `adminUserId`,
`adminUsername`, `adminEmailAddress` and `defaultCurrencyId`. Deliver it securely to the administrator;
it is not emailed automatically. It is never returned by list/get/update. Responses
are `Cache-Control: no-store`; ensure proxies/APM do not log provisioning responses.
There is no forced-password-change column/workflow yet; rotate the password via
trusted user-management tooling before normal use. No shared fallback password is
shipped in `UserDto`, so ordinary user updates cannot silently reset passwords.

The new admin signs in at `POST /api/v1/auth/tenant-login` with:

```json
{
  "accountId": "RhyolitePrimeLtd",
  "usernameOrEmail": "admin",
  "password": "the-one-time-provisioning-response-password"
}
```

Use the returned tenancy-name spelling for `accountId` (tenant lookup is exact).
Configure `AdminPermissions` before provisioning: existing roles are snapshots,
not automatically broadened when configuration later changes.

## Host wizard onboarding

Host → Tenants → **Onboard tenant** uses the progressive wizard at
`/host/tenants/onboard`. Its Nuxt proxy is `POST /api/host/tenants/onboard`; the
proxy forwards to `POST /api/v1/host/tenant-onboarding` with the host bearer
token. The original `POST /api/v1/tenants` endpoint remains available for
clients that only need base provisioning.

The onboarding body contains the same tenant fields as **Create**, plus an
`account` object using the account-update schema:

```json
{
  "tenancyName": "RhyolitePrimeLtd",
  "name": "RhyolitePrimeLtd",
  "adminEmailAddress": "admin@example.com",
  "defaultCurrencyId": "40000000-0000-4000-8000-000000000001",
  "account": {
    "version": 1,
    "name": "RhyolitePrimeLtd",
    "country": "GH",
    "isActive": true,
    "requireTwoFactorAuth": false,
    "modules": {
      "gl": {
        "enabled": true,
        "startDate": null,
        "endDate": null,
        "fee": "125.00",
        "billingCycle": "monthly",
        "nextRenewalDate": null
      }
    },
    "billing": {
      "currencyId": "40000000-0000-4000-8000-000000000001",
      "email": "billing@example.com",
      "phone": "",
      "paymentMethod": "invoice"
    }
  }
}
```

The example is illustrative: `modules` must contain **all fifteen** supported
module keys, each with `{enabled,startDate,endDate,fee,billingCycle,nextRenewalDate}`.
The account name must match the tenant name and a new account starts at version
1. Billing and module validation are the same as for the existing account PUT;
see `tenant-accounts.md` for cycles, decimal fees, dates and payment methods.
Apply migrations `018_tenant_accounts.sql` and `040_fleet_workshop_subscription.sql`
before using this flow.

The tenant, role, administrator, company profile, system-number copies, selected
module terms, billing profile and account audit event commit in **one
transaction**. Validation or commit failure rolls back the whole onboarding and
does not return a temporary password. Success returns the usual one-time
`result.temporaryPassword` and identifiers, plus the saved account in
`result.account`. As with base creation, the password is shown once and responses
are `Cache-Control: no-store`.

## Update, status and deletion

PUT supports partial updates of the same four fields. Omitted values are preserved;
explicit `connectionString: null` clears it. Updating `adminEmailAddress` changes
the oldest **live tenant-admin** account's email and auditing, not its password,
username, names or role. If no live admin remains, the request fails without
partially updating the tenant. Admin-email failure rolls back the tenant update.

Tenant creation/modification/deletion audit columns use the model's legacy names:
`creation_time`, `creator_user_id`, `last_modification_time`,
`last_modifier_user_id`, `deletion_time`, and `deleter_user_id`. AuditUtil supports
these alongside the newer auditing names used by Users/GL models.

Queries and update predicates always include `is_deleted = false`. Deactivation
sets only activation state (and audit fields); activation never restores a deleted
tenant. Deletion is soft and deactivates the tenant while retaining its users and
ledger references. Both login and the JWT filters check current tenant status,
so deactivation/deletion also denies existing tokens on their next protected
request. Filters resolve current user status and permissions without a cache.
Password/sign-out and per-token revocation still require a separate session/version
check; see `user-authentication.md`.

List/get return a safe projection: tenant ID/name/tenancy name, activation, creation
and modification times. Connection strings and billing/account secrets are never
serialized to the API.

## Tests

- `test/users/run.sh`: existing users/GL/JWT regressions, including bootstrap-host
  authentication. Uses in-memory ORM/HTTP seams with real bcrypt/JWT cryptography.
- `test/tenants/run.sh`: service/controller dispatch, authorization, validation,
  generated password hashing, audit stamps, lifecycle and soft-deletion guards,
  plus atomic onboarding terms, rollback and failed-commit credential handling.
- `test/tenants/sql_test.mjs`: production provisioning/update SQL, seed and indexes
  executed by PostgreSQL/PGlite (WASM), including rollback and rejection of duplicate seed runs.

Run the C++ harnesses with `JSONCPP_SOURCE_DIR` and `OPENSSL_SOURCE_DIR` set as
explained in `test/users/README.md`. For the SQL tests, install
`@electric-sql/pglite` outside the repository and pass its `dist/index.js` path:

```sh
node test/tenants/sql_test.mjs /path/to/node_modules/@electric-sql/pglite/dist/index.js
```

The PostgreSQL fixture derives columns from checked-in model metadata, retains
required fields and adds tenant/creator foreign keys. It is not a substitute for
an end-to-end HTTP test against the production schema. Changed production sources
are separately syntax-checked against actual Drogon/model/JWT headers.
