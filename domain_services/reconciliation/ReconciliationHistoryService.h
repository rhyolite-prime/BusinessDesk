#pragma once

#include <drogon/drogon.h>
#include <json/value.h>

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

namespace business_desk::domain_services::reconciliation {

/** Persistent, tenant- and owner-scoped reconciliation result snapshots. */
class ReconciliationHistoryService {
public:
    // unitId is the business the activity belongs to (Phase 2, multi-business).
    // Empty keeps the legacy owner-only scope: the snapshot is saved without a
    // business stamp and stays visible in every business view.
    static drogon::Task<dto::BaseApiResponse> save(
        const utils::AuditIdentity &identity,
        const std::string &activityName,
        const Json::Value &result,
        const std::string &unitId = "");
    // unitId filters to one business; legacy rows without a stamp are always
    // included so earlier activities never disappear from a business view.
    static drogon::Task<dto::BaseApiResponse> list(
        const utils::AuditIdentity &identity,
        int pageNo,
        int pageSize,
        const std::string &unitId = "");
    static drogon::Task<dto::BaseApiResponse> get(
        const utils::AuditIdentity &identity,
        const std::string &historyId);
    // Deletes one of the caller's own snapshots. Scoped exactly like get():
    // another tenant's or another user's activity reads as "not found".
    static drogon::Task<dto::BaseApiResponse> remove(
        const utils::AuditIdentity &identity,
        const std::string &historyId);
};

} // namespace business_desk::domain_services::reconciliation
