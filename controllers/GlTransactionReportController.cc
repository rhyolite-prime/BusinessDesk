#include "GlTransactionReportController.h"
#include "domain_services/reports/GlTransactionReportService.h"
#include <optional>
#include <utility>

namespace {
using business_desk::domain_services::GlTransactionReportService;

business_desk::dto::BaseApiResponse invalid(const char* message) {
 business_desk::dto::BaseApiResponse result;
 result.error["code"] = "validation_error";
 result.error["message"] = message;
 return result;
}

std::optional<bool> flag(const drogon::HttpRequestPtr& req, const char* name, bool fallback) {
 const auto value = req->getParameter(name);
 if (value.empty()) return fallback;
 if (value == "true" || value == "1") return true;
 if (value == "false" || value == "0") return false;
 return std::nullopt;
}

drogon::HttpResponsePtr respond(const business_desk::dto::BaseApiResponse& result) {
 auto response = drogon::HttpResponse::newHttpJsonResponse(result.toJson());
 response->addHeader("Cache-Control", "no-store");
 const auto code = result.error["code"].asString();
 response->setStatusCode(result.success ? drogon::k200OK
  : code == "unauthorized" ? drogon::k401Unauthorized
  : code == "forbidden" ? drogon::k403Forbidden
  : code == "not_found" ? drogon::k404NotFound
  : code == "validation_error" ? drogon::k400BadRequest
  : drogon::k503ServiceUnavailable);
 return response;
}
}

drogon::Task<drogon::HttpResponsePtr> GlTransactionReportController::report(drogon::HttpRequestPtr req) {
 const auto local = flag(req, "localTransactions", true);
 const auto foreign = flag(req, "foreignTransactions", true);
 if (!local || !foreign) co_return respond(invalid("Local and foreign currency flags must be true or false."));

 GlTransactionReportService::Query query;
 query.option = req->getParameter("option");
 query.subtype = req->getParameter("subtype");
 query.unit = req->getParameter("accountingUnitId");
 query.startDate = req->getParameter("startDate");
 query.endDate = req->getParameter("endDate");
 query.account = req->getParameter("accountId");
 query.batchNo = req->getParameter("batchNo");
 query.costCenter = req->getParameter("costCenterId");
 query.localTransactions = *local;
 query.foreignTransactions = *foreign;
 co_return respond(co_await GlTransactionReportService::generate(std::move(query), business_desk::utils::extractAuditIdentity(req)));
}
