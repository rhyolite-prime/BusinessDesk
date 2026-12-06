# Tenant API keys

Tenant administrators can generate and revoke keys from **Account → API keys**.
The scope picker uses the same configured permission catalog as role management;
group-level permissions are distinct from the individual permissions beneath
them. Select the minimum permissions needed. The server validates scopes against
the catalog and the caller's currently resolved permissions, and rejects unknown,
duplicate, empty, or wildcard scopes. Only a live tenant administrator can access
these operations; all key queries are restricted to their tenant UUID.

The existing `api_keys` table is required (see `models/ApiKeys.*` for its columns).
`business_id` is the tenant UUID, and `business_name` is a snapshot of the tenant
name. Random credentials are generated using OpenSSL; only a bcrypt hash of the
secret is stored. The secret is returned exactly once, on creation. If it is lost,
revoke the key and generate another. Responses are non-cacheable. The existing
schema does not record the creating user or key-management audit events.

**Important:** This feature only issues and revokes credentials. The existing API
still authenticates requests using tenant JWTs; there is no API-key authentication
or token exchange, scope enforcement, IP restriction enforcement, or last-used
tracking yet. Do not treat an issued key as usable for API access until those
pieces are implemented and independently reviewed. `is_active=false` records a
revocation for a future authenticator to enforce. No existing authentication flow
has been changed.

Backend routes (tenant JWT, administrator only):
- `GET /api/v1/account/api-keys` — public key metadata and permission catalog.
- `POST /api/v1/account/api-keys` — `{ "label": "…", "scopes": ["journals.view"] }`;
  returns `clientId` and one-time `clientSecret`.
- `POST /api/v1/account/api-keys/{id}/revoke` — marks the tenant's key inactive.

The same-origin Nuxt routes under `/api/account/api-keys` proxy these requests,
require a live tenant session, and enforce origin checks on mutations. Run the
controller regression seam using `test/api_keys/run.sh`; it uses the same external
JsonCpp and OpenSSL setup as `test/users/run.sh` and does not replace a PostgreSQL
integration test.

The account UI component regression test can be run after installing frontend
dependencies with `node test/api_keys/component_test.mjs` from the repository root.
