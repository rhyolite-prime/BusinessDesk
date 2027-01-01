import type { AnnualReportTemplate } from './annual-report'

/**
 * The standard Annual Report & Financial Statements layout, mirroring the
 * Asempa Fibre Packaging 2026 worked example that the ledger's industry
 * templates follow: contents and company information, chairperson's statement,
 * directors' report, auditor's report, the four statements, the notes and the
 * approval page.
 *
 * The placeholders `__CODE__`, `__NAME__` and `__ACCENT__` are replaced per
 * industry classification by `starterAnnualReportTemplate()`. The same document
 * is seeded into `host_annual_report_templates` by migration 071, so keep the two
 * copies of the layout in step when the standard report changes.
 */
export const STANDARD_ANNUAL_REPORT_TEMPLATE: AnnualReportTemplate = {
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
}
