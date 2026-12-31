# Petty cash batches, recipients and posting

## Deployment

Apply `056_petty_cash_posting.sql` after the existing ledger migrations (through
055), followed by `057_petty_cash_system_number.sql`, before deploying this
code. Migration 057 inserts the `petty-cash-batch-id` host template under
General Ledger (`module_id = 1`), propagates it to existing live tenants, and
seeds per-business counters in `core_unit_system_counters`. The three
`gl_petty_cash*` tables created by migration 001 already exist but hold no rows
and no application code, so no data is rewritten: migration 056 only tightens
them for real use.

Migration 056 adds:

- `version` (positive, default 1) to `gl_petty_cash_recipients` and
  `gl_petty_cash_transactions` for optimistic concurrency.
- `journal_mode`, `posted_at` and `posted_by_user_id` to
  `gl_petty_cash_transactions`, with `journal_mode` limited to
  `consolidated` / `non-consolidated` and a pair of guards that make a posted
  batch and its expense lines immutable (`status = 'posted'` must agree with
  `is_posted`, and a posted batch must keep its `journal_batch_id`).
- Live uniqueness for the recipient directory: case- and whitespace-insensitive
  `recipient` and `email`, plus digits-only `phone_number`, all scoped to
  tenant/accounting unit and ignoring archived rows.
- Triggers so a recipient cannot be archived while a draft batch still points at
  it, and so a recipient or expense account link can only reference a live,
  tenant- and unit-owned row.

Back up before deploying. Existing live rows that share a recipient name, email
or phone number make the uniqueness step fail atomically; resolve those
duplicates deliberately instead of letting the migration pick a winner. Rollback
(`056_petty_cash_posting.down.sql`) drops the new columns, indexes and triggers
and leaves the batches and journals already posted intact — posted journal
entries are never retracted by a schema rollback.

No seed rows are inserted for any petty cash table.

## API

All routes require `TenantJwtAuthFilter`. Tenant, accounting unit permission and
the audit actor come from the verified JWT, never from the request body; unknown
or server-owned fields are rejected on writes.

### Recipient directory

| Method | Route | Body/query |
| --- | --- | --- |
| GET | `/api/v1/ledger/petty-cash-recipients` | Required query `accountingUnitId` |
| GET | `/api/v1/ledger/petty-cash-recipients/{id}` | Detail |
| POST | `/api/v1/ledger/petty-cash-recipients` | `{ "accountingUnitId": "<UUID>", "recipient": "Ama Owusu", "phoneNo": "+233 24 555 0101", "email": "ama@example.com" }` |
| PUT | `/api/v1/ledger/petty-cash-recipients/{id}` | `{ "accountingUnitId": "<UUID>", "recipient": …, "phoneNo": …, "email": …, "version": 1 }` |
| DELETE | `/api/v1/ledger/petty-cash-recipients/{id}` | `{ "accountingUnitId": "<UUID>", "version": 2 }` |

List returns `{ data, totalCount }` ordered by name; each record carries `id`,
`accountingUnitId`, `recipient`, `phoneNo`, `email`, `version`, `createdAt` and
`lastModifiedAt`. Names are trimmed and 1–200 characters, phones are 6–80
characters of `[0-9+().- ]` with at least 7 digits, emails are lower-cased,
RFC-shaped and at most 254 characters. Delete is soft deletion and is refused
while a draft batch still uses the recipient.

### Petty cash batches

| Method | Route | Body/query |
| --- | --- | --- |
| GET | `/api/v1/ledger/petty-cash/options` | Required query `accountingUnitId` |
| GET | `/api/v1/ledger/petty-cash/next-number` | Required query `accountingUnitId` |
| GET | `/api/v1/ledger/petty-cash` | Query `accountingUnitId`, optional `status`, `search`, `dateFrom`/`startDate`, `dateTo`/`endDate`, `pageNo`, `pageSize` |
| POST | `/api/v1/ledger/petty-cash` | Batch header + `lines` |
| GET | `/api/v1/ledger/petty-cash/{id}` | Detail with expense lines |
| PUT | `/api/v1/ledger/petty-cash/{id}` | Header + `lines` + `version` (draft only) |
| DELETE | `/api/v1/ledger/petty-cash/{id}` | `{ "accountingUnitId": "<UUID>", "version": 3 }` (draft only) |
| POST | `/api/v1/ledger/petty-cash/{id}/post` | `{ "accountingUnitId": "<UUID>", "version": 3 }` |

Write header fields: `accountingUnitId`, `batchDate`, `batchNumber` (optional),
`sourceDocumentNumber`, `pettyCashAccountId`, `batchOriginator`, `currencyCode`
or `currencyId`, `exchangeRate`, `journalMode`, `lines`
(`version` on update/delete/post, `periodId` additionally on post). Line fields:
`position`, `transactionDate`, `referenceNumber`, `expenseAccountId`,
`description`, `amount`, `organizationUnitId`, `recipientId`, `recipientName`.
Amounts and rates are decimal **strings** — up to 6 and 10 decimals — matching
`frontend/app/features/ledger/money.ts`; `Number`-typed values are rejected.

`options` returns the live catalog the entry form needs: `baseCurrencyId`,
`companyCurrencyId`, `pettyCashAccounts` (active, manual-posting, non-control
asset accounts), `expenseAccounts` (same rules for expense accounts),
`currencies`, `costCenters` (with `allowedUserIds`), `recipients`, `periods`
(open ones only), and `defaultPettyCashAccountId` from `gl_default_accounts`.
`journalMode` itself is a two-value field (`consolidated`, `non-consolidated`)
offered by the entry form and enforced by a database CHECK constraint.
`next-number` answers with `{ batchNumber, reserved }`.

List returns `{ items, total, page, pageSize, totalPages }`; each item is the
batch header with its expense lines and the linked journal
(`journalBatchId`, `journalNumber`).

## Posting into the journal

Posting is the point where petty cash reaches the General Ledger, and it happens
entirely inside `POST /api/v1/ledger/petty-cash/{id}/post`:

1. The draft batch row is locked and its `version` checked, then the batch is
   re-validated from the rows it stores (never from the client).
2. The batch date must fall inside an open `gl_accounting_periods` row for the
   unit, and every expense line date must fall inside the same period.
3. Every account must still be live for the unit: active,
   `allow_manual_posting = true`, `is_control_account = false`, currency matching
   the line's currency; the petty cash account must also be an asset account and
   each expense account an expense account. Cost centres must be live and granted
   to the actor through `allowed_user_ids`, and recipients must still be live.
4. An active `gl_approval_policies` row for `transaction_type = 'petty_cash'`
   blocks direct posting and returns `approval_required` (HTTP 409).
5. The journal is built from the batch: one debit per expense line, or one debit
   per (expense account, cost centre) group when `journalMode = 'consolidated'`,
   and a single credit to the petty cash account for the exact batch total. The
   base-currency totals are recomputed in SQL and must balance exactly — no
   rounding plug is applied.
6. `JournalService::createAndPost` writes and posts that journal in the same
   database transaction, so a posted petty cash batch always has a **posted**
   journal batch, and the batch stores its `journal_batch_id`.
7. Recipient attribution is then stamped onto the resulting journal lines
   (`petty_cash_recipient_id` / `petty_cash_recipient_name`), matched to the
   debit lines in insertion order and skipped if the journal's line count does
   not match the plan.

The response is the posted batch plus a compact `journal` summary
(`id`, `batchNumber`, `status`, `totalDebit`, `totalCredit`, `lineCount`), which
is what the register links to. Because the whole flow is one transaction, a
failure at any step leaves the batch a draft with no journal written.

Batch numbers are drawn from the `core_system_numbers` definition keyed
`petty-cash-batch-id` (`module_id = 1`, prefix `PC-`, padding `4`, pattern
`{PREFIX}{NO}{SUFFIX}`), with per-business counters in
`core_unit_system_counters`. `GET /api/v1/ledger/petty-cash/next-number`
previews the next number read-only via `SystemNumberService::peekUnitNumber`
without consuming it. On create, the service validates any client-supplied
preview against the system number format (or takes the next counter value when
omitted), skips used numbers (including archived batches) under a
`SHARE ROW EXCLUSIVE` lock on the batch table, and advances the counter.
Updating an existing draft preserves its issued batch number.

Error codes `validation_error`, `unauthorized`, `forbidden`, `not_found`,
`conflict`, `approval_required` and `database_error` map to
HTTP 400/401/403/404/409/409/503. The recipient service reports a missing
migration as `database_error` naming migration 056, so an un-upgraded database is
obvious in the UI.

## Frontend

`/ledger/petty-cash` (form plus register), `/ledger/petty-cash/new`,
`/ledger/petty-cash/register`, `/ledger/petty-cash/history`,
`/ledger/petty-cash/transactions` and `/ledger/petty-cash-recipients` all read
the services above through the Nuxt routes in
`frontend/server/api/ledger/petty-cash/**` and
`frontend/server/api/ledger/petty-cash-recipients/**`, proxied by
`frontend/server/utils/petty-cash-api.ts`. That proxy sets `no-store`, checks the
origin of every write, requires the BusinessDesk session, validates UUIDs, keeps
the bearer token server-side, and bounds error text so SQL internals never reach
the browser.

- `useLedgerPettyCash()` (`features/ledger/petty-cash-data.ts`) is the batch
  store: `loadBatches`, `fetchBatch`, `nextBatchNumberFromServer`, `saveBatch`,
  `postBatch`, `deleteBatch`, plus `loading`, `busyId` and `error`. Everything is
  unit-scoped through `ledger-accounting-unit`; nothing is kept in local state as
  a source of truth, and a posted batch is re-opened from the server rather than
  edited locally.
- `usePettyCashRecipients()` (`features/ledger/usePettyCashRecipients.ts`) is the
  recipient directory; `useLedgerSetup().pettyCashRecipients`,
  `savePettyCashRecipient` and `removePettyCashRecipient` delegate to it, so the
  recipient picker in the entry form and the directory page share one live list.
  The page's "preview mode" notice is gone.
- Register row actions are real: **view** opens the stored detail, **edit**
  navigates to `/ledger/petty-cash/new?id=<id>` and loads that batch from the
  API, **post** calls the post endpoint and then shows the journal it created
  (`Posted journal` in the detail panel links to
  `/ledger/journals?search=<batchNumber>&status=Posted`), and **delete** removes
  the draft. Posted rows refuse edit/delete, and busy states follow `busyId`.
- The entry form keeps its four-decimal rate display (`voucherRateDisplay`) and
  its proposed-journal preview below the batch details card; the preview is
  presentation only — the journal actually written is the service's.

## Verification

`node test/ledger/petty_cash_test.mjs` (from the repository root) covers the
four-decimal rate contract, the entry-form field rules, and the register/detail
layout. The C++ services are compiled by the CI build job
(`.github/workflows/build-businessdesk.yml`); `domain_services/gl/PettyCashService.cc`
and `domain_services/gl/PettyCashRecipientService.cc` are listed explicitly in
`CMakeLists.txt` alongside the other GL services.

Against a real database, exercise the flow end to end: add two recipients, create
a draft batch with several expense lines, post it, then confirm the batch shows
`Posted` with a journal number and that the same batch appears under
**Ledger → Journals** in posted state with balanced debit/credit totals and the
petty cash account credited once.
