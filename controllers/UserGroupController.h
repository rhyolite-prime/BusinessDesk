#pragma once

#include <drogon/HttpController.h>

class UserGroupController : public drogon::HttpController<UserGroupController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(UserGroupController::listTenantUserGroups, "/api/v1/user-groups", drogon::Get, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::createTenantUserGroup, "/api/v1/user-groups", drogon::Post, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::updateTenantUserGroup, "/api/v1/user-groups/{1}", drogon::Put, drogon::Options, "TenantJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::deleteTenantUserGroup, "/api/v1/user-groups/{1}", drogon::Delete, drogon::Options, "TenantJwtAuthFilter");

    ADD_METHOD_TO(UserGroupController::listHostUserGroups, "/api/v1/host/user-groups", drogon::Get, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::createHostUserGroup, "/api/v1/host/user-groups", drogon::Post, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::updateHostUserGroup, "/api/v1/host/user-groups/{1}", drogon::Put, drogon::Options, "HostJwtAuthFilter");
    ADD_METHOD_TO(UserGroupController::deleteHostUserGroup, "/api/v1/host/user-groups/{1}", drogon::Delete, drogon::Options, "HostJwtAuthFilter");
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> listTenantUserGroups(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> createTenantUserGroup(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> updateTenantUserGroup(drogon::HttpRequestPtr request, std::string id);
    drogon::Task<drogon::HttpResponsePtr> deleteTenantUserGroup(drogon::HttpRequestPtr request, std::string id);

    drogon::Task<drogon::HttpResponsePtr> listHostUserGroups(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> createHostUserGroup(drogon::HttpRequestPtr request);
    drogon::Task<drogon::HttpResponsePtr> updateHostUserGroup(drogon::HttpRequestPtr request, std::string id);
    drogon::Task<drogon::HttpResponsePtr> deleteHostUserGroup(drogon::HttpRequestPtr request, std::string id);
};
