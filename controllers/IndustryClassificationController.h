#pragma once
#include <drogon/HttpController.h>
class IndustryClassificationController : public drogon::HttpController<IndustryClassificationController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(IndustryClassificationController::tenantList,"/api/v1/shared/industry-classifications",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::tenantGet,"/api/v1/shared/industry-classifications/{1}",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::session,"/api/v1/host/industry-classification-session",drogon::Get,drogon::Options,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::list,"/api/v1/host/industry-classifications",drogon::Get,drogon::Options,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::get,"/api/v1/host/industry-classifications/{1}",drogon::Get,drogon::Options,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::create,"/api/v1/host/industry-classifications",drogon::Post,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::update,"/api/v1/host/industry-classifications/{1}",drogon::Put,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::remove,"/api/v1/host/industry-classifications/{1}",drogon::Delete,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::templateGet,"/api/v1/host/industry-classifications/{1}/template",drogon::Get,drogon::Options,"HostJwtAuthFilter");
    ADD_METHOD_TO(IndustryClassificationController::templateSave,"/api/v1/host/industry-classifications/{1}/template",drogon::Put,"HostJwtAuthFilter");
    METHOD_LIST_END
    drogon::Task<drogon::HttpResponsePtr> tenantList(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> tenantGet(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> session(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> templateGet(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> templateSave(drogon::HttpRequestPtr req,std::string id);
};
