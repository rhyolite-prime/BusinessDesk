#include "PayrollController.h"
#include "domain_services/payroll/PayrollService.h"

namespace {

// Parent-child setup grids filter their child rows with a query parameter
// (for example allowance-types-rates?allowanceTypeId=...).
void mergeParentFilters(drogon::HttpRequestPtr req, Json::Value &body) {
  if (!body.isObject())
    body = Json::Value(Json::objectValue);
  for (const char *key : {"allowanceTypeId", "deductionTypeId",
                          "overtimeTypeId", "bikTypeId", "salaryGradeId",
                          "payCalendarId"}) {
    const auto value = req->getParameter(key);
    if (!value.empty() && !body.isMember(key))
      body[key] = value;
  }
}

std::string actionFor(const std::string &resource, const std::string &method) {
  if (method == "list" || method == "get")
    return method;
  if (method == "create")
    return resource == "tax-table-history" || resource == "irs-signature" ||
                   resource == "pay-month"
               ? "save"
               : "create";
  if (method == "update")
    return "update";
  if (method == "delete")
    return "delete";
  return method;
}

drogon::Task<drogon::HttpResponsePtr> run(drogon::HttpRequestPtr req,
                                          std::string resource,
                                          std::string method,
                                          std::string id = std::string{}) {
  if (req->getMethod() == drogon::Options) {
    auto r = drogon::HttpResponse::newHttpResponse();
    r->setStatusCode(drogon::k204NoContent);
    co_return r;
  }
  Json::Value body;
  if (req->getJsonObject())
    body = *req->getJsonObject();
  if (!body.isObject())
    body = Json::Value(Json::objectValue);
  if (req->getMethod() == drogon::Get && method == "list")
    mergeParentFilters(req, body);

  // Every payroll setup call is scoped to one business (accounting unit).
  const auto unitId = req->getParameter("accountingUnitId");
  const auto result = co_await business_desk::domain_services::PayrollService::
      execute(resource, actionFor(resource, method), id, body,
              business_desk::utils::extractAuditIdentity(req), unitId);

  auto r = drogon::HttpResponse::newHttpJsonResponse(result.toJson());
  r->addHeader("Cache-Control", "no-store");
  const auto code = result.error["code"].asString();
  r->setStatusCode(result.success
                       ? (method == "create" ? drogon::k201Created
                                             : drogon::k200OK)
                   : code == "validation_error"
                           ? drogon::k400BadRequest
                           : code == "unauthorized"
                                 ? drogon::k401Unauthorized
                                 : code == "forbidden"
                                       ? drogon::k403Forbidden
                                       : code == "not_found"
                                             ? drogon::k404NotFound
                                             : code == "conflict"
                                                   ? drogon::k409Conflict
                                                   : drogon::k503ServiceUnavailable);
  co_return r;
}

} // namespace

drogon::Task<drogon::HttpResponsePtr>
PayrollController::list(drogon::HttpRequestPtr req, std::string resource) {
  co_return co_await run(req, resource, "list");
}

drogon::Task<drogon::HttpResponsePtr>
PayrollController::create(drogon::HttpRequestPtr req, std::string resource) {
  co_return co_await run(req, resource, "create");
}

drogon::Task<drogon::HttpResponsePtr>
PayrollController::get(drogon::HttpRequestPtr req, std::string resource,
                       std::string id) {
  co_return co_await run(req, resource, "get", id);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollController::update(drogon::HttpRequestPtr req, std::string resource,
                          std::string id) {
  co_return co_await run(req, resource, "update", id);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollController::remove(drogon::HttpRequestPtr req, std::string resource,
                          std::string id) {
  co_return co_await run(req, resource, "delete", id);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollController::historyRestore(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await run(req, "tax-table-history", "restore", id);
}
