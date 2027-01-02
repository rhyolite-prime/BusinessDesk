#pragma once
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
#include <drogon/drogon.h>
#include <drogon/orm/CoroMapper.h>
#include <memory>
namespace business_desk::domain_services {
class TenantAccountService {
public:
  static drogon::Task<dto::BaseApiResponse>
  execute(std::string op, std::string id, Json::Value body,
          utils::AuditIdentity who, bool host);
  static std::string moduleForPath(const std::string &path);
  static drogon::Task<bool> moduleAllowed(std::string tenant,
                                          std::string module);
  // Apply the existing validated host update inside a caller-owned transaction.
  // This lets tenant provisioning and its initial billing terms commit together.
  static drogon::Task<dto::BaseApiResponse>
  updateInTransaction(drogon::orm::DbClientPtr db,
                      std::string id, Json::Value body,
                      utils::AuditIdentity who);
};
} // namespace business_desk::domain_services
