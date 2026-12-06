#pragma once
#include <drogon/HttpController.h>

class ApiKeyController : public drogon::HttpController<ApiKeyController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(ApiKeyController::list, "/api/v1/account/api-keys", drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(ApiKeyController::create, "/api/v1/account/api-keys", drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(ApiKeyController::revoke, "/api/v1/account/api-keys/{1}/revoke", drogon::Post, "TenantJwtAuthFilter");
  METHOD_LIST_END
  drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> revoke(drogon::HttpRequestPtr req, std::string id);
};
