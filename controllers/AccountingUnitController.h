#pragma once
#include <drogon/HttpController.h>
class AccountingUnitController : public drogon::HttpController<AccountingUnitController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AccountingUnitController::currencies,"/api/v1/ledger/accounting-unit-currencies",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::list,"/api/v1/ledger/accounting-units",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::create,"/api/v1/ledger/accounting-units",drogon::Post,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::provision,"/api/v1/ledger/accounting-units/provision",drogon::Post,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::archive,"/api/v1/ledger/accounting-units/{1}/archive",drogon::Post,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::listUsers,"/api/v1/ledger/accounting-units/users",drogon::Get,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::getPermissions,"/api/v1/ledger/accounting-units/{1}/permissions",drogon::Get,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::setPermissions,"/api/v1/ledger/accounting-units/{1}/permissions",drogon::Put,drogon::Post,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::get,"/api/v1/ledger/accounting-units/{1}",drogon::Get,drogon::Options,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::update,"/api/v1/ledger/accounting-units/{1}",drogon::Put,"TenantJwtAuthFilter");
    ADD_METHOD_TO(AccountingUnitController::remove,"/api/v1/ledger/accounting-units/{1}",drogon::Delete,"TenantJwtAuthFilter");
    METHOD_LIST_END
    drogon::Task<drogon::HttpResponsePtr> currencies(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> provision(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> archive(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> listUsers(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> getPermissions(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> setPermissions(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req,std::string id);
    drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req,std::string id);
};
