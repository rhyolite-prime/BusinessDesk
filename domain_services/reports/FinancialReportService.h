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
};
}
