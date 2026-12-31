#pragma once
//
// Petty cash batches (Ledger -> Petty Cash): entry form, register, history and
// General Ledger posting.
//
// Drafts live in gl_petty_cash_transactions with their expense rows in
// gl_petty_cash_transaction_lines. Posting creates a balanced, already-posted
// journal batch through JournalService and links it back to the petty cash
// batch, so a posted batch appears in Ledger -> Journals in posted state.
// See docs/petty-cash.md.
//
#ifndef BUSINESSDESKAPI_PETTYCASHSERVICE_H
#define BUSINESSDESKAPI_PETTYCASHSERVICE_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

namespace business_desk::domain_services {

class PettyCashService {
public:
    static drogon::Task<dto::BaseApiResponse>
    execute(std::string op, std::string id, Json::Value body,
            utils::AuditIdentity identity);
};

} // namespace business_desk::domain_services

#endif // BUSINESSDESKAPI_PETTYCASHSERVICE_H
