#pragma once
#include <drogon/drogon.h>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
namespace business_desk::domain_services {
// Tenant side of the Annual Report & Financial Statements feature.
//
// `context` returns the business (accounting unit) with its industry
// classification, the company profile data the report prints, the host generic
// template bound to that classification and the tenant's own custom templates.
// The generic template is read-only for tenants; `template_create`,
// `template_update` and `template_delete` maintain the tenant's reusable copies
// so an edited template never changes what the host publishes.
//
// Operations: context, templates, template_get, template_create,
// template_update, template_delete.
class AnnualReportService {
public:
    static drogon::Task<dto::BaseApiResponse> execute(std::string operation,std::string id,
        Json::Value input,int page,int size,std::string query,utils::AuditIdentity identity);
};
}
