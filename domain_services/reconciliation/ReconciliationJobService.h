#pragma once

#include <drogon/drogon.h>
#include <drogon/WebSocketConnection.h>
#include <json/value.h>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ReconciliationEngine.h"
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

namespace business_desk::domain_services::reconciliation {

struct ReconciliationJob {
    std::string id;
    std::string tenantId;
    std::string userId;
    std::string status = "queued";
    int progress = 0;
    std::string message = "Job queued.";
    Json::Value metadata;
    Json::Value result;
    Json::Value error;
    std::string leftFile;
    std::string rightFile;
    std::string leftFileName;
    std::string rightFileName;
    std::string createdAt;
    std::mutex mutex;
    std::vector<drogon::WebSocketConnectionPtr> sockets;
};

class ReconciliationJobService {
public:
    static std::shared_ptr<ReconciliationJob> create(
        const utils::AuditIdentity &identity,
        std::string leftFile,
        std::string rightFile,
        std::string leftFileName,
        std::string rightFileName,
        Json::Value metadata);

    static std::shared_ptr<ReconciliationJob> find(const std::string &jobId, const std::string &tenantId);
    static void start(const std::shared_ptr<ReconciliationJob> &job);
    static Json::Value statusJson(const std::shared_ptr<ReconciliationJob> &job, bool includeResult = true);

    /** Attach an authenticated Drogon socket and immediately replay current status. */
    static bool attach(const std::string &jobId, const std::string &tenantId, const drogon::WebSocketConnectionPtr &socket);
    static void detach(const drogon::WebSocketConnectionPtr &socket);

    static drogon::Task<dto::BaseApiResponse> journalPreview(
        const utils::AuditIdentity &identity,
        const std::string &accountingUnitId,
        const std::string &accountId,
        const std::string &dateFrom,
        const std::string &dateTo);
};

} // namespace business_desk::domain_services::reconciliation
