#pragma once
#include <drogon/drogon.h>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
namespace business_desk::domain_services {
// Host-owned industry classification catalogue and its generic Annual Report &
// Financial Statements templates.
//
// Exactly like the shared currency catalogue: the host administrator maintains
// the classifications and their host generic templates through
// HostJwtAuthFilter-protected routes, verified against a live
// `users.is_host_admin_user` row on every request. Tenants can only read the
// catalogue, so they can link a business to one classification and bind their
// ledger against the host generic template for it.
//
// Operations: session, list, get, create, update, delete, template_get,
// template_save.
class IndustryClassificationService {
public:
    // hostScope is selected by a HostJwtAuthFilter-protected route, never JSON.
    static drogon::Task<dto::BaseApiResponse> execute(std::string operation,std::string id,
        Json::Value input,int page,int size,std::string query,utils::AuditIdentity identity,bool hostScope);
};
}
