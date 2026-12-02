#include "RoleController.h"
#include "constants/ErrorCodes.h"
#include "domain_services/permissions/PermissionService.h"
#include "plugins/BusinessDeskServicePlugin.h"
#include <cctype>
#include <charconv>
#include <exception>
#include <utility>

namespace {
using namespace business_desk;
enum class Action { Permissions, List, Create, Update, Delete };

drogon::HttpResponsePtr respond(dto::BaseApiResponse body, bool created = false) {
    body.error.removeMember("detail");
    auto response = drogon::HttpResponse::newHttpJsonResponse(body.toJson());
    response->addHeader("Cache-Control", "no-store");
    if (body.success) response->setStatusCode(created ? drogon::k201Created : drogon::k200OK);
    else {
        const int code = body.error["code"].asInt();
        drogon::HttpStatusCode status = drogon::k500InternalServerError;
        if (code >= constants::ERR_VALIDATION && code <= constants::ERR_INVALID_PHONE) status = drogon::k400BadRequest;
        else if (code == constants::ERR_UNAUTHORIZED) status = drogon::k401Unauthorized;
        else if (code == constants::ERR_PERMISSION_DENIED) status = drogon::k403Forbidden;
        else if (code == constants::ERR_RESOURCE_NOT_FOUND || code == constants::ERR_USER_NOT_FOUND) status = drogon::k404NotFound;
        else if (code >= constants::ERR_DUPLICATE_RESOURCE && code <= constants::ERR_DUPLICATE_USERNAME) status = drogon::k409Conflict;
        response->setStatusCode(status);
    }
    return response;
}
drogon::HttpResponsePtr reject(int code, const std::string &message) {
    dto::BaseApiResponse body;
    body.message = message;
    body.error["code"] = code;
    body.error["message"] = message;
    return respond(body);
}
bool uuid(const std::string &value) {
    if (value.size() != 36) return false;
    for (size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) { if (value[i] != '-') return false; }
        else if (!std::isxdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
}
bool page(const std::string &value, int &out) {
    if (value.empty()) return true;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), out);
    return parsed.ec == std::errc() && parsed.ptr == value.data() + value.size() && out > 0;
}
bool permitted(const drogon::HttpRequestPtr &request, Action action, bool host) {
    auto has = [&](const char *permission) {
        return domain_services::PermissionService::hasPermission(request, permission);
    };
    if (has("roles.manage") || has("users.manage")) return true;
    if (!host && has("user_management.manage")) return true;
    switch (action) {
        case Action::Permissions:
        case Action::List:
            return has("roles.read") || has("users.read") ||
                   (!host && (has("user_management.roles.view") ||
                              has("user_management.user_groups.view") ||
                              has("user_management.users.view")));
        case Action::Create:
            return has("roles.create") || (!host && has("user_management.roles.create"));
        case Action::Update:
            return has("roles.update") || has("roles.edit") || (!host && has("user_management.roles.update"));
        case Action::Delete:
            return has("roles.delete") || (!host && has("user_management.roles.delete"));
    }
    return false;
}
std::string validate(const Json::Value &body, bool creating) {
    if (!body.isObject()) return "Expected a JSON object.";
    if (body.empty()) return "At least one role field is required.";
    for (const auto &key : body.getMemberNames()) {
        if (key != "name" && key != "description" && key != "permissions") {
            return "Unsupported role field: " + key + ".";
        }
        if (key == "name" || key == "description") {
            if (!body[key].isString()) return key + " must be a string.";
            const auto value = body[key].asString();
            const size_t max = (key == "name") ? 120 : 1000;
            if (value.size() > max) return key + " exceeds its maximum length.";
            if (value.find('\0') != std::string::npos) return key + " cannot contain NUL characters.";
            if (key == "name" && value.empty()) return "Role name cannot be empty.";
        } else if (key == "permissions") {
            if (!body[key].isArray()) return "permissions must be an array of strings.";
            for (const auto &perm : body[key]) {
                if (!perm.isString() || perm.asString().empty()) return "permissions entries must be non-empty strings.";
            }
        }
    }
    if (creating && !body.isMember("name")) return "Role name is required.";
    return {};
}
drogon::Task<drogon::HttpResponsePtr> dispatch(drogon::HttpRequestPtr request, std::string id, Action action, bool host) {
    if (request->getMethod() == drogon::Options) {
        auto response = drogon::HttpResponse::newHttpResponse();
        response->setStatusCode(drogon::k204NoContent);
        co_return response;
    }
    try {
        const auto &attributes = request->attributes();
        const auto key = host ? "hostUserId" : "tenantUserId";
        if (!attributes->find(key) || attributes->get<std::string>(key).empty())
            co_return reject(constants::ERR_UNAUTHORIZED, "Authenticated user identity required.");
        if ((host && (attributes->find("tenantId") || attributes->find("tenantUserId"))) ||
            (!host && attributes->find("hostUserId")))
            co_return reject(constants::ERR_PERMISSION_DENIED, "Wrong authentication scope.");
        const auto identity = utils::extractAuditIdentity(request);
        if (!host && (!identity.hasTenant() || !uuid(identity.tenantId)))
            co_return reject(constants::ERR_UNAUTHORIZED, "Authenticated tenant identity required.");
        if (!permitted(request, action, host))
            co_return reject(constants::ERR_PERMISSION_DENIED, "Role-management permission required.");
        if (!request->getParameter("tenantId").empty() || !request->getParameter("accountId").empty())
            co_return reject(constants::ERR_VALIDATION, "Role scope comes from authentication, not query parameters.");
        if ((action == Action::Update || action == Action::Delete) && !uuid(id))
            co_return reject(constants::ERR_VALIDATION, "Invalid role id.");

        auto plugin = drogon::app().getPlugin<plugins::BusinessDeskServicePlugin>();
        if (!plugin) co_return reject(constants::ERR_INTERNAL, "Role service is unavailable.");
        auto &service = plugin->getRoleService();
        dto::BaseApiResponse body;
        if (action == Action::Permissions) {
            body = co_await service.getAllPermissions();
        } else if (action == Action::List) {
            int pageNo = 1, pageSize = 50;
            if (!page(request->getParameter("pageNo"), pageNo) || !page(request->getParameter("pageSize"), pageSize))
                co_return reject(constants::ERR_VALIDATION, "pageNo and pageSize must be positive integers.");
            body = co_await service.getAll(pageNo, pageSize, identity.tenantId, request->getParameter("query"));
        } else if (action == Action::Delete) {
            body = co_await service.deleteRole(id, identity);
        } else {
            const auto json = request->getJsonObject();
            if (!json) co_return reject(constants::ERR_VALIDATION, "Expected a JSON object.");
            const auto validation = validate(*json, action == Action::Create);
            if (!validation.empty()) co_return reject(constants::ERR_VALIDATION, validation);
            dto::RoleDto input;
            input.fromJson(*json);
            if (action == Action::Create) body = co_await service.create(input, identity);
            else body = co_await service.update(input, id, identity);
        }
        co_return respond(body, action == Action::Create);
    } catch (const std::exception &) {
        co_return reject(constants::ERR_INTERNAL, "Unable to process role-management request.");
    }
}
}

drogon::Task<drogon::HttpResponsePtr> RoleController::listTenantPermissions(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Permissions, false);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::listTenantRoles(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::List, false);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::createTenantRole(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Create, false);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::updateTenantRole(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Update, false);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::deleteTenantRole(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Delete, false);
}

drogon::Task<drogon::HttpResponsePtr> RoleController::listHostPermissions(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Permissions, true);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::listHostRoles(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::List, true);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::createHostRole(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Create, true);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::updateHostRole(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Update, true);
}
drogon::Task<drogon::HttpResponsePtr> RoleController::deleteHostRole(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Delete, true);
}
