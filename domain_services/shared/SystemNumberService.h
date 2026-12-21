#pragma once
#include <drogon/drogon.h>
#include <drogon/orm/DbClient.h>
#include <cstdint>
#include <string>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
namespace business_desk::domain_services {
class SystemNumberService {
public:
 static drogon::Task<dto::BaseApiResponse> execute(std::string op,std::string id,Json::Value body,
   int page,int size,std::string query,std::string unit,utils::AuditIdentity identity,bool host);

 // Per-business numbering (048_multi_business_system_numbers.sql).
 // Definitions (format, prefix, suffix, padding) stay tenant-wide, but each
 // accounting unit reserves numbers from its own core_unit_system_counters
 // row so every business keeps a continuous, collision-free sequence.
 // seedUnitCounter is idempotent: it copies the tenant definition's
 // high-water mark on first use so numbers issued before per-unit counters
 // are never reissued. reserveUnitNumber increments atomically and returns
 // the reserved value; peekUnitNumber previews without consuming.
 static drogon::Task<void> seedUnitCounter(drogon::orm::DbClient* db,
   const std::string& tenantId,const std::string& unitId,
   const std::string& systemNumberId,const std::string& userId);
 static drogon::Task<int64_t> reserveUnitNumber(drogon::orm::DbClient* db,
   const std::string& tenantId,const std::string& unitId,
   const std::string& systemNumberId,const std::string& userId);
 static drogon::Task<int64_t> peekUnitNumber(drogon::orm::DbClient* db,
   const std::string& tenantId,const std::string& unitId,
   const std::string& systemNumberId,int64_t fallback);
};
}
