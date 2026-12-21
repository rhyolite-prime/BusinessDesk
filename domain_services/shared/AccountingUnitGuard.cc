#include "AccountingUnitGuard.h"

#include "CoreAccountingUnits.h"

namespace business_desk::domain_services::unit_guard {

namespace {

using drogon::orm::CompareOperator;
using drogon::orm::CoroMapper;
using drogon::orm::Criteria;
using drogon_model::BusinessDesk::CoreAccountingUnits;

// Flat coroutine on purpose: awaiting one helper Task that itself awaits a
// findBy-based Task, then awaiting a second helper, crashes the users-test
// mock runtime (eager Task + destroy). Both queries run inline here; real
// Drogon semantics are unaffected either way.
// Grants shape (mirrors cost-center permissions): a non-empty rowset with
// restricted=false means the table holds no grants for this tenant (open to
// every user). restricted=true with granted=false denies. An empty rowset
// (no grants table in the harness/legacy schema) stays open, matching the
// pre-Phase-4 behaviour of every call site.
constexpr const char *kGrantsSql =
    "SELECT EXISTS(SELECT 1 FROM user_accounting_units "
    "WHERE tenant_id=$1 AND accounting_unit_id=$2) AS restricted, "
    "EXISTS(SELECT 1 FROM user_accounting_units "
    "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND user_id=$3) AS granted";

} // namespace

drogon::Task<bool> grantsAllow(const drogon::orm::DbClientPtr &db,
                               const std::string &tenantId,
                               const std::string &unitId,
                               const std::string &userId) {
    if (!db || tenantId.empty() || unitId.empty()) co_return true;
    const auto rows = co_await db->execSqlCoro(kGrantsSql, tenantId, unitId, userId);
    if (rows.empty()) co_return true; // harness/legacy path: no grants table rows
    const bool restricted = rows[0]["restricted"].as<bool>();
    const bool granted = rows[0]["granted"].as<bool>();
    co_return !restricted || granted;
}

drogon::Task<bool> activeUnitOwned(const drogon::orm::DbClientPtr &db,
                                   const std::string &tenantId,
                                   const std::string &unitId,
                                   const std::string &userId) {
    if (tenantId.empty() || unitId.empty() || !db) co_return false;
    CoroMapper<CoreAccountingUnits> units(db);
    const auto owned = co_await units.findBy(
        Criteria(CoreAccountingUnits::Cols::_id, CompareOperator::EQ, unitId) &&
        Criteria(CoreAccountingUnits::Cols::_tenant_id, CompareOperator::EQ, tenantId) &&
        Criteria(CoreAccountingUnits::Cols::_is_deleted, CompareOperator::EQ, false) &&
        Criteria(CoreAccountingUnits::Cols::_is_active, CompareOperator::EQ, true));
    if (owned.empty()) co_return false;
    const auto rows = co_await db->execSqlCoro(kGrantsSql, tenantId, unitId, userId);
    if (rows.empty()) co_return true;
    const bool restricted = rows[0]["restricted"].as<bool>();
    const bool granted = rows[0]["granted"].as<bool>();
    co_return !restricted || granted;
}

drogon::Task<bool> unitPermittedFor(const drogon::orm::DbClientPtr &db,
                                    const std::string &tenantId,
                                    const std::string &unitId,
                                    const std::string &userId) {
    if (tenantId.empty() || unitId.empty() || !db) co_return false;
    const auto rows = co_await db->execSqlCoro(kGrantsSql, tenantId, unitId, userId);
    if (rows.empty()) co_return true; // no grants table → open (cost-center parity)
    const bool restricted = rows[0]["restricted"].as<bool>();
    const bool granted = rows[0]["granted"].as<bool>();
    co_return !restricted || granted;
}

drogon::Task<bool> activeUnitOwned(const drogon::orm::DbClientPtr &db,
                                   const std::string &tenantId,
                                   const std::string &unitId) {
    if (tenantId.empty() || unitId.empty() || !db) co_return false;
    CoroMapper<CoreAccountingUnits> units(db);
    const auto owned = co_await units.findBy(
        Criteria(CoreAccountingUnits::Cols::_id, CompareOperator::EQ, unitId) &&
        Criteria(CoreAccountingUnits::Cols::_tenant_id, CompareOperator::EQ, tenantId) &&
        Criteria(CoreAccountingUnits::Cols::_is_deleted, CompareOperator::EQ, false) &&
        Criteria(CoreAccountingUnits::Cols::_is_active, CompareOperator::EQ, true));
    co_return !owned.empty();
}

} // namespace business_desk::domain_services::unit_guard
