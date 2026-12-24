#include "PeriodClosingController.h"
#include "domain_services/gl/PeriodClosingService.h"
namespace {
drogon::Task<drogon::HttpResponsePtr>
handle(drogon::HttpRequestPtr req, std::string op, std::string periodId,
       std::string runId) {
  if (req->getMethod() == drogon::Options) {
    auto r = drogon::HttpResponse::newHttpResponse();
    r->setStatusCode(drogon::k204NoContent);
    co_return r;
  }
  const bool write = op != "listRuns" && op != "get";
  Json::Value body;
  if (write && req->getJsonObject()) body = *req->getJsonObject();
  std::string unit = req->getParameter("accountingUnitId");
  if (write && body.isObject() && body["accountingUnitId"].isString()) {
    if (!unit.empty() && unit != body["accountingUnitId"].asString())
      body["scopeMismatch"] = true;
    unit = body["accountingUnitId"].asString();
  }
  const auto result =
      co_await business_desk::domain_services::PeriodClosingService::execute(
          op, periodId, runId, unit, body,
          business_desk::utils::extractAuditIdentity(req));
  auto r = drogon::HttpResponse::newHttpJsonResponse(result.toJson());
  r->addHeader("Cache-Control", "no-store");
  const auto code = result.error["code"].asString();
  r->setStatusCode(result.success
                       ? (op == "start" ? drogon::k201Created : drogon::k200OK)
                   : code == "validation_error" ? drogon::k400BadRequest
                   : code == "unauthorized"     ? drogon::k401Unauthorized
                   : code == "forbidden"        ? drogon::k403Forbidden
                   : code == "not_found"        ? drogon::k404NotFound
                   : (code == "conflict" || code == "blocked" ||
                      code == "confirmation_required" ||
                      code == "approval_required")
                       ? drogon::k409Conflict
                       : drogon::k503ServiceUnavailable);
  co_return r;
}
} // namespace

drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::start(drogon::HttpRequestPtr req,
                               std::string periodId) {
  co_return co_await handle(req, "start", periodId, std::string{});
}
drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::listRuns(drogon::HttpRequestPtr req,
                                  std::string periodId) {
  co_return co_await handle(req, "listRuns", periodId, std::string{});
}
drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::get(drogon::HttpRequestPtr req, std::string periodId,
                             std::string runId) {
  co_return co_await handle(req, "get", periodId, runId);
}
drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::review(drogon::HttpRequestPtr req,
                                std::string periodId, std::string runId) {
  co_return co_await handle(req, "review", periodId, runId);
}
drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::execute(drogon::HttpRequestPtr req,
                                 std::string periodId, std::string runId) {
  co_return co_await handle(req, "execute", periodId, runId);
}
drogon::Task<drogon::HttpResponsePtr>
PeriodClosingController::cancel(drogon::HttpRequestPtr req,
                                std::string periodId, std::string runId) {
  co_return co_await handle(req, "cancel", periodId, runId);
}
