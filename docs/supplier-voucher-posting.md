# Voucher calculations and posting

## Saving and voucher preview

The draft action offers **Save** and **Save and Preview** for each voucher type. Save returns to the register filtered to that voucher type. Save and Preview first saves the draft, then opens a report viewer using the returned, authoritative calculation snapshot; closing it returns to the appropriate register tab. PDF, Word, Excel and printing use the same saved voucher data. The company header is loaded separately; an unavailable company profile does not cancel a successful save. The report is a draft preview, not a posting or approval.

The payment voucher preview also prints the saved **proposed journal entry**, after the settlement table and its totals. Proposed journal lines are stored with account UUIDs only, so the preview resolves each one to `number — name` from the chart of accounts of the voucher's accounting unit; when that catalog cannot be read it falls back to the allocation, retention, withholding and bank labels saved with the voucher, and finally to `Unavailable account`. A raw account UUID is never printed. Journal sections start on their own page with their own repeating `Account / Description / Debit / Credit` header in PDF, Excel and Word, and the same account names appear in the on-screen details modal.

The customer receipt preview, PDF download and print share the same official receipt layout. The title appears in the company header (with its logo when available), followed by receipt details, amount and preparer. Two copies normally fit on one portrait A4 page, separated by a cutting line; long content flows onto additional, correctly numbered pages. Missing company contact information is omitted rather than replaced with example details. The receipt PDF shows the receipt summary and first allocation's reference/registration; Word and Excel continue to use the standard tabular voucher export with all allocation rows and applicable totals.

## Withholding registers

The **Vouchers** menu also lists four statutory registers that reuse the voucher history columns, filters, preview and CSV export: **Unpaid Withholding**, **Unpaid VAT Withholding**, **Paid Withholding** and **Paid VAT Withholding**. Each one lists only vouchers that carry the corresponding withholding component — a positive `incomeWithholding` (income withholding) or `vatWithholding` amount in the saved calculation snapshot. Vouchers whose saved summary shows no such amount are excluded even if a form flag was once enabled; records with no calculation snapshot fall back to the stored `totalWithheld` / `totalVatWithheld` totals and the enabled flags. The source voucher's own status does not settle its withholding: an approved, a supplier-paid and even a posted voucher still queues its withholding until a withholding payment voucher for it is posted.

A withholding register row is settled by its own **withholding payment voucher**, not by the source voucher's posting: the source voucher credits the statutory withholding GL, and paying that withholding means debiting that GL against a bank. A row counts as **paid** as soon as *any* withholding payment voucher for it has been posted to the General Ledger, so a payment voucher that is still a draft, or still awaiting approval, leaves the row in the unpaid register. An older draft left behind after the remittance was posted does not pull the row back: the posted payment is what settles it, and it is the one the paid register credits as `Remitted by …`, whatever the order of the vouchers in the list. Reversed and voided vouchers appear in neither register, and a reversed or voided payment voucher settles nothing.

A payment voucher is attributed to the voucher it remits by its single positive line on that voucher's withholding GL for exactly the withheld amount, plus the voucher number it names — its line reference (the default) or, when the user edited the reference, its line description. Both are editable labels, so if neither names a loaded voucher the payment is attributed by payee and amount only when that identifies a single voucher; an ambiguous payment settles nothing rather than the wrong row. The payment voucher itself is a supplier payment, so it never appears as a withholding row in these registers.

These registers load every voucher type even when the type filter selects one, because the settling payment is a supplier payment: filtering it out of the response would leave a paid row in the unpaid register. The type filter is applied to the visible rows instead.

## Withholding payment voucher

Each row on **Unpaid Withholding** and **Unpaid VAT Withholding** offers a **Pay** action, which opens the withholding payment voucher entry page at `/ledger/vouchers/withholding-payment/{withholding|vat-withholding}?withholding={voucher id}`. The same pages are in the **Vouchers** menu without a source voucher; they then list the approved vouchers whose withholding can be remitted and let the user pick one, so a remittance can be started from either place.

The page is prefilled from the source voucher:

- **Supplier / payee** is the same searchable supplier picker used on the main supplier payment voucher, over the same supplier catalog scoped to the posting unit. It is prefilled with the source voucher's payee (`payeeId`) but can be changed — the withholding is often remitted to a different party than the supplier it was deducted from. No tax-authority payee record is created or required, and the selected supplier is what the voucher and its line description record.
- **Detail** holds exactly one transaction line — the statutory withholding being remitted. Its GL is the withholding account saved on the source voucher (`taxes.incomeWithholding.accountId` / `taxes.vatWithholding.accountId`) and its amount is the withheld amount from the source calculation snapshot (`taxSummary.incomeWithholding` / `taxSummary.vatWithholding`); both stay fixed and a missing or non-postable withholding GL blocks saving instead of guessing an account. The **invoice number** (default `0`, max 80) and **reference number** (default the source voucher number, max 40) are editable, so the payment can carry its own document references; they are saved trimmed with the voucher. The line description names the rate and the selected supplier, e.g. `7% VAT Withholding · Adom Trading Company`. Lines cannot be added or removed.
- **Bank / cash G/L** is the account the user selects — it forms the other leg of the journal (a credit), with the linked bank record, mode of payment, cheque number, entry/payment dates, posting period and description as usual. The source voucher's bank is prefilled but can be changed.
- The proposed journal is exactly two lines: debit the withholding GL, credit the selected bank GL, for the withheld amount. It is shown before saving and is what the voucher service posts.

The payment saves as an ordinary **supplier payment voucher** (`type: 'supplier-payment'`, the `SPV` sequence) through the normal `POST /api/ledger/vouchers` path, so its proposed journal entry is stored with the voucher and posted by `POST /api/ledger/vouchers/{id}/post`. All statutory tax components are disabled on the payment payload, so no second withholding or levy is calculated on it, and the single line is marked `isWithhold: false`. Amounts are in the accounting unit's base currency at rate 1; the source voucher's foreign-currency detail is not re-translated.

If a payment voucher already exists for that withholding (for example a draft raised earlier), the page reopens it and saving **updates** that draft rather than raising a second payment for the same withholding. Posting it moves the source voucher's row to the corresponding paid register, where the row names the settling payment voucher. Once that payment is posted the page no longer offers to save anything: it reports the posted payment and leaves the draft alone.

## Database and API
Apply `017_supplier_voucher_posting.sql` after migrations 001–016 and their prerequisites. It adds versioned, authoritative source/calculation/journal snapshots to the existing voucher tables, line soft-deletion audit fields, request-key uniqueness, a one-voucher/one-journal index and a tenant-reset-registered voucher sequence. Existing legacy vouchers are retained unchanged; records without the new source snapshot are deliberately not editable/postable through this API. Import/reconcile them separately, rather than manufacturing missing tax configuration.

Authenticated tenant routes under `/api/v1/ledger/vouchers`:
- `GET /`: supplier-payment register (`search`, `status`, `type`). `GET /{id}`: detail.
- `POST /`: create draft; `PUT /{id}`: replace a draft with its current `version`.
- `POST /preview`: authoritative calculation and proposed journal, without saving.
- `POST /{id}/submit`, `/approve`, `/post`: body `{ "version": 1 }`.
- `DELETE /{id}?version=1`: soft-delete a draft and its live allocations/retentions.

Create/preview use the entry form payload plus `accountingUnitId`, `periodId`, a UUID `requestId`, and `taxes`. Requests use the existing `BaseApiResponse` envelope; Nuxt unwraps `result`, forwards the session bearer token, rejects cross-origin writes and never substitutes demo records or success responses. The same voucher service supports employee-payment and customer-receipt drafts with their respective validation rules.

Every `taxes` key (`nhil`, `getfund`, `vat`, `cst`, `covid`, `incomeWithholding`, `vatWithholding`) defaults to `"enabled": false`, with `"rate": "5"` for `incomeWithholding`, `"rate": "7"` for `vatWithholding`, and `"rate": "0"` for the remaining levies/VAT. The two withholding objects additionally contain `accountId` (UUID when enabled; otherwise nullable). Rates are decimal strings representing percentages, not fractions; enabled rates must be >0 and ≤100. CST and COVID cannot both be enabled.

In the supplier-payment form, explicitly checking a row’s Withhold box enables NHIL 2.5%, GETFund 2.5%, VAT 15%, income withholding 5%, and VAT withholding 7%. Existing nonzero and manually edited rates remain editable and are preserved while at least one row remains checked. Unchecking a row excludes it from the tax calculation; unchecking the last withheld row disables all tax options and sets every rate to zero, including CST and COVID. Retentions and selected credit accounts are not cleared. Unchecking an individual supplier tax also clears its rate, including the component switched off by CST/COVID mutual exclusion. Re-enabling a component may require entering its rate again. Loading a draft does not trigger these defaults. Verify rates and withholding accounts for the transaction. This is form behavior only, not a change to API defaults or employee/receipt forms. The tax preview updates as foreign amounts or exchange rates change and may exclude blank rows (marked as partial); it ignores retentions. Save validation and the proposed journal still require the complete voucher.

A create retry must reuse its request ID and exact normalized input. Reusing that ID with a different actor or payload conflicts. After an ambiguous save, retry unchanged or reload/reconcile the register before starting another payment. Updates/transitions use optimistic versions. Retrying an already posted voucher returns its existing posted result even with the original pre-post version; it does not post again. If the existing journal link is missing or is no longer posted, the retry reports a conflict for reconciliation rather than creating a second batch.

## Confirmed calculation policy
- Convert source foreign row amounts to unit base currency using the supplied positive 10-decimal rate, rounding the conversion to 6 decimals as the journal engine does. Then round each gross row half-up to 2 decimals. Base-currency input uses rate one.
- Only allocations marked `isWithhold` participate in inclusive tax extraction or statutory withholding. An unmarked row remains an ordinary gross payment.
- For a marked row, exact extracted base is `gross / (1 + sum(enabled VAT/NHIL/GETFund/CST-or-COVID percentages)/100)`.
- Each enabled levy/VAT component and each income/VAT withholding is calculated on that exact extracted base and rounded half-up to 2 decimals **per row**, before summation. The displayed base is also rounded per row. There is no cascading/compounding of levies. The rounded components may not add back to gross by a cent; no artificial tax debit is created to hide this rounding.
- Inclusive VAT/levies are informational components of the gross allocation debit, matching the legacy voucher journal convention. Only statutory withholding and retentions reduce the bank payment and generate additional credits.
- Percentage retentions use the **voucher net before retentions**: gross across all rows, including unmarked rows, minus income and VAT withholding. Inclusive VAT/levies are already part of gross and are not separately subtracted. Multiple percentage retentions use the same non-compounding basis; fixed retentions remain base-currency amounts. Each retention rounds once to 2 decimals; `true` means percentage.
- Net bank credit = gross − income withholding − VAT withholding − all retentions. Deductions cannot exceed gross; zero-value calculated retentions/allocations are rejected. A zero net payment is allowed when deductions equal gross; no zero-sided journal line is emitted, but the selected linked bank GL is still validated and its name is saved.
- Decimal-string storage remains 6 decimals, using checked fixed-point integer calculations in C++ and BigInt in the browser, never binary floating-point arithmetic for financial values.

## Journal contract and transaction
`proposedJournal` is the original manual-journal input shape:
```
{ accountingUnitId, batchDate, description, periodId, isMultiCurrency, lines: [
  { accountId, currencyId, organizationUnitId, exchangeRate, debit, credit,
    description, referenceNumber, chequeNumber, transactionDate }
] }
```

The source voucher preserves foreign currency, rate and foreign amounts. Proposed journal amounts are already converted to **base currency**, so journal lines use the base currency and rate one; this prevents the legacy double-FX-conversion error. Select active, manual-postable, non-control, **base-currency GLs**. Foreign-denominated bank/GL posting is not supported by this supplier-voucher path; it must not silently mix base amounts with a foreign journal currency. Source foreign invoices can be paid through base-currency GLs. Allocation debits retain their own organizations; bank/statutory/retention credits use the first allocation's organization, explicitly shown in the form.

Previously saved vouchers retain their stored calculation snapshots. Drafts created under the old gross-based retention policy must be opened and updated before submission; affected pending or approved vouchers must be recreated and approved again. Submission, approval and posting reject a calculation that no longer matches its snapshot rather than silently posting a different amount. Already posted vouchers remain unchanged.

Workflow: Draft → Pending approval → Approved → Posted. A live tenant administrator approves. Posting rechecks live tenant/user, supplier, unit, linked bank, currencies, GLs, organizations and period. The existing journal engine additionally checks the company default/unit base-currency agreement, real line dates, exact balance, open period, and journal approval policies. Voucher approval does **not** bypass an active journal approval policy: those policies still block direct posting, as they do for manual journals.

For supplier payments, employee payments and customer receipts, one transaction locks the accounting unit and voucher, recomputes the authoritative proposal, and compares it with the entire saved `proposedJournal`. A missing or changed proposal is rejected, including changes to accounts, organizations, dates or references that would not change the tax totals. An approved voucher with a stale proposal must be recreated and approved again. The service passes the saved proposal to the same journal posting implementation used by `JournalService::execute`; it checks the resulting batch is posted and that its header, ordered lines, base amounts and totals match that proposal before linking it to the voucher. The journal engine updates the existing organization/cost-center balance dimensions and writes journal history and posting audits. Only then is the voucher marked posted. Any validation, policy, mismatch, database or commit failure rolls back the journal, sequence allocation, balances, history and voucher mutation together. A concurrent or repeated post returns the same journal without applying balances twice. Source voucher records are immutable after posting. This updates GL balances; it does not invent a separate supplier-subledger balance rule.

A posted voucher's details link directly to its journal batch in the correct accounting unit. The journal detail view shows its posted status and is read-only.

The downgrade keeps line audit/deletion fields (to avoid resurrecting archived allocations) and restores ordinary nullable request-key uniqueness, not the legacy one-NULL-key-per-unit defect. Reapplying the upgrade tolerates those retained audit columns. Downgrading removes source/calculation snapshots: back up and reconcile posted vouchers before downgrading a populated installation.

## Verification
- `g++ -std=c++20 -I. test/vouchers/batch_format_test.cc -o /tmp/voucher-batch-format-test && /tmp/voucher-batch-format-test`: standalone numbering pattern checks.
- `node test/vouchers/report_export_test.mjs` and `node test/vouchers/withholding_registers_test.mjs`: saved-preview report/export formatting, proposed-journal account-name resolution (no account UUIDs in PDF, Excel or Word), the journal page break, the withholding register selection rules, which vouchers count as withholding payment vouchers, and the Pay action's availability rule.
- Build Nuxt (`npx nuxi build --preset node-server`), then `node test/vouchers/withholding_payment_test.mjs`: boots the built server against a controlled upstream and checks the withholding payment voucher entry page end to end — routing and 404s, prefill from the source voucher, resolution of the withholding GL, the fixed single line, the two-line proposed journal, resuming an existing payment draft, saving through the `/api` proxy as a regular supplier payment voucher with every statutory tax disabled, and the register transitions once the payment is posted. `WITHHOLDING_PAYMENT_BASE_URL` points it at an already-running build instead.
- `bash test/vouchers/run_pg.sh`: real disposable PostgreSQL migrations/down/up and native service/transaction tests; accepts `VOUCHER_TEST_SANITIZERS='-fsanitize=address,undefined -fno-omit-frame-pointer'`. Tests exact proposed-versus-posted lines, balances across dimensions, FX, zero net, rollback, retries and simultaneous posts on independent PostgreSQL connections. Uses a synchronous Drogon coroutine transport seam, not a deployed HTTP backend. Requires a UTF-8 PostgreSQL database, `SUPPLIERS_TEST_DATABASE_URL`, `JSONCPP_SOURCE_DIR`, `LIBPQ_LIB_DIR`, and npm `pg` in `SUPPLIERS_PG_DEPS`. The concurrency test requires POSIX process and pipe support.
- Compile `test/vouchers/math_driver.cc` with JsonCpp; run `VOUCHER_MATH_DRIVER=/path/to/driver node --experimental-strip-types test/vouchers/math_test.mjs`: known results plus generated exact C++/TypeScript parity vectors (including cent ties, FX, mixed flagged rows, CST/COVID, limits and invalid inputs).
- Build Nuxt, then `LD_LIBRARY_PATH=/path/to/browser/libs node --experimental-strip-types test/vouchers/lookups_browser_test.mjs`: real browser/Nuxt with a controlled authenticated upstream, checking lookups, taxes, withholding credits, period selection, live saves, post response unwrapping, the link to the posted journal, and cross-origin rejection. Not a deployed C++ HTTP end-to-end claim.

### Voucher numbering

Creating a supplier-payment voucher requires a live tenant System numbers entry
in the General Ledger module (`module_id=1`) with key `gl-voucher-batch-id`.
Creating a customer-receipt voucher requires a live tenant System numbers entry
in the General Ledger module (`module_id=1`) with key `gl-receipt-voucher-id`.
Their prefix, suffix, format pattern, padding and last number determine the batch
and receipt number. For customer receipt vouchers, this sets the authoritative
receipt number, which is stored in the voucher payload under `receiptNo` (and
`receiptNumber`) and is indexed and searchable in the voucher register.
The pattern must contain exactly one `{NO}` and may also contain
`{PREFIX}` and `{SUFFIX}`; the resulting number must fit 40 bytes. The counter
is advanced transactionally when the voucher is saved, not on preview, update,
or an idempotent retry. Configure the tenant entry before saving a new voucher.
Employee-payment numbering is unchanged.
