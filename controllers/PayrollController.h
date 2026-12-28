#pragma once
#include <drogon/HttpController.h>

// One controller for the whole payroll module. Setup screens address their
// resource through the URL (for example /api/v1/payroll/employee-categories)
// and the action through the HTTP method, matching the single-module
// controller convention used by the rest of BusinessDesk.
class PayrollController : public drogon::HttpController<PayrollController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(PayrollController::historyRestore,
                "/api/v1/payroll/tax-table-history/{1}/restore", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollController::list, "/api/v1/payroll/{1}", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollController::create, "/api/v1/payroll/{1}",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollController::get, "/api/v1/payroll/{1}/{2}",
                drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollController::update, "/api/v1/payroll/{1}/{2}",
                drogon::Put, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PayrollController::remove, "/api/v1/payroll/{1}/{2}",
                drogon::Delete, "TenantJwtAuthFilter");
  METHOD_LIST_END

  drogon::Task<drogon::HttpResponsePtr>
  list(drogon::HttpRequestPtr req, std::string resource);
  drogon::Task<drogon::HttpResponsePtr>
  create(drogon::HttpRequestPtr req, std::string resource);
  drogon::Task<drogon::HttpResponsePtr>
  get(drogon::HttpRequestPtr req, std::string resource, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  update(drogon::HttpRequestPtr req, std::string resource, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  remove(drogon::HttpRequestPtr req, std::string resource, std::string id);
  drogon::Task<drogon::HttpResponsePtr>
  historyRestore(drogon::HttpRequestPtr req, std::string id);
};
