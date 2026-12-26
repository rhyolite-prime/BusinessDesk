#pragma once
//
// Petty cash recipient directory (Ledger -> Petty Cash -> Recipients).
//
// Tenant-scoped CRUD over gl_petty_cash_recipients. Tenant and audit actor come
// from the verified JWT, never from the payload. See docs/petty-cash.md.
//
#ifndef BUSINESSDESKAPI_PETTYCASHRECIPIENTSERVICE_H
#define BUSINESSDESKAPI_PETTYCASHRECIPIENTSERVICE_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

namespace business_desk::domain_services {

class PettyCashRecipientService {
public:
    static drogon::Task<dto::BaseApiResponse>
    execute(std::string op, std::string id, Json::Value body,
            utils::AuditIdentity identity);
};

} // namespace business_desk::domain_services

#endif // BUSINESSDESKAPI_PETTYCASHRECIPIENTSERVICE_H
