#pragma once

#include <drogon/HttpController.h>

class RoleController : public drogon::HttpController<RoleController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(RoleController::listTenantPermissions, "/api/v1/permissions", drogon::Get, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(RoleController::listTenantRoles, "/api/v1/roles", drogon::Get, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(RoleController::createTenantRole, "/api/v1/roles", drogon::Post, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(RoleController::updateTenantRole, "/api/v1/roles/{1}", drogon::Put, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(RoleController::deleteTenantRole, "/api/v1/roles/{1}", drogon::Delete, drogon::Options, "TenantJwtAuthFilter");

    ADD_METHOD_TO(RoleController::listHostPermissions, "/api/v1/host/permissions", drogon::Get, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(RoleController::listHostRoles, "/api/v1/host/roles", drogon::Get, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(RoleController::createHostRole, "/api/v1/host/roles", drogon::Post, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(RoleController::updateHostRole, "/api/v1/host/roles/{1}", drogon::Put, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(RoleController::deleteHostRole, "/api/v1/host/roles/{1}", drogon::Delete, drogon::Options, "HostJwtAuthFilter");
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> listTenantPermissions(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> listTenantRoles(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> createTenantRole(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> updateTenantRole(drogon::HttpRequestPtr request, std::string id);
    drogon::Task<drogon::HttpResponsePtr> deleteTenantRole(drogon::HttpRequestPtr request, std::string id);

    drogon::Task<drogon::HttpResponsePtr> listHostPermissions(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> listHostRoles(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> createHostRole(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> updateHostRole(drogon::HttpRequestPtr request, std::string id);
    drogon::Task<drogon::HttpResponsePtr> deleteHostRole(drogon::HttpRequestPtr request, std::string id);
};
