#pragma once
#include <drogon/drogon.h>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
namespace business_desk::domain_services {
class FinancialReportService {public:
 // Reports are based on G/L transactions by default: when glOnly is true
 // (the default), the snapshot query itself restricts posted batches to
 // transaction_source gl/general_journal/general in PostgreSQL.
 static drogon::Task<dto::BaseApiResponse> execute(std::string unit,std::string through,utils::AuditIdentity who,bool glOnly=true);

 struct BalanceQuery {
  std::string unit;
  std::string through;      // last posting date included
  std::string from;         // optional: postings before this date are totalled separately
  std::string account;      // optional
  std::string costCenter;   // optional; "unassigned" = lines without a cost center
  bool glOnly=true;
  bool revalue=false;       // also restate foreign-currency lines dated from..through
  Json::Value rates;        // new rate by currency code; others keep their current rate
 };
 // Posted totals per account for the trial balances and balance sheets, added
 // up in PostgreSQL, so the result size does not depend on the ledger size.
 static drogon::Task<dto::BaseApiResponse> balances(BalanceQuery query,utils::AuditIdentity who);
};
}
