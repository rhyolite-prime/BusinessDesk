#include "UserGroupController.h"
#include "constants/ErrorCodes.h"
#include "domain_services/permissions/PermissionService.h"
#include "plugins/BusinessDeskServicePlugin.h"
#include <cctype>
#include <charconv>
#include <exception>
#include <utility>

namespace {
using namespace business_desk;
enum class Action { List, Create, Update, Delete };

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
    if (has("user_groups.manage") || has("users.manage")) return true;
    if (!host && has("user_management.manage")) return true;
    switch (action) {
        case Action::List:
            return has("user_groups.read") || has("users.read") ||
                   (!host && (has("user_management.user_groups.view") ||
                              has("user_management.users.view")));
        case Action::Create:
            return has("user_groups.create") || (!host && has("user_management.user_groups.create"));
        case Action::Update:
            return has("user_groups.update") || has("user_groups.edit") || (!host && has("user_management.user_groups.update"));
        case Action::Delete:
            return has("user_groups.delete") || (!host && has("user_management.user_groups.delete"));
    }
    return false;
}
std::string validate(const Json::Value &body, bool creating, Json::Value &normalized) {
    if (!body.isObject()) return "Expected a JSON object.";
    if (body.empty()) return "At least one user group field is required.";
    normalized = body;
    for (const auto &key : body.getMemberNames()) {
        if (key != "title" && key != "description" && key != "parentId" && key != "roles" && key != "roleIds") {
            return "Unsupported user group field: " + key + ".";
        }
        if (key == "title" || key == "description") {
            if (!body[key].isString()) return key + " must be a string.";
            const auto value = body[key].asString();
            const size_t max = (key == "title") ? 120 : 1000;
            if (value.size() > max) return key + " exceeds its maximum length.";
            if (value.find('\0') != std::string::npos) return key + " cannot contain NUL characters.";
            if (key == "title" && value.empty()) return "Group title cannot be empty.";
        } else if (key == "parentId") {
            if (body[key].isNull()) {
                normalized["parentId"] = "";
            } else if (body[key].isString()) {
                const auto val = body[key].asString();
                if (!val.empty() && !uuid(val)) return "parentId must be a valid UUID.";
            } else {
                return "parentId must be a string or null.";
            }
        } else if (key == "roles") {
            if (!body[key].isArray()) return "roles must be an array.";
            for (const auto &entry : body[key]) {
                if (entry.isString()) {
                    if (!uuid(entry.asString())) return "roles entries must contain valid UUIDs.";
                } else if (entry.isObject()) {
                    if (!entry["id"].isString() || !uuid(entry["id"].asString())) return "roles[].id must be a valid UUID.";
                } else {
                    return "roles entries must be objects with id or UUID strings.";
                }
            }
        } else if (key == "roleIds") {
            if (!body[key].isArray()) return "roleIds must be an array of UUIDs.";
            for (const auto &entry : body[key]) {
                if (!entry.isString() || !uuid(entry.asString())) return "roleIds entries must be valid UUIDs.";
            }
        }
    }
    if (normalized.isMember("roleIds") && !normalized.isMember("roles")) {
        Json::Value mapped(Json::arrayValue);
        for (const auto &entry : normalized["roleIds"]) {
            Json::Value item(Json::objectValue);
            item["id"] = entry.asString();
            item["name"] = "";
            mapped.append(item);
        }
        normalized["roles"] = mapped;
    } else if (normalized.isMember("roles")) {
        Json::Value mapped(Json::arrayValue);
        for (const auto &entry : normalized["roles"]) {
            if (entry.isString()) {
                Json::Value item(Json::objectValue);
                item["id"] = entry.asString();
                item["name"] = "";
                mapped.append(item);
            } else {
                mapped.append(entry);
            }
        }
        normalized["roles"] = mapped;
    }
    if (creating && !body.isMember("title")) return "Group title is required.";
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
            co_return reject(constants::ERR_PERMISSION_DENIED, "User-group management permission required.");
        if (!request->getParameter("tenantId").empty() || !request->getParameter("accountId").empty())
            co_return reject(constants::ERR_VALIDATION, "User group scope comes from authentication, not query parameters.");
        if ((action == Action::Update || action == Action::Delete) && !uuid(id))
            co_return reject(constants::ERR_VALIDATION, "Invalid user group id.");

        auto plugin = drogon::app().getPlugin<plugins::BusinessDeskServicePlugin>();
        if (!plugin) co_return reject(constants::ERR_INTERNAL, "User group service is unavailable.");
        auto &service = plugin->getUserService();
        dto::BaseApiResponse body;
        if (action == Action::List) {
            int pageNo = 1, pageSize = 50;
            if (!page(request->getParameter("pageNo"), pageNo) || !page(request->getParameter("pageSize"), pageSize))
                co_return reject(constants::ERR_VALIDATION, "pageNo and pageSize must be positive integers.");
            body = co_await service.getAllUserGroups(pageNo, pageSize, identity.tenantId, request->getParameter("query"));
        } else if (action == Action::Delete) {
            body = co_await service.deleteUserGroup(id, identity);
        } else {
            const auto json = request->getJsonObject();
            if (!json) co_return reject(constants::ERR_VALIDATION, "Expected a JSON object.");
            Json::Value normalized;
            const auto validation = validate(*json, action == Action::Create, normalized);
            if (!validation.empty()) co_return reject(constants::ERR_VALIDATION, validation);
            dto::UserGroupDto input;
            input.fromJson(normalized);
            if (action == Action::Create) body = co_await service.createUserGroup(input, identity);
            else body = co_await service.updateUserGroup(input, id, identity);
        }
        co_return respond(body, action == Action::Create);
    } catch (const std::exception &) {
        co_return reject(constants::ERR_INTERNAL, "Unable to process user-group request.");
    }
}
}

drogon::Task<drogon::HttpResponsePtr> UserGroupController::listTenantUserGroups(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::List, false);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::createTenantUserGroup(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Create, false);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::updateTenantUserGroup(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Update, false);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::deleteTenantUserGroup(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Delete, false);
}

drogon::Task<drogon::HttpResponsePtr> UserGroupController::listHostUserGroups(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::List, true);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::createHostUserGroup(drogon::HttpRequestPtr request) {
    co_return co_await dispatch(request, "", Action::Create, true);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::updateHostUserGroup(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Update, true);
}
drogon::Task<drogon::HttpResponsePtr> UserGroupController::deleteHostUserGroup(drogon::HttpRequestPtr request, std::string id) {
    co_return co_await dispatch(request, std::move(id), Action::Delete, true);
}
