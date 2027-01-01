# Property Management Module — Behavioral Specification

**Document status:** Proposed v0.2 — dual-product behavioral specification for approval

**Research snapshot:** 31 December 2026 (UTC)

**Reference products:** MEWS **Operations** and Oracle Hospitality **OPERA Cloud Property Management Release 26.5 (PMS scope)**

**Localization baseline:** configurable global behavior with Ghana-focused tax, invoicing, privacy, and reporting requirements

**Companion document:** [Property Management implementation plan](property-management-implementation-plan.md)

**Implementation status:** Specification only; no property-management production code is implied by this document

## 1. Purpose and parity boundary

The objective is to give BusinessDesk a tenant-isolated property-management module whose operational behavior is aligned with **MEWS Operations** and **Oracle Hospitality OPERA Cloud Property Management Release 26.5**: property and space setup, bookable services, rates and inventory, complex reservations and groups, front desk, guest profiles, housekeeping and maintenance, billing and receivables, commissions, business-day close, operational reporting, multi-property administration, customization, and integration contracts.

“Exact same features as MEWS” and “all features from OPERA Cloud Property Management” cannot be satisfied by copying marketing pages. Both vendors deliver continuously, capabilities vary by package/control/region, and several capabilities are separate products or third-party integrations. The approved scope for this document is:

- The MEWS Operations PMS baseline remains required; it has not been replaced by OPERA.
- OPERA **26.5 PMS workflows** are required in addition to that baseline. Separately packaged Oracle products and services are not silently included.
- The localization baseline is configurable global behavior plus the Ghana requirements in §4.17. Ghana rules must be approved before a Ghanaian property goes live.

This specification therefore uses the following rule:

- **PMS-CORE** means a required shared behavior of the new Property Management module.
- **OPERA-CORE** means a required OPERA 26.5 PMS behavior in addition to the shared baseline.
- **PMS-EXT** means the PMS must expose or consume an integration contract; the external provider remains responsible for the provider-specific capability.
- **ADJACENT** means a separate product/program. It is not silently included in the first PMS release.
- **DECISION** means the behavior must be confirmed before implementation because public documentation is incomplete, packaging is unclear, region-dependent, or different from the desired BusinessDesk product.

If “MEWS parity” is intended to include the booking engine, channel manager, revenue management, native payments, advanced housekeeping, POS, guest messaging, AI, and native mobile applications as well, that is a **multi-product program**, not a single Property Management module. The same boundary applies to OPERA Cloud Central, Distribution, Loyalty, Guest Engagement/Nor1, Sales and Event Management, Reporting and Analytics, Mobile Guest Experience, Oracle Payments, fiscalization, and gaming services. The capability matrices below make that boundary explicit.

### 1.1 Capability matrix

| Capability | Treatment | Initial release treatment |
| --- | --- | --- |
| Property, space types/categories/spaces and property settings | PMS-CORE | Phase 2 |
| Bookable services: night, day, hour, and month/long-stay | PMS-CORE | Phase 2; service-period behavior is configurable |
| Products and product pricing | PMS-CORE | Phase 2–3 |
| Base/dependent rates, seasonality, occupancy adjustments, taxes | PMS-CORE | Phase 3 |
| Restrictions, sell limits, vouchers, payment/cancellation policies | PMS-CORE | Phase 3 |
| Guest, company, booker, and staff-related profile links | PMS-CORE | Phase 2; sensitive fields are separately protected |
| Reservation creation, timeline, walk-ins, quotes, modifications | PMS-CORE | Phase 4 |
| Check-in/check-out, room moves, keys integration hooks | PMS-CORE / PMS-EXT for keys | Phase 4 |
| Group blocks, rooming lists, group billing | PMS-CORE | Phase 4–5 |
| House use, availability blocks, out-of-order blocks | PMS-CORE | Phase 3–4 |
| Overbooking buffers and allocation strategies | PMS-CORE | Phase 3–4 |
| Dirty/Clean/Inspected/Out of order/Out of service and basic tasks | PMS-CORE | Phase 6 |
| Folios/bills, order items, accounting items, invoices/proforma invoices | PMS-CORE | Phase 5 |
| Deposits, rebates, payment routing, billing automations | PMS-CORE | Phase 5 |
| Manual cash/bank/external payment recording and allocation | PMS-CORE | Phase 5 |
| Card processing, terminals, tokenization, payouts, chargebacks | PMS-EXT / ADJACENT for native processing | Provider adapter first; native payment product separately |
| Automated business-day close / night audit and editable history windows | PMS-CORE | Phase 5 |
| Deposit, Guest, City ledgers, trial balance, ledger activity | PMS-CORE | Phase 5–6 |
| Operational reports, exports, scheduled report delivery | PMS-CORE | Phase 6 |
| Multi-property portfolio, property groups, entity mapping | PMS-CORE | Phase 6 |
| Roles, property-scoped permissions, invitations, action log | PMS-CORE | Phase 1 and each vertical slice |
| Versioned REST API, scoped credentials, webhooks | PMS-EXT | Phase 6 |
| Channel manager, direct OTA/CRS connections | PMS-EXT / ADJACENT for channel product | Adapter contracts only until selected |
| Dynamic revenue management, recommendations, autopilot | ADJACENT | Separate RMS program |
| Advanced housekeeping automation / Flexkeeping | ADJACENT | Separate housekeeping program |
| Booking engine, guest portal, online check-in/out, messaging | ADJACENT | Separate guest-journey program |
| Native payment processing, PCI service, payment terminals | ADJACENT | Separate payments program and provider review |
| POS, custom BI, AI Smart Tasks, Events | ADJACENT | Separate programs |
| Native iOS/Android app, kiosk, digital keys | ADJACENT / PMS-EXT hooks | Responsive staff web first; native program separately |
| Country-specific fiscalization and statutory/police/tourism reporting | PMS-EXT / DECISION | Adapter after jurisdiction and legal review |

**Parity conclusion:** the shared PMS-CORE matrix and the OPERA-CORE matrix below are the implementable dual-product baseline. They are not a claim that BusinessDesk already has either parity. A full MEWS OS or Oracle-suite parity claim requires separate approved backlogs for every ADJACENT row; a DECISION row remains a release blocker for that capability until resolved.

### 1.2 OPERA Cloud Property Management 26.5 capability matrix

This matrix is versioned to Oracle’s **26.5** user guide and the official 2025 OPERA Cloud Property Management datasheet. “OPERA-CORE” includes PMS-native workflows described in those sources, subject to the selected subscription’s OPERA Controls; it does not imply Oracle API or UI compatibility. The ADJACENT/DECISION labels are the working classification pending Phase 0 review of the subscription matrices, not a user-approved exclusion of those products. Phase numbers refer to the companion implementation plan.

| OPERA 26.5 capability | Treatment | Required scope and boundary | Delivery |
| --- | --- | --- | --- |
| Property, portfolio, and master data | OPERA-CORE | Property/chain/property settings, room types/classes/pools, floor plans where the relevant subscription is enabled, configurable fields and workflow rules. OPERA Cloud Central/hub services are separate. | Phases 1–2, 6 |
| Profiles and sales accounts | OPERA-CORE | Guest, contact, company, travel-agent, source, and sales-account profiles; relationships, preferences, notes, attachments, stay/block history, privacy, negotiated rates, AR accounts, and commission details. Loyalty and external program enrollment are separate. | Phases 2, 6 |
| Reservations and sales screens | OPERA-CORE | Look to Book, Reservation Sales Screen, manage/copy/cancel/reinstate, caller history, confirmation letters, alerts/traces, fixed charges, packages/items, routing, and external references. | Phase 4 |
| Complex reservation relationships | OPERA-CORE | Multi-segment/daily details, linked/shared/split/merged reservations, back-to-back handling, scheduled room moves, accompanying guests, waitlist/on-request, pseudo/owner reservations, and property moves. | Phases 4–5 |
| Rate management | OPERA-CORE | Base, dynamic, advanced, BAR, and tiered rates; multi-currency quoting; packages; posting rhythms; age buckets and occupant thresholds; rate ownership; discounts, fixed rates, and negotiated rates. | Phase 3 |
| Inventory, restrictions, and availability | OPERA-CORE | Property/sellable availability, inventory segmentation, sell limits and channel-limit contracts, on-hold/in-session controls, item inventory, restrictions/overrides, room pools, and room rotation. Channel distribution remains an adapter/separate product. | Phases 3–4 |
| Group blocks | OPERA-CORE | Master/sub-blocks and allocations, deduct/non-deduct blocks, elastic/non-elastic rules, sell limits/shoulder dates, tour series, rooming-list import, wash schedules, deposits/cancellations, and mass actions. | Phases 4–5 |
| Leisure experiences | OPERA-CORE | Experience catalog, resource/location schedules, timing/pricing, shared/inventory/primary resources, recurring schedules, multi-day courses/sessions, bookings/cancellations, passer-by bookings, reports, and business events. External leisure-provider scheduling and messaging are adapters. | Phases 4, 6 |
| Function spaces, rental codes, and setup styles | ADJACENT / DECISION | Inventory records and mappings may be needed by enabled simple-event integrations, but full function-space rental combinations, function diary, catering, and event resource workflows are adjacent products pending packaging review. | Phase 0 / Phase 8 |
| Simple events and full events | PMS-EXT / ADJACENT | Simple events only when the documented Simple Diary control or Sales and Event Management service is enabled. Full events, function diary, catering, and event resources are adjacent products. | Phase 0 / Phase 8 |
| Front desk | OPERA-CORE | Arrivals, pre-registration, walk-ins, advance check-in/ETR/mass/auto check-in, room hold/swap/queue, registration/e-signature, in-house moves, departures, quick/scheduled/early checkout, open folio, and reinstatement. | Phase 4 |
| Front-desk workspace and guest service | OPERA-CORE | Service orders/requests, Track It, tickets, locators, transportation, wake-up calls, messages, batch registration cards, and key-packet labels. External messaging and native guest apps are separate. | Phases 4, 6 |
| Room and inventory operations | OPERA-CORE | Room diary, floor plans, out-of-order/out-of-service rooms, room conditions/features/maintenance codes, buildings/groups/floors/bed types, room pools/central mapping, vacant-room/unit statuses, room rotation/ownership, overbooking protection, and alternate-property availability where authorized. | Phases 3–6 |
| Public spaces | OPERA-CORE | Bookable public-space types and spaces with the same tenant/property inventory, readiness, rate, reservation, and status controls as other bookable inventory; function-space/event rentals remain a separate boundary. | Phases 2–4 |
| Housekeeping | OPERA-CORE | Housekeeping board, forecasts, discrepancies, task sheets, room-type schedules, task supplies/credit rules and auto-priority, turndown, guest-service statuses, instructions, and reservation task schedules. Native mobile and Flexkeeping automation are separate. | Phase 6 |
| Maintenance | OPERA-CORE | Maintenance requests linked to rooms/reservations and their effect on room status; service orders/requests are covered with front-desk workflows. | Phase 6 |
| Cashiering and folios | OPERA-CORE | Billing windows, multiple folios/routing/split billing, folio styles/history, credit/debit/void documents, pre/post-stay charging, Post It, batch charges/deposits/folios, auto-settlement, currency exchange, gift cards, cashier sessions, and posting journal. | Phase 5 |
| Payments | OPERA-CORE + PMS-EXT | Manual/external payment recording and provider adapters for authorizations, settlements, Pay By Link, credit-limit overage, and transaction history. Native processor, terminals, wallet, and PCI operations are adjacent. | Phases 5–6 |
| Accounts receivable | OPERA-CORE | AR accounts, direct bills/transfers, invoices and fixed charges, payment allocation/reversal, aging, reminders/statements, batch charges, and transaction research. Casino comp AR/player accounting is adjacent. | Phases 5–6 |
| Agent/source commissions | OPERA-CORE | Attach/detach agents or sources, commission rules and holds, payment processing/activity/history, zero-commission handling, and authorized bank-account mapping. | Phases 5–6 |
| Complimentary accounting and gaming | OPERA-CORE / ADJACENT | Hotel complimentary windows, requests, folios, and settlement are PMS finance behavior. Casino gaming accounting, player snapshots/statistics, and patron tracking are adjacent vertical capabilities. | Phases 5, 8 |
| End of day, income audit, and fraud controls | OPERA-CORE | Post-room/tax procedure, automatic EOD schedules, income audit, EOD reports, configurable fraud-detection rules, and fiscal-payload retry contracts. | Phases 5–6 |
| Standard reports, exports, and stationery | OPERA-CORE | Versioned standard PMS report registry, operational/financial/group/AR reports, stationery templates, general/back-office/eFolio exports, mappings, schedules, and delivery results. Custom BI/Reporting and Analytics is adjacent. | Phase 6 |
| Customization, dashboard, and navigation | OPERA-CORE | Page Composer, flexible dynamic fields, search-panel fields, dashboard pages/tiles, role-based interfaces, deep links, keyboard navigation, and recently accessed records. Arbitrary custom code and AI agents are separate decisions. | Phases 1, 6 |
| Multi-property and Central | OPERA-CORE / ADJACENT | Multi-property administration and property-scoped configuration are core; OPERA Cloud Central/hub shared services are a separate product. | Phases 6, 8 |
| Integration platform and channel | PMS-EXT / ADJACENT | BusinessDesk versioned REST APIs, webhooks, and adapters for reservation/profile events, locks, POS, fiscal commands, SFTP, and back-office exports. OPERA Cloud Distribution and direct channel products are separate. | Phase 6 / Phase 8 |
| Loyalty | ADJACENT | OPERA Cloud Loyalty points, tiers, rewards, member rates, and enrollment are separate; PMS may retain approved membership references only. | Phase 8 |
| Guest engagement, Nor1, and AI | ADJACENT | Upsell recommendations, Nor1-powered offers, AI booking suggestions, and Ask Oracle AI Agent are separate. Native rule-based reservation upgrades remain PMS behavior. | Phase 8 |
| Mobile guest experience and native apps | ADJACENT | Staff responsive web workflows are core; OPERA Mobile Guest Experience, native guest apps, kiosks, and digital-key wallets are separate. | Phase 8 |
| Vacation ownership | DECISION | The datasheet names vacation ownership, but the reviewed public PMS sources do not establish its complete workflow or packaging. Confirm the product and requirements before claiming it. | Phase 0 gate |
| Gaming accounting | ADJACENT | Casino accounting and patron/player integration are separate from ordinary hotel complimentary folios. | Phase 8 |
| Reporting and Analytics / custom BI | ADJACENT | Standard PMS reports and exports are core; custom dashboards, visualizations, and the separate Reporting and Analytics service are adjacent. | Phase 8 |
| Oracle Payments and fiscal regulatory compliance | PMS-EXT / ADJACENT | Provide adapter contracts only. Payment processing, terminals, fiscal-device certification, and regulatory compliance remain provider/legal work. | Phases 6, 8 |
| Transaction, tax, currency, routing, and revenue configuration | OPERA-CORE | Transaction codes/groups/subgroups, generates, rounding factors, payment methods, tax types, collecting-agent taxes, foreign-currency limits, routing codes, revenue buckets/types, articles, additional charges, and transaction-code ownership/protection. | Phases 3, 5–6 |
| Rate approvals, promotions, yield controls, and property calendar | OPERA-CORE / DECISION | Rate-code approval/protection/access exclusion, promotion groups/codes/coupons, hurdle rates, yield categories/markets/strategies, day types, and property-calendar events. Automated RMS decisions are adjacent; configuration and authorized workflows are PMS scope. | Phases 3, 6 |
| Marketing, source, and sales-account master data | OPERA-CORE | Market/source/origin codes and groups, sell messages, sales territories/scopes, account priorities, business potential, competition/influence codes, industry codes, titles, VIP levels, and credit ratings. Marketing campaign automation is adjacent. | Phases 2, 6 |
| Geographic, fiscal, and profile reference data | OPERA-CORE | Countries, states, cities/postal codes, regions, districts, nationalities, languages, identification types/countries, tax categories/offices, fiscal guest types/regions, address formats/types, communication types, preference groups, profile protection/privacy rules, and inactive reasons. | Phases 2, 6 |
| Device, lock, delivery, and interface administration | PMS-EXT / ADJACENT | External-system mappings, property interface rights, lock/key encoders, card readers/terminals, printers, ID scanners, digital-registration devices, client devices, delivery management, interface logs/controller registry, and outbound monitoring. Hardware and provider operations are adjacent. | Phase 6 / Phase 8 |
| Chain/property roles and charge-level authorization | OPERA-CORE | Chain roles, template/property roles, task assignment, transaction (charge) code associations, interface users, and configured roles/tasks report. | Phase 1 and Phase 6 |
| Data synchronization, repair, and maintenance utilities | OPERA-CORE / PMS-EXT | Inventory/block/room/profile/financial/statistics synchronization, business-date management, imbalance analysis, external-reference updates, room/type/class/building/floor/bed-type changes, vacant-room/unit status and overbooking-protection configuration, sequence updates, postal-code import, AR old balances, and internal-settlement transfers. Utilities must be permissioned, audited, and never bypass financial invariants. | Phases 5–7 |
| Configuration import/export, outbound systems, and resynchronization | PMS-EXT | Property configuration shells, data imports (profiles, reservations, blocks, rooms, ledgers, stay records, Track It, mappings), SFTP/SMTP/external databases, domain allowlists, outbound mappings/monitoring, and interface resynchronization history for blocks, inventory, profiles, rates, reservations, restrictions, packages, promotions, stays, and turnaways. | Phases 6–7 |
| OPERA Exchange / Cloud Hub | PMS-EXT / ADJACENT | Own interface setup, communication methods, automatic transmission schedules, data requests, mappings, controls, message status, resynchronization, and monitoring. Do not claim OXI/OEDS/OHIP compatibility without a separately approved adapter contract. | Phase 8 |

### 1.3 OPERA source coverage and verification ledger

| Evidence status | Coverage and rule |
| --- | --- |
| Article-reviewed OPERA 26.5 sources | Booking reservations/controls, rate codes, housekeeping task schedules, blocks introduction, payment instructions, credit-card controls, and leisure administration/resources/experiences/package codes have direct article support. Their BusinessDesk requirements still need property-specific approval and tests. |
| TOC chunk 32 and related inventory articles | The complete TOC is now read. Chunk 32 identifies room hierarchy/types/features/maintenance codes, room pools/mapping, buildings/groups/floors, bed types, central pools/mapping, vacant-room/unit statuses, overbooking protection, inventory segments, public spaces, room rotation, task sheets/scheduling/supplies/credits, and function-space configuration. TOC entries establish coverage candidates, not exact field-level parity; review the linked articles in Phase 0 before implementation. |
| TOC-reviewed administrative surface | The complete 26.5 TOC was used to inventory enterprise, inventory, financial, booking, distribution, client-relations, interface, role, toolbox, and Exchange sections. Detailed administrative requirements in §4.16 are proposed BusinessDesk contracts until the corresponding article, field list, and subscription control are reviewed in Phase 0. |
| Marketing/datasheet-only claims | Vacation ownership, native loyalty/upsell behavior, gaming accounting, mobile guest experience, advanced analytics, “300+ reports,” and “100+ back-office systems” are not treated as exhaustive PMS proof. Each needs product/packaging and article-level verification or an ADJACENT/DECISION backlog. |
| Integration boundary | Oracle OHIP/OXI/OEDS/Cloud Hub, OFIS, channel, payment, lock, scanner, and fiscal materials define possible integration patterns only. BusinessDesk must publish and test its own versioned APIs/webhooks/adapters and must not claim Oracle API compatibility or provider certification. |

No OPERA-CORE row is implementation-complete until its requirement ID has an approved source/version, subscription decision, owner, and acceptance test. A TOC entry alone is not evidence of exact field-level behavior.

## 2. Users, tenancy, and security

### 2.1 Scope model

The following concepts must remain distinct:

- **Tenant:** the BusinessDesk customer/security boundary. Every PMS row and API authorization decision is scoped to a verified tenant.
- **Portfolio:** an optional group of properties under one tenant, used for central administration and reporting.
- **Property:** an operating location such as a hotel, hostel, serviced apartment, or other bookable property. Operational data belongs to a property.
- **Accounting unit:** the existing BusinessDesk Ledger books/base-currency/fiscal-calendar boundary. A property may use one accounting unit initially, but the two concepts must not be conflated.
- **Property group:** an optional portfolio grouping used for shared rates, vouchers, and reporting; it is not a tenant boundary.
- **User grant:** a user’s property-scoped role and permission set. A user with access to one property does not automatically have access to another.

A tenant’s existing subscription to `property_rentals` must not be treated as proof of entitlement to a new hotel PMS module. The implementation plan includes an explicit module-key and subscription decision.

### 2.2 Personas and minimum permissions

| Persona | Intended access | Important restrictions |
| --- | --- | --- |
| Tenant administrator | Tenant users, module entitlement, portfolio administration | Cannot bypass property/field authorization by calling an API directly; no self-escalation |
| Portfolio/central administrator | Central users, property groups, shared configuration, portfolio dashboard | Central and property scopes are explicit; sensitive financial/customer data still requires the relevant permission |
| Property administrator | Property settings, spaces/services/rates, users and roles for that property | Cannot edit another property or grant permissions above their own |
| Front desk / reservation agent | Timeline, arrivals/departures, reservations, room assignment, tasks, registration cards | Sensitive customer/company/financial reports require additional permissions |
| Reservation/revenue manager | Rates, restrictions, vouchers, availability, reservation and occupancy reports | Price/restriction overrides require a distinct audited permission |
| Housekeeper / housekeeping manager | Space status, assignments, basic tasks, cleaning instructions | Does not receive unrestricted guest payment or finance data |
| Cashier / finance user | Bills, payments, invoices, deposits, rebates, ledgers and finance reports | Rebate/reissue/refund and sensitive report permissions are separate |
| Integrator | Only the resources and events granted to an API credential | No browser user session or tenant-wide implicit access |
| Guest/booker (future) | Only a deliberately published booking/guest journey | Not part of the staff PMS authorization model; requires a separate public threat model |

### 2.3 Authorization invariants

1. `TenantJwtAuthFilter` and the existing permission/subscription services are authoritative. Tenant and actor IDs come from verified JWT identity, never from a request body or header.
2. Every PMS endpoint checks tenant, active user/tenant, module entitlement, property grant, and the operation’s permission. A property ID in a URL or query is a scope selector, not proof of access.
3. Roles are additive, but a user cannot assign a role or permission they do not possess. A user cannot edit their own roles or remove themselves; another authorized administrator must perform those actions.
4. Sensitive permissions are independent: view customer PII, view company financial data, access sensitive reports, rebate/reissue, refund, override restrictions, manage users, and export sensitive reports.
5. Cross-tenant and cross-property references are rejected. Reports, exports, webhooks, imports, and background jobs must repeat the same authorization scope as the UI.
6. All significant reads/writes and administrative actions are auditable. Logs and audit payloads must redact payment credentials, identity-document contents, and unnecessary PII.
7. Payment card data is never stored as complete card numbers or CVV. Only provider-issued, scoped tokens/references may be retained, subject to the approved payment-token sharing policy.

## 3. Domain model and common invariants

### 3.1 Principal entities

The schema will use lowercase `snake_case` PostgreSQL tables with a `pm_` prefix. Generated Drogon models are persistence models only; public API DTOs remain explicit.

| Entity group | Principal records | Required behavior |
| --- | --- | --- |
| Property/setup | `pm_property`, `pm_property_setting`, `pm_space_type`, `pm_space_category`, `pm_space`, `pm_bookable_service`, `pm_product` | Property-scoped master data, effective status, codes unique within the appropriate tenant/property/service scope |
| Pricing | `pm_rate`, `pm_rate_group`, `pm_rate_adjustment`, `pm_restriction`, `pm_voucher`, `pm_tax_rule`, `pm_accounting_category`, `pm_policy` | Versioned configuration; existing reservation snapshots do not change when configuration changes |
| Profiles | `pm_guest_profile`, `pm_company_profile`, profile relationships, consent and internal-note records | Guest/booker/company roles, stay history, preferences, loyalty/marketing consent, protected identity/payment references |
| Reservations | `pm_reservation`, `pm_reservation_guest`, `pm_reservation_space`, `pm_reservation_group`, `pm_rooming_list`, `pm_availability_block`, `pm_house_use_block` | Status/version, occupancy interval, requested and assigned space, rate snapshot, guests, group and block relationships |
| Operations | `pm_space_status`, `pm_housekeeping_task`, `pm_task_assignment`, `pm_audit_event` | Current operational state plus append-only action history; no destructive rewriting of history |
| Finance | `pm_bill`, `pm_order_item`, `pm_accounting_item`, `pm_payment`, `pm_payment_allocation`, `pm_invoice`, `pm_rebate`, `pm_deposit`, `pm_business_day` | Financial records are immutable after posting; corrections are linked reversing/counter entries |
| Portfolio/integrations | `pm_portfolio`, `pm_property_group`, `pm_entity_mapping`, `pm_integration_connection`, `pm_api_client`, `pm_webhook`, `pm_outbox_event`, `pm_report_export` | Scoped configuration and reliable, idempotent downstream delivery |

### 3.2 Common persistence rules

- Use UUID primary keys and a monotonically increasing `version` for optimistic concurrency on mutable records.
- Include `tenant_id` on tenant-owned rows. Include `property_id` on property-owned rows and `accounting_unit_id` on financial rows where required. Cross-tenant foreign keys are prohibited; composite references or service-level guards must preserve this rule.
- Mutable master data may be soft-deleted only when no financial/operational dependency prevents it. Posted bills, payments, accounting items, invoices, audit events, and ledger entries are never soft-deleted or edited in place.
- Store timestamps in UTC (`timestamptz`) and retain the property’s IANA time zone. Store a separate `business_date` where business-day semantics require it.
- Use half-open occupancy intervals for nightly/day services: arrival is included and departure is excluded. Hourly and monthly services use explicit start/end timestamps or periods; the service type determines the calculation.
- Represent money and rates as decimal strings at the API boundary and exact `numeric` values in PostgreSQL. Do not use binary floating point for tax, rate, payment, or balance calculations. Currency precision, rounding mode, and tax rounding are property/service configuration, with an immutable snapshot on each financial item.
- Every mutation records actor, tenant, property where applicable, timestamp, request/correlation ID, action, and old/new values or a safe reference to an audit event.
- Register every new tenant-owned table in `core_tenant_reset_registry` with an explicit reset group. Tenant reset must not silently erase financial history required for audit or legal retention; the reset policy must be reviewed before enabling it.

### 3.3 Existing BusinessDesk relationships

The design must reuse existing shared foundations rather than create competing identities:

- `core_accounting_units` for books and financial scope.
- `core_customers` / the existing customer service where a guest is also an ERP customer; Phase 0 must decide whether the PMS guest profile references that record or introduces a mapped profile identity.
- `hr_employee_biodata` for housekeeping and other employee assignments.
- The existing GL journal/posting contract for balanced accounting postings. The PMS must not directly mutate GL tables to bypass posting rules.
- The existing document-management service for reservation contracts, identity documents, and attachments, using its private storage and authorization model.

## 4. Detailed behavior

### 4.1 Property, space, and bookable-service setup

**Requirement IDs:** PM-SET-01 through PM-SET-08

1. **PM-SET-01 — Property setup.** A property has a unique property key/code, name, type, address, country, currency, time zone, active flag, and settings. Deactivation prevents new operational transactions but preserves historical records. Deletion is blocked while reservations, bills, payments, or other dependencies exist.
2. **PM-SET-02 — Property settings.** Settings include business-day closing offset, operational and accounting editable-history windows, default check-in/check-out times, housekeeping options, invoice/bill counters, tax/accounting mappings, payment/cancellation policy defaults, and integration settings. Changes are versioned and audited; changes do not rewrite historical documents.
3. **PM-SET-03 — Spaces.** A space type classifies bookable inventory (for example room, bed, apartment, meeting room, parking space). A space category groups spaces for capacity, pricing, restrictions, and reporting. A space belongs to a property, category, and optionally a floor; it has a number/code, features, capacity, active flag, and assignment preferences.
4. **PM-SET-04 — Capacity and assignment.** A category has standard capacity and extra capacity. Rate occupancy adjustments can use age/occupancy categories. Assignment strategy can be lowest-to-highest floor, highest-to-lowest floor, best match to guest preferences, or assign evenly. Automatic assignment cannot be disabled in the MEWS-aligned baseline; manual assignment remains available.
5. **PM-SET-05 — Bookable services.** A service has a name, short name, description, display order, bookable period (`night`, `day`, `hour`, or `month`), arrival/departure defaults, guest communications, housekeeping, ordering, city-tax, accounting, and advanced settings. The period is fixed after creation; a different period requires a new service. The default Stay service cannot be deleted if exact MEWS behavior is adopted.
6. **PM-SET-06 — Service readiness.** A service is bookable only when it has at least one space category, at least one active space, and an active rate. The UI shows unresolved readiness items; the backend independently enforces readiness before creating a sellable reservation.
7. **PM-SET-07 — Service options.** Configurable options include automatic check-in for confirmed reservations with a vacant space, payment/preauthorization before check-in, automatic check-out, check-in/check-out making a space dirty, closing balanced bills, confirmation and stay emails, skip cleaning, city tax included/excluded, dependent-rate pricing mode, and pro-rata charging for monthly stays.
8. **PM-SET-08 — Products and changes.** Products attach to a service and support quantity, amount/currency, tax, segment, consumption date/time, notes, and date/age-based price overrides. A product cannot be moved to another service by editing; it must be recreated. Changing a space’s category moves affected future blocked reservations to a matching category and checked-in reservations to the new category, with an action-log entry.

### 4.2 Rates, restrictions, vouchers, and availability

**Requirement IDs:** PM-RATE-01 through PM-RATE-09

1. **PM-RATE-01 — Rate types.** A service has rate groups and rates. A rate is public or private, independent/base or dependent, and has a rate group, accounting category, segment, optional reservation purpose, currency/tax configuration, and active dates. Only one default rate is allowed per service; deleting the default requires selecting another default first.
2. **PM-RATE-02 — Dependent rates.** A dependent rate references an immutable parent/base rate and applies an absolute or percentage adjustment. The parent cannot be changed after the dependent rate is saved; changing it requires recreating the dependent rate and remapping its restrictions/taxes/distribution settings. A service can select total-stay or standard-occupancy-only dependent-rate calculation for new reservations.
3. **PM-RATE-03 — Pricing grid.** Users can set base prices by space category, override a category/date/period, and configure extra-occupancy and negative-occupancy adjustments by age category. A dependent rate inherits tax settings from its parent unless explicitly overridden. Historical pricing amendments are available only for the approved retention window; MEWS’s public rate-management article describes a 14-day amendment view, which must be confirmed as a product requirement rather than assumed.
4. **PM-RATE-04 — Calculation order.** For each occupied period, the engine calculates: (a) base price for the selected category, (b) date/category overrides, (c) occupancy/age adjustments, (d) dependent-rate adjustment using the selected mode, (e) eligible voucher/negotiated-rate treatment, and (f) tax/city-tax rules and rounding. The reservation stores the rate ID/version, parent ID where applicable, currency, calculated amounts, tax amounts, and an explanation/snapshot of the inputs. Later configuration edits do not silently reprice an existing reservation.
5. **PM-RATE-05 — Restrictions.** Restrictions can apply to rates, rate groups, space categories, or space types and can be closed to arrival, closed to departure, closed to stay, minimum/maximum length of stay, minimum/maximum advance booking, or minimum/maximum price. Conditions and exceptions are evaluated for the proposed reservation. Restrictions without conditions/exceptions can block the entire property; the UI must require explicit confirmation because this is a high-impact setting.
6. **PM-RATE-06 — Restriction enforcement.** Restricted rates remain visible but cannot be selected without the `override_restrictions` permission. An authorized override requires confirmation and an audit event. Sell limits cap a rate or rate group on a given day; reaching the limit stops selection for that day without changing other dates.
7. **PM-RATE-07 — Vouchers.** A voucher has an immutable unique code, name, type (`public`, `company`, or `travel_agency`), assigned rates, booking-validity dates, and stay-validity dates. A voucher cannot be linked to both a company and a travel agency. Public vouchers appear in new-reservation flows; assigning a company or travel agency makes its attached voucher rates available automatically. Voucher changes do not alter already-created reservations.
8. **PM-RATE-08 — Availability calculation.** For a service/category/date, the baseline calculation is:

   ```text
   occupied       = confirmed reservations + optional reservations + confirmed blocks
   available      = spaces - occupied + availability_adjustment
                    - house_use - out_of_order - occupied_by_other_service
   free_spaces    = spaces - (occupied + occupied_by_other_service
                    + house_use + out_of_order)
   ```

   Inquired reservations do not remove public availability. Optional blocks, inquired blocks, canceled blocks, picked-up block percentage, house use, out-of-order space, and other-service occupation are reported separately. Shared inventory between services reduces availability for every affected service. Overbooking is flagged rather than silently hidden.
9. **PM-RATE-09 — Allocation and overbooking.** The service can use discrete overbooking (only the overbooked category is affected) or diffusive overbooking (lower-category overbooking spreads to higher categories). Automatic assignment follows the configured strategy. If capacity is exceeded, the system creates a visible overbooking placeholder requiring manual resolution; it does not claim a physical room is available. Resolving the placeholder by moving the reservation to a suitable vacant space removes the overbooking condition.

### 4.3 Timeline and reservation management

**Requirement IDs:** PM-RES-01 through PM-RES-12

1. **PM-RES-01 — Timeline.** The timeline is organized by service, then space category, then space. It supports date navigation, week/month zoom, service/category/space filtering, current-time indication, arrivals, departures, stayovers, in-house guests, house use, and out-of-order blocks. A details panel opens the reservation without losing the timeline context.
2. **PM-RES-02 — Timeline states.** Reservation blocks distinguish action today, in-house without action, past/future without action, urgent action/no-show/expired option, optional/unconfirmed (dashed), online check-in, and house use. Space status has separate Dirty/Clean/Inspected/Out of order/Out of service colors and non-color labels for accessibility. Drag-and-drop is never the only way to perform an action; a keyboard/list workflow is required.
3. **PM-RES-03 — Reservation creation.** Staff can create a reservation from the timeline or reservation screen, including walk-ins and quotes. The flow selects/creates guest and booker profiles, company/travel agency, voucher/segment, service, dates/times, guests by age category, requested category/space, rate, products, policies, and notes. Multiple reservations can be added to a cart before final creation. Confirmation numbers are allocated safely under concurrency.
4. **PM-RES-04 — Reservation editing.** The reservation screen contains Status, Properties, Group, Pricing, Items, Mailing, Action log, Summary, Billing, and Contracting areas. Staff can modify properties, rates/prices with permission, add/cancel products, add deposits, create tasks, resend/customize email, manage documents/signatures, view summary/nights/spaces, and perform bulk actions by status. Changes outside the occupancy interval or approved editable-history window are rejected.
5. **PM-RES-05 — Reservation states.** The state model and guards are:

   | Current state | Inventory/revenue effect | Allowed transitions and guards |
   | --- | --- | --- |
   | `inquired` | Does not hold public inventory or generate revenue | Can become `optional`, `confirmed`, or `canceled`; an expired inquiry becomes `canceled` with `confirmation_missed` |
   | `optional` | Holds inventory but does not generate revenue until confirmed/consumed | Can become `confirmed` or `canceled`; an expired option becomes `canceled` with `confirmation_missed` |
   | `confirmed` | Holds inventory and can generate revenue when consumed | Can become `checked_in` or `canceled`; if the arrival passes without check-in, it enters no-show handling |
   | `checked_in` | Represents the actual stay | Can become `checked_out`, or `undo_check_in` with a reason returns it to the eligible pre-check-in state; it cannot be canceled directly |
   | `checked_out` | Represents the completed stay | An approved undo within the operational window returns it to `checked_in`; financial corrections use linked rebates/counter entries |
   | `no_show` (derived handling) | Applies to a confirmed reservation that did not check in before midnight on the arrival day | Can be checked in later or automatically canceled according to stay settings; it is not applied to inquired/optional reservations |
   | `canceled` | Releases active inventory; cancellation fee follows policy | Can be restored only within the operational editable-history window; it cannot be checked in until restored |

   Inquired and optional reservations expire with `confirmation_missed` rather than being counted as confirmed no-shows. Automatic no-show cancellation uses the configured stay settings and records the applicable cancellation reason/fee.
6. **PM-RES-06 — Check-in.** Check-in requires an assigned space and the configured payment/preauthorization rules. If housekeeping requires an inspected space, staff can move the guest or explicitly mark it inspected with permission. The actual check-in timestamp is recorded. Key creation is an integration action with `new`, `additional`, `copy`, or `no physical key` behavior; failure does not silently undo a valid check-in. Automatic check-in, when enabled, applies only to confirmed reservations with a vacant space.
7. **PM-RES-07 — Check-out and cancellation.** Check-out records the actual departure, applies configured automatic check-out and housekeeping rules, and settles or closes bills. A checked-in reservation must first be undone (with reason) before cancellation. Cancellation can apply a policy fee and send customer/booker email. No-show automatic cancellation, when enabled, occurs at the configured time (MEWS documents 06:00 the following day) and posts the cancellation fee without automatically charging the guest; charging requires a payment against that fee or an approved rebate/offset.
8. **PM-RES-08 — Timeline moves and locks.** Dragging an unlocked reservation to a higher category creates an upgrade marker; drag-and-drop cannot downgrade. An unlocked move can be reverted by optimization or another move until the category is made explicit in the reservation. A lock prevents moving/editing the booking; editing arrival/departure or a channel modification unlocks it. Moving one reservation onto another slot attempts to reassign the displaced reservation and may create an overbooking placeholder.
9. **PM-RES-09 — House use.** A house-use block has a description, assigned room, start/end, and notes. It blocks sales inventory but is identified separately and excluded from revenue, ADR, and occupancy metrics as internal use. Its end time triggers the configured housekeeping transition (normally Dirty).
10. **PM-RES-10 — Groups and blocks.** A group block can be confirmed, optional, inquired, or canceled and can contain multiple reservations. The system tracks reserved/picked-up quantities and pickup percentage. Rooming-list import can create/update guest profiles and apply rooming preferences. Group billing displays all related bills, supports bulk movement of items to a booker/paymaster/company, and can create a separate bill per reservation.
11. **PM-RES-11 — Documents and communication.** Reservation contracting supports PDF/JPEG/PNG attachments and signature name/status/date/deadline/expiration/notes through the document service. Mailing supports confirmation, pre-arrival, post-stay, cancellation, custom messages, resend, and a mail queue with delivery status.
12. **PM-RES-12 — Registration and summary.** Registration cards can be printed/exported. The summary shows stay period, adults/children, occupied spaces by category/day, products consumed/upcoming, additional expenses, reservation states/rates, and a printable list of nights and spaces.

### 4.4 Guest and company profiles

**Requirement IDs:** PM-GUEST-01 through PM-GUEST-07

1. **PM-GUEST-01 — Profile roles and fields.** A profile distinguishes guest, booker, company, and related profiles. Editable information includes email, title/name, nationality, language, date of birth where required, addresses, contact details, loyalty/classification, invoiceable flag, marketing consent, internal code/notes, related guests, and files. Last name may be sufficient for initial creation, but jurisdiction-specific required fields must be validated before statutory submission.
2. **PM-GUEST-02 — Profile dashboard.** A profile connects current/future reservations, past/canceled reservations, bills, orders, payments/preauthorizations/payment requests, and action log. Staff can start a reservation or order from the profile and open registration cards, timeline, billing, and reservation management.
3. **PM-GUEST-03 — Preferences and consent.** Stay history, room/features preferences, loyalty information, invoiceable status, and marketing consent are visible according to permission. Marketing email requires an explicit opt-in; invoiceable status is separate from marketing consent.
4. **PM-GUEST-04 — Payments and identity data.** The profile can reference provider payment methods, preauthorizations, scheduled payments, failed attempts, and payment requests without exposing complete card data. Identity documents are private, access-controlled documents, not ordinary profile text.
5. **PM-GUEST-05 — Profile merging and channel synchronization.** Merge operations preserve reservation/bill/order references and audit history. For channel-created profiles, email is the synchronization key under the documented rules: new email creates a profile; unchanged email with changed details updates without blanking existing values; same email with a different name creates a separate guest profile and retains the existing profile as booker where applicable.
6. **PM-GUEST-06 — Multi-property sharing.** Shared profile data is limited to the approved portfolio sharing policy. The high-level MEWS Operations capability mentions shared guest data/payment tokens, while another public profile article says payment information is not shared between properties. BusinessDesk must default to **no cross-property payment-token sharing** until this conflict and consent/legal requirements are resolved.
7. **PM-GUEST-07 — Privacy and retention.** Configurable inactivity cleaning and payment-method clearing are supported only after retention/legal review. Manual deletion or anonymization must not erase immutable financial/audit records required for accounting; it must apply an approved anonymization/retention policy.

### 4.5 Housekeeping and space status

**Requirement IDs:** PM-HK-01 through PM-HK-07

1. **PM-HK-01 — Status model.** A space has one current status: `dirty`, `clean`, `inspected`, `out_of_order`, or `out_of_service`. Dirty requires cleaning, Clean is actionable pending inspection, and Inspected is ready/completed. Out of order is a long-term inventory block; Out of service is an urgent block that cannot be allocated.
2. **PM-HK-02 — Status report.** The report lists spaces by floor/category/service and filters by status, assignee, floor, category, reservation state (arrived, arriving, departed, departing, stayover, house use, vacant, out of order), and cleaning-skip state. It summarizes available, clean, dirty, inspected, out-of-order, and out-of-service counts plus arrivals, departures, stayovers, and skip-cleaning counts.
3. **PM-HK-03 — Historical versus current data.** Selecting a past date shows historical occupancy/availability, not historical housekeeping status or assignee in the MEWS-aligned report. Current status and assignee remain visible; append-only action history provides an audit trail rather than silently rewriting the current report semantics.
4. **PM-HK-04 — Assignment and tasks.** A space can be assigned to one employee at a time. Bulk assignment can filter by space type, status, floor, and spaces. Basic tasks can be created, assigned, completed, reassigned, and audited. Advanced automated housekeeping/Flexkeeping behavior is outside PMS-CORE.
5. **PM-HK-05 — Automatic transitions.** Service settings can make check-in/check-out set Dirty, change Inspected vacant spaces to Clean overnight, change Clean to Dirty after a configurable housekeeping interval, and mark a vacant space Dirty after seven consecutive unoccupied days. Automatic assignee removal at midnight is configurable. Out-of-order and house-use blocks have start/end and normally become Dirty at the end.
6. **PM-HK-06 — Cleaning instructions.** With the service option enabled, staff can mark a space inspected, skip today’s cleaning, skip all cleaning for an eligible stay, or re-enable cleaning. No-show reservations do not cause an unoccupied space to become Dirty solely because of the no-show.
7. **PM-HK-07 — Staff access.** Housekeeping users can update permitted space/task data without receiving unrestricted customer payment or finance data. A responsive staff web interface supports status updates and in-room charge posting; native mobile/kiosk/digital-key products are separate.

### 4.6 Billing, payments, and accounting

**Requirement IDs:** PM-FIN-01 through PM-FIN-10

1. **PM-FIN-01 — Bills/folios.** A bill/folio has a bill number/counter, owner (guest, company, booker, or paymaster), status (`open`/`closed`), items, payments/allocations, deposits, taxes, balance, notes, and optional invoice/proforma invoice. Items can be split or moved between open bills with authorization and audit. A bill cannot be closed with an unresolved nonzero balance unless the configured checkout automation explicitly settles eligible items.
2. **PM-FIN-02 — Order items versus accounting items.** Every charge has two linked but distinct records:
   - **Order item:** what was consumed, with `consumed_at`; editable within the applicable editable-history window and used for operational/revenue reporting.
   - **Accounting item:** the immutable financial posting, with `accounted_at`/business date; created only when posted and corrected by a counter-posting on the current business day.

   Room charges are posted to accounting at check-in, even if their consumption date is earlier. Cancellation fees are an exception and post on their cancellation/consumption date. Operational reports show the latest order-item state; ledger reports retain original postings plus corrections, so differences are expected and must be explainable.
3. **PM-FIN-03 — Products and adjustments.** Staff can add/cancel products, link additional services/charges to a reservation or bill, enter manual deposits, and issue rebates. Product order items retain quantity, amount, currency, tax, segment, consumption timestamp, and source. Rebates require the rebate/reissue permission and create linked corrections rather than editing posted accounting items.
4. **PM-FIN-04 — Payment routing.** Payment policies can charge a card on confirmation, arrival date, check-in time, departure date, or check-out time, with before/after offsets and automatic/preauthorization modes. Billing automations can run continuously or monthly, filter by service/additional service/condition/rate, choose a target bill and profile, and create separate bills per reservation. If all items covered by a payment policy are on one bill, the payment routes there; if they are split, it routes to Unpaid items/Deposits for manual allocation. Integrated virtual-card payments route to the bill containing the related reservation night.
5. **PM-FIN-05 — Checkout bill closing.** With “close balanced bills” enabled, checkout automatically bills/closes Unpaid items/Deposits only when they are balanced, associated with at most one reservation, and associated with the reservation being checked out. Otherwise checkout is blocked until items are manually assigned, balanced, and closed.
6. **PM-FIN-06 — Invoices and receivables.** The module supports tax invoices, proforma invoices, bill counters, due dates, and invoice status. With receivable tracking disabled, issued invoices are treated as paid at issuance and are not tracked for later payment/City ledger. With tracking enabled, invoices remain unpaid/pending/overdue and appear in the City ledger; the due interval drives overdue status. Automatic invoice issue/email at checkout is an optional automation for single-stay invoices when the AR capability is enabled; it does not automatically support consolidated group or long-stay monthly invoices.
7. **PM-FIN-07 — Payment adapter contract.** Manual cash, bank, and external payments can be recorded and allocated. A provider adapter may support authorization, capture, refund, preauthorization, payment request, recurring payment, card-on-file reference, multicurrency, chargeback, and payout events. Every provider mutation has an idempotency key, state (`pending`, `authorized`, `captured`, `failed`, `refunded`, `chargeback`), provider reference, amount/currency, and audit trail. A provider failure must not create a false successful balance. Native card processing/terminal/PCI functionality is not implied by this PMS module.
8. **PM-FIN-08 — Taxes and deposits.** Tax rules can be configured per property/market/service/rate, including city tax included in or excluded from price and configurable VAT/tax rounding. Optional tax declaration on deposits uses positive and negative deposit accounting categories. Deposit display on bills/invoices and automatic tax deposit are configurable. Jurisdiction-specific fiscalization remains an adapter/legal decision.
9. **PM-FIN-09 — Ledgers.** The financial model maintains:
   - **Deposit ledger:** advance/unallocated payments for services not yet consumed (liability).
   - **Guest ledger:** consumed but outstanding guest balances, including departed uninvoiced balances and cancellation/no-show fees (receivable).
   - **City ledger:** issued but unpaid invoices, including owner and aging (receivable).
   - **Trial balance:** revenue, taxes/non-revenue items, payments, and opening/closing Deposit/Guest/City balances for a period.
   - **Ledger activity:** every individual immutable movement behind those balances, including corrections and source references.
10. **PM-FIN-10 — GL reconciliation.** PMS financial postings use the existing GL posting contract as balanced, idempotent batches. The PMS retains operational bill ownership; GL owns general-ledger balances. Reconciliation reports compare source documents, PMS ledger entries, GL batches, payments, and payouts. A failed GL posting leaves a retryable, visible exception and never silently marks the source as reconciled.

### 4.7 Business day / night audit and editable history

**Requirement IDs:** PM-DAY-01 through PM-DAY-06

1. **PM-DAY-01 — Continuous posting.** The current MEWS-aligned model does not require a manual legacy night-audit button for every transaction. Charges, payments, taxes, and credits post continuously; a scheduled business-day close performs the daily close and reconciliation.
2. **PM-DAY-02 — Business-day interval.** Each property has a local closing offset after midnight. A 04:00 offset means the business day runs from 04:00 to 04:00 the next day. Transactions after midnight but before closing belong to the previous business date. The interval is stored explicitly so reports and postings use the same rule.
3. **PM-DAY-03 — Automatic close.** At the configured close, an idempotent worker posts outstanding eligible charges, rolls the business date, applies configured room-status transitions, and generates the daily trial balance/close snapshot. It does not require a user to trigger it manually. A failure is visible, alerted, and retryable; it never reports a successful close with partial postings.
4. **PM-DAY-04 — Editable history.** Operational and accounting editable-history windows are separate and each is capped at seven days in the MEWS-aligned baseline. When both apply, the shorter window governs. The booking’s own check-in time, not only the property default, is used for this calculation. Corrections to consumed items after the window require rebates/counter entries.
5. **PM-DAY-05 — Late corrections and close changes.** Once accounting items are posted, they cannot be edited retroactively. Corrections are posted on the current business day, causing expected differences between operational and ledger reports. Changing the business-day offset creates a longer or shorter current day and resets to a new 24-hour period from the next day; it must be permissioned and audited.
6. **PM-DAY-06 — Close evidence.** The close record contains property, business date, start/end timestamps, status, counts, posting totals, errors, actor/worker, and links to the trial balance and ledger activity. Re-running a close for the same business date does not duplicate postings.

### 4.8 Reporting, exports, and action log

**Requirement IDs:** PM-REPORT-01 through PM-REPORT-06

| Report / view | Required content and use |
| --- | --- |
| Dashboard | Arrivals, departures, in-house guests, space-status summary, open tasks, occupancy and revenue shortcuts |
| Reservation overview / Reservation report | Arrivals, departures, stayovers, creations/changes/cancellations, products, notes, revenue/ADR, historical volumes |
| Checkout report | Due checkouts, unsettled bills, bulk checkout eligibility |
| Guests in-House / Time Spent | Current and period guest lists, age/category demographics, emergency and city-tax support |
| Availability & Occupancy | Per-category/date/hour/month occupancy, availability adjustments, average/sales rates, gross/net/tax values, overbookings |
| Customer Profiles / Customer Statistics | Profile completeness, birthdays, check-in/out counts, assigned spaces, demographics/segment/classification analysis |
| Space Status | Current status/assignee, floor/category/service filters, arrivals/departures/stayovers and cleaning workload |
| Action Log | Changes by employee, time, type, and reason, including prices/rates/reservations/orders/spaces/statuses |
| Activity / Manager reports | Hourly/weekly operational hotspots and daily/MTD/YTD management revenue/operations summary |
| Accounting / Order Items / Ledger Activity | Consumed versus posted transactions, accounting categories, corrections, and source drill-through |
| Payments / Payment Card / Payouts / Chargebacks | Payment methods, attempts, preauthorizations, refunds, chargebacks, payouts and reconciliation |
| Bills and Invoices / Fiscal Record | Closed bills, issued invoices, reprints, due/paid status, fiscal records when an integration exists |
| Deposit / Guest / City Ledgers and Trial Balance | Outstanding balances, aging, daily/period reconciliation and immutable transaction drill-down |

1. **PM-REPORT-01 — Filters and drill-through.** Reports support property, service, date/period, space category/type, rate, company/travel agency, profile, reservation status/type, floor, and accounting category where relevant. A total can drill to its authorized source rows.
2. **PM-REPORT-02 — Metric definitions.** Occupancy, available/free spaces, ADR, revenue gross/net/tax, arrivals/departures/stayovers, and block pickup use the definitions in PM-RATE-08 and the business-day rules. ADR is room revenue divided by occupied room-nights; RevPAR, if offered, is room revenue divided by available room-nights (or ADR × occupancy), with the chosen gross/net basis displayed.
3. **PM-REPORT-03 — Exports.** Authorized users can export CSV, XLSX, JSON, or PDF where supported by the report. Exports use the same filters and authorization as the screen, protect against spreadsheet formula injection, and have size limits/background processing for large data.
4. **PM-REPORT-04 — Scheduled exports.** Reports can be scheduled daily, weekly, monthly, or annually and delivered to authorized users/teams through a durable outbox. Delivery failure is visible and retryable; scheduling does not broaden recipient permissions.
5. **PM-REPORT-05 — Action-log retention.** The initial operational action-log retention target is 12 months, with longer financial/legal retention as required. Retention does not permit deletion of immutable accounting evidence.
6. **PM-REPORT-06 — Report correctness.** Manager/operational reports use current order/consumption data; trial balance and ledger activity use immutable accounting postings. A reconciliation view explains timing/correction differences rather than forcing the two sources to match artificially.

### 4.9 Multi-property, users, APIs, and integrations

**Requirement IDs:** PM-ENT-01 through PM-ENT-08

1. **PM-ENT-01 — Portfolio.** A tenant can create a portfolio containing multiple properties and a portfolio dashboard. Property groups can organize properties by country/city/currency/type/brand/region and support bulk rate/voucher configuration.
2. **PM-ENT-02 — Entity mapping.** Rates, rate groups, vouchers, products, and companies can have stable mapping keys unique within the approved chain/service/property scope. Mapping supports central configuration without changing local IDs or breaking historical references.
3. **PM-ENT-03 — Users.** Central and property users are distinct. Invitations remain pending until accepted. Roles and permissions can be assigned locally or centrally according to the approved model; users without a role have no PMS actions. Removing a user preserves their audit history and reassigns dependent supervisory/team relationships according to policy.
4. **PM-ENT-04 — Public/API access.** A versioned REST API exposes only authorized resources. Integration credentials are scoped per integration/environment, rate-limited, revocable, and never embedded in browser code. A distributor/booking API is a separate enterprise decision, not an assumption of MEWS Connector API compatibility.
5. **PM-ENT-05 — Webhooks/events.** Events include reservation created/changed/canceled, availability/rate changed, payment state changed, housekeeping status changed, and business-day closed. Events are signed, versioned, idempotent, retried with backoff/dead-letter handling, and delivered through an outbox.
6. **PM-ENT-06 — Integration registry.** Connections have type, provider, environment, scoped credentials/secrets reference, mapping configuration, status, last success/failure, and test action. The PMS provides adapter contracts for channel managers, OTAs/CRS, locks, messaging, accounting, POS, and payments; it does not claim to operate every third-party integration or inherit their SLA.
7. **PM-ENT-07 — UI/accessibility.** The staff application supports current Chrome, Edge, Firefox, and Safari, responsive desktop/mobile layouts, keyboard operation, visible focus, labels, and non-color status cues. WCAG 2.1 AA is the target standard. A native mobile app, kiosk, and digital-key wallet experience are separate releases.
8. **PM-ENT-08 — Deployment.** The target is managed multi-tenant cloud with isolated production and sandbox/demo environments, continuous deployment behind feature flags, structured logs/metrics/traces, backups, and restore procedures. Data residency and environment-specific rollout are configuration decisions.

### 4.10 OPERA reservation and relationship behavior

**Requirement IDs:** OPERA-RES-01 through OPERA-RES-14

1. **OPERA-RES-01 — Look to Book availability.** Staff can search by property/destination, amenities, property type, package, dates, adults/children and ages, room type, rate category/rate code, inventory segment, and other approved criteria. A multi-segment search is restricted to one property. Cross-property search is allowed only in an explicitly authorized hub context; otherwise it is denied. Results show price breakdowns, policies, alternate dates, restrictions, on-request options, and currency where enabled. No result means no sell action; restricted and on-request results must not be presented as confirmed availability.
2. **OPERA-RES-02 — Reservation Sales Screen.** Staff can create, find, edit, copy, cancel, and reinstate reservations. The workflow records caller information/history, sell messages, notes/quick notes, attachments, external references, linked profiles, packages/items, payment instructions, and reservation delivery history. Confirmation and cancellation letters can be generated for one or many eligible reservations using a versioned template; sending does not change the reservation’s financial state by itself.
3. **OPERA-RES-03 — Multi-segment reservations.** A reservation can contain daily segments with different dates, room types, rates, and assigned spaces. Each segment retains its own occupancy and pricing snapshot. Scheduled room moves are segment-aware and appear in reservation and housekeeping views. Partial multi-segment check-in is allowed only when the property control permits it and the first segment is assigned; otherwise every segment requires an assignment before check-in.
4. **OPERA-RES-04 — Linked and multi-room reservations.** A multi-room request is split into separate linked reservations before arrival. A link group has a type/name and coordinated actions, but each reservation keeps its own status, inventory, room assignment, and account. Merging is permitted only for eligible sequential stay nights with the required permission. Back-to-back linked reservations can coordinate checkout/check-in, assignment, and visual indicators without losing their separate identities.
5. **OPERA-RES-05 — Shares and accompanying guests.** Share reservations can allocate one room to multiple reservations for the same stay dates, split the rate, and post charges to separate reservation accounts. Accompanying guest profiles can instead identify additional occupants without creating share reservations. When the age/relationship rule applies, check-in is blocked until the required birth date and relationship are present; detaching an accompanying guest preserves the reservation association required by policy.
6. **OPERA-RES-06 — Waitlist and on-request.** A waitlist reservation does not confirm inventory. An on-request room/rate combination remains unconfirmed until an authorized user accepts it in Manage Reservations; overriding another restriction does not itself confirm it. Acceptance rechecks availability and may return the user to the availability flow to select an alternative. Waitlist reason and approval state are auditable and cannot be bypassed through a generic status update.
7. **OPERA-RES-07 — Protection, alerts, traces, and auto-attach.** Reservation protection prevents edits except through the override permission and any configured automatic removal rule. Manual and global alerts can display or print according to configuration. Date-driven traces target departments with arrival/day/every-N-day/specific-date frequencies. Auto-attach rules can populate fields, packages, discounts, or traces for new and integrated reservations, with source and actor recorded.
8. **OPERA-RES-08 — Fixed charges and routing.** Fixed charges have configured transaction codes and can move with a reservation only when the destination property has the required code. Payment instructions and routing instructions select the billing window/account and enforce no-post behavior. Transaction diversion moves eligible postings through a linked, audited financial operation rather than editing the original accounting history.
9. **OPERA-RES-09 — Packages and item inventory.** Rate-included and sell-separate packages support start/end dates and quantities. Included packages cannot be arbitrarily detached; sell-separate packages can be added, edited, or deleted within the allowed workflow. Package items and other inventory items have stock levels, daily availability, consumption, and allowance/charge snapshots.
10. **OPERA-RES-10 — Pseudo, owner, and house accounts.** Pseudo rooms can represent non-physical inventory and accounts without claiming a physical room. Owner and owner-referral profiles/reservations retain their distinct roles. When always-checked-in pseudo-room behavior is enabled, checkout or end-of-day creates the documented add-on reservation with duplicated details and check-in; it does not create an unintended physical occupancy.
11. **OPERA-RES-11 — Property moves.** Moving a reservation between authorized properties validates destination rate codes, packages, fixed-charge codes, inventory segments, and user grants. A default destination rate is used only when configured; rate amount preservation requires its specific control. The destination creates its own charge number/reference and the source/destination audit links are preserved.
12. **OPERA-RES-12 — Mass operations.** Mass update, mass cancellation, mass check-in, batch confirmation letters, rooming-list updates, and key-packet actions preview eligible rows and return per-row successes/errors. A batch is resumable/idempotent and never reports all rows successful when only some succeeded.
13. **OPERA-RES-13 — Turnaways, closing scripts, and property calendar.** When no suitable availability exists, the turnaway flow records the reason and any authorized alternate-property option. Closing scripts can require configured information before confirmation. The property calendar supports its documented event fields, times, links, availability, and overlap rules; full event management remains adjacent.
14. **OPERA-RES-14 — Reservation auxiliary records.** Notes, attachments, external references, tickets, guest locators, transportation details, and delivery history remain linked to the reservation and protected by the same tenant/property permissions. Attachments use the document service; external references are mapping data, not proof of an external reservation’s status.

### 4.11 OPERA rates, inventory, and group behavior

**Requirement IDs:** OPERA-RATE-01 through OPERA-RATE-08 and OPERA-GROUP-01 through OPERA-GROUP-08

1. **OPERA-RATE-01 — Rate-code families.** Versioned rate codes support base, dynamic base, advanced daily/dynamic, BAR/dynamic BAR, and tiered schedules over effective date/season ranges. Base/child relationships and their effective schedules are validated; changing a schedule does not rewrite an existing reservation snapshot.
2. **OPERA-RATE-02 — Multi-currency quoting.** A rate can be quoted in a configured foreign currency using a fixed or effective exchange rate. The selected conversion point—check-in, reservation time, current date, or block—is stored with original currency, quote currency, rate, and converted amounts. Calculations use exact decimals and never silently exchange historical amounts.
3. **OPERA-RATE-03 — Posting rhythms.** Standard rate codes support nightly, weekly, or monthly posting for eligible extended stays; base/child rates must use the same interval. The selected rhythm and rate snapshot drive room/package posting and reports.
4. **OPERA-RATE-04 — Occupancy and age pricing.** Age buckets, children’s ages, minimum/maximum occupancy, and occupant-threshold pricing drive eligible rate adjustments. Tax-free guest classification, where enabled, is stored per reservation and reported separately rather than inferred from nationality.
5. **OPERA-RATE-05 — Packages, discounts, and negotiated rates.** Rate codes can wrap packages or multiple transaction codes. Reservation discounts support flat amount, percentage, and reason; fixed-rate overrides require permission and remain fixed for the configured dates. Profile/channel negotiated rates and automatic rate-refresh rules are versioned and audited.
6. **OPERA-RATE-06 — Restrictions and sell limits.** Restrictions can target house, room class, room type, dates, weekdays, length of stay, advance booking, and on-request availability. Block restrictions must fall within block dates. Channel sell limits are exposed as adapter configuration; overrides require a distinct audited permission.
7. **OPERA-RATE-07 — Availability and segmentation.** Property and sellable availability views include on-hold/in-session controls and item inventory. Inventory segments can be moved by room or room type with before/after statistics and reservation-impact validation. Alternate-property availability requires the relevant authorized portfolio/context.
8. **OPERA-RATE-08 — Room pools and rotation.** Room pools map generic sales categories to inventory room types with sequence/restricted mapping. Mapping changes synchronize affected existing inventory without changing historical reservation rates. Room rotation uses ownership and reservation rotation points to produce a deterministic, auditable assignment order.
9. **OPERA-GROUP-01 — Block inventory lifecycle.** A block allocates multiple room types without requiring individually named reservations. Deduct blocks consume inventory; non-deduct blocks hold according to status. Cancel/lost status returns held inventory to house availability, and confirmed pickup consumes the block allocation rather than silently consuming house inventory.
10. **OPERA-GROUP-02 — Master/sub-blocks and allocations.** Master and sub-blocks/allocations support their documented relationships, conversion, copying, and synchronized or explicitly non-synchronized status handling. Existing reservation and billing references remain stable through conversion.
11. **OPERA-GROUP-03 — Elasticity and controls.** Elastic/non-elastic blocks, sell limits, shoulder dates, group-room controls, and block restrictions are evaluated together. Restriction dates cannot exceed the block dates; overrides are permissioned and logged.
12. **OPERA-GROUP-04 — Tour series and recurring blocks.** Tour series create recurring blocks with custom flow statuses. Each generated block has its own dates, status, inventory, and audit history.
13. **OPERA-GROUP-05 — Rooming lists and mass actions.** Rooming-list templates can import/create/update profiles and reservations with preview, duplicate detection, row errors, and confirmation. Mass reservation updates, key packets, and check-ins preserve per-row results and references.
14. **OPERA-GROUP-06 — Wash schedules.** A wash schedule releases unused rooms according to configured dates/room types and reallocates them to house or another authorized block. Pickup, projected revenue, and inventory are recalculated with an auditable before/after snapshot.
15. **OPERA-GROUP-07 — Group financial and operational details.** Blocks support billing instructions/posting masters, deposits, cancellation policies, restrictions, items, packages, traces, notes, attachments, sell messages, projected-revenue refresh, and group billing. These operations use the same financial invariants as individual reservations.
16. **OPERA-GROUP-08 — Simple-event boundary.** A block can link simple events/catering only when the documented Simple Diary control or Sales and Event Management service is active. Full events, function diary, catering resources, and event revenue workflows are not included in the PMS baseline without a separate approved backlog.

### 4.12 OPERA leisure management

**Requirement IDs:** OPERA-LEISURE-01 through OPERA-LEISURE-08

The leisure requirements below are grounded in the 26.5 *Leisure Management*, *Configuring Leisure Resources*, *Configuring Leisure Experiences*, and *Configuring Experience Package Codes* articles. They are PMS workflows, not a claim that an external leisure provider is included.

1. **OPERA-LEISURE-01 — Experience catalog and configuration.** Leisure experiences have property-scoped code/name/description, group/type, location, long description, minimum/maximum age, sequence/inactive state, translations, price package, and at least one required resource. Prep, guest-facing duration, and turnover time are stored separately. Inactive experiences do not appear by default; localized descriptions use the same versioned configuration approach as other property codes.
2. **OPERA-LEISURE-02 — Resources and location availability.** Resources represent people, spaces/rooms, or equipment. Resource types can be quantity-controlled inventory; resources have features, quantity, sequence/inactive state, translations, and at least one location/date/time/occurrence-day availability schedule. Primary resources can require selected features; inventory resources reduce quantity; shared resources permit concurrent bookings only up to configured capacity. Resource duration cannot exceed experience duration, and resource schedules constrain availability.
3. **OPERA-LEISURE-03 — Experience schedules, courses, and pricing.** Recurring experience schedules can define specific days/times before resources are assigned. Without a schedule, resource availability drives availability. Multi-day courses support a maximum of 10 days, a full-course price package, and optionally separately bookable individual sessions with their own price package. A full course is offered only when every session fits the stay and has capacity; a first-day no-show cancels the whole course. Leisure package codes require separate-line and sell-separate attributes, with posting every night or on arrival night; checkout-date and some in-stay additions require manual posting, and full courses use arrival-night posting.
4. **OPERA-LEISURE-04 — Bookings, changes, and cancellation.** Staff can search, schedule, and manage leisure bookings for an authorized profile/reservation, assign or change resources where permitted, and cancel with reason and audit. Booking status, resource consumption, and linked charges remain distinct. Leisure packages attached to a reservation cannot be edited/cancelled directly there; changes go through the associated scheduled experience.
5. **OPERA-LEISURE-05 — Passer-by experiences.** An experience can be booked without a room stay through the passer-by workflow. The transaction still requires an authorized profile/account or approved guest reference and cannot create an unowned financial posting. Any passer-by payment uses the same provider/adapter and permission rules as other payments.
6. **OPERA-LEISURE-06 — Availability and concurrency.** Availability is evaluated independently of room inventory but respects experience/resource schedules and cannot oversell quantity-controlled or capacity-limited resources. Booking, cancellation, resource change, and course/session changes are serialized so concurrent requests cannot exceed capacity or create duplicate postings.
7. **OPERA-LEISURE-07 — Leisure reports and business events.** Leisure experience reports show configuration, availability, bookings, cancellations, resource usage, and revenue according to permission. Business-event contracts cover leisure changes without exposing unrelated guest or financial data.
8. **OPERA-LEISURE-08 — External providers and integrations.** External leisure providers use versioned integration contracts for scheduling/status and optional payment delivery. Provider-specific scheduling, guest messaging, and native provider applications are not silently included.

### 4.13 OPERA front desk, housekeeping, and maintenance behavior

**Requirement IDs:** OPERA-OPS-01 through OPERA-OPS-06, OPERA-HK-01 through OPERA-HK-07, and OPERA-MAINT-01 through OPERA-MAINT-03

1. **OPERA-OPS-01 — Arrivals and advance check-in.** Pre-registration does not check a guest in. Walk-in creation assigns an eligible space and creates the stay. Advance check-in supports single, mass, and auto-assign/auto-check-in flows with expected time of return; arrival/checked-in filters distinguish advance arrivals, checked-in guests, day-use stays, open-balance states, and queue states. Reversal follows the configured authorization and restores the prior operational state without deleting financial history.
2. **OPERA-OPS-02 — Room assignment.** The front desk can auto-assign, queue a room, hold a room, swap/shift assignments, batch-assign rooms, and search available rooms. A reservation can have a do-not-move status. A configured reason is mandatory for room moves, and upgrade offers respect the minimum room status and rate/discount eligibility rules.
3. **OPERA-OPS-03 — Registration and identity.** Electronic, pre-registration, e-signature, and digital registration workflows produce registration cards and batch cards. Country/state validation and required identity fields are property-configurable. Identity documents remain private documents with scanner integration where approved; they are never exposed as ordinary profile text.
4. **OPERA-OPS-04 — In-house and departures.** Staff can move an in-house reservation, reverse check-in with a reason, quick-check-out, schedule checkout, check out early, and reinstate a checked-out reservation within the approved window. Open-folio and post-stay charging rules are evaluated before checkout; actual timestamps and financial guards are recorded.
5. **OPERA-OPS-05 — Front-desk workspace and guest service.** Service orders/requests, Track It requests, tickets, guest locators, transportation, wake-up calls, guest messages, batch registration cards, key-packet labels, and available-room search are linked to the correct room/profile. External guest notification and messaging providers are adapters; native guest applications are not implied.
6. **OPERA-OPS-06 — Upgrades and welcome offers.** Native reservation upgrades use configured price, timing, room-status, fixed-rate, and discount eligibility. Nor1-powered upgrade offers are an adjacent integration. Welcome offers can present approved eCoupons, items, or Post It choices; the selected item uses its configured transaction code and posting master and is audited.
7. **OPERA-HK-01 — Housekeeping board and forecasts.** The board shows current room status, assignments, reservations, and workload. Forecasts estimate housekeeping services from arrivals/departures/stayovers and room conditions. Historical occupancy remains distinct from current housekeeping state, with append-only status history for audit.
8. **OPERA-HK-02 — Task sheets and prioritization.** Task sheets are generated automatically from room/reservation requirements, assigned with credit-based workload limits, and available as reports and a responsive staff task companion. Auto-priority uses room and reservation status; staff can reprioritize only with permission and an audit entry.
9. **OPERA-HK-03 — Reservation cleaning details and supplies.** Staff can set cleaning time, turndown, guest-service status, prioritization, and room instructions for all dates or individual dates. Instructions can default from the primary profile’s configured housekeeping note type. Task supplies have codes and quantities and can be edited or deleted per schedule.
10. **OPERA-HK-04 — Reservation task schedules.** A schedule supports entire-stay, every-N-days, and starting-day rules; replace-existing is restricted to the documented mass-update flow. Delete/reset actions are audited. When stay dates are extended, the user must explicitly choose: recreate the default schedule for all/remaining days, keep the customized schedule and apply default tasks to added nights using arrival-based frequency, or keep it without adding tasks (the default). The chosen behavior is stored and visible.
11. **OPERA-HK-05 — Out-of-order/service and discrepancies.** Out of order is a long-term inventory block; out of service is an urgent block that cannot be allocated. Room conditions and discrepant-room tracking are resolved through authorized status/maintenance actions. End dates trigger the configured housekeeping transition rather than silently making a room sellable.
12. **OPERA-HK-06 — Attendant console and staff access.** The attendant console and responsive staff interface support permitted room-status updates, assignments, task completion, and in-room charge commands. Housekeeping users do not receive unrestricted payment or finance data. Native mobile applications and Flexkeeping automation remain separate.
13. **OPERA-HK-07 — Status evidence.** Every status/assignee/task transition records actor, timestamp, old/new state, source reservation/maintenance request, and reason where required. Reports distinguish current state from historical occupancy and do not rewrite past housekeeping status to make a report appear consistent.
14. **OPERA-MAINT-01 — Maintenance requests.** Staff can create a maintenance request from a room, reservation, or profile with category, priority, description, assignee, and status. It links to the room and any affected reservation, remains visible to authorized housekeeping/front-desk users, and can drive out-of-order/service handling.
15. **OPERA-MAINT-02 — Service orders and Track It.** Service orders and Track It/service requests preserve request type, room/profile, priority, assignment, status, notes, and completion evidence. They can generate tasks or charges only through the relevant authorized workflow; a request is not automatically a posted charge.
16. **OPERA-MAINT-03 — Maintenance and charge integration.** Maintenance completion can update room condition/status with an audit link. Any mobile or in-room charge posting uses the payment/billing adapter and permission checks; it never bypasses folio immutability or creates a false successful payment.

### 4.14 OPERA billing, payments, receivables, and close behavior

**Requirement IDs:** OPERA-FIN-01 through OPERA-FIN-15

1. **OPERA-FIN-01 — Billing windows and multiple folios.** A reservation can have payment billing windows and separate complimentary windows, with payment instructions and charge routing per window. Multiple folios can be routed and split with authorization. Confidential billing windows are excluded from printing as configured; the UI never exposes complete card data.
2. **OPERA-FIN-02 — Folio generation and history.** Staff can generate a folio for a billing window, pro forma folios, and batch folios. Folio styles support detailed, daily/transaction/package/group summaries and daily-plan Lodging/Others grouping. Historical folios can be credited, debited, or voided only with the relevant permission; original documents and links remain immutable.
3. **OPERA-FIN-03 — Charges, adjustments, and transfers.** The finance workflow supports payments, adjustment charges, rate-code/package charges, custom-charge adjustments, service-recovery adjustments, comp redemptions, credit-card refunds, split charges/payments, posting transfers, and direct-bill settlement reversal. Same-day deletion or editing is allowed only inside the approved window; later corrections use linked counter entries.
4. **OPERA-FIN-04 — Pre/post-stay, open folio, and automation.** Pre-stay charging permits eligible charges/payments before check-in. Post-stay charging permits eligible charges after checkout and before end-of-day. An eligible checked-out reservation with a balance and post-stay/open-folio settings can become an open folio during EOD. Periodic auto-settlement uses the configured type/days or credit-limit rule; scheduled checkout and pseudo-room add-on behavior follow their controls.
5. **OPERA-FIN-05 — Payment instructions and authorization.** Each billing window can store an approved provider token/reference, method, no-post flag, auto-authorization exclusion, and preauthorization rule (amount or percentage). Authorization can occur at reservation/deposit, check-in, during the stay, stay extension, or checkout according to card-type rules. Authorization, payment, refund, failure, and reversal history is searchable; raw PAN/CVV is never stored.
6. **OPERA-FIN-06 — Settlement and credit monitoring.** Online settlement and batch settlement are mutually exclusive. Failed online settlements can be retained for offline/EOD processing where configured. Batch deposits, charges, and authorizations are idempotent. Credit-limit overage can auto-pay eligible methods at configured thresholds/intervals, honor no-post exclusions, and apply configured failure flags. A provider failure never creates a successful balance.
7. **OPERA-FIN-07 — Pay By Link adapter.** The PMS can send, resend, automatically generate on eligible confirmation, and check status of a provider payment link. Completing a link collects card details but does not itself charge the guest or create a deposit. Returned details are masked; automatic status checks honor the configured interval (minimum 60 minutes, default 1,440 minutes) and EOD processing. The external payment provider owns the actual transaction.
8. **OPERA-FIN-08 — Gift cards, vouchers, and currency exchange.** Prepaid gift cards have an immutable balance/transaction ledger and can be redeemed through authorized reservation/folio workflows. Batch vouchers are generated from approved templates. Currency exchange uses effective-dated property/global rates with original and converted amounts preserved; loyalty membership exchange rates remain adjacent unless separately enabled.
9. **OPERA-FIN-09 — Post It and cross-property charges.** Post It supports instant charge posting to a configured PM room/posting master. Cross-property charges require explicit source/destination authorization and mapping. POS check images or additional-service charges are read through an idempotent adapter and cannot directly edit a PMS bill.
10. **OPERA-FIN-10 — Cashier sessions and financial evidence.** Open/close cashier workflows produce cashier reports, receipt history, posting journal, batch voucher records, daily-cover adjustments, consumable-inventory monitoring, and optional SFTP folio uploads. Fiscal commands and failed-payload retry are adapter operations with status evidence, not an assertion of Ghana certification.
11. **OPERA-FIN-11 — AR accounts and invoices.** AR accounts support direct bills/transfers, fixed charges, notes, and traces. Invoice workflows support additional charges, adjustments, editing/transfer within policy, generation, finalization/unfinalization, compression/decompression, and statement links. Direct-bill settlement and AR invoice ownership reconcile with the PMS City ledger without creating two competing ledgers.
12. **OPERA-FIN-12 — AR payments, aging, and statements.** Payments can be posted to selected or oldest invoices, applied from unallocated funds, selectively allocated, unapplied, edited, reversed, or transferred with history. Aging, future/past stays, year view, and change logs are available. Single/batch reminder letters and statements, batch charges, transaction research, direct-bill transfers, and consolidated credit-card transfer follow permissioned, tenant-scoped rules.
13. **OPERA-FIN-13 — Commissions.** Travel-agent/source profiles can be attached or detached from reservations. Commission payment can target the agent, source, or both. Rules support payment holds, zero-commission history transfer, payment processing/activity, reservation research, and authorized bank-account mapping/copying between properties without cross-tenant disclosure.
14. **OPERA-FIN-14 — Internal charge numbers and complimentary windows.** Internal charge numbers use a configurable pattern prefix and are created for eligible new or integrated reservations; a property move creates the destination number. Postings are visible in the journal/change log. Hotel complimentary windows support requests, routing, transfers, settlement, and printing; casino player/patron accounting remains adjacent.
15. **OPERA-FIN-15 — End of day and income audit.** EOD performs the configured post-room/tax procedure, automatic schedules, income audit, EOD reports, cashier close, and retryable fiscal-payload handling. Fraud-detection rules produce reviewable exceptions rather than automatic irreversible financial changes. Close is atomic/idempotent and cannot report success with partial postings.

### 4.15 OPERA profiles, customization, reporting, and enterprise behavior

**Requirement IDs:** OPERA-ENT-01 through OPERA-ENT-12

1. **OPERA-ENT-01 — Profile types and relationships.** Profiles distinguish guest, contact, company, travel agent, source, and sales account. Linked profiles can apply to a whole reservation or selected days/segments; primary relationships can populate related profiles. Reservation contact/billing profile, accompanying guests, owner referrals, and linked-profile notes retain their distinct roles and permissions.
2. **OPERA-ENT-02 — Profile records and activities.** Profiles support addresses, communication details, notes, negotiated rates, preferences, attachments/images, service orders/requests, and future/past stay/block history and statistics. Sales activities, to-dos, and appointments are available when the documented Activities control is enabled and use the same profile/block links.
3. **OPERA-ENT-03 — Identity, correspondence, and privacy.** Identification/personal details support approved desktop/mobile scanner adapters. Privacy options cover promotional email, phone, SMS/text, third-party information, and market research; mailing action codes can be global or property-specific. Marketing consent is separate from invoiceable status and financial authorization.
4. **OPERA-ENT-04 — Merge, batch update, and anonymization.** Profile merges preserve reservation, bill, order, payment, and audit references. Batch profile updates have preview and row-level errors. Anonymization/de-identification and purge follow approved retention rules without erasing immutable financial evidence; suspended stay records remain auditable. Smart-profile review/AI matching is a separate decision, not a hidden core feature.
5. **OPERA-ENT-05 — Sales-account financial relationships.** Profile AR accounts, credit ratings used in deposit/cancellation schedules, channel negotiated rates, travel-agent/source commission details, and default routing instructions are versioned and property-scoped. Cross-property sharing requires an approved portfolio policy and never shares payment tokens by default.
6. **OPERA-ENT-06 — Page Composer and flexible fields.** Chain/property administrators can configure fields, screens, required information, and workflow rules. Page Composer and flexible dynamic fields support reservation/profile data and search panels; dashboard pages/tiles and the property brochure/site-plan images are configurable. Configuration is versioned and audited, and arbitrary code execution is prohibited.
7. **OPERA-ENT-07 — Dashboard, search, and navigation.** Customizable tiles show arrivals, in-house guests, departures, rooms sold, and rate-code information. Quick Launch includes advance check-in; deep links, keyboard shortcuts, recently accessed records, basic/advanced search, column selection, and authorized search export work without losing tenant/property scope.
8. **OPERA-ENT-08 — Standard report registry.** The report catalog covers arrivals, departures, in-house guests, room status, occupancy, financial activity, reservation pace/cancellations/pre-blocked rooms/rate checks/discounts/repeat guests/upgrades/restrictions/room plans, blocks/groups, AR, and activity. Native upgrade reports are included; Nor1-powered offer reports are adjacent. Every implemented report must have a versioned definition, owner, metric fixture, and authorization rule before release.
9. **OPERA-ENT-09 — Stationery and templates.** The stationery editor supports placeholders/groups, images/QR codes, date/number formatting, conditional formatting, hyperlinks, and barcode fonts. Templates preview against sample XML, support watermarks, and are versioned. Extended SQL or arbitrary server-side template execution is not permitted in BusinessDesk.
10. **OPERA-ENT-10 — Exports and delivery.** General, component, back-office, and eFolio exports support XML revenue, City ledger, bills, statistics, and customer data, plus export mappings/expression rules, scheduled exports, file delivery, results, and SFTP where approved. Oracle’s “more than 100 back-office systems” statement is not a promise to build every connector; each BusinessDesk mapping requires its own contract and test.
11. **OPERA-ENT-11 — API and external-system contracts.** BusinessDesk exposes its own versioned REST resources and signed events. Reservation create/update notification contracts define fallback rate, market, room-type, and guarantee behavior only where applicable. Profile lookup/download uses an external-system adapter. Credentials are scoped and revocable; no Oracle/OHIP API compatibility is claimed.
12. **OPERA-ENT-12 — Enterprise administration and queues.** Chain/property settings, central/property users, entity mappings, change logs, asynchronous/business-event queues, and IATA/ADS/fiscal error monitoring are auditable. OPERA Cloud Central and enterprise-management services remain separate products; their presence does not weaken property or tenant authorization.

### 4.16 OPERA administration, interfaces, and data management

**Requirement IDs:** OPERA-ADM-01 through OPERA-ADM-11

The 26.5 table of contents includes a large administrative surface in addition to the operating screens. The following requirements cover that surface without assuming that every Oracle product or hardware integration is included. Field-level behavior must be checked against the linked 26.5 articles during Phase 0; where a subscription control is not present, the corresponding capability is an integration/adjacent decision rather than a silent core feature.

1. **OPERA-ADM-01 — Financial and transaction configuration.** Versioned configuration covers transaction codes/groups/subgroups, generates, rounding factors, payment methods, tax types, collecting-agent taxes, foreign-currency codes/limits, routing codes, revenue buckets/types, articles, additional charges, and transaction-code ownership/protection. A referenced code cannot be deleted or repurposed without impact analysis; existing financial snapshots remain unchanged.
2. **OPERA-ADM-02 — Rate administration and controls.** Rate-code approval, protection, restrictions, access exclusion, default routing, negotiated profiles, package inclusions, multi-transaction rates, daily rates, BAR schedules, occupant thresholds, age buckets, posting rhythms, rate ownership, and tiers have explicit workflow states and permissions. Promotion groups/codes/coupons, hurdle rates, yield categories/markets/strategies, and property-calendar/day-type configuration are supported where enabled. Automated RMS optimization is not implied.
3. **OPERA-ADM-03 — Marketing and sales-account master data.** Market/source/origin codes and groups, sell messages, sales territories/scopes/cities, sales-account types/priorities, business potential, competition/influence codes, industry codes, titles, travel-agent types, VIP levels, and credit ratings are property/chain scoped as appropriate. Source attribution and negotiated commercial relationships remain auditable; campaign automation is a separate product decision.
4. **OPERA-ADM-04 — Geographic, fiscal, and profile reference data.** Countries, states, cities/postal codes, regions, districts, nationalities, languages, identification types/countries, tax categories/offices, fiscal guest types/regions, address formats/types, communication types, preference groups, profile protection/privacy customization, and inactive reasons are versioned and validated. Fiscal/reference fields are not treated as proof of tax exemption or consent.
5. **OPERA-ADM-05 — Role and charge permissions.** Chain roles, template/property roles, task assignments, transaction (charge) code associations, interface users, and the configured roles/tasks report are supported. Charge-level restrictions complement rather than replace tenant, property, role, and operation checks; a role cannot grant itself permissions it does not hold.
6. **OPERA-ADM-06 — Device and interface administration.** External-system mappings, property interface rights, lock/key encoders, card readers/terminals, printers, ID scanners, digital-registration devices, client devices, delivery management, interface logs/controller registry, and outbound monitoring are configurable through scoped integration permissions. Hardware/provider operation is adjacent; no complete card number, PIN, CVV, or identity-document image is exposed in logs or API responses.
7. **OPERA-ADM-07 — Synchronization.** Room inventory/status/physical rooms, block occupancies/rates/projected revenues, profile statistics, financial statistics, stay records, package pricing, sales allowances, and item-class sequence have explicit synchronization commands and conflict queues. Each run is idempotent, property-scoped, auditable, and reports partial failures; synchronization cannot silently overwrite newer local financial or reservation state.
8. **OPERA-ADM-08 — Data-management utilities.** Business-date management, imbalance analysis, external-reference updates, room number/type/class changes, document/folio/receipt sequence updates, postal-code import, AR old balances, internal-settlement AR transfers, and approved profile purge have dedicated permissions and before/after reports. Utilities never bypass immutable postings, tenant/property scope, or legal retention.
9. **OPERA-ADM-09 — Imports and configuration shells.** Property configuration shell import/export and data import for profiles/relationships, reservations, blocks/room-rate grids, rooms, ledgers, stay records, Track It, sales activities, export mappings, and other enabled datasets use staged preview, mapping, row-level validation, duplicate detection, resumable execution, and audit. An upload never writes directly to live tables.
10. **OPERA-ADM-10 — Outbound systems and resynchronization.** SFTP, SMTP, external databases, outbound mappings/monitoring, custom headers, domain allowlists, and interface resynchronization for blocks, events/function spaces, hurdles, inventory/items, packages, profiles, promotions, rates, reservations, restrictions, stays, and turnaways are supported as integration contracts. Destinations are allowlisted and credentials are scoped; arbitrary URL fetching and uncontrolled resynchronization are prohibited.
11. **OPERA-ADM-11 — Exchange and hub boundary.** Exchange/hub setup, communication methods, automatic transmission schedules, data requests, mappings, interface controls, message status, resynchronization history, and monitoring have BusinessDesk-owned contracts and test fakes. OXI/OEDS/OHIP/Cloud Hub compatibility is a separate adapter decision and is never claimed merely because the capability appears in Oracle documentation.

### 4.17 Ghana localization, invoicing, fiscalization, privacy, and reporting

**Requirement IDs:** GH-LOCAL-01, GH-TAX-01 through GH-TAX-04, GH-TOUR-01, GH-EVAT-01 through GH-EVAT-02, GH-PRIV-01, and GH-REPORT-01

**Research basis (31 December 2026):** the official GRA VAT guidance, GRA E-VAT guidance, GRA VAT taxpayer notice, GRA Corporate Income Tax guidance, GRA Communications Service Tax guidance, GRA Retail Scheme guidance, GRA Income Tax Amendment Act 2026 notice, Ghana Tourism Authority Tourism Development Fund page, and Data Protection Commission Act 843/compliance/draft-bill pages were fetched. These are research inputs for qualified review, not legal/tax advice or certification.

1. **GH-LOCAL-01 — Jurisdiction and effective dating.** Jurisdiction is a property setting. Tax definitions, invoice layouts, fiscal providers, retention, reporting, and localization labels are configurable and effective-dated. Ghana rules are not universal defaults, and changing a rule never rewrites a historical invoice or accounting snapshot.
2. **GH-TAX-01 — 2026 VAT and levy calculation.** For standard-rated Ghanaian supplies from **1 January 2026**, GRA guidance under the Value Added Tax Act 2025 (Act 1151) specifies VAT **15%**, NHIL **2.5%**, and GETFund **2.5%**, each calculated on the same taxable base. The example for a GH₵1,000 taxable supply is NHIL GH₵25 + GETFund GH₵25 + VAT GH₵150 = **GH₵200**, for a GH₵1,200 total. The system must preserve the separate components and exact rounding rules after accountant approval; it must not calculate VAT on a COVID-19/NHIL/GETFund-inclusive base for the new period. The worked example is the proposed test fixture; the reviewer must confirm treatment of non-deductible costs and any conflicting general wording on the guidance page before production.
3. **GH-TAX-02 — Hotel/restaurant invoice fields and scheme boundary.** GRA’s VAT guidance requires separate NHIL, GETFund, and VAT invoice lines and a mandatory total of those amounts, and explicitly says these points apply to hotel and restaurant receipts/invoices and sales receipts. Ghanaian invoice templates must expose those fields and the tax-inclusive total where applicable. GRA’s Retail Scheme guidance says hotel accommodation and restaurant meals use normal VAT invoicing; a retail scheme requires written Commissioner-General approval and must not be applied to those supplies by default. The COVID-19 Health Recovery Levy is abolished for the new period and must not be added to new Ghanaian invoices; historical rules remain selectable only for historical documents.
4. **GH-TAX-03 — CIT/COTAX distinction and hotel income tax review.** No official source reviewed establishes a hotel-specific “COTAX” guest charge; “COTAX” is also ambiguous in secondary research and must not be implemented as an unverified levy. GRA’s official Corporate Income Tax (CIT) guidance lists a **22%** rate for a company principally engaged in the hotel industry, distinct from the general 25% rate and from VAT. CIT is an income tax, not an invoice charge to the guest. GRA’s Income Tax (Amendment) Act 2026 (Act 1178), effective **1 September 2026**, changes individual income-tax bands and the Modified Taxation Scheme threshold; it does not provide a basis to invent a new hotel VAT rate. A Ghanaian tax adviser must confirm current CIT eligibility, incentives, withholding, and filing treatment before any rule is enabled.
5. **GH-TAX-04 — Communications Service Tax is separate.** GRA’s Communications Service Tax guidance states **5%** for eligible electronic communications service providers, under the CST Acts and amendments. CST is not the abolished COVID-19 Health Recovery Levy, not the tourism levy, and not a default hotel-room tax. The module must not apply CST to accommodation unless the property’s provider/legal review establishes that a specific communication service is in scope.
6. **GH-TOUR-01 — Ghana Tourism Development Fund levy.** The Ghana Tourism Authority states that a **1% tourism levy** is payable by a patron of a tourism enterprise on the net cost of services/products, that a licensed/certified operator collects and remits it to the Fund, and that the operator has a one-month collection period followed by the next 30 days to remit. A Ghanaian property must be able to classify covered charges, calculate/show the levy separately, and produce reconciliation/reporting data. The reviewed page does not provide a worked calculation or settle how the levy interacts with VAT/NHIL/GETFund and other charges; do not infer an inclusive or exclusive formula. Applicability, licensing, base/exclusions, invoice particulars, and current filing instructions require GTA/tax review; this requirement does not assert that every property is registered or liable.
7. **GH-EVAT-01 — E-VAT capabilities and offline behavior.** GRA describes E-VAT as electronic VAT invoicing with an installed no-cost option or an integrated option for existing invoicing systems. Its published receipt features include Commissioner-General signature, QR code, alteration-resistant receipt signature, exact timestamp, serial number, receipt number, and machine registration code; receipts can be generated online or offline for up to 24 hours. BusinessDesk must model the required fields and an adapter/offline queue without claiming that its own PDF is an E-VAT receipt.
8. **GH-EVAT-02 — Fiscal integration is a gated adapter.** The reviewed GRA page does not establish a public general-purpose API or a certification route for BusinessDesk’s software. Before Ghana go-live, obtain the applicable integration/certification route directly from GRA and record provider response, signed payload hash, idempotency key, offline timestamp, retry, and failure evidence. Documentation alone does not establish certification; “E-VAT certified” is prohibited until that evidence and the responsible provider’s approval exist.
9. **GH-PRIV-01 — Privacy and controller/processor obligations.** The DPC compliance guidance describes Ghana’s Data Protection Act, 2012 (Act 843), including registration of controllers/processors before processing personal data, data-subject rights, security safeguards, breach notification, DPIA guidance, and compliance reporting, and says the Act has been in effect since 16 October 2012. The DPC’s Act 843 instrument page separately says its legal status is “not yet verified” and is being confirmed. The 2025 Data Protection Bill is expressly a **draft, not law**. These sources must be reconciled by legal counsel against the official Act and any amendments before implementation sign-off. The module must support approved consent/purpose records, field-level access, retention/anonymization, subject requests, and breach workflow without deleting immutable financial evidence.
10. **GH-REPORT-01 — Ghana reporting and filing boundary.** GRA states that monthly VAT/levy returns and payment are due by the last working day of the following month. The VAT/invoice model must support auditable filtering, export, and monthly-return preparation; the tourism levy has its own collection/remittance timing. Exports do not automatically file or pay a return. Withholding, exemptions, CIT, tourism-levy, fiscal submission, and accounting entries require qualified review and any applicable GRA/GTA/ITAS integration.

These are implementation constraints and legal-review gates, not a declaration that the module is tax- or data-protection compliant.

## 5. API and frontend contract

### 5.1 Route families

The recommended new route prefix is `/api/v1/property-management` (subject to the Phase 0 module-key decision). Browser code calls same-origin Nuxt BFF routes under `/api/property-management/**`; the BFF forwards the verified bearer token and never exposes upstream credentials.

| Route family | Representative operations |
| --- | --- |
| `/properties`, `/properties/{id}/settings` | List/select property; get/update settings; property scope options |
| `/space-types`, `/space-categories`, `/spaces`, `/bookable-services`, `/products` | CRUD and readiness/options lookups |
| `/rates`, `/rate-groups`, `/restrictions`, `/vouchers`, `/policies` | CRUD, pricing grid, restriction preview, voucher/rate eligibility |
| `/availability`, `/timeline` | Availability by service/category/date; timeline blocks and allocation options |
| `/guests`, `/companies` | Profile CRUD/search, stay history, consent and protected-field projections |
| `/reservations`, `/reservations/{id}` | Create/read/update reservation and child guests/spaces/products |
| `/reservations/{id}/actions` | Confirm, optional, cancel, restore, check-in, check-out, undo, assign/move, lock, issue-key command |
| `/groups`, `/rooming-lists`, `/wash-schedules` | Group/block management, import preview, pickup, wash schedules and rooming-list actions |
| `/leisure/experiences`, `/leisure/resources`, `/leisure/bookings` | Leisure configuration, resource availability, schedules/courses, bookings and passer-by actions |
| `/bills`, `/bills/{id}/items`, `/payments`, `/invoices`, `/ar/accounts`, `/commissions`, `/rebates`, `/deposits` | Billing/folios, allocation, AR, commissions, invoicing, corrections and provider-state reads/actions |
| `/housekeeping/status`, `/housekeeping/tasks` | Current status, assignment, task and automatic-transition actions |
| `/business-day/status`, `/business-day/close` | Current/previous close status and permissioned close/reconciliation |
| `/reports/{reportKey}`, `/reports/{reportKey}/exports` | Authorized report query, export queue and scheduled exports |
| `/portfolio`, `/property-groups`, `/entity-mappings` | Portfolio/property-group administration and central mapping |
| `/administration/configuration`, `/administration/roles`, `/administration/synchronization`, `/administration/imports` | Flexible configuration, role/charge permissions, synchronization, imports and audit |
| `/fiscal/commands`, `/fiscal/retries` | Versioned fiscal adapter commands, offline queue and provider-status evidence (no certification implied) |
| `/audit-events`, `/integration-connections`, `/webhooks`, `/outbox` | Audit, integration configuration, event delivery and retry inspection |

State changes use explicit action routes or a versioned transition command; they do not expose a generic status field that bypasses business rules. List endpoints use bounded pagination and filters. Create returns 201; reads/updates return 200; validation returns 400; authentication returns 401; authorization/subscription failure returns 403; missing/out-of-scope records return 404; stale version/state/unique conflicts return 409; unavailable database/provider/worker dependencies return 503 or a documented `202 Accepted` for asynchronous work. Responses use `Cache-Control: no-store` and a correlation/request ID.

### 5.2 Frontend workspaces

The initial Nuxt workspace should include:

- Dashboard and property switcher.
- Timeline and reservation list/detail.
- Guest and company profiles.
- Services, spaces/categories, rates/restrictions/vouchers, and products.
- Arrivals/departures/check-in/check-out, front-desk service workflows, housekeeping/maintenance, and leisure scheduling.
- Bills/folios, payments, AR/invoices, commissions/complimentary records, deposits/rebates, and ledgers.
- Business-day/EOD close and reconciliation.
- Operational/financial reports, stationery, exports, and export queue.
- Portfolio, users/roles/charge permissions, flexible configuration, imports/synchronization, integrations, and audit.
- Jurisdiction-specific invoice/tax/levy/privacy settings and fiscal adapter status, disabled until the required review/evidence gate passes.

Each screen must have loading, empty, error, stale-version, and permission-denied states. Decimal values remain strings in forms/API contracts and are formatted only for display.

## 6. Nonfunctional requirements

| Area | Requirement |
| --- | --- |
| Security | TLS in transit, encryption at rest, secrets outside source control, scoped API tokens, origin checks for mutations, rate limiting, audit, and independent security review before launch |
| Privacy | Data minimization, field-level access, consent/retention configuration, protected identity documents, no raw card storage, and tested tenant reset/deletion behavior |
| Performance (proposed targets, not MEWS claims) | Timeline and availability p95 ≤2 seconds for a representative 400-space/90-day property; large reports/exports run asynchronously; load targets are signed off in Phase 0 |
| Reliability | Idempotent mutations and close workers; transactional inventory/payment/GL side effects; retryable outbox; no partial successful close; monitored dead-letter queues |
| Availability/recovery (proposed) | 99.9% monthly service target and RPO ≤15 minutes/RTO ≤4 hours, subject to infrastructure and business approval |
| Scalability | Tenant/property indexes for timeline, availability, reservations, bills, payments, audit, and reports; bounded pagination; no unbounded in-memory report result |
| Observability | Request/correlation IDs, structured logs, metrics for close failures/payment failures/queue lag, traces for reservation and posting workflows, and alert runbooks |
| Accessibility/compatibility | WCAG 2.1 AA target, keyboard/list alternative to drag-and-drop, responsive layouts, current evergreen browsers |
| Deployment | Managed multi-tenant cloud, separate production/sandbox, feature flags, versioned migrations, backup/restore drills, and no client-hosted requirement unless separately approved |

## 7. Acceptance criteria and traceability

Each requirement must have an automated test or an explicitly approved manual test. The following are release-gate examples, not a substitute for the full requirement matrix.

| ID | Acceptance scenario |
| --- | --- |
| PM-SET-01/06 | Create a property/service; service cannot be sold until category, space, and active rate exist; deactivating a property blocks new transactions and preserves history |
| PM-RATE-04 | Calculate a multi-night stay with category override, extra occupancy, dependent discount, voucher, and tax; verify the stored snapshot and exact rounding |
| PM-RATE-05/06 | A restricted rate is blocked without permission, requires audited override with permission, and a sell limit stops only the capped date |
| PM-RATE-08/09 | Confirm/optional/inquired/house-use/out-of-order reservations produce the expected availability; concurrent overbooking creates a visible unresolved placeholder |
| PM-RES-05/06/07 | Inquired → optional → confirmed → checked-in → checked-out; checked-in cancellation requires undo; no-show and confirmation-missed follow different reasons |
| PM-RES-08 | Locked reservation cannot move; date/channel change unlocks it; drag upgrade is marked and drag downgrade is rejected |
| PM-GUEST-02/06 | Profile shows authorized stay/bill/order history; cross-property payment token and unauthorized PII are not exposed |
| PM-HK-01/05 | Dirty → Clean → Inspected and out-of-order end transitions follow service settings; no-show does not dirty an unoccupied space |
| PM-FIN-02 | Reprice a consumed order item after posting; operational report shows corrected order value while ledger retains original plus counter-entry |
| PM-FIN-04/05 | Payment routes to one bill or Unpaid items/Deposits when split; checkout closes only eligible balanced items |
| PM-FIN-06/09 | Receivable tracking on/off produces the specified invoice/City ledger behavior; Deposit/Guest/City balances reconcile to ledger activity |
| PM-DAY-03/06 | Close at 04:00 assigns after-midnight activity to the previous business date and a repeated close creates no duplicate postings |
| PM-REPORT-03/04 | Export and scheduled delivery contain only authorized rows and preserve filters/correlation/audit metadata |
| PM-ENT-03/04 | Cross-tenant/property API calls, self-privilege escalation, and revoked integration credentials are denied; retries are idempotent |
| OPERA-RES-03/06 | A multi-segment reservation retains segment snapshots and assignment rules; waitlist/on-request cannot become confirmed without the authorized acceptance and availability check |
| OPERA-RATE-02/03 | Original/quote currency, conversion point, and nightly/weekly/monthly posting rhythm are stored and produce the approved fixture without rewriting history |
| OPERA-GROUP-01/06 | Deduct/non-deduct block pickup and wash schedules release/reallocate inventory with an auditable before/after snapshot |
| OPERA-FIN-05/07/15 | Provider authorization/settlement failures never create a false balance; Pay By Link remains a provider transaction; EOD is atomic and retryable |
| OPERA-ADM-07/09/10 | Synchronization, import, outbound, and resynchronization commands are scoped, idempotent, previewed where required, and expose partial failures |
| GH-TAX-01/02 | A Ghanaian GH₵1,000 standard-rated supply produces separate GH₵25 NHIL, GH₵25 GETFund, GH₵150 VAT, and GH₵1,200 total under the reviewed 2026 rule; hotel/restaurant invoice fields are present and no new COVID-19 levy is added |
| GH-TOUR-01/GH-EVAT-02 | Tourism-levy reconciliation is separate from VAT, and a fiscal adapter cannot claim certification or successful submission without provider evidence |
| GH-PRIV-01 | Cross-tenant PII, raw payment credentials, and identity-document contents are denied; retention/anonymization preserves approved financial/audit evidence |
| UX accessibility | Complete check-in, room move, status update, and report export using keyboard alone and with non-color status cues |

## 8. Decisions required before implementation

**Confirmed product and localization inputs (not open questions):** retain the MEWS Operations PMS baseline; use Oracle OPERA Cloud Property Management **26.5 public documentation** as the OPERA baseline; include OPERA PMS workflows and treat separately packaged products as adjacent/integration scope; use configurable global behavior with a Ghana-focused tax, invoicing, fiscalization, privacy, and reporting review. The ADJACENT/DECISION classifications in §1.2 still require Phase 0 sign-off against the selected subscription matrices.

1. **Domain and module identity:** Is this a hotel/accommodation PMS (the MEWS use case), or the existing long-term rental module? Should the new module be `property_management` with `/property-management`, or may it extend `property_rentals`? Preserve existing lease/rent behavior either way.
2. **Parity edition and packaging:** Which MEWS package/region and which exact OPERA subscription controls are targeted? Approve every ADJACENT item as an exclusion, a separate program, or an integration contract; resolve vacation ownership and any other datasheet-only capability before claiming it.
3. **Property/service types:** Which property types, night/day/hour/month services, shared inventory, occupancy/age rules, and long-stay/pro-rata rules are required initially?
4. **Localization:** Which countries/currencies/languages and tax, city-tax, invoice, fiscalization, tourism/statutory reporting, and privacy rules apply? For Ghana, obtain qualified tax/legal/GTA/GRA review of §4.17 before enabling production rules.
5. **Business rules:** What are the approved business-day closing time, operational/accounting editable-history windows, no-show cancellation timing, housekeeping intervals, and default assignment strategies?
6. **Payment/provider scope:** Which payment processor, terminal, bank/cash methods, OTA/channel manager, CRS, lock, email, messaging, fiscal, and accounting providers are required? Who owns PCI and provider certification?
7. **Guest identity/privacy:** How should PMS guests map to existing `core_customers`, how are duplicates/merges handled, and what consent/retention/payment-token sharing rules apply?
8. **Multi-property model:** Should central users have admin over all properties as in the current public multi-property article, or should BusinessDesk implement the high-level per-property access-control model? Which entities are centrally shared?
9. **Guest journey/mobile:** Are booking engine, guest portal, online check-in/out, native mobile, kiosk, digital keys, and OPERA Mobile PWA behavior in this release or separate programs? Distinguish responsive staff workflows from guest/native applications.
10. **Migration and reporting:** What source data must be migrated, which reports/exports are mandatory, and what historical retention/performance/SLA/data-residency targets apply?

**Gate:** these decisions are Phase 0 outputs. They must be resolved or explicitly marked as follow-up releases before schema and API implementation begins.

## 9. Reference material

Public MEWS documentation consulted for this specification (continuous-delivery documentation; access snapshot 31 December 2026):

1. [Mews Operations — product capabilities, UI, deployment, API and integrations](https://help.mews.com/s/article/Mews-Operations?language=en_US)
2. [Managing reservations on the Timeline](https://help.mews.com/s/article/Managing-reservations-on-the-Timeline?language=en_US)
3. [The Reservations management screen](https://help.mews.com/s/article/what-is-the-reservation-module-and-what-are-its-features?language=en_US)
4. [Set up and overview of bookable service settings](https://help.mews.com/s/article/set-up-a-bookable-service?language=en_US)
5. [Managing the pricing details of a rate](https://help.mews.com/s/article/rate-management?language=en_US)
6. [Understanding restrictions in Mews Operations](https://help.mews.com/s/article/Understanding-restrictions-in-Mews-Operations?language=en_US)
7. [Understanding vouchers in Mews Operations](https://help.mews.com/s/article/Understanding-Vouchers)
8. [Overview of Mews Reports and their uses](https://help.mews.com/s/article/Overview-Mews-Reports?language=en_US)
9. [Understanding order items versus accounting items](https://help.mews.com/s/article/Understanding-order-items-versus-accounting-items-in-Mews-Operations?language=en_US)
10. [Understanding the new Ledgers and Trial balance](https://help.mews.com/s/article/Understanding-the-new-Ledgers-and-Trial-balance-in-Mews-Operations)
11. [Configuring the business day for late charges](https://help.mews.com/s/article/How-to-configure-your-business-day-in-Mews-Operations-to-include-late-charges-in-reports-and-ledgers?language=en_US)
12. [The Space status report](https://help.mews.com/s/article/space-status-report?language=en_US)
13. [The Customer management screen](https://help.mews.com/s/article/what-is-the-customer-module-and-what-does-it-contain?language=en_US)
14. [How to set up a multi-property portfolio](https://help.mews.com/s/article/How-to-set-up-your-portfolio-using-Mews-Multi-Property?language=en_US)
15. [How to manage user roles and permissions](https://help.mews.com/s/article/setting-up-workplace-privileges?language=en_US)
16. [Understanding the Mews Core subscription package](https://help.mews.com/s/article/Understanding-the-Mews-Core-subscription-package?language=en_US)

Oracle 26.5 documentation consulted for the OPERA overlay (access snapshot 31 December 2026):

17. [OPERA Cloud Property Management product overview](https://www.oracle.com/hospitality/hotel-property-management/)
18. [OPERA Cloud Property Management datasheet](https://www.oracle.com/a/ocom/docs/industries/hospitality/hosp-opera-cloud-property-manage-ds.pdf)
19. [OPERA Cloud 26.5 documentation table of contents](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/toc.htm)
20. [OPERA Cloud 26.5 booking reservations](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_central_reservation_booking_reservations.htm)
21. [OPERA Cloud 26.5 reservation controls](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/c_opera_controls_reservations.htm)
22. [OPERA Cloud 26.5 rate codes](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/c_rate_codes.htm)
23. [OPERA Cloud 26.5 housekeeping task schedules](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_managing_reservation_housekeeping_task_schedule.htm)
24. [OPERA Cloud 26.5 blocks introduction](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_blocks_intro.htm)
25. [OPERA Cloud 26.5 payment instructions](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_managing_reservation_payment_instructions.htm)
26. [OPERA Cloud 26.5 credit-card controls](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/c_opera_controls_credit_card.htm)
27. [OPERA Cloud 26.5 front desk](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_front_desk.htm)
28. [OPERA Cloud 26.5 client relations](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_client_relations.htm)
29. [OPERA Cloud 26.5 enterprise administration](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_enterprise_admin_intro.htm)
30. [OPERA Cloud 26.5 interfaces administration](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_interfaces_admin_section.htm)
31. [OPERA Cloud 26.5 toolbox utilities](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/ch_toolbox_utilities.htm)
32. [OPERA Cloud 26.5 Exchange](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/part_exchange_menu.htm)
33. [OPERA Cloud 26.5 Leisure Management administration](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/c_leisure_management_administration.htm)
34. [OPERA Cloud 26.5 leisure resources](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_configuring_leisure_resources.htm)
35. [OPERA Cloud 26.5 leisure experiences](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_configuring_leisure_experiences.htm)
36. [OPERA Cloud 26.5 experience package codes](https://docs.oracle.com/en/industries/hospitality/opera-cloud/26.5/ocsuh/t_configuring_experience_package_codes.htm)

Ghana research inputs consulted for §4.17 (access snapshot 31 December 2026; qualified review still required):

37. [GRA — Value Added Tax and 2026 reforms](https://gra.gov.gh/domestic-tax/tax-types/vat/)
38. [GRA — Notice to all VAT registered taxpayers](https://gra.gov.gh/news/portfolio/notice-to-all-vat-registered-taxpayers/)
39. [GRA — Electronic VAT System (E-VAT)](https://gra.gov.gh/e-services/e-vat/)
40. [GRA — Retail Scheme](https://gra.gov.gh/domestic-tax/tax-types/retail-scheme/)
41. [GRA — Corporate Income Tax](https://gra.gov.gh/domestic-tax/tax-types/corporate-income-tax/)
42. [GRA — Communications Service Tax](https://gra.gov.gh/domestic-tax/tax-types/communication-service-tax/)
43. [GRA — Income Tax (Amendment) Act 2026 (Act 1178)](https://gra.gov.gh/news/portfolio/amendments-income-tax-act-2026-act-1178/)
44. [Ghana Tourism Authority — Tourism Development Fund and 1% levy](https://ghana.travel/our-services/tourism-development-fund/)
45. [Data Protection Commission — Act 843](https://dpc.gov.gh/regulation/instruments/act-843/)
46. [Data Protection Commission — compliance guidelines](https://dpc.gov.gh/about/compliance/)
47. [Data Protection Commission — draft Data Protection Bill, 2025 (not law)](https://dpc.gov.gh/regulation/instruments/data-protection-bill-draft/)

These sources describe capabilities, not a license to reproduce MEWS or Oracle branding, proprietary APIs, or undisclosed implementation details. BusinessDesk must maintain its own feature traceability and obtain approval for any behavior not covered by the public sources.
