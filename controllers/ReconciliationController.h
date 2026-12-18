#pragma once

#include <drogon/HttpController.h>

class ReconciliationController : public drogon::HttpController<ReconciliationController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ReconciliationController::preview, "/api/v1/ledger/reconciliation/preview", drogon::Post, "TenantJwtAuthFilter");
    ADD_METHOD_TO(ReconciliationController::createJob, "/api/v1/ledger/reconciliation/jobs", drogon::Post, "TenantJwtAuthFilter");
    ADD_METHOD_TO(ReconciliationController::getJob, "/api/v1/ledger/reconciliation/jobs/{1}", drogon::Get, "TenantJwtAuthFilter");
    ADD_METHOD_TO(ReconciliationController::journalPreview, "/api/v1/ledger/reconciliation/journal-preview", drogon::Get, "TenantJwtAuthFilter");
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> preview(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> createJob(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> getJob(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> journalPreview(drogon::HttpRequestPtr req);
};
