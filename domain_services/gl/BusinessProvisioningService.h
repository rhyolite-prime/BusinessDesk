#pragma once
#include <drogon/drogon.h>
#include <drogon/orm/CoroMapper.h>
#include <string>
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
namespace business_desk::domain_services {

// Business provisioning (Phase 3, multi-business): seeds a freshly created
// accounting unit inside the caller's transaction so a wizard request either
// provisions the whole business or nothing at all.
//
// Seed contents (company profile deliberately excluded — it stays the firm's
// shared identity):
//   - chart of accounts: cloned from an existing business of the same tenant
//     (groups, controls, accounts, bank accounts, imprest categories and
//     default GL references, with every reference remapped), or a conventional
//     starter chart when no source business is chosen;
//   - accounting periods: open monthly periods for the requested fiscal
//     years, aligned to the unit's fiscal-year start month;
//   - system numbers: reported as ready/missing (definitions are tenant-wide
//     and provisioned by host template sync, never by this wizard).
class BusinessProvisioningService {
public:
  static drogon::Task<dto::BaseApiResponse> seed(
      drogon::orm::DbClientPtr db, const std::string &unitId,
      const Json::Value &seedOptions, const std::string &baseCurrencyId,
      const utils::AuditIdentity &who);
};
} // namespace business_desk::domain_services
