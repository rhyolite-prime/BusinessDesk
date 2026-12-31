#pragma once
#include <drogon/HttpController.h>

class GlTransactionReportController : public drogon::HttpController<GlTransactionReportController> {
public:
 METHOD_LIST_BEGIN
 ADD_METHOD_TO(GlTransactionReportController::report,"/api/v1/ledger/gl-transactions/reports",drogon::Get,"TenantJwtAuthFilter");
 METHOD_LIST_END

 drogon::Task<drogon::HttpResponsePtr> report(drogon::HttpRequestPtr req);
};
