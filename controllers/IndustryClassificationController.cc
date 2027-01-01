#include "IndustryClassificationController.h"
#include "domain_services/shared/IndustryClassificationService.h"
namespace {
int number(const std::string &value,int fallback){try{size_t end;auto n=std::stoi(value,&end);return end==value.size()&&n>0?n:fallback;}catch(...){return fallback;}}
drogon::Task<drogon::HttpResponsePtr> handle(drogon::HttpRequestPtr req,std::string op,bool host,std::string id={}){
    if(req->getMethod()==drogon::Options){auto response=drogon::HttpResponse::newHttpResponse();response->setStatusCode(drogon::k204NoContent);co_return response;}
    Json::Value body;if(req->getJsonObject())body=*req->getJsonObject();
    const auto result=co_await business_desk::domain_services::IndustryClassificationService::execute(op,id,body,
        number(req->getParameter("pageNo"),1),number(req->getParameter("pageSize"),20),req->getParameter("query"),
        business_desk::utils::extractAuditIdentity(req),host);
    auto response=drogon::HttpResponse::newHttpJsonResponse(result.toJson());
    response->addHeader("Cache-Control","no-store");
    const auto code=result.error["code"].asString();
    response->setStatusCode(result.success?(op=="create"||op=="template_create"?drogon::k201Created:drogon::k200OK):
        code=="validation_error"?drogon::k400BadRequest:code=="unauthorized"?drogon::k401Unauthorized:
        code=="forbidden"?drogon::k403Forbidden:code=="not_found"?drogon::k404NotFound:
        code=="conflict"?drogon::k409Conflict:drogon::k503ServiceUnavailable);
    co_return response;
}
}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::tenantList(drogon::HttpRequestPtr req){co_return co_await handle(req,"list",false);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::tenantGet(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"get",false,id);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::session(drogon::HttpRequestPtr req){co_return co_await handle(req,"session",true);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::list(drogon::HttpRequestPtr req){co_return co_await handle(req,"list",true);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::get(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"get",true,id);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::create(drogon::HttpRequestPtr req){co_return co_await handle(req,"create",true);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::update(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"update",true,id);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::remove(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"delete",true,id);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::templateGet(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"template_get",true,id);}
drogon::Task<drogon::HttpResponsePtr> IndustryClassificationController::templateSave(drogon::HttpRequestPtr req,std::string id){co_return co_await handle(req,"template_save",true,id);}
