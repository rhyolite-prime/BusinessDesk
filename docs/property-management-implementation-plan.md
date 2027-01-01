# Property Management Module — Implementation Plan

**Document status:** Proposed v0.2 — dual-product delivery plan derived from the behavioral specification

**Baseline reviewed:** current repository branch, including migrations through `066_payroll_salary_increments.sql`

**Specification:** [Property Management behavioral specification](property-management-specification.md)

**Planning baseline:** MEWS Operations PMS plus Oracle OPERA Cloud Property Management **Release 26.5 PMS workflows**

**Localization baseline:** configurable global behavior plus Ghana-focused tax, invoicing, fiscalization, privacy, and reporting review

**Planning assumption:** a hotel/accommodation PMS; the existing rental module is not silently repurposed

**Implementation status:** plan only; no schema, API, UI, fiscal certification, legal compliance, or full MEWS/OPERA parity is claimed

## 1. Delivery objective and release boundary

Build a production-ready, tenant-isolated Property Management module in BusinessDesk’s existing architecture. The delivery combines the MEWS Operations PMS baseline with the OPERA Cloud Property Management 26.5 PMS workflows, while keeping separately packaged Oracle products and services in adjacent/integration scope. The first deliverable is a usable operational PMS slice, followed by financial, housekeeping, reporting, multi-property, and integration releases.

The implementation must satisfy the requirement IDs and acceptance criteria in the specification. A screen or CRUD endpoint alone is not “done”: each vertical slice must include persistence, authorization, business invariants, audit, API/BFF contracts, frontend states, and tests. Public documentation does not prove exhaustive parity; every capability must have an explicit PMS-CORE, OPERA-CORE, PMS-EXT, ADJACENT, or DECISION classification.

### 1.1 Recommended release slices

| Slice | Outcome | Relationship to MEWS/OPERA scope |
| --- | --- | --- |
| Foundation | Secure tenant/property model, schema, permissions, audit, flexible configuration, shared UI shell | Enables PMS-CORE and OPERA-CORE requirements |
| Setup and profiles | Properties, spaces/services/products, guest/company/sales profiles, geographic/fiscal reference data | PMS-CORE setup/profile requirements plus OPERA profile/master-data workflows |
| Pricing and inventory | MEWS rates plus OPERA rate families, currencies, posting rhythms, restrictions, availability and allocation | Shared pricing/inventory requirements and OPERA rate administration |
| Reservations/front desk | Timeline, complex/linked reservations, groups/blocks/wash schedules, leisure, check-in/out and front-desk workspace | PMS-CORE operational requirements plus OPERA reservation/front-desk workflows |
| Finance and business day | Bills/folios, payments adapters, AR, commissions, comp accounting, ledgers, close and GL reconciliation | PMS-CORE financial requirements plus OPERA finance workflows; native payments remain separate |
| Operations and enterprise | Housekeeping/maintenance/task schedules, leisure/service workflows, reports/stationery/exports, multi-property, roles and scoped APIs | PMS-CORE, OPERA-CORE and PMS-EXT requirements |
| Administration and data movement | Configuration shells, imports, synchronization, outbound systems, resynchronization and interface monitoring | OPERA administrative/integration surface, implemented as BusinessDesk contracts |
| Pilot and hardening | Migration, Ghana legal/tax review, fiscal adapter evidence, security, load, accessibility, operations and rollout | Production readiness gate; no compliance claim without approval |
| Adjacent products | Booking engine, channel manager, RMS, full events, loyalty, advanced housekeeping, native payments/mobile/BI/AI, gaming and other separately packaged products | Separate programs with separate estimates and approvals |

## 2. Repository-specific starting point

### 2.1 Existing capabilities to reuse

| Area | Current repository capability | Implementation implication |
| --- | --- | --- |
| Backend | C++20 Drogon controllers, domain services, DTOs, generated ORM models | Add one thin `PropertyManagementController` and one public `PropertyManagementService`; do not generate CRUD controllers |
| Persistence | PostgreSQL 15+ migrations under `database/migrations/`, current highest migration is `066` | Add numbered, reversible migrations after the current highest number; use lowercase `snake_case` and a `pm_` prefix |
| Authentication | `TenantJwtAuthFilter`, `JwtRequestAuth`, live user/tenant checks, permission resolution | Derive tenant/actor from JWT; add property and operation authorization in the service |
| Entitlements | `TenantAccountService::moduleForPath` and tenant module subscriptions | Add an explicit PMS module key and path mapping; do not assume `property_rentals` entitles hotel PMS |
| Financial foundation | Accounting units, currencies, journals, GL posting and reconciliation services | Use the existing GL posting contract; do not duplicate or bypass double-entry rules |
| Shared identities | `core_customers`, customer service, `hr_employee_biodata`, departments/users/roles | Decide and document guest/employee identity mappings before adding foreign keys |
| Documents | Document Management service and private storage | Use it for contracts, identity documents and attachments rather than public file URLs |
| Frontend | Nuxt 4, Tailwind/shared layers, same-origin BFF pattern, module catalog and navigation registry | Add a property-management workspace and server-only API adapters; browser calls remain relative/same-origin |
| Testing | C++ service/controller seam tests, PostgreSQL/PGlite tests, Nuxt typecheck/build and browser tests | Add real PostgreSQL/Drogon integration and multi-user E2E tests, not only mocks |

### 2.2 Existing rental-module collision

The current frontend catalog describes `property-rentals` as a **preview** module for rental units, lease agreements, tenant accounts, rent schedules, and maintenance requests. Its subscription key is `property_rentals`, and its backend path mapping is `/api/v1/property-rentals`.

That is a different product from MEWS’s reservation/front-desk PMS. The implementation must not overwrite or silently reinterpret it.

**Recommended decision:** create a new module key `property_management`, route prefix `/api/v1/property-management`, frontend route `/property-management`, and `pm_` tables. If the product owner instead wants to extend `property_rentals`, Phase 0 must approve a combined-domain design, subscription migration, route compatibility, and a complete inventory of existing rental behavior before any schema changes.

## 3. Architecture and module responsibilities

### 3.1 Module boundaries

- `PropertyManagementController` owns HTTP routing, request parsing/serialization, and HTTP status mapping. It remains thin.
- `PropertyManagementService` owns all public PMS use cases and business invariants. Implementation may be split into internal files for setup, inventory/rates, reservations, finance, operations, and integrations, but there is one public module service.
- DTOs under `dto/property_management/` define public camelCase JSON contracts. Persistence entities are never returned directly.
- Generated ORM models under `models/` are used for ordinary persistence. Parameterized raw SQL is reserved for genuinely complex reporting/availability queries, with whitelisted filters and tenant/property scope.
- Shared authentication, audit, document, notification, and integration infrastructure is reused. A separate business service is not created for every screen.
- Cross-module workflows use explicit versioned contracts or service calls inside a transaction. The PMS must not directly update another module’s tables to simulate a handoff.

### 3.2 Proposed source layout

```text
controllers/
  PropertyManagementController.h
  PropertyManagementController.cc

domain_services/property_management/
  PropertyManagementService.h
  PropertyManagementInternal.h
  PropertyManagementSetup.cc
  PropertyManagementProfiles.cc
  PropertyManagementInventory.cc
  PropertyManagementReservations.cc
  PropertyManagementLeisure.cc
  PropertyManagementFinance.cc
  PropertyManagementOperations.cc
  PropertyManagementAdministration.cc
  PropertyManagementIntegrations.cc
  PropertyManagementGhana.cc

dto/property_management/
  ... request/response DTOs and enums ...

models/
  Pm... generated ORM models ...

database/migrations/
  067_property_management_foundations.sql
  067_property_management_foundations.down.sql
  068_property_management_inventory_rates.sql
  068_property_management_inventory_rates.down.sql
  069_property_management_reservations.sql
  069_property_management_reservations.down.sql
  070_property_management_finance.sql
  070_property_management_finance.down.sql
  071_property_management_operations_reporting.sql
  071_property_management_operations_reporting.down.sql
  072_property_management_administration.sql
  072_property_management_administration.down.sql
  073_property_management_integrations.sql
  073_property_management_integrations.down.sql
  074_property_management_ghana_localization.sql
  074_property_management_ghana_localization.down.sql

frontend/app/
  pages/property-management/
  features/property-management/
  layouts/admin-property-management.vue

frontend/server/
  api/property-management/
  utils/property-management-api.ts

test/property_management/
```

The migration numbers above are proposed starting points. If another migration is added before implementation, use the next unused numbers and preserve dependency order. Each down migration is for disposable development databases only; production rollback requires a reviewed forward-fix or restore plan.

### 3.3 Schema delivery sequence

| Migration | Contents | Dependencies / invariants |
| --- | --- | --- |
| Foundations | `pm_property`, settings, portfolios/property groups, space types/categories/spaces/public-space types, services/products, tax/accounting categories, buildings/groups/floors/bed types/room features/maintenance codes, flexible fields/configuration, audit/outbox base, reset registry entries | Tenant/property/accounting-unit guards; no financial tables yet |
| Inventory and rates | MEWS and OPERA rate families/groups, adjustments, restrictions, vouchers, policies, currencies/posting rhythms, availability blocks/segments/room pools, rate/availability projections | Effective dates, rate snapshots, restriction/sell-limit rules, currency/posting fixtures, concurrency-safe availability |
| Reservations/profiles | Guest/contact/company/travel-agent/source/sales profiles, relationships/consent, geographic/fiscal reference data, reservations and children, complex links/shares, groups/rooming lists/wash schedules, leisure experiences, house use, space status/tasks | Occupancy intervals, state machine, allocation/overbooking, profile/employee references, relationship and segment invariants |
| Finance | Bills/folios/billing windows, order/accounting items, payments/allocations, AR invoices/accounts, commissions/comp records, rebates/deposits, business-day close, GL handoff records | Immutable postings, exact decimals/tax snapshots, idempotent GL/payment integration, AR/City ledger reconciliation |
| Operations/reporting | Housekeeping/task schedules/supplies, maintenance/service orders, leisure reports, report definitions/stationery/exports, action-log projections, portfolio dashboard queries | Authorized report scope, scheduled-export outbox, metric fixtures |
| Administration/interfaces | Configuration shells, role/charge permissions, device/external-system mappings, synchronization/import/outbound/resynchronization records | Scoped secrets, audited utilities, idempotent conflict queues, retry/dead-letter and monitoring |
| Ghana localization | Jurisdiction/tax rule versions, separate NHIL/GETFund/VAT components, tourism-levy configuration, invoice templates, fiscal adapter/outbox evidence, privacy/retention configuration | Ghana rules require qualified approval; no certification or automatic filing claim |

All tenant-owned tables are registered in `core_tenant_reset_registry` with a deliberate reset group. Financial/audit retention and tenant-reset behavior require security/finance approval before the reset flow is enabled.

### 3.4 Cross-module contracts

| Integration | Contract and safety rule |
| --- | --- |
| General Ledger | Submit balanced, idempotent posting batches through the existing GL service/contract. PMS retains source-document ownership; GL retains ledger balances. Failed postings remain visible and retryable. |
| Accounts Receivable | Decide whether hotel invoice/city-ledger ownership stays in PMS or is handed to AR. Do not create two competing invoice ledgers; document the transition and reconciliation. |
| Customers / CRM | Map PMS guest profiles to existing customer IDs where appropriate. Preserve AR/receipt references and define merge/duplicate behavior. |
| HR / employees | Reference `hr_employee_biodata` for housekeeping assignees and supervisors; enforce tenant/property/role scope. |
| Document Management | Store contracts, registration/identity documents and attachments through its authorized private-storage API; PMS stores metadata and access classification. |
| POS / additional services | Ingest idempotent order-item commands with source ID and consumption timestamp; never let a POS client directly edit a PMS bill. |
| Payments | Provider adapter commands and signed state webhooks; store only provider references/tokens approved by the payment security design. |
| Channel manager / OTA / CRS | Availability/rate/reservation adapters with mapping keys, idempotency and conflict queues; channel product functionality remains separate. |
| Notifications | Durable outbox for email/invoice/reminder/report delivery; recipient permission and template version are recorded. |
| Ghana fiscal/GTA/GRA integrations | Versioned adapter contracts for approved E-VAT/fiscal and tourism-levy evidence; separate tax/levy data, scoped credentials, offline/retry status, and qualified approval before submission. No automatic certification or filing claim. |
| Leisure providers | Optional scheduling/status/payment adapters with idempotency and property/resource mapping; external provider capability remains adjacent. |
| Administration/data movement | Configuration-shell and data-import contracts, synchronization/conflict queues, outbound mappings, SFTP/SMTP/external databases, and resynchronization history use scoped permissions and audit. |

## 4. Phased delivery plan

The ranges below are rough elapsed-time estimates assuming approximately four engineers (two backend and two frontend), one QA engineer, and part-time product, security, and DevOps support. They assume stable decisions and no external provider certification delay. Phases may overlap only where their dependencies are satisfied; they are not a commitment to full MEWS OS or Oracle-suite parity, and external certification/legal review can extend the schedule.

### Phase 0 — Discovery, dual-product parity contract, and architecture decision (2–3 weeks)

**Work**

1. Resolve the domain/module-key decision and preserve the existing `property_rentals` behavior.
2. Approve the combined PMS-CORE/OPERA-CORE/PMS-EXT/ADJACENT/DECISION matrix, target MEWS package/region, OPERA 26.5 subscription controls, and first-release requirement IDs. Review the working adjacent classifications explicitly rather than silently accepting them.
3. Interview front desk, reservations, groups/sales, leisure, housekeeping, maintenance, finance/AR, commissions, revenue, property/portfolio administrators, and integrators. Document personas, fields, permissions, and edge cases.
4. Confirm property/service types, target jurisdictions, currencies/languages, business-day and editable-history settings, payment/channel/document/fiscal providers, and multi-property model. Record the Ghana-focused legal/tax/privacy review plan.
5. Inventory existing customer, employee, accounting-unit, document, GL, subscription, and tenant-reset relationships.
6. Produce the data dictionary, OpenAPI draft, threat model, migration inventory, requirement-to-source traceability, acceptance-test matrix, and delivery estimate. The complete 26.5 TOC, including room/inventory/public-space/task/function-space coverage, must be mapped to article-level evidence; mark datasheet-only/unverified OPERA claims as DECISION rather than implementing them by assumption.

**Exit criteria**

- Product owner approves scope, the dual-product baseline, adjacent/integration boundaries, and the rental-versus-hotel module decision.
- Every PMS-CORE/OPERA-CORE requirement has an owner, release slice, source, and acceptance test; every ADJACENT item has a separate backlog, integration contract, or explicit exclusion; every DECISION item has a resolution gate.
- Security/finance approve the identity, payment, immutability, privacy, and GL integration approach.
- Ghana tax/legal/privacy reviewers identify required rules and evidence; no production fiscal or statutory claim is made without their approval.
- Engineering approves schema, API, worker/outbox, administration/import/synchronization, and frontend architecture.

### Phase 1 — Security, schema foundation, and shared workspace (3–4 weeks)

**Work**

1. Apply foundation migrations to a disposable PostgreSQL database; generate/review ORM models with generated REST controllers disabled.
2. Add tenant/property/accounting-unit guards, property grants, PMS permissions, subscription mapping, optimistic versions, audit events, flexible-field/configuration metadata, role/charge-permission foundations, and reset-registry entries.
3. Implement property/portfolio CRUD and settings APIs, property switcher, BFF adapter, and the shared workspace/layout/navigation.
4. Add standardized validation, error mapping, correlation IDs, no-store responses, pagination, and idempotency helpers.
5. Establish CI for C++ build/tests, Nuxt typecheck/build, migration checks, and security policy checks.

**Exit criteria**

- Clean database migrates up/down/up in a disposable environment; models compile.
- Users cannot access another tenant/property or call an operation without permission/subscription.
- Property settings and portfolio/property-group APIs have authorized UI/API round trips and audit events.
- No credentials or demo fallback are required in production configuration.

### Phase 2 — Property setup, spaces/services/products, and profiles (3–4 weeks)

**Work**

1. Implement space types, categories, spaces, capacity/features/assignment strategies, bookable services, service readiness, products, room classes/types/pools, and inventory segmentation foundations.
2. Implement guest/contact/company/travel-agent/source/sales-account profiles, booker/guest/profile relationships, consent/internal fields, protected projections, stay/block history, preferences, and approved merge/deduplication behavior.
3. Implement geographic, identification, fiscal-guest/tax-office, address/communication, preference, marketing/source/origin, and sales-account reference data with effective dates and property/chain scope.
4. Build setup screens and profile dashboard with loading/error/empty/permission states; add flexible fields and profile privacy/protection rules without arbitrary code execution.
5. Add staged CSV/XLSX import for spaces/rates/profiles/relationships where required: preview, row-level errors, duplicate detection, confirmation, and audit; never write an upload directly to live tables.
6. Integrate document uploads and employee references using the existing services.

**Exit criteria**

- A property can be configured from intake through a bookable service with spaces, categories, products, and active rates.
- Service readiness is enforced server-side; invalid category/capacity/service-period changes are rejected safely.
- Sensitive profile fields and documents are not exposed to unauthorized roles; imports are previewed and auditable.

### Phase 3 — Rates, restrictions, vouchers, availability, and allocation (4–5 weeks)

**Work**

1. Implement MEWS base/dependent rates and OPERA base/dynamic-base/advanced-daily/advanced-dynamic/BAR/BAR-based/tiered rate families, rate groups, approvals/protection, package inclusions, multi-transaction rates, and default-routing rules.
2. Implement pricing grids, category/date overrides, occupancy/age buckets/thresholds, tax inheritance/overrides, posting rhythms (nightly/weekly/monthly), original/quote currency and effective/fixed conversion snapshots, discounts, promotions/coupons, hurdle/yield configuration, and property-calendar/day types where enabled.
3. Implement the rate calculation engine and immutable reservation/rate snapshots with exact decimal arithmetic, currency/posting fixtures, and rounding tests.
4. Implement restrictions, exceptions, sell limits/channel-limit contracts, override permission, vouchers, payment/cancellation policy snapshots, inventory segmentation/room pools/rotation, and restriction preview.
5. Implement availability calculations, shared-service inventory, item inventory, availability adjustments, assignment strategies, discrete/diffusive overbooking, and concurrency-safe allocation.
6. Build rate/restriction/voucher/promotion setup and availability screens; add a read-only timeline foundation and allocation preview.

**Exit criteria**

- Golden rate fixtures match approved calculations, including dependent rates, extra occupancy, vouchers, taxes, and rounding.
- Restricted rates and sell limits behave correctly with and without override permission.
- Concurrent reservation attempts cannot silently double-book a physical space; overbooking is visible and resolvable.
- Existing reservation prices do not change when rate configuration changes.

### Phase 4 — Reservations, timeline, and front desk (5–6 weeks)

**Work**

1. Implement reservation CRUD, Look to Book search, Reservation Sales Screen behavior, confirmation numbering, guest/booker/company/voucher/segment selection, guests by age, requested/assigned spaces, products/packages/items, quotes, walk-ins, fixed charges, alerts/traces, and reservation documents.
2. Implement the full reservation state machine plus OPERA multi-segment/daily details, linked/shared/split/merged/back-to-back reservations, accompanying guests, waitlist/on-request acceptance, pseudo/owner reservations, property moves, mass operations, turnaways, and closing scripts.
3. Implement editable-history validation, check-in/check-out, undo/cancel/restore, no-show/confirmation-missed scheduling, reason/audit requirements, advance/mass/auto check-in, pre-registration/e-signature, room hold/queue/swap/shift, scheduled/early checkout, and registration cards.
4. Build the interactive timeline, details panel, arrivals/departures/stayovers, room moves/upgrades, locks, overbooking resolution, front-desk service orders/Track It/tickets/locators/transportation/messages, and keyboard/list alternative.
5. Implement house-use and availability blocks, OPERA master/sub-blocks/allocations, deduct/non-deduct/elastic rules, tour series, rooming-list import, wash schedules, group billing inputs, bulk actions, and simple-event boundary handling.
6. Implement leisure experience catalog, resource/location schedules, timing/pricing, primary/inventory/shared resources, recurring schedules, multi-day courses/individual sessions, bookings/cancellations/passer-by bookings, reports, and business events without implying an external leisure provider.
7. Add key-encoder command hooks and optional payment/preauthorization checks without making a provider mandatory for basic front-desk operation.

**Exit criteria**

- End-to-end reservation creation through check-in/check-out works for a real test tenant.
- State transitions, no-show behavior, cancellation fees, room moves, locks, and editable-history windows pass API and browser tests.
- Group/rooming-list and overbooking workflows preserve references and audit history.
- Timeline actions are usable without drag-and-drop and on mobile-sized screens.

### Phase 5 — Billing, payments, ledgers, business day, and GL (6–8 weeks)

**Work**

1. Implement bills/folios/billing windows/complimentary windows, owners/counters, folio styles/routing/split billing/history, order items, accounting items, split/move items, products/packages, deposits, rebates, invoices/proforma invoices, batch folios, and bill closing.
2. Implement payment policies, billing automations, payment routing, pre/post-stay charging, open-folio behavior, Unpaid items/Deposits, balanced-bill checkout automation, group billing, currency exchange, gift cards/vouchers, Post It/cross-property charge adapters, and cashier sessions/journal.
3. Add manual cash/bank/external payments and provider adapter contracts for authorization/capture/refunds/preauthorization/settlement/Pay By Link/credit-limit overage/chargebacks/payouts. Do not store raw card data or claim native Oracle Payments compatibility.
4. Implement AR accounts/direct bills/transfers/fixed charges, AR invoice generation/finalization/allocation/aging/reminders/statements, agent/source commissions/holds/payment activity/EFT mapping, complimentary accounting, and transaction diversion.
5. Implement receivable tracking, due/overdue status, Deposit/Guest/City ledgers, trial balance, ledger activity, tax/deposit configuration, no-show posting rules, and reconciliation queries.
6. Implement continuous posting, configurable business-day/EOD close, income audit, mandatory/optional procedures, editable-history windows, fraud-review exceptions, idempotent close worker, failure/dead-letter handling, and close evidence.
7. Connect balanced posting batches to the existing GL service and define AR/POS/payment/fiscal handoffs. Build billing, payment, AR, commission, ledger, and close screens.

**Exit criteria**

- A consumed charge can be corrected without editing immutable accounting history; operational and ledger reports explain the difference.
- Payments allocate correctly, failed provider calls never create false successful balances, and duplicate retries are idempotent.
- Checkout blocks or closes bills according to the approved rules; invoices and City ledger reflect receivable-tracking settings.
- Business-day close is atomic/idempotent and produces a reconciled trial balance; GL batches reconcile to source documents.
- Finance and security approve the payment/tax/accounting design before pilot use.

### Phase 6 — Housekeeping, reporting, multi-property, and integrations (4–6 weeks)

**Work**

1. Complete space-status reports, housekeeping board/forecasts, assignee/task sheets/credits/auto-priority, reservation cleaning details/supplies/schedules, turndown/instructions, discrepancies, maintenance requests/service orders, and responsive housekeeping/charge-posting workflows.
2. Implement the MEWS and OPERA report catalogs, metric definitions, drill-through, filters, exports, stationery/templates/QR codes, scheduled report delivery, action-log search, and copy-to-multiple-properties authorization where applicable.
3. Implement portfolio/property groups, central entity mapping, chain/template/property roles, transaction-code associations, central/property user/interface administration, portfolio dashboard, and shared-profile policy.
4. Implement flexible fields/Page Composer/dashboard/search/navigation configuration, property localization/control settings, and versioned configuration-code copying without arbitrary code execution.
5. Implement scoped REST credentials, webhook/business events, integration connection registry, external-system/data-value mappings, provider test/status actions, device/interface logs, and reliable outbox retries.
6. Implement configuration shell import/export, staged data imports, synchronization/conflict queues, outbound systems/SFTP/SMTP/external databases/domain allowlists, resynchronization history, and interface monitoring as BusinessDesk-owned contracts.
7. Add report/export browser tests, scheduled-job tests, multi-property permission tests, role/charge-permission tests, import/synchronization tests, and integration contract tests.

**Exit criteria**

- Housekeeping, maintenance, front-desk, and room status agree without exposing unauthorized financial data; task schedules and extensions behave according to the approved policy.
- Every required report has signed-off metric fixtures and authorized exports; large exports are asynchronous and retryable; stationery remains a safe versioned template, not arbitrary SQL/code.
- Portfolio users receive only their approved property scopes; central mapping preserves local historical IDs.
- API/webhook consumers can test, retry, and inspect deliveries without receiving other tenants’ data.
- Imports and synchronization are resumable/idempotent, show row-level or partial failures, and never bypass immutable financial state.

### Phase 7 — Hardening, migration, pilot, and release (3–4 weeks)

**Work**

1. Run the complete unit, PostgreSQL/Drogon integration, API contract, frontend, accessibility, security, load, backup/restore, import/synchronization, and E2E suites, including OPERA relationship/rate/finance/administration fixtures.
2. Build and reconcile the tenant data-migration process: source mapping, staged validation, duplicate/error review, counts/totals/checksums, configuration-shell/data-import review, and sign-off.
3. Rehearse cutover with a frozen legacy-write window or a tested idempotent sync; never perform uncoordinated dual writes. Reconcile resynchronization and outbound queues before switching.
4. For any Ghanaian pilot, obtain and attach qualified tax/legal/privacy/GTA/GRA review, approved effective-dated rules, invoice fixtures, fiscal-provider evidence, and registration/filing responsibilities. Do not enable an uncertified E-VAT or statutory submission path.
5. Configure feature flags, monitoring/alerts, support runbooks, training, sandbox data, backup verification, and rollback/forward-fix procedures.
6. Pilot with one property and a small set of front-desk/housekeeping/maintenance/finance users; resolve defects before broader rollout.

**Exit criteria**

- A clean environment can migrate, configure a property, complete reservation → charge → payment → checkout → invoice → business-day close → reports, and reconcile to GL; OPERA-specific reservation/group/finance/admin fixtures also pass.
- Cross-tenant/property isolation, immutable financial history, concurrent allocation/payment/close, import/synchronization recovery, and failed-provider recovery pass.
- Accessibility, responsive, security, performance, restore, and operational-readiness gates pass.
- Ghanaian go-live additionally has qualified tax/legal/privacy/GTA/GRA approval and documented fiscal-integration evidence; no uncertified compliance claim remains.
- Product owner and pilot property approve go-live; no critical defects remain.

### Phase 8 — Adjacent MEWS and OPERA products (separate estimates)

Do not start these as hidden work inside the PMS phases:

1. MEWS booking engine, guest portal, online check-in/out, messaging, kiosk, digital keys, native mobile, channel manager, direct OTA/CRS distribution, RMS, advanced housekeeping/Flexkeeping, native payments/PCI, POS, custom BI, AI Smart Tasks, and full Events.
2. OPERA Cloud Central/Enterprise Management, Distribution/channel publishing, full Sales and Event Management/function diary/catering resources, Loyalty/membership point and reward programs, Guest Engagement/Nor1/AI offers, Reporting and Analytics/custom BI, Mobile Guest Experience/native guest apps, Oracle Payments/terminals, gaming accounting/patron systems, and vacation ownership unless separately approved.
3. OPERA Exchange/Cloud Hub/OXI/OEDS/OHIP integrations, OFIS fiscal integration, third-party lock/payment/ID-scanner providers, and jurisdiction-specific fiscal/statutory adapters require explicit adapter contracts and provider/legal review; they are not automatically included in the PMS release.

Each receives its own discovery, subscription/packaging decision, provider/legal review, security threat model, estimate, and release gate. PMS-EXT adapter work in earlier phases must remain limited to the approved BusinessDesk contract and must not silently become a full adjacent product.

## 5. Vertical-slice implementation pattern

For every resource or workflow, use the same sequence:

1. Write the PMS-CORE/OPERA-CORE/PMS-EXT requirement ID (or Ghana decision ID), source/version, classification, state transitions, authorization matrix, DTO, validation rules, and acceptance tests. Do not start a DECISION row until its gate is resolved.
2. Add the migration and constraints; generate/review ORM models without generated CRUD controllers.
3. Implement service use cases with tenant/property/permission checks, transactions, optimistic versions, audit, and idempotency where required.
4. Add thin controller routes and consistent HTTP/error responses.
5. Add same-origin Nuxt BFF routes and a server-only upstream adapter; never put upstream credentials or bearer tokens in browser code.
6. Build the Nuxt page/components with loading, empty, error, stale-version, and forbidden states.
7. Run unit, PostgreSQL integration, API, and browser tests before marking the slice complete.

## 6. API and frontend delivery map

The detailed behavioral route contract is in the specification. The frontend delivery order is:

1. Property switcher, dashboard, property/settings/flexible fields, chain/property users/roles/charge permissions, and audit foundation.
2. Services/spaces/room pools/products, guest/contact/company/sales profiles, relationships, consent, and geographic/marketing/source reference data.
3. MEWS and OPERA rates/restrictions/vouchers/promotions/currencies/posting rhythms, availability/segmentation, and allocation.
4. Timeline, complex reservations/links/shares/waitlist, groups/rooming lists/wash schedules, leisure, front desk, maintenance/service orders, and housekeeping/task schedules.
5. Bills/folios/billing windows/payments/AR/commissions/comp records/invoices/deposits/rebates, ledgers, fiscal adapter evidence, and business-day/EOD close.
6. Reports/stationery/export queue, portfolio administration, configuration administration, imports/synchronization/outbound/resynchronization, integrations, and API credentials.
7. Ghana-localized invoice/tax/levy/privacy/reporting configuration only after the relevant qualified review and provider gate.

Use explicit action endpoints for state transitions and financial operations. Do not expose generic “update status” or “update balance” routes. Preserve decimal strings, UTC timestamps plus property time zone, bounded pagination, and no-store responses.

## 7. Data migration and cutover

1. Inventory source properties, spaces/room types/pools, rates/currencies/posting rhythms, guests/profiles/relationships, reservations/segments/links, blocks/rooming lists/wash schedules, leisure bookings, bills/folios/AR/commissions, payments, invoices, documents, users/roles, and historical audit data. Record source IDs and unresolved mappings.
2. Define canonical mappings for property, accounting unit, existing customer, employee, rate, voucher, product/package/item, leisure experience, AR account, commission/bank account, document, fiscal provider, and document/receipt sequence IDs. Do not invent missing financial or identity values.
3. Import configuration shells and supported data in bounded, resumable batches with preview/validation, row-level errors, duplicate detection, checksums, conflict review, and a review queue; use the OPERA import categories only through BusinessDesk-owned contracts.
4. Deploy compatible readers and shadow availability/rate/close calculations behind tenant flags. Compare results against approved fixtures before enforcement.
5. During cutover, freeze affected legacy writes or use a tested idempotent sync with a watermark and final reconciliation. Do not run uncoordinated dual writes.
6. Reconcile counts, IDs, statuses, reservation totals, bill/payment balances, invoice totals, and GL batches. Obtain property/finance approval.
7. Switch reads/writes only after backup verification. Publish API deprecation notices before retiring old contracts; use a tested forward fix or reconciled restore if new incompatible writes exist.

## 8. Test and release gates

### 8.1 Unit and domain tests

- Reservation and bill state machines, no-show/cancellation, room moves/locks, editable-history windows, OPERA multi-segment/linked/shared/waitlist/property-move rules, and group block/wash-schedule behavior.
- Rate/dependent-rate/OPERA rate-family/occupancy/currency/posting-rhythm/voucher/tax calculations, exact decimal rounding, and snapshot immutability.
- Availability formulas, shared services, item inventory, overbooking modes, assignment strategies/rotation, leisure capacity, and close/business-day boundaries.
- Payment allocation, OPERA billing-window/folio/AR/commission/comp states, rebate/counter-entry behavior, and ledger reconciliation.
- Ghana VAT/NHIL/GETFund/tax-inclusive-total, tourism-levy separation, effective-dated historical rules, and fiscal retry fixtures after qualified approval.
- Permission/property-scope rules, role/charge associations, flexible-field authorization, import/synchronization idempotency, and integration keys.

### 8.2 PostgreSQL and Drogon integration tests

- Migration up/down/up on a disposable database, constraints/indexes, reset registry, and ORM compatibility.
- Tenant/property/accounting-unit isolation and cross-module reference protection.
- Transaction rollback for reservation/relationship, allocation/wash schedule, payment/AR/commission, close, GL handoff, import, synchronization, and outbound/resynchronization failures.
- Concurrent reservation/allocation, payment capture, close, configuration change, import, and numbering attempts.
- Real provider/GL/fiscal contract fakes with failure, timeout, duplicate, offline, partial, and retry scenarios; Ghana fiscal tests require approved provider fixtures and never assert certification from a fake.

### 8.3 API and frontend tests

- Route/status/error contracts, validation, pagination, no-store headers, origin protection, subscription and permission denial.
- BFF token forwarding without browser exposure; same-origin requests and no hard-coded localhost in production code.
- Nuxt typecheck/build, responsive browser tests, keyboard/screen-reader basics, stale edits, error/empty/loading states, and non-color status cues.
- Import preview/error download, export authorization, scheduled delivery, correlation IDs, flexible-field/role/charge permission UI behavior, configuration administration, synchronization/resynchronization status, and no arbitrary template/code execution.
- Ghana invoice field and privacy/retention workflows are tested against approved fixtures; no test labels an adapter E-VAT certified without real provider evidence.

### 8.4 End-to-end and operational tests

- Configure property → rate → reservation → check-in → charge → payment → checkout → invoice → business-day close → reports → GL reconciliation, plus OPERA group/leisure/AR/commission/admin scenarios.
- Overbooking, no-show, undo/cancel/restore, room move, linked/shared/waitlist reservation, wash schedule, split bill/AR allocation, rebate, failed payment/fiscal retry, failed close/import/synchronization retry, and cross-tenant attack attempts.
- Security/privacy review, Ghana tax/legal/privacy/GTA/GRA review where applicable, load/performance tests, backup/restore drill, migration/rehearsal of imports and resynchronization, alert/runbook validation, and pilot sign-off.

## 9. Risks and mitigations

| Risk | Mitigation |
| --- | --- |
| Hotel PMS is confused with the existing rental module | Phase 0 domain decision; preserve `property_rentals`; use a new module key by default |
| Scope expands into all MEWS or Oracle-suite products | Approved dual-product PMS-CORE/OPERA-CORE/PMS-EXT/ADJACENT/DECISION matrix and separate Phase 8 programs |
| Public datasheet claims are mistaken for implementable PMS behavior | 26.5 source traceability, subscription-control review, and explicit DECISION gates for unverified/vacation-ownership claims |
| Ghana rules or fiscal claims are implemented without qualified approval | Effective-dated configurable rules, hotel-specific invoice fixtures, legal/tax/privacy/GTA/GRA review, and fiscal-provider evidence before go-live |
| Double booking under concurrency | Transactional allocation, locking/optimistic versions, overbooking placeholders, concurrency tests |
| Financial history is rewritten | Separate order/accounting items, immutable postings, linked counter entries, close snapshots |
| Payment/provider complexity | Adapter contract first, manual/external payment recording, no raw card storage, provider security review |
| Cross-tenant or cross-property data exposure | Server-derived identity, property grants on every operation/report/export/job, independent security tests |
| Timeline performance | Indexed availability projections, bounded queries, asynchronous large reports, measured load targets |
| Data migration corrupts live data | Staged validation, reconciliation, frozen-write cutover, backup and forward-fix plan |
| Inaccessible drag-only timeline | Keyboard/list workflow and non-color cues are acceptance criteria, not optional polish |

## 10. Definition of done

A release is done only when the corresponding specification requirements have:

- approved behavior and open decisions resolved or explicitly deferred;
- versioned schema and generated/reviewed models;
- authoritative backend business rules and authorization;
- documented API/BFF contracts and frontend workflows;
- audit, idempotency, error handling, and operational telemetry;
- passing unit, real PostgreSQL/Drogon integration, API, browser/E2E, security, and accessibility tests appropriate to the slice;
- migration/rollback or forward-fix instructions and support documentation;
- product, finance/security, and operations approval for the relevant release gate.

The first production pilot is not declared MEWS Operations complete or OPERA 26.5 PMS complete until every approved PMS-CORE and OPERA-CORE slice and its acceptance tests pass. PMS-EXT contracts require provider tests; DECISION items require resolution; ADJACENT products require their own completion criteria. Ghanaian go-live additionally requires the legal/tax/privacy/fiscal evidence gates in §4.17 of the specification.

## 11. Decisions to close before Phase 1

Use section 8 of the [behavioral specification](property-management-specification.md#8-decisions-required-before-implementation) as the decision log. The confirmed inputs are MEWS Operations plus OPERA Cloud Property Management **26.5 PMS workflows**, separately packaged products as adjacent/integration scope, and configurable global behavior with Ghana-focused review. The minimum blocking decisions are:

1. Hotel PMS versus existing rental module and the final module/subscription key.
2. Exact MEWS edition/region, OPERA 26.5 subscription controls, and approval of every ADJACENT/DECISION classification, including vacation ownership and full events/loyalty/gaming/R&A boundaries.
3. Target property/service types, jurisdictions, currencies/languages, and Ghana-specific qualified tax/legal/privacy/GTA/GRA review.
4. Business-day, editable-history, no-show, housekeeping/task-schedule, and default assignment/rotation rules.
5. Payment/channel/document/GL/fiscal/provider and ownership model, including E-VAT integration/certification evidence.
6. Guest identity, privacy, retention, role/charge permissions, flexible fields, and multi-property sharing rules.
7. OPERA administration/import/synchronization/outbound/resynchronization scope and BusinessDesk-owned integration contracts.
8. Data-migration scope and production performance/recovery targets.

## 12. References

- [Property Management behavioral specification](property-management-specification.md)
- [MEWS Operations product documentation](https://help.mews.com/s/article/Mews-Operations?language=en_US)
- [MEWS Timeline reservation management](https://help.mews.com/s/article/Managing-reservations-on-the-Timeline?language=en_US)
- [MEWS order items versus accounting items](https://help.mews.com/s/article/Understanding-order-items-versus-accounting-items-in-Mews-Operations?language=en_US)
- [MEWS ledgers and trial balance](https://help.mews.com/s/article/Understanding-the-new-Ledgers-and-Trial-balance-in-Mews-Operations)
- [MEWS business-day configuration](https://help.mews.com/s/article/How-to-configure-your-business-day-in-Mews-Operations-to-include-late-charges-in-reports-and-ledgers?language=en_US)
- [MEWS multi-property setup](https://help.mews.com/s/article/How-to-set-up-your-portfolio-using-Mews-Multi-Property?language=en_US)
- [Oracle OPERA Cloud Property Management overview](https://www.oracle.com/hospitality/hotel-property-management/)
- [Oracle OPERA Cloud Property Management datasheet](https://www.oracle.com/a/ocom/docs/industries/hospitality/hosp-opera-cloud-property-manage-ds.pdf)
- [Oracle OPERA Cloud 26.5 documentation and table of contents](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/toc.htm)
- [Oracle OPERA Cloud 26.5 leisure experiences and package configuration](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_configuring_leisure_experiences.htm)
- [GRA VAT and 2026 reforms](https://gra.gov.gh/domestic-tax/tax-types/vat/)
- [GRA E-VAT](https://gra.gov.gh/e-services/e-vat/)
- [GRA Corporate Income Tax](https://gra.gov.gh/domestic-tax/tax-types/corporate-income-tax/)
- [GRA Communications Service Tax](https://gra.gov.gh/domestic-tax/tax-types/communication-service-tax/)
- [Ghana Tourism Authority Tourism Development Fund](https://ghana.travel/our-services/tourism-development-fund/)
- [Ghana Data Protection Commission Act 843 and compliance guidance](https://dpc.gov.gh/about/compliance/)

The plan is based on public product documentation and the current repository structure. It is not a claim of MEWS or Oracle API compatibility, provider certification, legal/tax/privacy compliance, exhaustive feature parity, or completed implementation.
