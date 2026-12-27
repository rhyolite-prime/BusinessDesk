#pragma once
#include <drogon/HttpController.h>
class DepartmentController : public drogon::HttpController<DepartmentController> {
public:
 METHOD_LIST_BEGIN
 ADD_METHOD_TO(DepartmentController::list,"/api/v1/shared/departments",drogon::Get,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::listUsers,"/api/v1/shared/departments/users",drogon::Get,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::getPermissions,"/api/v1/shared/departments/{1}/permissions",drogon::Get,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::setPermissions,"/api/v1/shared/departments/{1}/permissions",drogon::Put,drogon::Post,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::get,"/api/v1/shared/departments/{1}",drogon::Get,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::create,"/api/v1/shared/departments",drogon::Post,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::update,"/api/v1/shared/departments/{1}",drogon::Put,"TenantJwtAuthFilter");
 ADD_METHOD_TO(DepartmentController::remove,"/api/v1/shared/departments/{1}",drogon::Delete,"TenantJwtAuthFilter");
 METHOD_LIST_END
 drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
 drogon::Task<drogon::HttpResponsePtr> listUsers(drogon::HttpRequestPtr req);
 drogon::Task<drogon::HttpResponsePtr> getPermissions(drogon::HttpRequestPtr req, std::string id);
 drogon::Task<drogon::HttpResponsePtr> setPermissions(drogon::HttpRequestPtr req, std::string id);
 drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
 drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
 drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
 drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req, std::string id);
};
