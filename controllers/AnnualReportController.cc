#include "AnnualReportController.h"
#include "domain_services/reports/AnnualReportService.h"
namespace {
int number(const std::string &value,int fallback){try{size_t end;auto n=std::stoi(value,&end);return end==value.size()&&n>0?n:fallback;}catch(...){return fallback;}}
drogon::Task<drogon::HttpResponsePtr> handle(drogon::HttpRequestPtr req,std::string op,std::string id={}){
    if(req->getMethod()==drogon::Options){auto response=drogon::HttpResponse::newHttpResponse();response->setStatusCode(drogon::k204NoContent);co_return response;}
    Json::Value body;if(req->getJsonObject())body=*req->getJsonObject();
    const auto result=co_await business_desk::domain_services::AnnualReportService::execute(op,id,body,
        number(req->getParameter("pageNo"),1),number(req->getParameter("pageSize"),20),req->getParameter("query"),
        business_desk::utils::extractAuditIdentity(req));
    auto response=drogon::HttpResponse::newHttpJsonResponse(result.toJson());
    response->addHeader("Cache-Control","no-store");
    const auto code=result.error["code"].asString();
    response->setStatusCode(result.success?(op=="template_create"?drogon::k201Created:drogon::k200OK):
        code=="validation_error"?drogon::k400BadRequest:code=="unauthorized"?drogon::k401Unauthorized:
        code=="forbidden"?drogon::k403Forbidden:code=="not_found"?drogon::k404NotFound:
        code=="conflict"?drogon::k409Conflict:drogon::k503ServiceUnavailable);
    co_return response;
}
}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::context(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"context",id);}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::templates(drogon::HttpRequestPtr req){co_return co_await handle(req,"templates");}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::createTemplate(drogon::HttpRequestPtr req){co_return co_await handle(req,"template_create");}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::templateDetail(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"template_get",id);}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::updateTemplate(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"template_update",id);}
drogon::Task<drogon::HttpResponsePtr> AnnualReportController::removeTemplate(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"template_delete",id);}
