#include "PettyCashRecipientController.h"

#include "domain_services/gl/PettyCashRecipientService.h"

namespace {

Json::Value queryParams(const drogon::HttpRequestPtr &req) {
  Json::Value body(Json::objectValue);
  const auto &unit = req->getParameter("accountingUnitId");
  if (!unit.empty())
    body["accountingUnitId"] = unit;
  return body;
}

drogon::Task<drogon::HttpResponsePtr>
handle(drogon::HttpRequestPtr req, std::string op, std::string id) {
  if (req->getMethod() == drogon::Options) {
    auto response = drogon::HttpResponse::newHttpResponse();
    response->setStatusCode(drogon::k204NoContent);
    co_return response;
  }
  Json::Value body;
  if (req->getJsonObject())
    body = *req->getJsonObject();
  else if (req->method() == drogon::Get)
    body = queryParams(req);
  else
    body = Json::objectValue;
  if (op == "list")
    body = queryParams(req);

  const auto result =
      co_await business_desk::domain_services::PettyCashRecipientService::execute(
          op, id, body, business_desk::utils::extractAuditIdentity(req));

  auto response = drogon::HttpResponse::newHttpJsonResponse(result.toJson());
  response->addHeader("Cache-Control", "no-store");
  const auto code = result.error["code"].asString();
  response->setStatusCode(
      result.success
          ? (op == "create" ? drogon::k201Created : drogon::k200OK)
          : code == "validation_error" ? drogon::k400BadRequest
          : code == "unauthorized"     ? drogon::k401Unauthorized
          : code == "forbidden"        ? drogon::k403Forbidden
          : code == "not_found"        ? drogon::k404NotFound
          : code == "conflict"         ? drogon::k409Conflict
                                       : drogon::k503ServiceUnavailable);
  co_return response;
}

} // namespace

drogon::Task<drogon::HttpResponsePtr>
PettyCashRecipientController::list(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "list", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashRecipientController::create(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "create", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashRecipientController::get(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await handle(req, "get", id);
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashRecipientController::update(drogon::HttpRequestPtr req,
                                     std::string id) {
  co_return co_await handle(req, "update", id);
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashRecipientController::remove(drogon::HttpRequestPtr req,
                                     std::string id) {
  co_return co_await handle(req, "delete", id);
}
