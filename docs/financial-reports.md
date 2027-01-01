# General Ledger reports — AccountType only

The Reports menu now holds **General Reports** (this screen, `/ledger/reports`)
and **Annual Reports** (`/ledger/reports/annual`). The annual report binds a
host-published template to the same posted balances; see
[Industry classifications and Annual Reports](annual-reports.md).

## Classification and workflow

All reports use the existing `AccountType` enum as their sole classification:

| Value | Classification |
|---|---|
| -1 | Unknown |
| 0 | Asset |
| 1 | Liability |
| 2 | Equity |
| 3 | Revenue |
| 4 | Expense |

No account-name/range heuristics or persisted report mappings are used. Invalid
or unsupported type values are treated as Unknown. Current live chart types are
used; historical unavailable accounts retain their posted identity/type. A type
change between the current chart and posted lines generates a review warning.

`/ledger/reports` is the single rendering page. Selection and params live
in one card: at the top the user picks **Report Type**, **Report Options**
and **Sub-type** (if the option has any) from dropdowns (with the last
closed period for the selected OU displayed boldly on the same card), and
below a divider line configures the **Report Params** for the selected
option — changing a dropdown shows/hides those params — then Generate
smooth-scrolls the separate **Report Results** card below into view and
runs the report into it. Only once at
least 80% of the selection card has scrolled out of view does a floating
**Configure report** button appear; it opens a small modal containing the same
report type/option/sub-type dropdowns and params, preselected with the
current values. Editing the modal only changes a draft — Cancel discards
it, while submitting commits the draft and regenerates. Selection and
params are memory-only state: nothing about them is written to the page
URL, and every Generate call POSTs the accounting unit, report type,
option, sub-type and params as JSON to `/api/ledger/reports/generate`,
which validates the whole payload against the catalogue before loading
data. The catalogue
is data-driven (`frontend/app/features/reports/report-structure.ts`):

| Report Type | Report Options (sub-types) |
|---|---|
| Chart of Accounts | Chart of Accounts (no sub-types, no parameters) |
| Trial Balance | Standard Trial Balance (Closing Balances Only · Activity Detail — Accounts with Transactions · Full Account Listing — All Accounts) · Prior Period (none) |
| Balance Sheet | Standard Balance Sheet (Account Detail — With Subtotals · Summary — Main Headings Only · Expanded Summary — All Headings) · Prior Period (Account Detail — With Subtotals · Summary — Main Headings Only) · Comparative Balance Sheet (none) |
| Operating Statement | Basic Operating Statement · Budget · Prior period · Expenditure Returns · Comparative Operating Statement · Revenue · Cross Tab (Cumulative · Quarter 1 · Quarter 2 · Quarter 3 · Quarter 4) |

Params are per report option (OU — the cost-center searchable dropdown, as
on the journal entry form — account number, plus dates/accounting period
and include checkboxes as specified for the option). The accounting unit
itself comes from the shared ledger unit selection.
All reports are accounting-unit aware: every fetch (accounts, cost
centers, accounting periods, posted totals) follows the globally
selected accounting unit from the shared ledger selection, and the
backend re-validates tenant + active unit server-side. Report amounts
are based solely on posted ledger transactions — never drafts,
approved-only, voided or unposted entries. The G/L include checkbox
(Standard Trial Balance and Standard Balance Sheet) defaults to true and
limits the report to posted G/L sources (`lower(btrim(transaction_source))
IN ('gl', 'general_journal', 'general')`); clearing it includes all posted
transaction sources. Reports without the checkbox use the same G/L-only
default.

### Where the work happens

PostgreSQL filters and adds up the ledger; the browser never receives
ledger lines for the trial balances and balance sheets.
`GET /api/v1/ledger/financial-reports/balances`
(`FinancialReportService::balances`) runs one statement and returns:

| Field | Content |
|---|---|
| `accounts` | Live chart accounts with their type, control and group. |
| `balances` | Posted base debit and credit per account and account type, for the selected unit, dates, G/L flag, account and OU. Split at `from` and at the fiscal year starts, so the report can tell opening, period, current-year and earlier-year amounts apart. |
| `postedAccounts` | Accounts posted to that are missing from the chart or now have another type, whatever the account and OU filters. |
| `costCenters` | Cost centers found on posted lines, for the picker and titles. |
| `revaluation` | With `revalue=true`: the foreign currencies in scope and the change per account. |

Parameters: `accountingUnitId`, `through`, and optionally `from`, `accountId`,
`costCenterId` (an ID or `unassigned`), `gl`, `revalue` and `rates` (JSON
object of new rates by currency code). The browser arranges these totals under
the account headings and creates the preview and exports.

The sidebar links to All Reports, not individual report pages. Old
financial/chart URLs redirect here.

> Generation is implemented for **Chart of Accounts** (full chart listing
> for the selected accounting unit; no sub-types or parameters),
> **Standard Trial Balance** sub-types — **Closing Balances Only** (I),
> **Activity Detail — Accounts with Transactions** (II), and
> **Full Account Listing — All Accounts** (III) — from the legacy samples in
> `report-templates/` (type-2.pdf → I,
> type-1.pdf → II, type-3.pdf → III; see
> `frontend/app/features/reports/standard-trial-balance.ts`), and
> **Prior Period Trial Balance** from `report-templates/prior-period.pdf`
> (see `frontend/app/features/reports/prior-period-trial-balance.ts`). For
> Prior Period, the server resolves the selected accounting period by ID and
> loads the posted totals through that period's end date; the report shows
> closing Debit/Credit balances as of the period ending, with the heading
> always marked "(Closed Period)". The "Accounts without
> transactions" option further limits it to accounts with a non-zero closing
> balance and no posted transactions dated inside the selected period. The
> Standard Trial Balance **Revalue** option and the **Balance Sheet** reports
> are implemented and documented below. The **Operating Statement** report
> type (all seven options and the Cross Tab sub-types) is implemented from
> the samples in `report-templates/` and documented under
> [Operating Statement](#operating-statement). The AccountType engine and variants
> documented below are retained in code; they are not currently selectable on
> the page.

Financial Report Mappings has been removed from the workflow and navigation.
Its old page redirects to All Reports. Its old Nuxt PUT endpoint requires the
usual session/origin checks and responds **410 Gone** without forwarding a write;
the C++ PUT route and service write path are removed. Snapshot reads neither join
mapping tables nor return categories/admin mapping capabilities. Historical
mapping tables, audit rows, ORM models and migration 027 are intentionally retained
for existing deployments, but are not read or modified by reporting. No destructive
migration or manual clearing of data is needed. Mapping tables are not required
for the snapshot query to work.

## Available reports

| Report | Basis |
|---|---|
| Journal Register | Posted transactions grouped by transaction year → month → batch, with base-currency batch/month/year subtotals and grand total. |
| General Ledger / Account Activity | Per-account opening balance before From, chronological activity, running balance and closing balance. |
| Trial Balance | As-of closing debit/credit balances grouped by Asset, Liability, Equity, Revenue, Expense, Unknown. Ends with one bold, underlined GRAND TOTAL row. No control-difference section. |
| Balance Sheet | Broad Assets, Liabilities and Equity only, with cumulative unclosed earnings and an explicit accounting-equation reconciliation. |
| Cost-Center Report | Period posted debit, credit and signed net per center, including unassigned activity. |
| Basic Income Statement | Revenue, Expenses and net income/loss. |
| Budget vs Actual | Actual, approved/closed original or revised budget, difference, percentage and favourable variance. |
| Prior-period Operating Statement | Current period vs the immediately preceding equal day count. |
| Comparative Operating Statement | Current period vs prior-year dates, with leap-day clamping. |
| Expenditure Returns | Expense-account activity; a management report, not a statutory/tax filing. |
| Revenue Statement | Revenue-account activity. |
| Cross-Tab / Cost-Center Comparison | Income/expense activity and net income across centers. |
| Monthly Operating Trends | Income/expense activity and net income across calendar months. |
| Year-to-Date Income Statement | From is replaced by Company Profile's fiscal-year start. |
| Common-Size Income Statement | Income/expense amounts as a percentage of total revenue; N/A if revenue is zero. |

Chart of Accounts renders the screenshot-style chart: company header, `Account No.` / `Account Name` / `Currency` columns, and nested headings derived from real data — account type → account-head ancestry (via each control's group, following head parents) → control ancestry (following `parentAccountHeaderId`), expanding `/` name segments, merging shared full-path segments once, and suppressing repeated heading prefixes. Generate POSTs the selection to `/api/ledger/reports/generate`, which loads heads, accounts and controls server-side, scoped to the globally selected accounting unit.
Chart of Accounts retains its original account/control hierarchy and type, status
and search filters. It loads all pages of setup accounts and controls, rather
than posted transactions. Legacy unimplemented Voucher, Imprest, Reconciliation,
Petty Cash and H/W menu items remain disabled “coming soon” dropdown entries.

### Operating Statement

The **Operating Statement** report type is built to the samples in
`report-templates/` (`basic.pdf`, `budget.pdf`, `prior-period.pdf`,
`comparative-operating-statement.pdf`, `revenue.pdf`, and
`cross-tab.pdf` / `cross-tab-quater-q1..q4.pdf`). The seven builders live in
`frontend/app/features/reports/operating-statement.ts`; the BFF branch in
`frontend/server/utils/report-generation-api.ts` loads one or more
posted-total windows (plus approved budgets where the option needs them)
per generation.

| Option | Params | Columns / layout |
|---|---|---|
| Basic Operating Statement | End Date, OU, G/L (default on), A/R, AP, Accounts without transactions | `Account · Current · YTD`; revenue and expense types under their headings with subtotals and a single `Net income / (loss)` row. |
| Budget | End Date, OU, Accounts without transactions | Nine columns: cumulative actual, cumulative revised budget, cumulative variance, month budget, month actual, month variance, then Month % and Cumulative % (`N/A` on a zero budget). All classifications, natural direction. |
| Prior period | Accounting period, OU, Accounts without transactions | `Account · Current · YTD` for the selected period against the fiscal year to its end. |
| Expenditure Returns | End Date, OU | Budget-execution scheme: `Account · Classification · A (approved estimate for the fiscal year) · B (reporting month) · C (previous months, D − B) · D (to date) · Balance (A − D)`, grouped by classification with subtotals. A management return, not a statutory/tax filing. |
| Comparative Operating Statement | 1st Month, 2nd Month (month-year), OU | `Account · <1st month> · <2nd month>`, two complete calendar months side by side in the selected order. |
| Revenue | End Date, OU | `Account · Actual (fiscal year to date) · Expected (approved budget for the same months)`, revenue type only, with a `Total` row. |
| Cross Tab | End Date, OU, G/L, A/R, AP, Accounts without transactions, sub-type | Cumulative: `Account · Jan … Dec · Total`, one column per fiscal-year month up to the end date (landscape). Quarters Q1–Q4: `Account · 1st … Nth Quarter` for quarters 1..N. |

Decisions worth knowing:

- Amounts are the natural-direction movement of posted totals inside each
  window (Revenue `Cr − Dr`, Expense `Dr − Cr`, balance-sheet types
  `Dr − Cr`); comparative and cross-tab month/quarter columns are query
  windows, not cumulative. Cross-tab sections are type-level only.
- Budgets are the revised approved monthly amounts (`status in (approved,
  closed)`) for the fiscal year through the end date; budget months outside
  that range are excluded. The OU filter applies to budgets by exact
  cost-center match — unit-wide (`null`) budgets belong to the whole unit.
- Fiscal windows follow the Company Profile's first month of fiscal year
  (default January); cross-tab quarters are fiscal quarters.
- Gross/Operating Profit rows are not manufactured (AccountType cannot
  split cost of sales from expenses); a warning discloses this. Unknown
  (`AccountType -1`) rows are shown in their own section, excluded from
  totals, with a warning.
- G/L applies through the posted-totals query; A/R and AP filters are not
  applied yet and say so in a warning. Without any posted lines the report
  says so instead of rendering empty totals.

### Unsupported classifications and subtotals

The enum cannot distinguish current/noncurrent assets or liabilities, cost of
sales vs operating expenses, depreciation, finance costs or income tax. Therefore
current/noncurrent sections, gross profit, detailed operating profit and EBITDA
are not inferred. Multi-step and EBITDA are removed from the dropdown and engine;
old deep links show a notice and a supported-report selector. No replacement
numbers are manufactured from account names, account-number ranges or old mappings.

### Unknown accounts

Unknown accounts remain included in the Trial Balance, ledger and transaction
reports. The Balance Sheet shows their signed debit-minus-credit balances in a
separate Unknown section, excluded from Assets/Liabilities/Equity. Income variants
show a separate full-width Unknown disclosure with signed period activity (and
comparison-period activity when applicable); it is not placed into a month or
percentage column or included in income totals. Statements warn that their totals
may be incomplete. Unknown balances are never plugged into equity, revenue or
expense. Correct the AccountType in the Chart of Accounts when its purpose is known.

### Balance sheets

Built to the samples in `report-templates/`; see
`frontend/app/features/reports/balance-sheet.ts`.

Sub-types keep the stable values I, II and III in requests and file names.

| Report | Sub-type | Sample | Params |
|---|---|---|---|
| Standard I | Account Detail — With Subtotals | `balance-sheet-detail.pdf` | End date, OU, G/L · A/R · AP |
| Standard II | Summary — Main Headings Only | `balance-sheet-summary-type-i.pdf` | End date, OU, G/L · A/R · AP |
| Standard III | Expanded Summary — All Headings | `balance-sheet-summary-type-ii.pdf` | End date, OU, G/L · A/R · AP |
| Prior Period I | Account Detail — With Subtotals | `balance-sheet-prior-period.pdf` | Accounting period, OU |
| Prior Period II | Summary — Main Headings Only | `balance-sheet-prior-period-summary.pdf` | Accounting period, OU |
| Comparative | — | `balance-comparative-balance.pdf` | 1st month, 2nd month, OU, Accounts |

- Balances are cumulative through the end date, period end or month end.
  Assets are debit-positive; liabilities and equity are credit-positive.
- Headings follow account heads, then account controls. A root head named after
  the type is kept ("Asset / Assets / Current Assets"), as in the samples.
  Prior Period I and Comparative stop at two heading levels.
- Unclosed revenue less expense is added to equity: the current fiscal year on
  the Current Earnings account and earlier years on Retained Earnings, both
  mapped in **Default GL Numbers**. An unmapped one prints without an account
  number under "Earnings", with a warning. The mapping never changes the totals.
  The fiscal year starts in the Company Profile's first month.
- G/L (default on) filters by transaction source in the database, as on the
  trial balance. A/R and AP do not change amounts yet and add a warning: posted
  batches carry no A/R or A/P source. Prior Period and Comparative have no
  checkboxes and use the G/L default.
- Comparative "Accounts": **All** lists every asset, liability and equity
  account; **with transactions** keeps those posted to by the later month end,
  so totals stay complete; **without transactions** lists the rest.
- Unknown accounts are listed after the totals. A difference between assets and
  liabilities plus equity is never plugged.
- Warnings, including that difference, appear on the page above the report.
  They are not part of the report, so prints and exports do not carry them.

The samples contain errors that are deliberately not reproduced: Prior Period
II prints the loss as positive equity (1,244.00 instead of 1,224.00),
Comparative leaves out accounts with no balance in the first month, and
Standard III repeats amounts on unlabelled rows.

### Standard Trial Balance revalue

The Standard Trial Balance form's **Revalue** checkbox runs an FX revaluation
over the report period. Checking it opens a small modal listing the distinct
foreign currencies found on multi-currency journal lines inside the report
scope as `Currency | Current Rate | New Rate`. Lines without an amount are
ignored. Each current rate is the
latest in-scope line's rate for that currency and each new rate defaults to
it, so an untouched Run restates consistently and cannot break the report.
Reports stay in company-local currency; only the entered rates change.

Run requests the report again with the entered rates. PostgreSQL recomputes
every in-scope foreign line's local equivalent at its currency's new rate,
rounded to six places line by line as posting does (the normalized local leg
of each double-entry pair is untouched), and returns the change per account.
Lines posted between opening the modal and Run are therefore included. The
page adds up the unrealized gains/losses in exact BigInt arithmetic and
renders the restated report:

- The signed total appears as an FX gain/loss row under a new **Other Income**
  section (credited for a gain, debited for a loss), so the grand totals stay
  balanced. The chart head, a leaf control and the account are provisioned on
  the fly when the chart has no FX gain/loss account yet: the number comes
  from a free slot in the control's range and the default name follows the
  sign of the total. The subtitle is marked `· Revalued`.
- After rendering, a three-step form wizard proposes the journal entry.
  Step 1: first-timers name the account created on the fly (existing setups
  skip ahead). Step 2: review — one line per foreign account debited or
  credited by its individual gain/loss, plus the FX Gain/Loss account line in
  Other Income carrying the net total so the entry balances. Step 3: Commit
  saves it as a journal batch dated with the report end date, the FX line in
  base currency at rate 1. Runs whose restatement nets to zero skip the
  journal with a notice instead.
- Revalue runs are transient: nothing is persisted to `gl_fx_revaluation_*`
  tables — the saved journal batch is the system of record. Cancel, or
  unchecking Revalue, tears the flow down.
- A checked Revalue without a provisioned account keeps the
  "not applied yet" warning (also emitted when A/R or AP is checked —
  neither changes amounts yet; G/L is applied by the database query
  instead). Applied runs add no report note; the
  subtitle's `· Revalued` marker identifies them.

## Accounting and display rules

- Only live posted batches and live lines are included; drafts, approved-only,
  voided/unposted entries and archived batches/lines are excluded.
- Financial dates use transaction-date basis. As-of reports include all posted
  history through the selected date. Income excludes opening-balance entries.
- Amounts are added up in PostgreSQL as exact numerics with six places, and
  calculated in the browser with exact BigInt arithmetic, not Number. Any longer decimal
  representation supplied to a report builder is rounded half-up to the nearest
  micro. Company Profile controls display precision only (0–6, default 2).
- Revenue is credit-minus-debit; expenses are debit-minus-credit. Net income is
  revenue less expenses. Balance-sheet earnings are cumulative unclosed revenue
  less expenses; assets minus liabilities minus equity minus earnings is disclosed,
  never silently plugged. Equity closing journals must be interpreted accordingly.
- Budget comparisons require complete calendar months, with no daily proration.
  Revised zero is a real value, not a fallback to original. Overlapping approved
  budgets are additive. Revenue favourable variance is actual-minus-budget;
  expense favourable variance is budget-minus-actual.
- Journal subtotals add base debit/credit only; mixed transaction currencies are
  never added together. A batch spanning transaction months appears within each
  applicable month, without duplicating any line.
- Account/Cost Center use the Journal Entry searchable `AccountControlPicker`.
  Catalog choices load before first generation, including all account pages;
  historical snapshot choices are retained. All accounts, All cost centers and
  Unassigned only remain available. Cross-unit directory responses are ignored.
- Selected cost centers appear by name in titles and scope, not UUID. Identifiers
  remain authoritative for filtering, including duplicate names.
- Report dates, ranges, batch dates, as-of headings, monthly column start dates
  and footer dates use **dd-MMM-yyyy**. Calendar grouping labels may say October
  2026. Query/storage dates stay ISO; user-entered descriptions are not rewritten.
- Exchange rates display two decimals using exact half-up rounding; posting,
  transaction rounding, stored precision and calculations are unchanged.
- The printed-on footer uses the accounting unit's timezone and 24-hour hour/minute
  time, e.g. `30-Oct-2026, 12:34`. Invalid legacy zones fall back to UTC. The label
  is frozen with the generated report and shared across preview and all exports.
- All reports use Chart of Accounts font settings. PDF/print, Excel and Word share
  the report model, warnings and complete rows, not just the current preview page.
  Grand-total labels and amounts are always bold and underlined.

## Security, deployment and limits

The authenticated BFF forwards the session bearer token; backend scope derives
from the authenticated tenant/user, never client-supplied tenant or admin fields.
Only active, unlocked tenant users and live active units are accepted. Reads use
one PostgreSQL MVCC JSON snapshot and no-store responses. Errors are sanitized.

Existing ledger, journal, company profile/display-decimal and budget schema
prerequisites still apply. No new migration is required for AccountType-only
reporting. Historical migration 027 remains in upgrade history; it is not a report
configuration prerequisite. This change does not modify the application database.

- Trial balances and balance sheets have no limit on the number of posted lines.
  The size of the response depends on the number of accounts, not on the ledger.
- The older line snapshot, `GET /api/v1/ledger/financial-reports`, still rejects
  more than **50,000** posted lines through the date. The page no longer uses it.
- Monthly/cross-tab reports support at most **12** dimensions; excess is rejected,
  not silently omitted.
- Setup listings/picker loading has explicit pagination/capacity guards.
- Cost-center scope can be unbalanced if only one journal side has that center.

## Validation

```sh
npm --prefix frontend run typecheck
npm --prefix frontend run build
node test/reports/financial_reports_test.mjs
node test/reports/report_timestamp_test.mjs
node test/reports/standard_trial_balance_test.mjs
node test/reports/prior_period_trial_balance_test.mjs
node test/reports/balance_sheet_test.mjs
node test/reports/fx_revaluation_test.mjs
node test/reports/export_test.mjs
node test/ledger/chart_of_accounts_report_test.mjs
node test/reports/report_generation_post_test.mjs
node test/reports/operating_statement_test.mjs
node test/reports/operating_statement_post_test.mjs
node test/ledger/report_export_files_test.mjs
node test/ledger/report_print_test.mjs
```

`test/reports/browser_test.mjs` exercises the built Nuxt app and authenticated BFF
against a controlled upstream in desktop/mobile Chromium, including exports,
filters, redirects, removed variants, retired mapping writes and CSRF. It requires
external temporary Playwright/Chromium dependencies, documented in the script.

`test/reports/run_pg.sh` exercises the real service SQL against disposable PostgreSQL
using a Drogon transport seam. Supply REPORT_TEST_DATABASE_URL,
JSONCPP_SOURCE_DIR and LIBPQ_LIB_DIR (plus the library loader path if needed).
It verifies tenant isolation, posted-only data, exact decimals, budgets, Unknown
types and successful reads with mapping tables absent. For the posted totals it
also covers the date splits, account, OU and G/L filters, removed and retyped
accounts, and revaluation rates and rounding. Never target production.
Native export test artifacts are written outside Git to `/tmp`.
