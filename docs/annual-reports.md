# Industry classifications and Annual Reports

The General Ledger **Reports** menu is now a parent with two submenus:

| Submenu | Route | Contents |
| --- | --- | --- |
| General Reports | `/ledger/reports` | The existing financial report screens (unchanged). |
| Annual Reports | `/ledger/reports/annual` | Annual Report & Financial Statements generated from a template. |

Host administrators also get **Industry classifications** in the host console at
`/host/industry-classifications`.

## Scope decision

Industry classifications are a **host-owned shared catalogue**, exactly like
`core_currencies`: the host administrator maintains the list and publishes one
generic Annual Report & Financial Statement template per classification, while
tenant users read the catalogue and may save their own editable copy of a
template. Every business (accounting unit) is linked to exactly one
classification, and that link chooses the template the Annual Reports page starts
from.

The eleven seeded classifications are the list requested for the ledger upgrade:

| Code | Name | Sort |
| --- | --- | --- |
| `general-trading-retail` | General Trading & Retail | 10 |
| `manufacturing-industrial` | Manufacturing & Industrial | 20 |
| `agriculture-agribusiness` | Agriculture & Agribusiness | 30 |
| `construction-real-estate` | Construction & Real Estate | 40 |
| `technology` | Technology | 50 |
| `transport-logistics` | Transport & Logistics | 60 |
| `hospitality-tourism` | Hospitality & Tourism | 70 |
| `education-training` | Education & Training | 80 |
| `healthcare-pharmaceuticals` | Healthcare & Pharmaceuticals | 90 |
| `professional-business-services` | Professional & Business Services | 100 |
| `non-profit-public-sector` | Non-Profit & Public Sector | 110 |

## Schema (migration 071)

| Table | Purpose |
| --- | --- |
| `core_industry_classifications` | Host catalogue: `code` (lowercase slug, `^[a-z][a-z0-9-]{1,39}$`), `name`, `description`, `sort_order`, `is_active`, audit/soft-delete columns. |
| `host_annual_report_templates` | One live generic template per classification (`uq_host_annual_report_templates_classification`), `code = '<classification>-annual-report'`, `structure` jsonb, `template_version`. The seeded document is the 14-section standard layout described below. |
| `tenant_annual_report_templates` | Tenant copies: `tenant_id`, `industry_classification_id`, optional `based_on_template_id`, `name`, `description`, `structure` jsonb, `template_version`, `is_active`. Unique per tenant on `lower(name)` where `is_deleted = false`. |

`core_accounting_units.industry_classification_id` is `NOT NULL`, references the
catalogue, and is backfilled to `general-trading-retail` for existing businesses.
`trg_core_accounting_units_default_industry_classification` supplies the default
for writers that do not name a classification. Migration 071 is paired with
`071_...down.sql`, and `core_tenant_reset_registry` gains the
`tenant_annual_report_templates` row so tenant resets clear tenant copies only.

## Template document

A template is one JSON document (`schemaVersion: 1`) validated by
`domain_services/reports/AnnualReportTemplateSchema`:

```jsonc
{
  "schemaVersion": 1,
  "classification": "general-trading-retail",   // forced by the server
  "title": "Annual Report & Financial Statements",
  "subtitle": "Financial year ended {{period.endLong}}",
  "accentColor": "#176B53",
  "cover": { "kicker": "...", "tagline": "...", "summary": "...", "facts": [{ "label": "...", "value": "..." }] },
  "performanceHighlights": [{ "label": "Revenue", "metric": "revenue", "note": "optional" }], // max 12
  "sections": [ /* 1–40 sections, unique lowercase `key` */ ]
}
```

Section types:

- `narrative` — paragraphs with tokens.
- `statement` — statement lines with columns for the current and prior year. A
  line's `source` is `heading`, `category`, `account`, `metric` or `blank`, with
  `keys`, `indent`, `style` (`normal|subtotal|total|heading`) and an optional
  `noteRef`.
- `cash-flow` — labels plus optional `detail` to print the derived working-capital
  movements.
- `notes` — numbered notes with paragraphs.
- `signature` — approval paragraphs and signature lines.
- `table` — a template-authored table with 1–8 columns and 1–60 rows. Every cell
  is either `text` (placeholders allowed) or `metric` (+ optional `prior`), so a
  contents page, a statement of changes in equity or a movement note stays bound
  to posted balances. Columns can be right-aligned and `footer` carries the note
  beneath the table.

A classification created after the seed has no generic template yet; the host
editor starts from the same standard document (`starterAnnualReportTemplate`,
source in `frontend/app/features/reports/annual-report-standard-template.ts`) so
version 1 can be published immediately.

The standard layout mirrors the worked example supplied in
`report-templates/Asempa_Fibre_Packaging_2026_Annual_Report.pdf` (14 pages) and is
seeded for every classification with the sections `contents`,
`company-information`, `chairpersons-statement`, `directors-report`,
`independent-auditors-report`, `statement-of-profit-or-loss`,
`statement-of-financial-position`, `statement-of-changes-in-equity`,
`statement-of-cash-flows`, `notes-policies`, `notes-operating-results`,
`notes-operating-assets`, `notes-equity-borrowings` and `approval`.

Figures the ledger cannot derive (dividend movements, directors, auditor,
share capital detail) are printed as editable placeholders in the host template
rather than invented, so the tenant completes them in the editor before
generating the report.

Tokens: `{{period.*}}`, `{{company.*}}`, `{{unit.*}}`, `{{classification.*}}`,
`{{generated.date}}` and `{{metrics.<metric>}}` / `{{metrics.<metric>.prior}}`.
Thirteen account classifications (from mapped account types and chart headings)
and thirty-five metrics are available; both lists are exposed by the schema
helpers so the editor never offers a value the validator rejects. Documents are
capped at 200 KB after normalisation.

## Backend routes

All responses use the standard `{success,result,error}` envelope, `Cache-Control:
no-store`, validation=400, unauthenticated/wrong scope=401, insufficient
privilege=403, missing live UUID=404, reference conflict=409 and DB/commit
failure=503. Creates return 201. Mutations run in one transaction and are
committed before success is reported.

| Method | Path | Authorization |
| --- | --- | --- |
| GET | `/api/v1/shared/industry-classifications` | Tenant JWT; active, nondeleted catalogue (paged, `query` search) |
| GET | `/api/v1/shared/industry-classifications/{id}` | Tenant JWT; one active classification |
| GET | `/api/v1/host/industry-classification-session` | Host JWT + live host admin; `canManageIndustryClassifications` |
| GET | `/api/v1/host/industry-classifications` | Host admin; full catalogue with template summary and live business count |
| POST | `/api/v1/host/industry-classifications` | Host admin; create |
| GET/PUT/DELETE | `/api/v1/host/industry-classifications/{id}` | Host admin; detail, replace, audited soft delete |
| GET | `/api/v1/host/industry-classifications/{id}/template` | Host admin; generic template (structure included) |
| PUT | `/api/v1/host/industry-classifications/{id}/template` | Host admin; publish generic template (insert v1, then `template_version + 1`) |
| GET | `/api/v1/ledger/annual-reports/context/{unitId}` | Tenant JWT; business, classification, host template and custom templates |
| GET | `/api/v1/ledger/annual-report-templates` | Tenant JWT; the tenant's custom templates |
| POST | `/api/v1/ledger/annual-report-templates` | Tenant JWT; save a custom template |
| GET/PUT/DELETE | `/api/v1/ledger/annual-report-templates/{id}` | Tenant JWT; scoped to the caller's `tenant_id` |

Host administration is never granted by a valid host JWT alone: every host-scope
request re-reads a live, active `users.is_host_admin_user = true` row, so
privilege revocation takes effect on the next request. Tenant copies are
validated against the same schema, with `structure.classification` forced to the
classification's own code; a copy without an edited structure starts from the
host generic template so it is always renderable.

Business rules enforced by the service:

- Deleting a classification is refused while live businesses reference it, and
  while it is the last remaining classification.
- Codes stay reserved after soft deletion (unique violation is reported as 409).
- An inactive classification cannot be chosen for new tenant template copies.
- Tenant template names are unique per tenant while live; renaming a template
  without a `structure` keeps the tenant's edited structure.

## Frontend

- `/host/industry-classifications` — host catalogue CRUD, with the generic
  template editor in a dialog and audited delete confirmation.
- `/ledger/accounting-units` and `/ledger/accounting-units/provision` — the
  industry classification is a required field of the business form; existing
  units show their classification in the table, and provisioning preselects the
  first active classification.
- `/ledger/reports/annual` — choose the business and fiscal year, and the page
  loads the context so the classification's host template is applied
  automatically. The tenant can edit any part of the template, generate the
  report from live posted balances, and optionally **Save as custom template**
  (kept per tenant, reusable, and separate from the host generic template), or
  **Reset to host template**. Generated reports export to PDF, Word, Excel or the
  browser print dialog.
- `/ledger/reports` — the existing General Reports screen, unchanged.

Server proxies mirror the backend under `/api/host/industry-classifications`,
`/api/host/industry-classification-session`,
`/api/shared/industry-classifications`, `/api/ledger/annual-report-templates`
and `/api/ledger/annual-reports/*`; browser code only uses relative URLs. The
annual report data proxy `/api/ledger/annual-reports/data` performs three posted
balance reads (this year end, prior year end, and the day the prior year opened)
plus the chart headings and the line snapshot the cash-flow statement is derived
from.

## Numbers

`frontend/app/features/reports/annual-report.ts` classifies every posted account
into the thirteen classification keys from its mapped `AccountType`
(0 assets, 1 liabilities, 2 equity, 3 revenue, 4 expenses) plus chart heading and
account-name heuristics, then produces:

- statement figures by category movement year on year;
- profit as revenue + other income − cost of sales − operating expense −
  depreciation − finance cost − income tax;
- cash flow as profit + depreciation − Δ current assets + Δ current liabilities
  (operating), − Δ non-current assets (investing), and Δ non-current liabilities +
  Δ equity (financing), with a printed difference row and a warning when it does
  not tie to the change in cash;
- money text through `Intl.NumberFormat('en-GH')` with the business currency and
  `display_decimals`, and ratios as `x` or `%`.

Templates the tenant cannot satisfy (for example an empty ledger) still generate,
with warnings listed on the page.

## Verification

- `npm --prefix frontend run typecheck`
- `npm --prefix frontend run build`
- `test/users/industry_classification_service_test.cc` (part of
  `test/users/run.sh`): schema validation, host-admin re-verification, tenant
  read-only catalogue, create/update/delete rules, template versioning, tenant
  custom template create/rename/delete and the annual report context.
- `test/users/accounting_unit_service_test.cc`: a business without a valid
  industry classification is rejected before any write.
- The seeded and starter documents were validated with the real
  `AnnualReportTemplateSchema` (14 sections, 18 KB, within the 200 KB cap) and
  rendered through `buildAnnualReport` with a synthetic posted-balance source.

## Known follow-ups

- The three new tables do not yet have drogon model classes; the services read and
  write them with parameterised SQL. Generate `CoreIndustryClassifications`,
  `HostAnnualReportTemplates` and `TenantAnnualReportTemplates` with `drogon_ctl`
  before other code starts using `CoroMapper` for them.
- The standard layout is seeded from migration 071 and duplicated in
  `annual-report-standard-template.ts` for classifications created later. Keep the
  two copies in step when the standard report changes; a host re-publish bumps
  `template_version` and leaves tenant copies intact.
- Narrative wording is generic. Sector-specific paragraphs come from the per
  classification seed text (`__SECTOR__`, `__REVIEW__`, `__DRIVERS__`,
  `__POLICY__`) and can be refined per classification in the host editor.
