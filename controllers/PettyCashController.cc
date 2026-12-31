#include "PettyCashController.h"

#include "domain_services/gl/PettyCashService.h"

#include <string>

namespace {

std::string number(const std::string &value) {
  for (const char c : value)
    if (c < '0' || c > '9')
      return std::string();
  return value;
}

// Reads never carry a body, so their filters arrive as query parameters.
Json::Value queryParams(const drogon::HttpRequestPtr &req, const std::string &op) {
  Json::Value body(Json::objectValue);
  const auto &unit = req->getParameter("accountingUnitId");
  if (!unit.empty())
    body["accountingUnitId"] = unit;
  if (op != "list")
    return body;
  for (const auto &key :
       {"status", "search", "query", "dateFrom", "dateTo", "startDate", "endDate"}) {
    const auto &value = req->getParameter(key);
    if (!value.empty())
      body[key] = value;
  }
  const auto &pageNo = number(req->getParameter("pageNo"));
  if (!pageNo.empty())
    body["pageNo"] = Json::Int64(std::stoll(pageNo));
  const auto &pageSize = number(req->getParameter("pageSize"));
  if (!pageSize.empty())
    body["pageSize"] = Json::Int64(std::stoll(pageSize));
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
  const bool reads = op == "list" || op == "get" || op == "options" ||
                     op == "next-number";
  if (reads) {
    body = queryParams(req, op);
  } else if (req->getJsonObject()) {
    body = *req->getJsonObject();
  } else if (op == "delete") {
    // Older clients may still send the delete scope as query parameters.
    body = Json::objectValue;
    const auto &unit = req->getParameter("accountingUnitId");
    if (!unit.empty())
      body["accountingUnitId"] = unit;
    const auto &version = number(req->getParameter("version"));
    if (!version.empty())
      body["version"] = Json::Int(std::stoi(version));
  } else {
    body = Json::objectValue;
  }

  const auto result =
      co_await business_desk::domain_services::PettyCashService::execute(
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
          : code == "conflict" || code == "approval_required"
              ? drogon::k409Conflict
          : code == "schema_not_ready" ? drogon::k503ServiceUnavailable
                                       : drogon::k503ServiceUnavailable);
  co_return response;
}

} // namespace

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::options(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "options", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::nextNumber(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "next-number", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::list(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "list", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::create(drogon::HttpRequestPtr req) {
  co_return co_await handle(req, "create", std::string{});
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::get(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await handle(req, "get", id);
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::update(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await handle(req, "update", id);
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::remove(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await handle(req, "delete", id);
}

drogon::Task<drogon::HttpResponsePtr>
PettyCashController::post(drogon::HttpRequestPtr req, std::string id) {
  co_return co_await handle(req, "post", id);
}
