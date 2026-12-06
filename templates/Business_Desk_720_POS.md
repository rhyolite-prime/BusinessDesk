# Business Desk 720 POS
## Software Requirements Specification (SRS)

**Version:** 1.0  
**Date:** 6 December 2026  
**Status:** Draft for stakeholder review  
**Product:** Multi-merchant, multi-branch POS and retail operations platform

> This specification is derived from the supplied EF Core `DbSet` list and the additional requirements for merchants, commissions, a future merchant portal, and General Ledger (GL) integration. “Shall” indicates a mandatory requirement; “should” indicates a recommended requirement.

---

## Document Control

| Field | Value |
|---|---|
| Document | Business Desk 720 POS — Software Requirements Specification |
| Version / Status | 1.0 / Draft for stakeholder review |
| Product | Multi-merchant, multi-branch POS and retail operations platform |
| Audience | Product owner, engineering, QA, UX, operations and integration partners |
| Source basis | Provided DbSet list and stated product requirements |

## 1. Introduction

### 1.1 Purpose

This SRS defines functional, non-functional, integration, data, security and acceptance requirements for Business Desk 720 POS. It is intended to guide implementation, estimation, testing and product acceptance.

### 1.2 Product Scope

Business Desk 720 POS is a multi-tenant retail and commerce platform for merchants and their authorized selling entities, operating across branches and channels. It supports sales of goods and services, direct-sale and commission-based earning arrangements, inventory, payments, customer accounts, credit sales, fulfilment, reporting and GL posting/integration.

### 1.3 Goals

- Enable fast and controlled in-store checkout and sales processing.
- Support a platform merchant and separately registered selling entities operating under its merchant relationship.
- Calculate, accrue, track and settle commissions according to merchant-level configuration and applicable overrides.
- Provide a future-ready authenticated merchant self-service portal without coupling portal access to core transaction ownership.
- Post balanced, traceable accounting entries to an integrated GL or internal accounting interface.
- Support multi-branch operations, digital channels and external integrations.

### 1.4 Out of Scope / Explicitly Deferred

- The merchant self-service portal UI and full self-service workflows are future-phase capabilities; identity, permissions and APIs shall be designed to support them.
- Payroll, full procurement, supplier payment automation and a full accounting suite are not assumed unless separately approved.
- Offline POS synchronization is not guaranteed in the initial release; it requires explicit architecture and conflict-resolution design.
- Regulatory tax/e-invoicing certification and country-specific compliance are subject to separate validation.

## 2. Definitions & Business Concepts

| Term | Definition |
|---|---|
| Platform / Tenant | Application environment serving segregated businesses and merchant accounts. |
| Merchant | Registered commercial account/configuration owner that can sell directly and/or register or onboard selling entities under its merchant relationship. |
| Merchant Entity / Selling Entity | Business, outlet, partner, agent, service provider or other authorized entity registered under a merchant that sells goods/services and may earn direct proceeds or commission. The legal/ownership model must be configurable and confirmed. |
| Direct Sale | Transaction attributed to the merchant/entity as seller, with proceeds allocated under direct-sale settlement rules. |
| Commission Sale | Transaction in which a selling entity earns a configured percentage, fixed amount or tiered commission on eligible sales. |
| Commission Basis | Amount against which commission is calculated, e.g. gross item amount or net amount after discount, with explicit tax/shipping treatment. |
| GL | General Ledger accounting system or accounting module receiving balanced journal entries. |
| Posting | Creation and transmission of accounting entries for a business event, with status, reference and audit history. |
| Branch | Physical or operational location belonging to a business/merchant, with permissions and inventory/sales controls. |
| Future Merchant Portal | Authenticated self-service interface for merchant/entity users to manage permitted profile, catalogue, sales, commission, payout and reporting activities. |

## 3. Stakeholders & User Classes

| User Class | Responsibilities / Access Summary |
|---|---|
| Platform Administrator | Tenant lifecycle, platform configuration, global security and support operations. |
| Merchant Owner / Administrator | Merchant profile, branches, selling entities, users, commission policy, catalogue, reporting and permitted settlement configuration. |
| Merchant Finance User | Commission statements, reconciliation, settlement review and GL/export reporting within assigned scope. |
| Selling Entity Owner / User | Own assigned catalogue/services, sales, fulfilment, commission and reports; portal access in future phase. |
| Branch Manager | Branch sales, inventory, staff and operational reporting. |
| Cashier | Checkout, payments, receipts, returns and limited transaction operations. |
| Inventory Officer | Stock receipt, transfer, adjustment and reconciliation. |
| Accountant | Invoices, payment reconciliation, credit, commission liability, journal review and GL posting. |
| Sales Agent | Assigned sales/customer workflows and attribution. |
| Delivery / Fulfilment User | Shipment, delivery status and confirmation. |
| Customer | Optional online cart, order, payment, account and order tracking. |
| Integration Service Account | Scoped API access for payment, GL, webhook and external systems. |

## 4. System Context & Architecture Requirements

- The system shall be logically multi-tenant and enforce tenant/merchant/entity/branch data boundaries server-side.
- Core domain services shall expose authenticated application services/API contracts for POS, merchant administration, commissions, accounting and integrations.
- The POS transaction domain shall remain authoritative for sale/order state; accounting posting shall be an idempotent downstream operation linked by stable business references.
- The system shall support configurable payment providers, notification providers and GL adapters without embedding provider-specific logic in sales workflows.
- Future merchant portal access shall use the same authorization and business rules as internal interfaces; hiding UI controls alone is not authorization.
- The implementation shall define service boundaries and transactional consistency, including outbox/retry patterns for external GL/webhook integrations where appropriate.

## 5. Functional Requirements

### 5.1 Identity, Tenant, Merchant & Branch Administration

- **FR-ADM-001:** The system shall create, activate, suspend and archive merchant accounts subject to platform permissions.
- **FR-ADM-002:** The system shall associate merchants with one or more registered selling entities and maintain the relationship, status, effective dates and responsible merchant.
- **FR-ADM-003:** The system shall support merchant-owned branches/outlets and branch-level operational settings.
- **FR-ADM-004:** The system shall assign users to merchant, selling-entity and/or branch scopes with role-based permissions.
- **FR-ADM-005:** The system shall prevent cross-tenant and cross-merchant access unless an explicitly authorized platform-level role is used.
- **FR-ADM-006:** The system shall record audit events for changes to merchant/entity status, access, commission and financial settings.

### 5.2 Merchant Account & Selling Entity Management

- **FR-MER-001:** A merchant account shall store legal/display name, identifiers, contact details, addresses, status, currency, tax settings and operational metadata as applicable.
- **FR-MER-002:** A merchant shall be able to register or administer selling entities under its account, subject to permissions and approval rules.
- **FR-MER-003:** A selling entity shall be identifiable as a seller/beneficiary on eligible order lines and transactions.
- **FR-MER-004:** The system shall support goods and service catalogue entries and distinguish stock-controlled goods from non-stock services.
- **FR-MER-005:** The system shall capture entity-specific status, onboarding/verification state, payout/settlement profile reference and permitted channels where applicable.
- **FR-MER-006:** Entity ownership/association changes shall be effective-dated and shall not rewrite historical transaction attribution.
- **FR-MER-007:** The system shall support direct-sale attribution and commission-based attribution, including a defined policy for mixed carts.

### 5.3 Commission Configuration & Calculation

- **FR-COM-001:** The merchant account shall expose commission configuration, including commission mode: none/direct, percentage, fixed amount, tiered, or a supported combination.
- **FR-COM-002:** Commission configuration shall specify eligible entity/entities, eligible products/services or categories, sales channels, effective dates, currency and calculation basis.
- **FR-COM-003:** The commission basis shall explicitly define treatment of discounts, taxes, shipping/delivery fees, refunds, chargebacks and payment fees.
- **FR-COM-004:** The system shall support merchant-level default commission settings and optional entity/product/category overrides only where precedence rules are defined.
- **FR-COM-005:** Commission calculation shall be deterministic, reproducible and stored as a transaction snapshot (rate, basis, amount, rule/version and beneficiary) on the sale.
- **FR-COM-006:** The system shall support line-level commission allocation for multi-entity baskets and mixed direct/commission sales.
- **FR-COM-007:** The system shall accrue commission as pending at the configured business event (e.g. paid, fulfilled or delivered) and transition it to payable/settled according to policy.
- **FR-COM-008:** Returns, partial refunds and cancellations shall reverse or adjust commission proportionately or by configured policy, with a traceable adjustment rather than destructive edits.
- **FR-COM-009:** Authorized users shall view commission ledger, pending/approved/payable/paid balances, statement periods and transaction-level calculations.
- **FR-COM-010:** The system shall prevent duplicate commission accrual when payment, fulfillment or webhook events are retried.
- **FR-COM-011:** Commission changes shall be versioned and shall apply prospectively unless an explicitly authorized recalculation process is initiated.
- **FR-COM-012:** Commission reports shall reconcile to sales, refunds, adjustments and settlement/payout records.

### 5.4 Future Merchant Self-Service Portal (Foundation now; portal later)

- **FR-PORT-001:** The system shall support login identities associated with merchant accounts and selling entities, including multiple users per merchant/entity.
- **FR-PORT-002:** Credentials shall be represented through a secure identity subsystem; passwords, secrets and authentication tokens shall not be stored in plaintext in merchant business records.
- **FR-PORT-003:** The authorization model shall support merchant owner, administrator, finance, catalogue, fulfilment and read-only roles.
- **FR-PORT-004:** Portal APIs shall enforce tenant, merchant and entity scope and expose only data authorized for the signed-in principal.
- **FR-PORT-005:** Future portal capabilities may include profile management, catalogue/service management, order viewing, fulfilment updates, commission statements, settlement status and reports.
- **FR-PORT-006:** Sensitive changes (commission policy, payout destination, ownership, credentials) shall require elevated permission, audit logging and configurable verification/approval.
- **FR-PORT-007:** The initial release shall provide the underlying identity, account association, permissions and API design even if the full self-service UI is deferred.

### 5.5 POS Checkout & Sales

- **FR-POS-001:** Cashiers shall initiate a sale, add goods/services by barcode, SKU, search or manual selection, set permitted quantities and view totals.
- **FR-POS-002:** The POS shall support configured taxes, discounts, coupons, customer assignment and applicable merchant/entity attribution.
- **FR-POS-003:** The POS shall support full and split tender across configured payment methods, recording tender amounts, provider references and statuses.
- **FR-POS-004:** The POS shall validate payment completion or authorized offline/manual tender before finalizing sale according to payment policy.
- **FR-POS-005:** The POS shall generate a unique sale/order number and printable or digital receipt.
- **FR-POS-006:** The POS shall support quotation-to-order and invoice workflows where enabled.
- **FR-POS-007:** The POS shall support void/cancel with permission checks, reason codes and audit trail; completed financial transactions shall be reversed, not silently deleted.
- **FR-POS-008:** The POS shall record cashier, branch, merchant, selling entity, channel, timestamp, currency and line-level attribution.
- **FR-POS-009:** The POS shall calculate commission and accounting-event payloads from persisted sale data and configuration snapshots.
- **FR-POS-010:** The POS shall support sale of services that do not decrement inventory and configurable fulfilment/service completion states.

### 5.6 Inventory & Product Catalogue

- **FR-INV-001:** Authorized users shall create and maintain items, categories, tags, manufacturers, units of measure, currencies, SKU/barcode, pricing and tax classification.
- **FR-INV-002:** The system shall distinguish stock-tracked goods, non-stock goods and services.
- **FR-INV-003:** The system shall record stock receipts, transfers, adjustments and sale/return movements with branch, quantity, reason and source reference.
- **FR-INV-004:** Stock transfers shall support requested, dispatched, received and discrepancy states where operationally required.
- **FR-INV-005:** The system shall prevent negative stock by default, with configurable override permissions and audit.
- **FR-INV-006:** The system shall maintain an inventory ledger or equivalent auditable movement history and derive stock balances consistently.
- **FR-INV-007:** Product ownership/merchant/entity attribution shall be explicit for marketplace or multi-seller inventory; shared inventory shall require a defined ownership model.
- **FR-INV-008:** The system shall provide low-stock thresholds and inventory reports.

### 5.7 Orders, Invoices, Payments & Refunds

- **FR-ORD-001:** Orders shall preserve line items, seller/entity attribution, pricing, discount, tax, commission, payment and fulfilment snapshots.
- **FR-ORD-002:** Payment records shall include amount, currency, tender/provider, status, external reference, timestamps and reconciliation state.
- **FR-ORD-003:** The system shall support idempotent payment notifications and reconcile asynchronous payment statuses.
- **FR-ORD-004:** Refunds and returns shall reference original order/payment and record amount, items, reason, approval and disposition.
- **FR-ORD-005:** Partial refunds shall update refundable balance and generate proportional inventory, commission and accounting adjustments where applicable.
- **FR-ORD-006:** Gift cards/coupons shall validate status, dates, limits, eligible products/entities and redemption history.

### 5.8 Credit Sales

- **FR-CR-001:** Authorized users shall create credit sales with customer, credit terms, limit, due dates and schedule.
- **FR-CR-002:** The system shall record repayment allocations, outstanding balance, overdue status and adjustments.
- **FR-CR-003:** Credit sale and repayment events shall be eligible for GL posting using configured accounting mappings.
- **FR-CR-004:** The system shall not recognize cash receipt merely from schedule generation; repayment posting shall require an actual confirmed payment event.

### 5.9 Fulfilment, Delivery & Pickup

- **FR-FUL-001:** The system shall create fulfilment/delivery records linked to orders and relevant seller/entity.
- **FR-FUL-002:** Delivery channels and pickup points shall be configurable and scoped.
- **FR-FUL-003:** Delivery confirmation shall capture authorized confirmer, timestamp, evidence/reference and confirmation outcome.
- **FR-FUL-004:** Commission accrual may be gated on delivery/confirmation where merchant policy specifies; policy shall be snapshotted on order.
- **FR-FUL-005:** Shipment and delivery state changes shall be auditable and trigger configured notifications/integration events.

### 5.10 General Ledger Integration & Posting

- **FR-GL-001:** The POS shall integrate with a GL through an internal accounting module or adapter/API, with configurable posting mappings.
- **FR-GL-002:** Each accounting-relevant event shall create a posting request containing event type, source ID, merchant, branch, currency, transaction date, lines, dimensions and idempotency key.
- **FR-GL-003:** Posting shall use balanced debit/credit journal entries; the system shall reject or quarantine unbalanced entries.
- **FR-GL-004:** The system shall support mapping by event, payment method, tax, merchant/entity, branch, inventory, commission and revenue category as required.
- **FR-GL-005:** Typical events shall include completed sale, payment receipt, credit sale, credit repayment, stock receipt/valuation, return/refund, commission accrual/reversal and settlement/payout.
- **FR-GL-006:** The system shall support synchronous internal posting or asynchronous external GL integration and persist status: pending, posted, failed, retrying, reversed or rejected.
- **FR-GL-007:** Every posting shall retain source transaction ID, journal ID, external GL reference, request/response metadata (redacted), attempt count and timestamps.
- **FR-GL-008:** Posting retries shall be idempotent and shall not create duplicate journals.
- **FR-GL-009:** Failed postings shall be visible in an exception queue with authorized retry/reconciliation actions and reason.
- **FR-GL-010:** Posted journals shall not be edited or deleted in place; corrections shall use reversal and replacement entries.
- **FR-GL-011:** The system shall support posting period controls and reject or route entries to an approved open period.
- **FR-GL-012:** The system shall provide reconciliation reports comparing POS source totals to GL posted totals by period, branch, event and account.
- **FR-GL-013:** GL integration credentials shall be stored securely, scoped and rotated; sensitive payload fields shall be excluded from logs.
- **FR-GL-014:** The product shall define whether inventory uses perpetual valuation (FIFO/weighted average/etc.) or periodic accounting before enabling automated COGS and stock valuation journals.

### 5.11 Notifications, APIs & Webhooks

- **FR-INT-001:** The system shall manage notification accounts, sender IDs and templates with controlled access.
- **FR-INT-002:** External integration configurations shall store endpoint, credential reference, request/response mapping and activation state securely.
- **FR-INT-003:** Webhook subscriptions shall support event selection, endpoint verification, signing, retry/backoff and delivery logs.
- **FR-INT-004:** Events shall include applicable sale completed, payment status changed, refund issued, commission accrued/adjusted, fulfilment changed and GL posting status.
- **FR-INT-005:** WSSD/USSD service requests, session interactions, data buckets, top-ups, subscription renewals and deployments shall remain segregated from POS financial source records while linkable by reference.

### 5.12 Reporting & Audit

- **FR-RPT-001:** Reports shall be filterable by date, merchant, selling entity, branch, channel, cashier, product, payment method and status where relevant.
- **FR-RPT-002:** The system shall provide sales, payment, tax, discount, inventory, credit, refund, commission, settlement and GL posting reports.
- **FR-RPT-003:** Exported reports shall apply the same authorization and data-scope controls as interactive views.
- **FR-RPT-004:** Financial and configuration actions shall record actor, timestamp, scope, action, target and before/after values where appropriate.
- **FR-RPT-005:** Report downloads shall be recorded for audit and operational tracking.

## 6. Commission & Merchant Business Rules

| Rule ID | Rule |
|---|---|
| BR-COM-01 | Merchant-level configuration is the default policy; overrides must be explicitly enabled and precedence documented. |
| BR-COM-02 | Recommended precedence: explicit item/entity rule → category rule → merchant default → no commission. Conflicting rules shall be rejected or resolved by deterministic priority. |
| BR-COM-03 | Commission basis is configurable; recommended default is eligible item net amount after line discount, excluding tax and delivery charges. |
| BR-COM-04 | Commission rate and calculation snapshot are immutable on finalized transaction; policy changes affect new transactions only. |
| BR-COM-05 | Use decimal monetary arithmetic with currency precision and explicit rounding mode; do not use binary floating-point for money. |
| BR-COM-06 | Commission on unpaid orders remains pending/unearned unless merchant explicitly chooses another accrual trigger. |
| BR-COM-07 | Refund/cancel reversal references original commission ledger entry and is capped to previously accrued commission. |
| BR-COM-08 | Direct sale and commission sale must not double-allocate the same economic proceeds. Mixed carts require line-level allocation. |
| BR-COM-09 | Commission payable is a liability/settlement amount, not automatically a payment. Payment/settlement requires a separate confirmed event. |
| BR-COM-10 | Commission configuration requires effective-from date, actor, approval (if configured), and change audit. |

## 7. GL Posting Model (Illustrative)

> These entries are examples only. Actual accounts, tax treatment, inventory costing and revenue recognition must be approved by the finance owner and mapped to the target chart of accounts.

| Business Event | Illustrative Debit | Illustrative Credit | Notes |
|---|---|---|---|
| Cash/card sale | Cash / payment clearing | Sales revenue; tax payable (if applicable) | Recognize payment and sale according to policy. |
| Commission earned by selling entity | Commission expense or selling cost (if merchant bears it) | Commission payable | For merchant accounting where commission is payable. |
| Refund | Sales returns / tax reversal as applicable | Cash / payment clearing or refund payable | Reference original sale and refund. |
| Credit sale | Accounts receivable | Revenue; tax payable | Subject to revenue recognition policy. |
| Credit repayment | Cash / payment clearing | Accounts receivable | Repayment reduces receivable. |
| Inventory receipt (perpetual) | Inventory | GRNI / accounts payable / clearing | Depends on receiving and supplier invoice workflow. |
| COGS on sale (perpetual) | Cost of goods sold | Inventory | Requires valuation method and cost layer/average cost. |
| Commission settlement | Commission payable | Cash / bank / payout clearing | Settlement is separate from commission accrual. |

The accounting integration shall support configurable account mappings, dimensions, journal batching, posting date/period, currency and exchange-rate policy, source references, reversal and reconciliation.

## 8. Data Requirements & Entity Coverage

| Domain | Provided Entities / DbSets | Notes / Gaps to Validate |
|---|---|---|
| Business | `BusinessProfile`, `Merchant`, `Branch`, `PickupPoint` | Confirm merchant-to-business-to-branch hierarchy and entity ownership. |
| Catalogue | `Item`, `Category`, `ItemTag`, `Manufacturer`, `UomCode`, `Currency`, `TaxTable` | Add item type (goods/service), seller ownership, pricing and stock-control fields if absent. |
| Sales | `Order`, `ShopCart`, `Quotation`, `Invoice`, `Payment`, `Coupon`, `GiftCard` | Verify order-line entity and payment allocation/split tender support. |
| Customers | `Customer`, `CustomerRank`, `ProductReview` | Define customer identity and privacy boundaries. |
| Credit | `CreditSale`, `CreditTerm`, `CreditSaleRepaymentSchedule`, `CreditAdjustment` | Verify repayment transaction/allocation model. |
| Inventory | `StockReceipt`, `StockTransfer` | Inventory transaction ledger, adjustment, valuation and balance persistence need confirmation. |
| Returns/Fulfilment | `RefundAndReturn`, `Delivery`, `DeliveryConfirmation`, `DeliveryChannel`, `Shipment` | Ensure line-level return/refund and status history. |
| Merchant/Commission | `Merchant` | Commission config, rule version, ledger and settlement/payout entities are not evident in supplied DbSets; add or verify. |
| Merchant Portal Identity | `Merchant` | Identity/user/role/merchant-user association entities or external identity provider required; add or verify. |
| Accounting/GL | No explicit GL DbSets shown | Add `JournalEntry`, `JournalLine`, `AccountMapping`, `PostingBatch`, `GLIntegrationConfig`, `PostingAttempt`/outbox and reconciliation entities, or use a dedicated accounting service. |
| Integrations | `FlexConnectSetup`, `FlexConnectResponseHistory`, `WebHookRegistry`, `NotificationAccount`, `MessageTemplate`, `SmsSenderAddress` | Secrets must be stored in a vault/secret store, not plain entity fields. |
| WSSD | `WssdServiceRequest`, `WssdSessionInteraction`, `WssdDataBucket`, `WssdServiceMenu`, `WssdService`, `WssdWalletTopupHistory`, `WssdSubscriptionRenewalHistory`, `WssdDeployment` | Link to POS by external reference only where a genuine business relationship exists. |
| Administration | `SystemNumber`, `ReportDownload`, `FutureIntent` | Define sequence concurrency, audit and retention. |

### 8.1 Suggested New or Verified Data Models

- **MerchantUser / MerchantIdentityLink:** user subject, merchant ID, optional selling-entity ID, role, status, invitation and last-login metadata.
- **MerchantSellingEntity:** merchant ID, legal/display identity, status, verification, business type, contact and settlement profile reference.
- **CommissionPolicy / CommissionRuleVersion:** merchant, mode, basis, eligible scope, rate/fixed/tier details, effective dates, priority and approval status.
- **CommissionLedgerEntry:** sale line/source, beneficiary, rule snapshot, amount, currency, state, accrual/reversal/settlement references.
- **CommissionSettlement / SettlementLine:** payout period, approved entries, payment reference, status and reconciliation.
- **JournalEntry / JournalLine / AccountMapping / PostingBatch / PostingAttempt:** durable accounting lifecycle and audit.
- **InventoryTransaction / InventoryCostLayer (if perpetual valuation):** source, quantity, location, cost and valuation method.
- **OrderLine / PaymentAllocation / RefundLine:** verify that existing models provide line-level ownership, split payments and partial refunds.

## 9. API & Integration Requirements

- All APIs shall be versioned and authenticated; sensitive administrative endpoints shall require authorization scopes and, where appropriate, step-up verification.
- API requests that create sales, payments, commissions, settlements or journals shall accept or generate idempotency keys.
- APIs shall return stable business identifiers and machine-readable error codes.
- External integration calls shall have timeouts, bounded retries, circuit-breaking where appropriate and observable failure states.
- Webhook delivery shall be at-least-once; consumers must deduplicate using event ID. Exactly-once delivery over networks shall not be assumed.
- The GL adapter shall define account mapping, journal payload, posting response, external IDs, period validation, reversal and reconciliation contracts.
- Merchant portal APIs shall be designed independently of portal presentation and must not expose privileged internal APIs.

## 10. Non-Functional Requirements

| ID | Requirement |
|---|---|
| NFR-001 Availability | Target availability and maintenance windows shall be defined by deployment tier and SLA before production. |
| NFR-002 Performance | Under agreed production load, checkout catalogue lookup should respond within 300 ms p95 and non-provider transaction API calls within 700 ms p95; payment-provider latency is measured separately. Validate targets through load tests. |
| NFR-003 Scalability | Architecture shall support horizontal scaling of stateless API components and document tenant-aware data partitioning strategy. |
| NFR-004 Security | Use TLS in transit, encryption at rest, secure secret storage, least privilege, secure session handling and OWASP-aligned controls. |
| NFR-005 Privacy | Collect only required personal data; enforce retention, access, export and deletion rules appropriate to applicable law and contracts. |
| NFR-006 Auditability | Financial, commission and configuration changes shall be attributable and tamper-evident to the extent supported by architecture. |
| NFR-007 Reliability | Financial writes shall use transactional boundaries; external side effects shall use durable outbox/retry patterns or equivalent. |
| NFR-008 Data Integrity | Use database constraints, unique business references, currency precision and referential integrity for core financial records. |
| NFR-009 Observability | Provide structured logs, metrics, tracing, correlation IDs, alerting and operational dashboards without leaking secrets or payment data. |
| NFR-010 Recovery | Define and test backup, restore, RPO and RTO for each deployment tier. |
| NFR-011 Compatibility | Responsive interface shall support current major browsers and supported POS peripherals, with a documented compatibility matrix. |
| NFR-012 Maintainability | Use automated tests, migrations, documented API contracts, feature flags and safe deployment/rollback procedures. |
| NFR-013 Accessibility | Core checkout and administrative workflows should meet WCAG 2.1 AA where applicable. |
| NFR-014 Localization | Support configurable currency, timezone, date/number formats, tax rules and language-ready labels. |

## 11. Security & Controls

- Role-based access control shall be combined with row/object-level scope enforcement.
- Merchant and entity users shall not access other merchants’ orders, customers, stock, commissions, payout details or reports.
- Commission and payout destination changes shall be audited and optionally require dual approval.
- Cashier permissions shall separate sale completion, void, refund, discount override and cash drawer actions.
- GL posting credentials and payment secrets shall never be included in ordinary logs, exports or client-side code.
- Administrative and financial operations shall support MFA for privileged users where identity infrastructure allows.
- Rate-limit login, OTP, payment callback and sensitive API endpoints; protect against replay and request forgery.
- Use soft archival only where permitted; financial source records and posted journals shall remain immutable with reversals.

## 12. Workflows

### 12.1 Sale with Commission

1. Cashier selects merchant/branch and adds eligible goods or services to cart.
2. System resolves selling entity and direct-sale/commission attribution per line.
3. System calculates price, discount, tax, tender total and commission estimate using active policy.
4. Payment is authorized/confirmed or credit workflow is approved.
5. Sale is finalized and immutable transaction snapshots are stored.
6. Commission ledger is accrued at configured trigger (payment, fulfilment or delivery).
7. Accounting events are posted or queued for GL; idempotency keys prevent duplicates.
8. Commission is reviewed, settled and reconciled in a separate settlement lifecycle.
9. A later refund/return creates linked reversal/adjustment entries and GL reversal as required.

### 12.2 POS to GL

1. Business event commits to source database.
2. An accounting event/outbox record is created atomically with the source event.
3. Posting worker validates mapping, currency, period and debit/credit balance.
4. Journal is posted to internal GL or sent to external GL adapter with idempotency key.
5. Response and journal reference are persisted; status and source are linked.
6. Failure is retried safely or routed to exception queue.
7. Period reconciliation compares POS totals, posting batches and GL responses.

## 13. Acceptance Criteria (High-Level)

| ID | Acceptance Test / Expected Result |
|---|---|
| AC-01 | A merchant can be created and assigned one or more selling entities; access boundaries prevent another merchant from viewing them. |
| AC-02 | A merchant commission rule can be configured, effective-dated and audited; a qualifying sale stores the exact rule and calculation snapshot. |
| AC-03 | A multi-seller basket calculates line-level direct proceeds/commission without duplicate allocation; totals reconcile to order amounts. |
| AC-04 | A partial refund reverses the appropriate commission and accounting amounts and remains linked to the original sale. |
| AC-05 | A merchant/entity user identity can be provisioned and assigned scoped roles; portal UI may be deferred, but authorization tests pass through APIs. |
| AC-06 | A completed sale produces balanced journal lines or a durable posting queue record; repeated event delivery does not create duplicate journals. |
| AC-07 | A GL outage leaves the sale committed and posting queued/retryable, with visible status and no duplicate financial entry after recovery. |
| AC-08 | A posted journal cannot be edited/deleted; correction creates an authorized reversal and replacement. |
| AC-09 | Inventory movements reconcile to on-hand balance for tested receipts, transfers, sales and returns. |
| AC-10 | Reports export data only within the requesting user’s merchant/entity/branch permissions. |

## 14. Test Strategy

- Unit tests for pricing, tax, commission basis, tiering, rounding, refunds and journal balancing.
- Integration tests for payment providers, GL adapter, webhook retries, outbox and reconciliation.
- Authorization tests covering merchant, selling entity, branch, cashier and finance scopes.
- Concurrency tests for stock reservation, duplicate payment callbacks, commission accrual and number generation.
- End-to-end scenarios for sale, split tender, service sale, credit sale, return, commission settlement and GL posting.
- Load and resilience tests for peak checkout, payment-provider delays and GL outage/recovery.
- Migration tests ensuring historical orders, commissions and posted journals retain snapshots and references.

## 15. Risks, Decisions & Open Questions

| Decision Needed | Recommended Baseline / Question |
|---|---|
| Merchant hierarchy | Confirm whether Merchant is parent tenant and Selling Entity is child business/vendor/agent, or whether “merchant” already represents the legal seller. |
| Commission beneficiaries | Can one order line have one beneficiary only, or support multiple split beneficiaries? |
| Commission formula | Choose gross/net basis and treatment of taxes, discounts, shipping, payment fees, returns and rounding. |
| Accrual trigger | Payment confirmed, order fulfilled, delivery confirmed or configurable per merchant/category? |
| Commission settlement | Manual payout, mobile money/bank integration, payable ledger, approval workflow and payout reconciliation? |
| GL scope | Internal GL module versus external accounting product; one-way posting versus bidirectional synchronization? |
| Accounting basis | Cash/accrual treatment, revenue recognition, inventory costing method and tax mapping. |
| Inventory ownership | Merchant-owned stock, entity-owned stock, consignment, or combinations? |
| Offline POS | Required in phase one? If yes, define local storage, authorization, limits and conflict handling. |
| Portal delivery | Phase, supported actions, invitations, MFA, recovery, approval and identity provider. |
| Ghana compliance | Confirm applicable tax invoicing, privacy, payment, consumer and record-retention obligations with qualified advisors. |
| Entity verification | Define business verification documents, approvals, risk states and who may activate an entity. |

## 16. Traceability to Supplied DbSets

The requirements are grounded in the supplied entities:

`Branch`, `BusinessProfile`, `Category`, `Coupon`, `Customer`, `CustomerRank`, `Delivery`, `DeliveryConfirmation`, `Order`, `DeliveryChannel`, `NotificationAccount`, `RefundAndReturn`, `Item`, `CreditSale`, `CreditSaleRepaymentSchedule`, `CreditTerm`, `CreditAdjustment`, `Payment`, `PickupPoint`, `ReportDownload`, `StockReceipt`, `StockTransfer`, `SystemNumber`, `TaxTable`, `UomCode`, `ItemTag`, `ProductReview`, `Manufacturer`, `Currency`, `Merchant`, `ShopCart`, `SalesAgent`, `MessageTemplate`, `SmsSenderAddress`, `FlexConnectSetup`, `FlexConnectResponseHistory`, `WssdServiceRequest`, `WssdSessionInteraction`, `WssdDataBucket`, `WssdServiceMenu`, `WssdService`, `WssdWalletTopupHistory`, `WssdSubscriptionRenewalHistory`, `WssdDeployment`, `WebHookRegistry`, `Quotation`, `Invoice`, `Shipment`, `FutureIntent` and `GiftCard`.

> A DbSet indicates a persistence model is exposed, not that all described business rules, relationships, constraints, workflows or UI features already exist. Entity-by-entity schema review and relationship mapping are required before treating this SRS as implementation-complete.

## Appendix A — Recommended Release Phasing

| Release | Scope |
|---|---|
| MVP | Merchant/business/branch setup; catalogue; checkout; payment records; receipts; basic stock ledger; customer records; tax/discount; sales reports; role/scope enforcement; GL event interface and posting queue. |
| R1 | Selling entity onboarding; commission rules and ledger; returns/refund commission reversal; commission statements; multi-seller attribution; GL reconciliation and exception queue. |
| R2 | Merchant self-service portal; invitations and scoped user management; catalogue/order/commission/report self-service; settlement workflow enhancements. |
| R3 | Advanced marketplace settlement, automated payouts, offline POS, advanced inventory valuation, service fulfilment extensions and analytics as prioritized. |

## Appendix B — Approval

| Role | Name | Approval / Date |
|---|---|---|
| Product Owner |  |  |
| Engineering Lead |  |  |
| Finance / Accounting Owner |  |  |
| Operations / Merchant Representative |  |  |
| QA Lead |  |  |
