#pragma once
#include <drogon/HttpController.h>
class PeriodClosingController
    : public drogon::HttpController<PeriodClosingController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(PeriodClosingController::start,
                "/api/v1/ledger/accounting-periods/{1}/close-runs",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PeriodClosingController::listRuns,
                "/api/v1/ledger/accounting-periods/{1}/close-runs",
                drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PeriodClosingController::get,
                "/api/v1/ledger/accounting-periods/{1}/close-runs/{2}",
                drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PeriodClosingController::review,
                "/api/v1/ledger/accounting-periods/{1}/close-runs/{2}/review",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PeriodClosingController::execute,
                "/api/v1/ledger/accounting-periods/{1}/close-runs/{2}/execute",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PeriodClosingController::cancel,
                "/api/v1/ledger/accounting-periods/{1}/close-runs/{2}/cancel",
                drogon::Post, "TenantJwtAuthFilter");
  METHOD_LIST_END
  drogon::Task<drogon::HttpResponsePtr> start(drogon::HttpRequestPtr req,
                                              std::string periodId);
  drogon::Task<drogon::HttpResponsePtr> listRuns(drogon::HttpRequestPtr req,
                                                 std::string periodId);
  drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req,
                                            std::string periodId,
                                            std::string runId);
  drogon::Task<drogon::HttpResponsePtr> review(drogon::HttpRequestPtr req,
                                               std::string periodId,
                                               std::string runId);
  drogon::Task<drogon::HttpResponsePtr> execute(drogon::HttpRequestPtr req,
                                                std::string periodId,
                                                std::string runId);
  drogon::Task<drogon::HttpResponsePtr> cancel(drogon::HttpRequestPtr req,
                                               std::string periodId,
                                               std::string runId);
};
