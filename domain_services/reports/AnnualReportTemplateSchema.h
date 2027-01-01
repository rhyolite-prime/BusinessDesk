#pragma once
#include <json/json.h>
#include <string>
#include <vector>

namespace business_desk::domain_services {
// Validation for the Annual Report & Financial Statements template document.
//
// One schema is shared by the host generic templates (one per industry
// classification) and by the tenant copies, so a tenant editing a template can
// never persist a document the generator cannot render. The document is a
// declarative description of the report: cover, performance highlights and an
// ordered list of sections. Statement lines bind ledger amounts by account
// classification (`category`), by GL account number (`account`) or by a derived
// `metric`; narrative and note bodies carry `{{placeholder}}` tokens that the
// generator resolves against the business data.
namespace annual_report_template {
// Account classifications a statement line may bind to. The generator maps each
// posted account onto exactly one of these from the chart headings and the
// standard account type.
const std::vector<std::string> &categories();
// Derived amounts the templates may print.
const std::vector<std::string> &metrics();
// Section type names.
const std::vector<std::string> &sectionTypes();

// Empty string when the structure is a valid template; otherwise the reason a
// host administrator or tenant user can act on.
std::string validate(const Json::Value &structure);

// Trimmed copy with lengths already checked; safe to store as jsonb.
Json::Value normalize(Json::Value structure);

// Largest accepted template document, in bytes of compact JSON.
constexpr std::size_t maxDocumentBytes = 200000;
} // namespace annual_report_template
} // namespace business_desk::domain_services
