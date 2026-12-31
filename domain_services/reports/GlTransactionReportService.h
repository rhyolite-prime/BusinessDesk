#pragma once
#include <drogon/drogon.h>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
#include <string>

namespace business_desk::domain_services {

/**
 * General Ledger transaction reports (Account Ledger, Batch Transactions, Daily
 * Transaction Journal, transaction exception lists and the Bank Account
 * Register). Every report is one PostgreSQL statement over posted, live
 * journal lines and batches of the selected accounting unit; the browser only
 * receives the finished rows and totals.
 */
class GlTransactionReportService {
public:
    struct Query {
        std::string option;        // report option id, e.g. "account-ledger"
        std::string subtype;       // sub-type value, e.g. "I"; empty when the option has none
        std::string unit;          // accounting unit UUID
        std::string startDate;     // YYYY-MM-DD, inclusive
        std::string endDate;       // YYYY-MM-DD, inclusive
        std::string account;       // optional account UUID
        std::string batchNo;       // optional batch number, exact match
        std::string costCenter;    // optional org unit UUID, or "unassigned"
        bool localTransactions = true;
        bool foreignTransactions = true;
    };

    static drogon::Task<dto::BaseApiResponse> generate(Query query, utils::AuditIdentity who);
};

}
