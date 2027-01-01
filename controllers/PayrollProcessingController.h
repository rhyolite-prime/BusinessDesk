#pragma once
#include <drogon/HttpController.h>

// Payroll run-time endpoints: the pre-payroll checklist, processing runs,
// proposed journal entries, ledger posting, schedules and the payroll float
// account. Setup resources stay on PayrollController.
class PayrollProcessingController
    : public drogon::HttpController<PayrollProcessingController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(PayrollProcessingController::checklist,
                "/api/v1/payroll-processing/checklist", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::runs,
                "/api/v1/payroll-processing/runs", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::process,
                "/api/v1/payroll-processing/runs", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::run,
                "/api/v1/payroll-processing/runs/{1}", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::postingPreview,
                "/api/v1/payroll-processing/runs/{1}/posting", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::post,
                "/api/v1/payroll-processing/runs/{1}/post", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::postingAccounts,
                "/api/v1/payroll-processing/posting-accounts", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::savePostingAccounts,
                "/api/v1/payroll-processing/posting-accounts", drogon::Put,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::schedules,
                "/api/v1/payroll-processing/schedules", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::createSchedule,
                "/api/v1/payroll-processing/schedules", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::updateSchedule,
                "/api/v1/payroll-processing/schedules/{1}", drogon::Put,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::deleteSchedule,
                "/api/v1/payroll-processing/schedules/{1}", drogon::Delete,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::runSchedule,
                "/api/v1/payroll-processing/schedules/{1}/run-now",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::specialEarnings,
                "/api/v1/payroll-processing/special-earnings", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::saveSpecialEarning,
                "/api/v1/payroll-processing/special-earnings", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::specialEarning,
                "/api/v1/payroll-processing/special-earnings/{1}", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::updateSpecialEarning,
                "/api/v1/payroll-processing/special-earnings/{1}", drogon::Put,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::deleteSpecialEarning,
                "/api/v1/payroll-processing/special-earnings/{1}",
                drogon::Delete, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::previewSpecialEarning,
                "/api/v1/payroll-processing/special-earnings/{1}/preview",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::processSpecialEarning,
                "/api/v1/payroll-processing/special-earnings/{1}/process",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::floatAccount,
                "/api/v1/payroll-float/account", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::floatTransactions,
                "/api/v1/payroll-float/transactions", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::fundFloat,
                "/api/v1/payroll-float/fund", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::payoutFloat,
                "/api/v1/payroll-float/payout", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::hostFee,
                "/api/v1/host/payroll-float-fee", drogon::Get,
                "HostJwtAuthFilter");
  ADD_METHOD_TO(PayrollProcessingController::updateHostFee,
                "/api/v1/host/payroll-float-fee", drogon::Put,
                "HostJwtAuthFilter");
  METHOD_LIST_END

  drogon::Task<drogon::HttpResponsePtr> checklist(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> runs(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> process(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> run(drogon::HttpRequestPtr req,
                                            std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  postingPreview(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr> post(drogon::HttpRequestPtr req,
                                             std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  postingAccounts(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  savePostingAccounts(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> schedules(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  createSchedule(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  updateSchedule(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  deleteSchedule(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  runSchedule(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  specialEarnings(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  saveSpecialEarning(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  specialEarning(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  updateSpecialEarning(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  deleteSpecialEarning(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  previewSpecialEarning(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  processSpecialEarning(drogon::HttpRequestPtr req, std::string id);
  drogon::Task<drogon::HttpResponsePtr> floatAccount(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr>
  floatTransactions(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> fundFloat(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> payoutFloat(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> hostFee(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> updateHostFee(drogon::HttpRequestPtr req);
};
