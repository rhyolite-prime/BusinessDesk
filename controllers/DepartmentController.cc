#include "DepartmentController.h"
#include "domain_services/shared/DepartmentService.h"
namespace {
drogon::Task<drogon::HttpResponsePtr> handle(drogon::HttpRequestPtr req,std::string op,std::string id){
    if(req->getMethod()==drogon::Options){auto r=drogon::HttpResponse::newHttpResponse();r->setStatusCode(drogon::k204NoContent);co_return r;}
    Json::Value body;if(req->getJsonObject())body=*req->getJsonObject();
    if(!body.isMember("accountingUnitId")){const auto u=req->getParameter("accountingUnitId");if(!u.empty())body["accountingUnitId"]=u;}
    const auto result=co_await business_desk::domain_services::DepartmentService::execute(op,id,body,business_desk::utils::extractAuditIdentity(req));
    auto r=drogon::HttpResponse::newHttpJsonResponse(result.toJson());r->addHeader("Cache-Control","no-store");const auto code=result.error["code"].asString();
    r->setStatusCode(result.success?(op=="create"?drogon::k201Created:drogon::k200OK):code=="validation_error"?drogon::k400BadRequest:code=="unauthorized"?drogon::k401Unauthorized:code=="forbidden"?drogon::k403Forbidden:code=="not_found"?drogon::k404NotFound:code=="conflict"?drogon::k409Conflict:drogon::k503ServiceUnavailable);co_return r;
}
}

drogon::Task<drogon::HttpResponsePtr> DepartmentController::list(drogon::HttpRequestPtr req) { co_return co_await handle(req,"list",std::string{}); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::listUsers(drogon::HttpRequestPtr req) { co_return co_await handle(req,"users",std::string{}); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::getPermissions(drogon::HttpRequestPtr req, std::string id) { co_return co_await handle(req,"get_permissions",id); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::setPermissions(drogon::HttpRequestPtr req, std::string id) { co_return co_await handle(req,"set_permissions",id); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::get(drogon::HttpRequestPtr req, std::string id) { co_return co_await handle(req,"get",id); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::create(drogon::HttpRequestPtr req) { co_return co_await handle(req,"create",std::string{}); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::update(drogon::HttpRequestPtr req, std::string id) { co_return co_await handle(req,"update",id); }
drogon::Task<drogon::HttpResponsePtr> DepartmentController::remove(drogon::HttpRequestPtr req, std::string id) { co_return co_await handle(req,"delete",id); }
