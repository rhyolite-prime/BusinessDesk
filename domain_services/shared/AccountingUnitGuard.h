#pragma once
#include <drogon/drogon.h>
#include <drogon/orm/CoroMapper.h>
#include <string>

namespace business_desk::domain_services::unit_guard {

// Multi-business scope guard. Returns true only when unitId identifies a
// live, active accounting unit of tenantId.
//
// Every module API that accepts an accountingUnitId must run the value
// through this guard before using it, so a request's business context can
// never reference another tenant's books (the document-management tables
// deliberately use simple, non-composite foreign keys, which makes this
// service-level check their isolation boundary).
//
// The three-argument form checks ownership only. The four-argument overload
// additionally enforces unit-level user permissions (Phase 4): when the
// business carries rows in user_accounting_units the caller must be listed
// (an empty user id is denied on a restricted business, matching the
// cost-center permission rules). Businesses without rows stay unrestricted.
drogon::Task<bool> activeUnitOwned(const drogon::orm::DbClientPtr &db,
                                   const std::string &tenantId,
                                   const std::string &unitId);
drogon::Task<bool> activeUnitOwned(const drogon::orm::DbClientPtr &db,
                                   const std::string &tenantId,
                                   const std::string &unitId,
                                   const std::string &userId);

// Grants-only check for services that already validated the unit inline:
// true when the business is unrestricted or userId is explicitly granted.
// A missing database, empty unit/tenant, or a failing grants query fails
// closed (false); an empty result set (test doubles without the grants
// table) counts as unrestricted.
drogon::Task<bool> unitPermittedFor(const drogon::orm::DbClientPtr &db,
                                    const std::string &tenantId,
                                    const std::string &unitId,
                                    const std::string &userId);

} // namespace business_desk::domain_services::unit_guard
