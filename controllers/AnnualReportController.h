#pragma once
#include <drogon/HttpController.h>
class AnnualReportController : public drogon::HttpController<AnnualReportController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AnnualReportController::context,"/api/v1/ledger/annual-reports/context/{1}",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AnnualReportController::templates,"/api/v1/ledger/annual-report-templates",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AnnualReportController::createTemplate,"/api/v1/ledger/annual-report-templates",drogon::Post,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AnnualReportController::templateDetail,"/api/v1/ledger/annual-report-templates/{1}",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AnnualReportController::updateTemplate,"/api/v1/ledger/annual-report-templates/{1}",drogon::Put,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AnnualReportController::removeTemplate,"/api/v1/ledger/annual-report-templates/{1}",drogon::Delete,"TenantJwtAuthFilter");
    METHOD_LIST_END
    drogon::Task<drogon::HttpResponsePtr> context(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> templates(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> createTemplate(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> templateDetail(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateTemplate(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> removeTemplate(drogon::HttpRequestPtr req,std::string id);
};
