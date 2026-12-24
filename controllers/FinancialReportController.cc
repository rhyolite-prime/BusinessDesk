#include "FinancialReportController.h"
#include "domain_services/reports/FinancialReportService.h"
#include <optional>
namespace {
using business_desk::domain_services::FinancialReportService;
business_desk::dto::BaseApiResponse invalid(const char* message){business_desk::dto::BaseApiResponse result;result.error["code"]="validation_error";result.error["message"]=message;return result;}
std::optional<bool> flag(const drogon::HttpRequestPtr& req,const char* name,bool fallback){
 const auto value=req->getParameter(name);
 if(value.empty())return fallback;
 if(value=="true"||value=="1")return true;
 if(value=="false"||value=="0")return false;
 return std::nullopt;
}
drogon::HttpResponsePtr respond(const business_desk::dto::BaseApiResponse& result){
 auto response=drogon::HttpResponse::newHttpJsonResponse(result.toJson());response->addHeader("Cache-Control","no-store");const auto code=result.error["code"].asString();
 response->setStatusCode(result.success?drogon::k200OK:code=="unauthorized"?drogon::k401Unauthorized:code=="forbidden"?drogon::k403Forbidden:code=="not_found"?drogon::k404NotFound:code=="validation_error"?drogon::k400BadRequest:drogon::k503ServiceUnavailable);return response;
}
}
drogon::Task<drogon::HttpResponsePtr> FinancialReportController::snapshot(drogon::HttpRequestPtr req){
 const auto gl=flag(req,"gl",true);
 if(!gl)co_return respond(invalid("G/L filter must be true or false."));
 co_return respond(co_await FinancialReportService::execute(req->getParameter("accountingUnitId"),req->getParameter("through"),business_desk::utils::extractAuditIdentity(req),*gl));
}
drogon::Task<drogon::HttpResponsePtr> FinancialReportController::balances(drogon::HttpRequestPtr req){
 const auto gl=flag(req,"gl",true),revalue=flag(req,"revalue",false);
 if(!gl||!revalue)co_return respond(invalid("G/L and Revalue must be true or false."));
 FinancialReportService::BalanceQuery query;
 query.unit=req->getParameter("accountingUnitId");query.from=req->getParameter("from");query.through=req->getParameter("through");
 query.account=req->getParameter("accountId");query.costCenter=req->getParameter("costCenterId");query.glOnly=*gl;query.revalue=*revalue;
 if(const auto rates=req->getParameter("rates");!rates.empty()){
  Json::Reader reader;
  if(!reader.parse(rates,query.rates)||!query.rates.isObject())co_return respond(invalid("Exchange rates must be a JSON object."));
 }
 co_return respond(co_await FinancialReportService::balances(std::move(query),business_desk::utils::extractAuditIdentity(req)));
}
