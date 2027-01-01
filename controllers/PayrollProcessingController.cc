#include "PayrollProcessingController.h"

#include "domain_services/payroll/PayrollFloatAccountService.h"
#include "domain_services/payroll/PayrollProcessingService.h"

namespace {

using business_desk::domain_services::PayrollFloatAccountService;
using business_desk::domain_services::PayrollProcessingService;
// The file scope is global here, so the response type needs its namespace.
using business_desk::dto::BaseApiResponse;

drogon::HttpStatusCode statusFor(const BaseApiResponse &result,
                                 bool created = false) {
  if (result.success)
    return created ? drogon::k201Created : drogon::k200OK;
  const auto code = result.error["code"].asString();
  if (code == "validation_error")
    return drogon::k400BadRequest;
  if (code == "unauthorized")
    return drogon::k401Unauthorized;
  if (code == "forbidden")
    return drogon::k403Forbidden;
  if (code == "not_found")
    return drogon::k404NotFound;
  if (code == "conflict")
    return drogon::k409Conflict;
  return drogon::k503ServiceUnavailable;
}

drogon::HttpResponsePtr respond(const BaseApiResponse &result,
                                bool created = false) {
  auto response = drogon::HttpResponse::newHttpJsonResponse(result.toJson());
  response->setStatusCode(statusFor(result, created));
  response->addHeader("Cache-Control", "no-store");
  return response;
}

drogon::HttpResponsePtr noContent() {
  auto response = drogon::HttpResponse::newHttpResponse();
  response->setStatusCode(drogon::k204NoContent);
  return response;
}

Json::Value requestBody(const drogon::HttpRequestPtr &req) {
  Json::Value body;
  if (req->getJsonObject())
    body = *req->getJsonObject();
  if (!body.isObject())
    body = Json::Value(Json::objectValue);
  return body;
}

// Every payroll processing call is scoped to one business.
std::string unitOf(const drogon::HttpRequestPtr &req) {
  return req->getParameter("accountingUnitId");
}

} // namespace

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::checklist(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  Json::Value body = requestBody(req);
  for (const char *key : {"month", "year"}) {
    const auto value = req->getParameter(key);
    if (value.empty() || body.isMember(key))
      continue;
    try {
      body[key] = std::stoi(value);
    } catch (...) {
    }
  }
  co_return respond(co_await PayrollProcessingService::execute(
      "checklist", "get", "", body,
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::runs(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  Json::Value body = requestBody(req);
  for (const char *key : {"month", "year"}) {
    const auto value = req->getParameter(key);
    if (value.empty() || body.isMember(key))
      continue;
    try {
      body[key] = std::stoi(value);
    } catch (...) {
    }
  }
  co_return respond(co_await PayrollProcessingService::execute(
      "runs", "list", "", body, business_desk::utils::extractAuditIdentity(req),
      unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::process(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(
      co_await PayrollProcessingService::execute(
          "runs", "create", "", requestBody(req),
          business_desk::utils::extractAuditIdentity(req), unitOf(req)),
      true);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::run(drogon::HttpRequestPtr req, std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "runs", "get", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::postingPreview(drogon::HttpRequestPtr req,
                                            std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  Json::Value body = requestBody(req);
  const auto date = req->getParameter("postingDate");
  if (!date.empty() && !body.isMember("postingDate"))
    body["postingDate"] = date;
  co_return respond(co_await PayrollProcessingService::execute(
      "runs", "preview", id, body,
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::post(drogon::HttpRequestPtr req, std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "runs", "post", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::postingAccounts(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "posting-accounts", "get", "", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::savePostingAccounts(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "posting-accounts", "update", "", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::schedules(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "schedules", "list", "", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::createSchedule(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(
      co_await PayrollProcessingService::execute(
          "schedules", "create", "", requestBody(req),
          business_desk::utils::extractAuditIdentity(req), unitOf(req)),
      true);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::updateSchedule(drogon::HttpRequestPtr req,
                                             std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "schedules", "update", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::deleteSchedule(drogon::HttpRequestPtr req,
                                             std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "schedules", "delete", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::runSchedule(drogon::HttpRequestPtr req,
                                         std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "schedules", "run-now", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::specialEarnings(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "list", "", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::saveSpecialEarning(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(
      co_await PayrollProcessingService::execute(
          "special-earnings", "create", "", requestBody(req),
          business_desk::utils::extractAuditIdentity(req), unitOf(req)),
      true);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::specialEarning(drogon::HttpRequestPtr req,
                                            std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "get", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::updateSpecialEarning(drogon::HttpRequestPtr req,
                                                  std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "update", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::deleteSpecialEarning(drogon::HttpRequestPtr req,
                                                  std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "delete", id, requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::previewSpecialEarning(drogon::HttpRequestPtr req,
                                                   std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  Json::Value body = requestBody(req);
  for (const char *key : {"month", "year"}) {
    const auto value = req->getParameter(key);
    if (value.empty() || body.isMember(key))
      continue;
    try {
      body[key] = std::stoi(value);
    } catch (...) {
    }
  }
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "preview", id, body,
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::processSpecialEarning(drogon::HttpRequestPtr req,
                                                   std::string id) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  Json::Value body = requestBody(req);
  for (const char *key : {"month", "year"}) {
    const auto value = req->getParameter(key);
    if (value.empty() || body.isMember(key))
      continue;
    try {
      body[key] = std::stoi(value);
    } catch (...) {
    }
  }
  co_return respond(co_await PayrollProcessingService::execute(
      "special-earnings", "process", id, body,
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::floatAccount(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::execute(
      "overview", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::floatTransactions(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::execute(
      "transactions", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::fundFloat(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::execute(
      "fund", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)),
      true);
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::payoutFloat(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::execute(
      "payout", requestBody(req),
      business_desk::utils::extractAuditIdentity(req), unitOf(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::hostFee(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::hostFee(
      "get", requestBody(req),
      business_desk::utils::extractAuditIdentity(req)));
}

drogon::Task<drogon::HttpResponsePtr>
PayrollProcessingController::updateHostFee(drogon::HttpRequestPtr req) {
  if (req->getMethod() == drogon::Options)
    co_return noContent();
  co_return respond(co_await PayrollFloatAccountService::hostFee(
      "update", requestBody(req),
      business_desk::utils::extractAuditIdentity(req)));
}
