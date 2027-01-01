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
  "subtitle": "For the year ended {{period.endLong}}",
  "accentColor": "__ACCENT__",
  "cover": {
    "kicker": "Annual Report {{period.year}}",
    "tagline": "__NAME__",
    "summary": "__SUMMARY__",
    "facts": [
      {
        "label": "Financial year",
        "value": "{{period.label}}"
      },
      {
        "label": "Reporting currency",
        "value": "{{unit.currencyCode}}"
      },
      {
        "label": "Reporting basis",
        "value": "IFRS for SMEs Accounting Standard"
      },
      {
        "label": "Industry classification",
        "value": "{{classification.name}}"
      }
    ]
  },
  "performanceHighlights": [],
  "sections": [
    {
      "key": "contents",
      "type": "table",
      "title": "Contents and company information",
      "subtitle": "Annual report for the year ended {{period.endLong}}",
      "columns": [
        {
          "label": "Section"
        },
        {
          "label": "Contents"
        }
      ],
      "rows": [
        {
          "cells": [
            {
              "text": "Chairperson's statement"
            },
            {
              "text": "Review of the year and priorities for the coming year"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Directors' report"
            },
            {
              "text": "Principal activity, dividends, interests register and responsibilities"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Independent auditor's report"
            },
            {
              "text": "Insert the report issued by the appointed auditor, if any"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Statement of profit or loss and other comprehensive income"
            },
            {
              "text": "Revenue, expenses, finance costs and income tax for the year"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Statement of financial position"
            },
            {
              "text": "Assets, equity and liabilities at the reporting date"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Statement of changes in equity"
            },
            {
              "text": "Movements in stated capital, retained earnings and total equity"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Statement of cash flows"
            },
            {
              "text": "Operating, investing and financing cash flows for the year"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Notes to the financial statements"
            },
            {
              "text": "Reporting entity, accounting policies and supporting disclosures"
            }
          ]
        }
      ],
      "footer": "All amounts are presented in {{unit.currencyCode}} to the precision of the business currency unless stated otherwise."
    },
    {
      "key": "company-information",
      "type": "table",
      "title": "Company information",
      "columns": [
        {
          "label": "Company details"
        },
        {
          "label": "Information"
        }
      ],
      "rows": [
        {
          "cells": [
            {
              "text": "Legal name"
            },
            {
              "text": "{{company.name}}"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Registered office"
            },
            {
              "text": "{{company.address}}, {{company.city}}, {{company.country}}"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Tax identification number"
            },
            {
              "text": "{{company.tin}}"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Telephone"
            },
            {
              "text": "{{company.phone}}"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Email"
            },
            {
              "text": "{{company.email}}"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Reporting entity"
            },
            {
              "text": "{{unit.name}} ({{unit.code}})"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Directors"
            },
            {
              "text": "Insert the directors in office during the year"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Company secretary"
            },
            {
              "text": "Insert the company secretary"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Independent auditor"
            },
            {
              "text": "Insert the appointed auditor's details, if adapting"
            }
          ]
        }
      ],
      "footer": "Edit this table so every statutory detail matches the company register."
    },
    {
      "key": "chairpersons-statement",
      "type": "narrative",
      "title": "Chairperson's statement",
      "subtitle": "To our shareholders",
      "body": [
        "Revenue for the year was {{metrics.revenue}} against {{metrics.revenue.prior}} in the prior year. Gross profit was {{metrics.grossProfit}} against {{metrics.grossProfit.prior}}, and profit for the year was {{metrics.profitForYear}} ({{period.priorYear}}: {{metrics.profitForYear.prior}}). __REVIEW__",
        "Investing and financing. Investment in non-current assets and the resulting depreciation charge of {{metrics.depreciation}} are reported in the statement of cash flows, together with finance costs of {{metrics.financeCosts}}. Cash and cash equivalents closed the year at {{metrics.cash}} ({{period.priorYear}}: {{metrics.cash.prior}}).",
        "Priorities for the coming year. The board's attention remains on __DRIVERS__. The directors review receivable ageing, inventory turnover and the cash position each quarter alongside the commitments reported in the notes.",
        "On behalf of the board, [insert chairperson's name], Chairperson."
      ]
    },
    {
      "key": "directors-report",
      "type": "narrative",
      "title": "Directors' report",
      "body": [
        "Principal activity and state of affairs. __SECTOR__ The principal activity was unchanged during the year. Profit after tax was {{metrics.profitForYear}} ({{period.priorYear}}: {{metrics.profitForYear.prior}}) and year-end equity was {{metrics.totalEquity}}.",
        "Dividends. Dividends are recorded in the statement of changes in equity and disclosed in the notes. The directors recommend no further dividend in respect of the year unless the notes state otherwise.",
        "Interests register. Directors disclose any interest in contracts considered by the board, and the disclosure is recorded in the interests register. A director with a declared interest takes no part in the decision.",
        "Corporate social responsibility, audit fees and director development. Spending on community, environmental and staff initiatives is included in administrative expenses, as are the audit fee and director development costs. Amounts are disclosed in the notes where they are material.",
        "Directors' responsibilities and going concern. The directors are responsible for the financial statements, accounting records and internal controls needed to prepare reliable financial information. Having reviewed forecasts, budgets and scheduled debt repayments for at least twelve months from the reporting date, the directors consider the going concern basis appropriate.",
        "Approved by the board of directors on [insert approval date] and signed on its behalf by the chairperson and a director."
      ]
    },
    {
      "key": "independent-auditors-report",
      "type": "narrative",
      "title": "Independent auditor's report",
      "body": [
        "Insert the signed report issued for these financial statements. Where an audit report is required, replace this page with the complete report as issued by the appointed independent auditor, including the signature and date.",
        "If the business is not audited, replace the title with 'Report of the directors on the financial statements' or remove this section from the template."
      ]
    },
    {
      "key": "statement-of-profit-or-loss",
      "type": "statement",
      "title": "Statement of profit or loss and other comprehensive income",
      "subtitle": "For the year ended {{period.endLong}}",
      "lines": [
        {
          "label": "Revenue",
          "source": "metric",
          "keys": [
            "revenue"
          ],
          "noteRef": "3"
        },
        {
          "label": "Cost of sales",
          "source": "category",
          "keys": [
            "cost_of_sales"
          ],
          "indent": 1,
          "noteRef": "4"
        },
        {
          "label": "Gross profit",
          "source": "metric",
          "keys": [
            "grossProfit"
          ],
          "style": "subtotal"
        },
        {
          "label": "Other income",
          "source": "category",
          "keys": [
            "other_income"
          ],
          "indent": 1,
          "noteRef": "4"
        },
        {
          "label": "Operating expenses",
          "source": "category",
          "keys": [
            "operating_expense"
          ],
          "indent": 1,
          "noteRef": "4"
        },
        {
          "label": "Depreciation and amortisation",
          "source": "category",
          "keys": [
            "depreciation"
          ],
          "indent": 1,
          "noteRef": "4"
        },
        {
          "label": "Operating profit",
          "source": "metric",
          "keys": [
            "operatingProfit"
          ],
          "style": "subtotal"
        },
        {
          "label": "Finance costs",
          "source": "category",
          "keys": [
            "finance_cost"
          ],
          "indent": 1,
          "noteRef": "4"
        },
        {
          "label": "Profit before income tax",
          "source": "metric",
          "keys": [
            "profitBeforeTax"
          ],
          "style": "subtotal"
        },
        {
          "label": "Income tax expense",
          "source": "category",
          "keys": [
            "income_tax"
          ],
          "indent": 1,
          "noteRef": "5"
        },
        {
          "label": "Profit for the year",
          "source": "metric",
          "keys": [
            "profitForYear"
          ],
          "style": "total"
        },
        {
          "label": "Other comprehensive income",
          "source": "metric",
          "keys": [
            "otherComprehensiveIncome"
          ],
          "indent": 1
        },
        {
          "label": "Total comprehensive income for the year",
          "source": "metric",
          "keys": [
            "totalComprehensiveIncome"
          ],
          "style": "total"
        }
      ]
    },
    {
      "key": "statement-of-financial-position",
      "type": "statement",
      "title": "Statement of financial position",
      "subtitle": "As at {{period.endLong}}",
      "lines": [
        {
          "label": "Assets",
          "source": "heading",
          "style": "heading"
        },
        {
          "label": "Non-current assets",
          "source": "heading",
          "style": "heading",
          "indent": 1
        },
        {
          "label": "Property, plant and equipment and other non-current assets",
          "source": "category",
          "keys": [
            "noncurrent_asset"
          ],
          "indent": 2,
          "noteRef": "6"
        },
        {
          "label": "Total non-current assets",
          "source": "metric",
          "keys": [
            "noncurrentAssets"
          ],
          "style": "subtotal",
          "indent": 1
        },
        {
          "label": "Current assets",
          "source": "heading",
          "style": "heading",
          "indent": 1
        },
        {
          "label": "Inventories, trade receivables and prepayments",
          "source": "category",
          "keys": [
            "current_asset"
          ],
          "indent": 2,
          "noteRef": "7"
        },
        {
          "label": "Cash and cash equivalents",
          "source": "category",
          "keys": [
            "cash"
          ],
          "indent": 2,
          "noteRef": "8"
        },
        {
          "label": "Total current assets",
          "source": "metric",
          "keys": [
            "currentAssets"
          ],
          "style": "subtotal",
          "indent": 1
        },
        {
          "label": "Total assets",
          "source": "metric",
          "keys": [
            "totalAssets"
          ],
          "style": "total"
        },
        {
          "label": "Equity",
          "source": "heading",
          "style": "heading"
        },
        {
          "label": "Stated capital",
          "source": "metric",
          "keys": [
            "equity"
          ],
          "indent": 1,
          "noteRef": "9"
        },
        {
          "label": "Retained earnings",
          "source": "metric",
          "keys": [
            "retainedEarnings"
          ],
          "indent": 1
        },
        {
          "label": "Total equity",
          "source": "metric",
          "keys": [
            "totalEquity"
          ],
          "style": "total"
        },
        {
          "label": "Liabilities",
          "source": "heading",
          "style": "heading"
        },
        {
          "label": "Non-current liabilities",
          "source": "category",
          "keys": [
            "noncurrent_liability"
          ],
          "indent": 1,
          "noteRef": "10"
        },
        {
          "label": "Total non-current liabilities",
          "source": "metric",
          "keys": [
            "noncurrentLiabilities"
          ],
          "style": "subtotal"
        },
        {
          "label": "Current liabilities",
          "source": "category",
          "keys": [
            "current_liability"
          ],
          "indent": 1,
          "noteRef": "11"
        },
        {
          "label": "Total current liabilities",
          "source": "metric",
          "keys": [
            "currentLiabilities"
          ],
          "style": "subtotal"
        },
        {
          "label": "Total liabilities",
          "source": "metric",
          "keys": [
            "totalLiabilities"
          ],
          "style": "total"
        },
        {
          "label": "Total equity and liabilities",
          "source": "metric",
          "keys": [
            "totalEquityAndLiabilities"
          ],
          "style": "total"
        }
      ]
    },
    {
      "key": "statement-of-changes-in-equity",
      "type": "table",
      "title": "Statement of changes in equity",
      "subtitle": "For the year ended {{period.endLong}}",
      "columns": [
        {
          "label": "Line item"
        },
        {
          "label": "Stated capital",
          "align": "right"
        },
        {
          "label": "Retained earnings",
          "align": "right"
        },
        {
          "label": "Total equity",
          "align": "right"
        }
      ],
      "rows": [
        {
          "cells": [
            {
              "text": "At 1 January {{period.priorYear}}"
            },
            {
              "text": "-"
            },
            {
              "text": "-"
            },
            {
              "text": "-"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Profit for the year ({{period.priorYear}})"
            },
            {
              "text": "-"
            },
            {
              "metric": "profitForYear",
              "prior": true
            },
            {
              "metric": "profitForYear",
              "prior": true
            }
          ]
        },
        {
          "cells": [
            {
              "text": "At 31 December {{period.priorYear}}",
              "bold": true
            },
            {
              "metric": "equity",
              "prior": true
            },
            {
              "metric": "retainedEarnings",
              "prior": true
            },
            {
              "metric": "totalEquity",
              "prior": true,
              "bold": true
            }
          ]
        },
        {
          "cells": [
            {
              "text": "Profit for the year"
            },
            {
              "text": "-"
            },
            {
              "metric": "profitForYear"
            },
            {
              "metric": "profitForYear"
            }
          ]
        },
        {
          "cells": [
            {
              "text": "At {{period.endLong}}",
              "bold": true
            },
            {
              "metric": "equity",
              "bold": true
            },
            {
              "metric": "retainedEarnings",
              "bold": true
            },
            {
              "metric": "totalEquity",
              "bold": true
            }
          ]
        }
      ],
      "footer": "Stated capital and retained earnings are derived from the equity accounts of the ledger; dividends and other movements are entered from the accounting records. See note 9."
    },
    {
      "key": "statement-of-cash-flows",
      "type": "cash-flow",
      "title": "Statement of cash flows",
      "subtitle": "For the year ended {{period.endLong}}",
      "detail": true,
      "labels": {
        "operating": "Net cash from operating activities",
        "investing": "Net cash used in investing activities",
        "financing": "Net cash from financing activities",
        "netChange": "Net increase/(decrease) in cash and cash equivalents",
        "opening": "Cash and cash equivalents at the beginning of the year",
        "closing": "Cash and cash equivalents at the end of the year"
      }
    },
    {
      "key": "notes-policies",
      "type": "notes",
      "title": "Notes to the financial statements",
      "subtitle": "Reporting entity and accounting policies",
      "notes": [
        {
          "number": "1",
          "title": "Reporting entity and basis of preparation",
          "body": [
            "{{company.name}} is a company operating in the {{classification.name}} industry classification. Its registered office is {{company.address}}, {{company.city}}, {{company.country}} and its tax identification number is {{company.tin}}.",
            "These financial statements cover the financial year from {{period.startLong}} to {{period.endLong}} and are presented in {{unit.currencyCode}}. The measurement basis is historical cost and the going concern basis is used.",
            "The financial statements have been prepared in accordance with the IFRS for SMEs Accounting Standard and the Companies Act, 2019 (Act 992) of Ghana."
          ]
        },
        {
          "number": "2",
          "title": "Significant accounting policies",
          "body": [
            "Revenue is recognised when control of the goods or services passes to the customer, measured at the fair value of the consideration received or receivable, net of discounts and indirect taxes.",
            "Property, plant and equipment is carried at cost less accumulated depreciation and impairment losses. Depreciation is charged on a straight-line basis over the estimated useful lives of the assets. Trade receivables are reduced for impairment when there is objective evidence of loss, and borrowings are measured at amortised cost using the effective interest method.",
            "__POLICY__"
          ]
        }
      ]
    },
    {
      "key": "notes-operating-results",
      "type": "notes",
      "title": "Notes to the financial statements",
      "subtitle": "Operating results and income tax",
      "notes": [
        {
          "number": "3",
          "title": "Revenue",
          "body": [
            "Revenue for the year was {{metrics.revenue}}, compared with {{metrics.revenue.prior}} in the prior year. Revenue is analysed by the product and service lines recorded in the ledger, net of discounts and indirect taxes.",
            "No single customer accounted for a majority of revenue unless disclosed below; the directors review customer concentration each year."
          ]
        },
        {
          "number": "4",
          "title": "Expenses and finance costs",
          "body": [
            "Cost of sales for the year was {{metrics.costOfSales}} ({{period.priorYear}}: {{metrics.costOfSales.prior}}). Operating expenses were {{metrics.operatingExpenses}} and depreciation charged in the year was {{metrics.depreciation}}.",
            "Finance costs of {{metrics.financeCosts}} ({{period.priorYear}}: {{metrics.financeCosts.prior}}) relate to bank borrowings and are presented in operating activities in the statement of cash flows.",
            "The audit fee and director development costs are included in operating expenses and are disclosed separately where they are material."
          ]
        },
        {
          "number": "5",
          "title": "Income tax",
          "body": [
            "Profit before income tax was {{metrics.profitBeforeTax}}. The income tax expense for the year was {{metrics.incomeTax}} ({{period.priorYear}}: {{metrics.incomeTax.prior}}), comprising current tax and deferred tax on temporary differences.",
            "Current tax is based on taxable profit for the year using the rate enacted or substantively enacted at the reporting date. Deferred tax is recognised on differences between the carrying amounts of assets and liabilities and their tax bases."
          ]
        }
      ]
    },
    {
      "key": "notes-operating-assets",
      "type": "notes",
      "title": "Notes to the financial statements",
      "subtitle": "Operating assets",
      "notes": [
        {
          "number": "6",
          "title": "Property, plant and equipment",
          "body": [
            "The carrying amount of non-current assets at the year end was {{metrics.noncurrentAssets}} ({{period.priorYear}}: {{metrics.noncurrentAssets.prior}}). Depreciation charged during the year was {{metrics.depreciation}}, against {{metrics.depreciation.prior}} in the prior year.",
            "Additions and disposals of property, plant and equipment are presented in investing activities in the statement of cash flows. At each reporting date the directors consider whether there are indicators of impairment."
          ]
        },
        {
          "number": "7",
          "title": "Inventories and receivables",
          "body": [
            "Inventories, trade receivables and prepayments at the year end totalled {{metrics.currentAssets}} less cash and cash equivalents. The movement in these balances is presented in operating activities in the statement of cash flows.",
            "Inventories are measured at the lower of cost and estimated selling price less costs to complete and sell. Trade receivables are reduced for impairment when there is objective evidence of loss, and overdue balances are reviewed monthly."
          ]
        },
        {
          "number": "8",
          "title": "Cash and cash equivalents",
          "body": [
            "Cash and cash equivalents comprise cash on hand and balances held with banks, and are carried at {{metrics.cash}} at the year end ({{period.priorYear}}: {{metrics.cash.prior}}). They are available on demand and unrestricted unless disclosed otherwise.",
            "Movements in these accounts are analysed in the statement of cash flows by operating, investing and financing activities."
          ]
        }
      ]
    },
    {
      "key": "notes-equity-borrowings",
      "type": "notes",
      "title": "Notes to the financial statements",
      "subtitle": "Equity, borrowings and other disclosures",
      "notes": [
        {
          "number": "9",
          "title": "Stated capital and dividends",
          "body": [
            "Stated capital was {{metrics.equity}} and retained earnings were {{metrics.retainedEarnings}} at the year end, giving total equity of {{metrics.totalEquity}}.",
            "Dividends paid during the year are recorded in the statement of changes in equity. Insert the number and class of shares in issue and the dividend per share declared for the year."
          ]
        },
        {
          "number": "10",
          "title": "Borrowings",
          "body": [
            "Non-current liabilities at the year end were {{metrics.noncurrentLiabilities}} ({{period.priorYear}}: {{metrics.noncurrentLiabilities.prior}}). Current liabilities were {{metrics.currentLiabilities}}.",
            "Borrowings are measured at amortised cost. Insert the facilities, interest rates, security given and covenant compliance for the year."
          ]
        },
        {
          "number": "11",
          "title": "Trade and other payables",
          "body": [
            "Trade and other payables comprise amounts due to suppliers, accrued expenses and statutory liabilities recorded in the ledger. The movement in the year is presented in operating activities in the statement of cash flows."
          ]
        },
        {
          "number": "12",
          "title": "Related parties",
          "body": [
            "Insert the controlling shareholders, directors' remuneration and any other related-party transactions or balances for the year and the prior year."
          ]
        },
        {
          "number": "13",
          "title": "Commitments, contingencies and subsequent events",
          "body": [
            "Insert material commitments, contingencies, guarantees and any events after the reporting date that require adjustment to, or disclosure in, these financial statements.",
            "The board is responsible for authorising these financial statements for issue."
          ]
        }
      ]
    },
    {
      "key": "approval",
      "type": "signature",
      "title": "Approval of the financial statements",
      "body": [
        "The financial statements were approved by the board of directors on [insert approval date] and are signed on its behalf by:"
      ],
      "lines": [
        {
          "label": "Chairperson",
          "value": "_____________________________"
        },
        {
          "label": "Director",
          "value": "_____________________________"
        },
        {
          "label": "Company secretary",
          "value": "_____________________________"
        }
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
        '{sections,9,notes,1,body,2}',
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
