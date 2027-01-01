-- Migration 071: Industry classifications, host annual-report templates and
-- the tenant custom annual-report templates.
--
-- Industry classifications are a host-owned shared catalogue, exactly like
-- core_currencies: the host administrator maintains the eleven classifications
-- and, for each one, the generic Annual Report & Financial Statements template
-- that binds ledger data to a finished report. Tenants read the catalogue, link
-- every business (accounting unit) to one classification, and may copy the
-- host template into their own reusable custom template.
--
-- Template structures are stored as jsonb so a host template and a tenant copy
-- share one validated schema (see domain_services/reports/AnnualReportTemplateSchema.h).

BEGIN;

CREATE TABLE core_industry_classifications (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    code varchar(40) NOT NULL UNIQUE,
    name varchar(120) NOT NULL,
    description varchar(600) NOT NULL DEFAULT '',
    sort_order integer NOT NULL DEFAULT 0,
    is_active boolean NOT NULL DEFAULT true,
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid,
    last_modified_at timestamptz,
    last_modified_by_user_id uuid,
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid,
    CONSTRAINT ck_core_industry_classifications_code CHECK (code ~ '^[a-z][a-z0-9-]{1,39}$'),
    CONSTRAINT ck_core_industry_classifications_name CHECK (btrim(name) <> '')
);

CREATE INDEX ix_core_industry_classifications_live
    ON core_industry_classifications (sort_order, code) WHERE is_deleted = false;

CREATE TABLE host_annual_report_templates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    industry_classification_id uuid NOT NULL REFERENCES core_industry_classifications(id),
    code varchar(80) NOT NULL UNIQUE,
    name varchar(160) NOT NULL,
    description varchar(600) NOT NULL DEFAULT '',
    template_version integer NOT NULL DEFAULT 1 CHECK (template_version > 0),
    structure jsonb NOT NULL,
    is_active boolean NOT NULL DEFAULT true,
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid,
    last_modified_at timestamptz,
    last_modified_by_user_id uuid,
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid,
    CONSTRAINT ck_host_annual_report_templates_name CHECK (btrim(name) <> ''),
    CONSTRAINT ck_host_annual_report_templates_structure CHECK (jsonb_typeof(structure) = 'object')
);

-- One live generic template per classification; the template is edited (and its
-- version incremented) rather than duplicated, so a tenant always binds against
-- the current host generic template for its classification.
CREATE UNIQUE INDEX uq_host_annual_report_templates_classification
    ON host_annual_report_templates (industry_classification_id) WHERE is_deleted = false;

CREATE TABLE tenant_annual_report_templates (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    tenant_id uuid NOT NULL REFERENCES tenants(id),
    industry_classification_id uuid NOT NULL REFERENCES core_industry_classifications(id),
    based_on_template_id uuid REFERENCES host_annual_report_templates(id),
    name varchar(160) NOT NULL,
    description varchar(600) NOT NULL DEFAULT '',
    template_version integer NOT NULL DEFAULT 1 CHECK (template_version > 0),
    structure jsonb NOT NULL,
    is_active boolean NOT NULL DEFAULT true,
    created_at timestamptz NOT NULL DEFAULT now(),
    created_by_user_id uuid,
    last_modified_at timestamptz,
    last_modified_by_user_id uuid,
    is_deleted boolean NOT NULL DEFAULT false,
    deleted_at timestamptz,
    deleted_by_user_id uuid,
    CONSTRAINT ck_tenant_annual_report_templates_name CHECK (btrim(name) <> ''),
    CONSTRAINT ck_tenant_annual_report_templates_structure CHECK (jsonb_typeof(structure) = 'object')
);

CREATE UNIQUE INDEX uq_tenant_annual_report_templates_tenant_name
    ON tenant_annual_report_templates (tenant_id, lower(name)) WHERE is_deleted = false;

CREATE INDEX ix_tenant_annual_report_templates_unit
    ON tenant_annual_report_templates (tenant_id, industry_classification_id)
    WHERE is_deleted = false;

-- Every business belongs to exactly one industry classification. The column is
-- nullable while existing businesses are backfilled, then a trigger keeps
-- direct inserts (seeds, tests, migrations) linked as well.
ALTER TABLE core_accounting_units
    ADD COLUMN industry_classification_id uuid REFERENCES core_industry_classifications(id);

INSERT INTO core_industry_classifications (code, name, description, sort_order) VALUES
    ('general-trading-retail', 'General Trading & Retail',
     'Wholesale and retail trading, distribution, merchandising and consumer goods outlets.', 10),
    ('manufacturing-industrial', 'Manufacturing & Industrial',
     'Manufacturing, processing, fabrication, assembly and industrial production operations.', 20),
    ('agriculture-agribusiness', 'Agriculture & Agribusiness',
     'Crop and livestock farming, agro-processing, forestry, fisheries and agribusiness value chains.', 30),
    ('construction-real-estate', 'Construction & Real Estate',
     'Building and civil works, contractors, quantity surveying, property development and facilities.', 40),
    ('technology', 'Technology',
     'Software, platforms, information technology services, telecommunications and digital products.', 50),
    ('transport-logistics', 'Transport & Logistics',
     'Haulage, freight forwarding, fleet operations, warehousing and last-mile delivery.', 60),
    ('hospitality-tourism', 'Hospitality & Tourism',
     'Hotels, restaurants, catering, travel, tour operations and leisure businesses.', 70),
    ('education-training', 'Education & Training',
     'Schools, colleges, universities, training providers and educational services.', 80),
    ('healthcare-pharmaceuticals', 'Healthcare & Pharmaceuticals',
     'Hospitals, clinics, pharmacies, laboratories, medical supplies and pharmaceutical distribution.', 90),
    ('professional-business-services', 'Professional & Business Services',
     'Audit, tax, legal, consulting, agency, outsourcing and other professional service firms.', 100),
    ('non-profit-public-sector', 'Non-Profit & Public Sector',
     'Non-governmental organisations, donor-funded programmes, trusts, associations and public entities.', 110);

-- The generic template skeleton every classification starts from. The tokens are
-- replaced per classification below; the resulting document is the host-owned
-- generic Annual Report & Financial Statements layout seeded for each industry.
CREATE TEMP TABLE _annual_report_template_base AS
SELECT $tpl${
  "schemaVersion": 1,
  "classification": "__CODE__",
  "title": "Annual Report & Financial Statements",
  "subtitle": "For the financial year ended {{period.endLong}}",
  "accentColor": "__ACCENT__",
  "cover": {
    "kicker": "Annual Report {{period.year}}",
    "tagline": "__NAME__",
    "summary": "__SUMMARY__",
    "facts": [
      { "label": "Financial year", "value": "{{period.label}}" },
      { "label": "Reporting currency", "value": "{{unit.currencyCode}}" },
      { "label": "Basis of preparation", "value": "IFRS for SMEs" },
      { "label": "Industry classification", "value": "__NAME__" }
    ]
  },
  "performanceHighlights": [],
  "sections": [
    {
      "key": "directors-report",
      "type": "narrative",
      "title": "Directors' Report",
      "body": [
        "The directors present their annual report and the financial statements of {{company.name}} for the financial year from {{period.startLong}} to {{period.endLong}}. The company operates in the __NAME__ industry classification. __SECTOR__",
        "The financial statements have been prepared in accordance with the International Financial Reporting Standard for Small and Medium-sized Entities (IFRS for SMEs) and the Companies Act. They comprise the statement of financial position, the statement of profit or loss and other comprehensive income, the statement of cash flows and the notes to the financial statements.",
        "The company recorded revenue of {{metrics.revenue}} and a profit for the year of {{metrics.profitForYear}}. Total assets at the year end were {{metrics.totalAssets}} and total equity was {{metrics.totalEquity}}. __REVIEW__"
      ]
    },
    {
      "key": "operating-review",
      "type": "narrative",
      "title": "Operating and Financial Review",
      "body": [
        "Revenue for the year was {{metrics.revenue}}, compared with {{metrics.revenue.prior}} in the prior year. Gross profit was {{metrics.grossProfit}} against {{metrics.grossProfit.prior}}, and operating profit was {{metrics.operatingProfit}} against {{metrics.operatingProfit.prior}}.",
        "The principal drivers of performance during the year were: __DRIVERS__ Operating expenses of {{metrics.operatingExpenses}} (prior year {{metrics.operatingExpenses.prior}}) were held in line with the plan for the year.",
        "At the year end, total assets were {{metrics.totalAssets}}, cash and cash equivalents were {{metrics.cash}} and net current assets were {{metrics.netCurrentAssets}}. The directors consider the company's liquidity and capital position adequate for the year ahead."
      ]
    },
    {
      "key": "statement-of-financial-position",
      "type": "statement",
      "title": "Statement of Financial Position",
      "subtitle": "As at {{period.endLong}}",
      "lines": [
        { "label": "Non-current assets", "source": "heading", "style": "heading" },
        { "label": "Property, plant and equipment", "source": "category", "keys": ["noncurrent_asset"], "indent": 1 },
        { "label": "Total non-current assets", "source": "metric", "keys": ["noncurrentAssets"], "style": "subtotal" },
        { "label": "Current assets", "source": "heading", "style": "heading" },
        { "label": "Cash and cash equivalents", "source": "category", "keys": ["cash"], "indent": 1 },
        { "label": "Trade and other receivables and inventories", "source": "category", "keys": ["current_asset"], "indent": 1 },
        { "label": "Total current assets", "source": "metric", "keys": ["currentAssets"], "style": "subtotal" },
        { "label": "Total assets", "source": "metric", "keys": ["totalAssets"], "style": "total" },
        { "label": "Equity", "source": "heading", "style": "heading" },
        { "label": "Share capital and reserves", "source": "category", "keys": ["equity"], "indent": 1 },
        { "label": "Retained earnings", "source": "metric", "keys": ["retainedEarnings"], "indent": 1 },
        { "label": "Total equity", "source": "metric", "keys": ["totalEquity"], "style": "subtotal" },
        { "label": "Non-current liabilities", "source": "category", "keys": ["noncurrent_liability"], "style": "normal" },
        { "label": "Current liabilities", "source": "heading", "style": "heading" },
        { "label": "Trade and other payables", "source": "category", "keys": ["current_liability"], "indent": 1 },
        { "label": "Total current liabilities", "source": "metric", "keys": ["currentLiabilities"], "style": "subtotal" },
        { "label": "Total liabilities", "source": "metric", "keys": ["totalLiabilities"], "style": "subtotal" },
        { "label": "Total equity and liabilities", "source": "metric", "keys": ["totalEquityAndLiabilities"], "style": "total" }
      ]
    },
    {
      "key": "statement-of-profit-or-loss",
      "type": "statement",
      "title": "Statement of Profit or Loss and Other Comprehensive Income",
      "subtitle": "For the year ended {{period.endLong}}",
      "lines": [
        { "label": "Revenue", "source": "category", "keys": ["revenue"], "style": "normal" },
        { "label": "Other income", "source": "category", "keys": ["other_income"], "indent": 1 },
        { "label": "Cost of sales", "source": "category", "keys": ["cost_of_sales"], "indent": 1 },
        { "label": "Gross profit", "source": "metric", "keys": ["grossProfit"], "style": "subtotal" },
        { "label": "Operating expenses", "source": "category", "keys": ["operating_expense"], "indent": 1 },
        { "label": "Depreciation and amortisation", "source": "category", "keys": ["depreciation"], "indent": 1 },
        { "label": "Operating profit", "source": "metric", "keys": ["operatingProfit"], "style": "subtotal" },
        { "label": "Finance costs", "source": "category", "keys": ["finance_cost"], "indent": 1 },
        { "label": "Profit before income tax", "source": "metric", "keys": ["profitBeforeTax"], "style": "subtotal" },
        { "label": "Income tax expense", "source": "category", "keys": ["income_tax"], "indent": 1 },
        { "label": "Profit for the year", "source": "metric", "keys": ["profitForYear"], "style": "total" },
        { "label": "Other comprehensive income", "source": "metric", "keys": ["otherComprehensiveIncome"], "style": "normal" },
        { "label": "Total comprehensive income for the year", "source": "metric", "keys": ["totalComprehensiveIncome"], "style": "total" }
      ]
    },
    {
      "key": "statement-of-cash-flows",
      "type": "cash-flow",
      "title": "Statement of Cash Flows",
      "subtitle": "For the year ended {{period.endLong}}",
      "labels": {
        "operating": "Net cash from operating activities",
        "investing": "Net cash used in investing activities",
        "financing": "Net cash from financing activities",
        "netChange": "Net increase in cash and cash equivalents",
        "opening": "Cash and cash equivalents at the beginning of the year",
        "closing": "Cash and cash equivalents at the end of the year"
      },
      "detail": true
    },
    {
      "key": "notes",
      "type": "notes",
      "title": "Notes to the Financial Statements",
      "notes": [
        {
          "number": "1",
          "title": "Reporting entity",
          "body": [
            "{{company.name}} is a company operating in the __NAME__ industry classification. Its registered office is {{company.address}}, {{company.city}}, {{company.country}} and its tax identification number is {{company.tin}}.",
            "The financial statements cover the financial year from {{period.startLong}} to {{period.endLong}} and are presented in {{unit.currencyCode}}."
          ]
        },
        {
          "number": "2",
          "title": "Basis of preparation",
          "body": [
            "The financial statements have been prepared on the historical cost basis and in accordance with IFRS for SMEs. They are presented in the reporting currency of the business, {{unit.currencyCode}}.",
            "Amounts are drawn from the posted general ledger and grouped by the account classifications of the business chart of accounts. The statement of cash flows is derived from the cash and bank accounts of the business by counterpart activity."
          ]
        },
        {
          "number": "3",
          "title": "Summary of significant accounting policies",
          "body": [
            "Revenue is recognised when control of the goods or services passes to the customer, measured at the fair value of the consideration received or receivable, net of discounts and indirect taxes.",
            "Property, plant and equipment is carried at cost less accumulated depreciation and impairment losses. Depreciation is charged on a straight-line basis over the estimated useful lives of the assets.",
            "__POLICY__"
          ]
        },
        {
          "number": "4",
          "title": "Property, plant and equipment",
          "body": [
            "The carrying amount of non-current assets at the year end was {{metrics.noncurrentAssets}}. Depreciation and amortisation charged during the year was {{metrics.depreciation}}, against {{metrics.depreciation.prior}} in the prior year.",
            "Additions and disposals of property, plant and equipment are presented in investing activities in the statement of cash flows."
          ]
        },
        {
          "number": "5",
          "title": "Cash and cash equivalents",
          "body": [
            "Cash and cash equivalents comprise cash on hand and balances held with banks and are carried at {{metrics.cash}} at the year end (prior year {{metrics.cash.prior}}).",
            "Movements in these accounts are analysed in the statement of cash flows by operating, investing and financing activities."
          ]
        },
        {
          "number": "6",
          "title": "Going concern",
          "body": [
            "The directors have reviewed the company's budgets, cash-flow forecasts and available facilities and are satisfied that it has adequate resources to continue in operational existence for the foreseeable future. The financial statements are therefore prepared on a going concern basis."
          ]
        },
        {
          "number": "7",
          "title": "Events after the reporting period",
          "body": [
            "There were no material events after the reporting period that require adjustment to, or disclosure in, these financial statements."
          ]
        }
      ]
    },
    {
      "key": "approval",
      "type": "signature",
      "title": "Approval of the Financial Statements",
      "body": [
        "The financial statements were approved by the board of directors and are signed on its behalf by:"
      ],
      "lines": [
        { "label": "Director", "value": "_____________________________" },
        { "label": "Date", "value": "_____________________________" }
      ]
    }
  ]
}$tpl$::text AS template;

INSERT INTO host_annual_report_templates
    (industry_classification_id, code, name, description, template_version, structure, is_active)
SELECT c.id,
       c.code || '-annual-report',
       c.name || ' Annual Report & Financial Statements',
       'Host generic Annual Report & Financial Statements template for the ' || c.name || ' industry classification.',
       1,
       replace(replace(replace(replace(replace(replace(replace(
           b.template,
           '__CODE__', seed.code),
           '__NAME__', seed.name),
           '__ACCENT__', seed.accent),
           '__SUMMARY__', seed.summary),
           '__SECTOR__', seed.sector),
           '__REVIEW__', seed.review),
           '__DRIVERS__', seed.drivers)
       ,
       true
FROM _annual_report_template_base b
CROSS JOIN (VALUES
    ('general-trading-retail', '#176B53',
     'Annual report, statements and notes for a wholesale or retail trading business, built on the trading margin of the ledger.',
     'The company buys and sells merchandise and reports its trading margin after the cost of the goods sold.',
     'Revenue growth was supported by assortment, pricing and distribution decisions, while inventory and receivables absorbed part of the trading balance.',
     'footfall and customer demand; supplier prices and landed cost of goods; inventory turnover and stock losses; and the mix of cash and credit sales.',
     'Inventories are measured at the lower of cost, determined on a first-in first-out basis, and net realisable value. Revenue from the sale of goods is recognised when the goods are delivered and accepted by the customer.'),
    ('manufacturing-industrial', '#1F4E79',
     'Annual report, statements and notes for a manufacturer, built on production cost, gross margin and plant utilisation from the ledger.',
     'The company converts raw materials and bought-in components into finished goods and reports production cost separately from distribution and administration.',
     'Production volumes, plant utilisation and input costs shaped the result, with maintenance shutdowns and input price movements absorbed in the year.',
     'order book and plant utilisation; raw material and energy prices; production efficiency and scrap; and maintenance and tooling spend.',
     'Raw materials and consumables are measured at the lower of cost and net realisable value. Production overheads are absorbed into the cost of finished goods on a normal-capacity basis, and unabsorbed overheads are expensed in the year incurred.'),
    ('agriculture-agribusiness', '#2E6B2E',
     'Annual report, statements and notes for a farm or agribusiness, covering biological assets, harvest costs and seasonality from the ledger.',
     'The company produces, processes or markets agricultural produce and reports the effect of the season, weather and harvest timing on its result.',
     'Volume, yield and commodity prices drove the result, while seasonal working capital and input costs affected the cash position through the year.',
     'harvest volumes and yields; farm-gate and export prices; fertiliser, seed and feed costs; and rainfall and season timing.',
     'Biological assets are measured at fair value less costs to sell at initial recognition and at each reporting date, with changes recognised in profit or loss. Produce harvested from biological assets is measured at fair value less costs to sell at the point of harvest, which becomes its cost for subsequent measurement.'),
    ('construction-real-estate', '#8A5A20',
     'Annual report, statements and notes for a contractor or property business, covering contract revenue, work in progress and retentions from the ledger.',
     'The company delivers building and civil works or develops property and reports contract revenue against contract costs over the life of each project.',
     'The result reflects project progress measured against contract programmes, variations certified in the year and the timing of retention releases.',
     'contract awards and project programmes; certified valuations and variations; subcontractor and material costs; and retention and defect-liability exposure.',
     'Contract revenue and contract costs are recognised by reference to the stage of completion of each contract at the reporting date, measured by the proportion of contract costs incurred for work performed to date against estimated total contract costs. Where a contract is expected to make a loss, the expected loss is recognised immediately.'),
    ('technology', '#3B3B98',
     'Annual report, statements and notes for a technology business, covering recurring revenue, development cost and deferred income from the ledger.',
     'The company sells software, platforms or technology services and reports recurring subscription revenue alongside implementation and support income.',
     'Recurring and project revenue, customer contract renewals and investment in product development shaped the result for the year.',
     'annual recurring revenue and renewal rates; new customer acquisition; platform and hosting costs; and engineering capacity and capitalised development.',
     'Revenue from subscriptions is recognised over the period the service is made available to the customer. Upfront implementation fees are deferred and recognised over the expected customer relationship, and amounts invoiced in advance are presented as deferred income.'),
    ('transport-logistics', '#1B5E6B',
     'Annual report, statements and notes for a transport or logistics operator, covering fleet costs, trip revenue and utilisation from the ledger.',
     'The company moves goods or passengers and reports trip or contract revenue against fuel, driver, maintenance and fleet costs.',
     'Fleet utilisation, fuel prices and route mix drove the result, with workshop and tyre costs recognised as the fleet aged during the year.',
     'volumes and route utilisation; fuel prices and driver costs; fleet maintenance, tyres and spares; and vehicle replacement and financing costs.',
     'Revenue from haulage and logistics services is recognised as the service is performed. Fleet assets are depreciated over their estimated useful lives to their residual values, and routine maintenance is expensed as incurred.'),
    ('hospitality-tourism', '#8A4B2F',
     'Annual report, statements and notes for a hotel, restaurant or tourism business, covering occupancy, food and beverage margins and seasonality.',
     'The company provides accommodation, catering or travel experiences and reports room and outlet revenue against operating costs by department.',
     'Occupancy and average room rate, food and beverage margins and the season pattern of demand shaped the result for the year.',
     'occupancy and room rate; food, beverage and consumable costs; staff costs and service quality; and season length and booking channels.',
     'Revenue from rooms is recognised over the nights occupied, and revenue from food and beverage and other services is recognised when the service is delivered. Loyalty and prepaid booking liabilities are recognised when payment is received and released when the service is consumed.'),
    ('education-training', '#4A3B8A',
     'Annual report, statements and notes for a school, college or training provider, covering tuition income, deferred fees and term patterns.',
     'The company delivers education or training and reports tuition and related income across academic terms, with fees received in advance deferred.',
     'Enrolment, fee levels and term timing drove the result, with staff costs and facilities forming the bulk of operating expenditure.',
     'enrolment and retention; tuition and examination fee levels; teaching and support staff costs; and facilities and learning materials.',
     'Tuition and training fees are recognised over the period of instruction to which they relate. Fees received for future terms are deferred and released as the teaching is delivered, and scholarships and discounts are recognised as a reduction of revenue.'),
    ('healthcare-pharmaceuticals', '#1F6F6B',
     'Annual report, statements and notes for a healthcare provider or pharmaceutical business, covering service revenue, medical supplies and stock.',
     'The company provides health services or supplies pharmaceuticals and medical consumables and reports service income against clinical and stock costs.',
     'Patient or prescription volumes, service mix and the cost of medical supplies shaped the result, with stock control central to the margin.',
     'patient or prescription volumes; service and product mix; pharmaceutical and consumable costs; and licensing, staffing and regulatory compliance.',
     'Revenue from healthcare services is recognised when the service is delivered. Pharmaceutical and medical inventories are measured at the lower of cost and net realisable value, with slow-moving and expired stock written down when identified.'),
    ('professional-business-services', '#2C3E50',
     'Annual report, statements and notes for a professional services firm, covering engagement revenue, work in progress and staff utilisation.',
     'The company delivers professional services and reports engagement revenue against staff cost and recoverable expenses, with work in progress at the year end.',
     'Utilisation, charge-out rates and the mix of engagements drove the result, with unbilled time at the year end carried as work in progress.',
     'engagement wins and utilisation; charge-out rates and recoverability; staff costs and recruitment; and unbilled work in progress and debtor days.',
     'Revenue from engagements is recognised as the related services are performed, measured by time and expenses incurred to the reporting date. Unbilled time on incomplete engagements is carried as work in progress and billed in accordance with the engagement terms.'),
    ('non-profit-public-sector', '#5B3A6E',
     'Annual report, statements and notes for a non-profit or public-sector entity, covering grants, restricted funds and programme spend.',
     'The entity pursues a not-for-profit mission and reports grant and donation income against programme and support expenditure, with restricted funds tracked separately.',
     'Grant income, programme delivery and donor conditions shaped the year, and unspent restricted balances were carried forward for their intended purpose.',
     'grant and donation income; programme delivery and beneficiary reach; restricted and unrestricted balances; and administrative cost ratios.')
) AS seed(code, accent, summary, sector, review, drivers)
JOIN core_industry_classifications c ON c.code = seed.code;

-- The lateral join above keeps the argument list readable; the industry-specific
-- accounting policy is written into note 3 of each template.
UPDATE host_annual_report_templates t
SET structure = jsonb_set(
        t.structure,
        '{sections,5,notes,2,body,2}',
        to_jsonb(p.policy),
        false)
FROM (VALUES
    ('general-trading-retail',
     'Inventories are measured at the lower of cost, determined on a first-in first-out basis, and net realisable value. Revenue from the sale of goods is recognised when the goods are delivered and accepted by the customer.'),
    ('manufacturing-industrial',
     'Raw materials and consumables are measured at the lower of cost and net realisable value. Production overheads are absorbed into the cost of finished goods on a normal-capacity basis, and unabsorbed overheads are expensed in the year incurred.'),
    ('agriculture-agribusiness',
     'Biological assets are measured at fair value less costs to sell at initial recognition and at each reporting date, with changes recognised in profit or loss. Produce harvested from biological assets is measured at fair value less costs to sell at the point of harvest, which becomes its cost for subsequent measurement.'),
    ('construction-real-estate',
     'Contract revenue and contract costs are recognised by reference to the stage of completion of each contract at the reporting date, measured by the proportion of contract costs incurred for work performed to date against estimated total contract costs. Where a contract is expected to make a loss, the expected loss is recognised immediately.'),
    ('technology',
     'Revenue from subscriptions is recognised over the period the service is made available to the customer. Upfront implementation fees are deferred and recognised over the expected customer relationship, and amounts invoiced in advance are presented as deferred income.'),
    ('transport-logistics',
     'Revenue from haulage and logistics services is recognised as the service is performed. Fleet assets are depreciated over their estimated useful lives to their residual values, and routine maintenance is expensed as incurred.'),
    ('hospitality-tourism',
     'Revenue from rooms is recognised over the nights occupied, and revenue from food and beverage and other services is recognised when the service is delivered. Loyalty and prepaid booking liabilities are recognised when payment is received and released when the service is consumed.'),
    ('education-training',
     'Tuition and training fees are recognised over the period of instruction to which they relate. Fees received for future terms are deferred and released as the teaching is delivered, and scholarships and discounts are recognised as a reduction of revenue.'),
    ('healthcare-pharmaceuticals',
     'Revenue from healthcare services is recognised when the service is delivered. Pharmaceutical and medical inventories are measured at the lower of cost and net realisable value, with slow-moving and expired stock written down when identified.'),
    ('professional-business-services',
     'Revenue from engagements is recognised as the related services are performed, measured by time and expenses incurred to the reporting date. Unbilled time on incomplete engagements is carried as work in progress and billed in accordance with the engagement terms.'),
    ('non-profit-public-sector',
     'Grant and donation income is recognised when entitlement is established and receipt is probable. Income subject to donor conditions is deferred until the conditions are met, and restricted funds are presented separately from unrestricted reserves in the notes.')
) AS p(code, policy)
JOIN core_industry_classifications c ON c.code = p.code
WHERE t.industry_classification_id = c.id AND t.is_deleted = false;

DROP TABLE _annual_report_template_base;

-- Performance highlight cards per classification: the headline metrics the
-- board reads first, in template order.
UPDATE host_annual_report_templates t
SET structure = jsonb_set(t.structure, '{performanceHighlights}', v.highlights, false)
FROM (VALUES
    ('general-trading-retail', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Cash and cash equivalents","metric":"cash"}]'::jsonb),
    ('manufacturing-industrial', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating expenses","metric":"operatingExpenses"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Net current assets","metric":"netCurrentAssets"}]'::jsonb),
    ('agriculture-agribusiness', '[{"label":"Revenue","metric":"revenue"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Total equity","metric":"totalEquity"},{"label":"Cash and cash equivalents","metric":"cash"}]'::jsonb),
    ('construction-real-estate', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Net current assets","metric":"netCurrentAssets"}]'::jsonb),
    ('technology', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating expenses","metric":"operatingExpenses"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Cash and cash equivalents","metric":"cash"},{"label":"Total equity","metric":"totalEquity"}]'::jsonb),
    ('transport-logistics', '[{"label":"Revenue","metric":"revenue"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Depreciation and amortisation","metric":"depreciation"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Cash and cash equivalents","metric":"cash"}]'::jsonb),
    ('hospitality-tourism', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Total equity","metric":"totalEquity"}]'::jsonb),
    ('education-training', '[{"label":"Revenue","metric":"revenue"},{"label":"Operating expenses","metric":"operatingExpenses"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Cash and cash equivalents","metric":"cash"},{"label":"Total equity","metric":"totalEquity"}]'::jsonb),
    ('healthcare-pharmaceuticals', '[{"label":"Revenue","metric":"revenue"},{"label":"Gross profit","metric":"grossProfit"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Total assets","metric":"totalAssets"},{"label":"Net current assets","metric":"netCurrentAssets"}]'::jsonb),
    ('professional-business-services', '[{"label":"Revenue","metric":"revenue"},{"label":"Operating profit","metric":"operatingProfit"},{"label":"Profit for the year","metric":"profitForYear"},{"label":"Cash and cash equivalents","metric":"cash"},{"label":"Total equity","metric":"totalEquity"},{"label":"Current ratio","metric":"currentRatio","format":"ratio"}]'::jsonb),
    ('non-profit-public-sector', '[{"label":"Total income","metric":"revenue"},{"label":"Operating expenses","metric":"operatingExpenses"},{"label":"Total assets","metric":"totalAssets"},{"label":"Total equity","metric":"totalEquity"},{"label":"Cash and cash equivalents","metric":"cash"},{"label":"Net current assets","metric":"netCurrentAssets"}]'::jsonb)
) AS v(code, highlights)
JOIN core_industry_classifications c ON c.code = v.code
WHERE t.industry_classification_id = c.id AND t.is_deleted = false;

-- Link every existing business to the general trading classification before the
-- column becomes mandatory, and keep direct inserts linked through a trigger.
UPDATE core_accounting_units
SET industry_classification_id = (
        SELECT id FROM core_industry_classifications
        WHERE code = 'general-trading-retail' AND is_deleted = false)
WHERE industry_classification_id IS NULL;

CREATE OR REPLACE FUNCTION core_accounting_units_default_industry_classification()
RETURNS trigger AS $$
BEGIN
    IF NEW.industry_classification_id IS NULL THEN
        SELECT id INTO NEW.industry_classification_id
        FROM core_industry_classifications
        WHERE code = 'general-trading-retail' AND is_deleted = false
        LIMIT 1;
    END IF;
    RETURN NEW;
END;
$$ LANGUAGE plpgsql;

CREATE TRIGGER trg_core_accounting_units_default_industry_classification
BEFORE INSERT ON core_accounting_units
FOR EACH ROW EXECUTE FUNCTION core_accounting_units_default_industry_classification();

ALTER TABLE core_accounting_units
    ALTER COLUMN industry_classification_id SET NOT NULL;

CREATE INDEX ix_core_accounting_units_industry_classification
    ON core_accounting_units (industry_classification_id) WHERE is_deleted = false;

INSERT INTO core_tenant_reset_registry(table_name, module, reset_group) VALUES
    ('tenant_annual_report_templates', 'Annual reports', 'Configuration');

COMMIT;
