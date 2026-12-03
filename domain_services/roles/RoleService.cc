#include "RoleService.h"
#include "Roles.h"
#include "UserGroups.h"
#include "Users.h"
#include "constants/ErrorCodes.h"
#include "constants/TenantConstants.h"
#include "domain_services/permissions/PermissionService.h"
#include <algorithm>
#include <cctype>
#include <drogon/orm/CoroMapper.h>
#include <unordered_set>

using namespace drogon::orm;
using drogon_model::BusinessDesk::Roles;
using drogon_model::BusinessDesk::UserGroups;
using drogon_model::BusinessDesk::Users;

namespace business_desk::domain_services {
namespace {

dto::BaseApiResponse failure(int code, const std::string &message) {
    dto::BaseApiResponse r;
    r.message = message;
    r.error["code"] = code;
    r.error["message"] = message;
    return r;
}

std::string trim(std::string value) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    return value;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}

bool containsIgnoreCase(const std::string &haystack, const std::string &needle) {
    if (needle.empty()) return true;
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

Criteria roleScope(const std::string &tenantId) {
    if (tenantId.empty()) {
        return Criteria(Roles::Cols::_tenant_id, CompareOperator::IsNull) ||
               Criteria(Roles::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId));
    }
    return Criteria(Roles::Cols::_tenant_id, CompareOperator::EQ, tenantId);
}

Criteria userScope(const std::string &tenantId) {
    const auto scope = tenantId.empty()
        ? (Criteria(Users::Cols::_tenant_id, CompareOperator::IsNull) ||
           Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId)))
        : Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, tenantId);
    return scope && Criteria(Users::Cols::_is_deleted, CompareOperator::EQ, false);
}

Criteria groupScope(const std::string &tenantId) {
    const auto scope = tenantId.empty()
        ? (Criteria(UserGroups::Cols::_tenant_id, CompareOperator::IsNull) ||
           Criteria(UserGroups::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId)))
        : Criteria(UserGroups::Cols::_tenant_id, CompareOperator::EQ, tenantId);
    return scope && Criteria(UserGroups::Cols::_is_deleted, CompareOperator::EQ, false);
}

Json::Value parsePermissions(const std::string &raw) {
    if (raw.empty()) return Json::Value(Json::arrayValue);
    Json::Value parsed;
    Json::Reader reader;
    if (reader.parse(raw, parsed) && parsed.isArray()) {
        Json::Value out(Json::arrayValue);
        for (const auto &entry : parsed) {
            if (entry.isString() && !entry.asString().empty()) out.append(entry.asString());
        }
        return out;
    }
    return Json::Value(Json::arrayValue);
}

Json::Value roleToCamelJson(const Roles &role) {
    const auto raw = role.toJson();
    Json::Value out(Json::objectValue);
    out["id"] = raw["id"];
    out["name"] = raw["name"];
    out["description"] = raw["description"].isNull() ? Json::Value("") : raw["description"];
    out["permissions"] = parsePermissions(role.getValueOfPermissions());
    out["createdAt"] = raw["created_at"];
    out["updatedAt"] = raw["updated_at"];
    return out;
}

std::string normalizePermissionsJson(const std::vector<std::string> &permissions, std::string &errorMsg) {
    Json::Value arr(Json::arrayValue);
    std::unordered_set<std::string> seen;
    for (const auto &rawPerm : permissions) {
        const auto perm = trim(rawPerm);
        if (perm.empty()) {
            errorMsg = "Permission identifiers cannot be empty.";
            return {};
        }
        if (perm.size() > 120 || perm.find('\0') != std::string::npos) {
            errorMsg = "Invalid permission identifier.";
            return {};
        }
        if (seen.insert(perm).second) arr.append(perm);
    }
    Json::FastWriter writer;
    return writer.write(arr);
}

bool referencesRole(const std::string &jsonText, const std::string &roleId) {
    if (jsonText.empty()) return false;
    Json::Value parsed;
    Json::Reader reader;
    if (!reader.parse(jsonText, parsed) || !parsed.isArray()) return false;
    for (const auto &item : parsed) {
        if (item.isString() && item.asString() == roleId) return true;
        if (item.isObject() && item["id"].isString() && item["id"].asString() == roleId) return true;
    }
    return false;
}

} // namespace

drogon::Task<dto::BaseApiResponse> RoleService::getAllPermissions() {
    dto::BaseApiResponse response;
    response.success = true;
    response.result["data"] = PermissionService::getAllPermissionGroups();
    co_return response;
}

drogon::Task<dto::BaseApiResponse> RoleService::getAll(
    int pageNo, int pageSize, const std::string &tenantId, const std::string &query) {
    pageNo = std::max(pageNo, 1);
    pageSize = std::clamp(pageSize, 1, 200);
    dto::BaseApiResponse response;
    try {
        CoroMapper<Roles> mapper(drogon::app().getDbClient());
        auto rows = co_await mapper.orderBy(Roles::Cols::_name).findBy(roleScope(tenantId));
        std::vector<Roles> filtered;
        const auto trimmedQuery = trim(query);
        for (const auto &row : rows) {
            if (trimmedQuery.empty() ||
                containsIgnoreCase(row.getValueOfName(), trimmedQuery) ||
                containsIgnoreCase(row.getValueOfDescription(), trimmedQuery)) {
                filtered.push_back(row);
            }
        }
        std::sort(filtered.begin(), filtered.end(), [](const Roles &a, const Roles &b) {
            const auto la = lower(a.getValueOfName());
            const auto lb = lower(b.getValueOfName());
            if (la != lb) return la < lb;
            return a.getValueOfId() < b.getValueOfId();
        });

        const size_t totalCount = filtered.size();
        const size_t offset = static_cast<size_t>(pageNo - 1) * pageSize;
        Json::Value data(Json::arrayValue);
        for (size_t i = offset; i < filtered.size() && i < offset + static_cast<size_t>(pageSize); ++i) {
            data.append(roleToCamelJson(filtered[i]));
        }

        response.success = true;
        response.result["data"] = data;
        response.result["totalCount"] = static_cast<Json::UInt64>(totalCount);
        response.result["pageNo"] = pageNo;
        response.result["pageSize"] = pageSize;
        response.result["totalPages"] = totalCount == 0 ? 0 : static_cast<int>((totalCount + pageSize - 1) / pageSize);
        response.result["lowerBound"] = data.empty() ? Json::UInt64(0) : Json::UInt64(offset + 1);
        response.result["upperBound"] = data.empty() ? Json::UInt64(0) : Json::UInt64(offset + data.size());
    } catch (const DrogonDbException &) {
        co_return failure(constants::ERR_DB_QUERY, "Database error while fetching roles.");
    }
    co_return response;
}

drogon::Task<dto::BaseApiResponse> RoleService::create(
    const dto::RoleDto &roleDto, const utils::AuditIdentity &identity) {
    if (!identity.hasUser()) {
        co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    }
    const auto name = trim(roleDto.getName());
    if (name.empty() || name.size() > 120 || name.find('\0') != std::string::npos) {
        co_return failure(constants::ERR_VALIDATION, "Role name must be between 1 and 120 characters.");
    }
    const auto description = trim(roleDto.getDescription());
    if (description.size() > 500 || description.find('\0') != std::string::npos) {
        co_return failure(constants::ERR_VALIDATION, "Role description cannot exceed 500 characters.");
    }
    std::string permError;
    const auto permissionsJson = normalizePermissionsJson(roleDto.getPermissions(), permError);
    if (!permError.empty()) {
        co_return failure(constants::ERR_VALIDATION, permError);
    }

    try {
        CoroMapper<Roles> mapper(drogon::app().getDbClient());
        const auto existing = co_await mapper.findBy(roleScope(identity.tenantId));
        const auto targetName = lower(name);
        for (const auto &row : existing) {
            if (lower(trim(row.getValueOfName())) == targetName) {
                co_return failure(constants::ERR_DUPLICATE_RESOURCE, "A role with this name already exists.");
            }
        }

        Roles role;
        role.setName(name);
        if (description.empty()) role.setDescriptionToNull();
        else role.setDescription(description);
        if (identity.tenantId.empty()) role.setTenantIdToNull();
        else role.setTenantId(identity.tenantId);
        role.setPermissions(permissionsJson);
        const auto now = trantor::Date::now();
        role.setCreatedAt(now);
        role.setUpdatedAt(now);

        auto inserted = co_await mapper.insert(role);
        dto::BaseApiResponse response;
        response.success = true;
        response.message = "Role created successfully";
        response.result = roleToCamelJson(inserted);
        co_return response;
    } catch (const UniqueViolation &) {
        co_return failure(constants::ERR_DUPLICATE_RESOURCE, "A role with this name already exists.");
    } catch (const DrogonDbException &) {
        co_return failure(constants::ERR_DB_QUERY, "Database error while creating role.");
    }
}

drogon::Task<dto::BaseApiResponse> RoleService::update(
    const dto::RoleDto &roleDto, const std::string &roleId, const utils::AuditIdentity &identity) {
    if (!identity.hasUser()) {
        co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    }
    if (roleId.empty()) {
        co_return failure(constants::ERR_VALIDATION, "Role id is required.");
    }
    try {
        CoroMapper<Roles> mapper(drogon::app().getDbClient());
        auto role = co_await mapper.findOne(
            Criteria(Roles::Cols::_id, CompareOperator::EQ, roleId) && roleScope(identity.tenantId));

        if (roleDto.hasName()) {
            const auto name = trim(roleDto.getName());
            if (name.empty() || name.size() > 120 || name.find('\0') != std::string::npos) {
                co_return failure(constants::ERR_VALIDATION, "Role name must be between 1 and 120 characters.");
            }
            const auto targetName = lower(name);
            const auto existing = co_await mapper.findBy(roleScope(identity.tenantId));
            for (const auto &other : existing) {
                if (other.getValueOfId() != roleId && lower(trim(other.getValueOfName())) == targetName) {
                    co_return failure(constants::ERR_DUPLICATE_RESOURCE, "A role with this name already exists.");
                }
            }
            role.setName(name);
        }

        if (roleDto.hasDescription()) {
            const auto description = trim(roleDto.getDescription());
            if (description.size() > 500 || description.find('\0') != std::string::npos) {
                co_return failure(constants::ERR_VALIDATION, "Role description cannot exceed 500 characters.");
            }
            if (description.empty()) role.setDescriptionToNull();
            else role.setDescription(description);
        }

        if (roleDto.hasPermissions()) {
            std::string permError;
            const auto permissionsJson = normalizePermissionsJson(roleDto.getPermissions(), permError);
            if (!permError.empty()) {
                co_return failure(constants::ERR_VALIDATION, permError);
            }
            role.setPermissions(permissionsJson);
        }

        role.setUpdatedAt(trantor::Date::now());
        co_await mapper.update(role);

        dto::BaseApiResponse response;
        response.success = true;
        response.message = "Role updated successfully";
        response.result = roleToCamelJson(role);
        co_return response;
    } catch (const UnexpectedRows &) {
        co_return failure(constants::ERR_RESOURCE_NOT_FOUND, "Role not found.");
    } catch (const UniqueViolation &) {
        co_return failure(constants::ERR_DUPLICATE_RESOURCE, "A role with this name already exists.");
    } catch (const DrogonDbException &) {
        co_return failure(constants::ERR_DB_QUERY, "Database error while updating role.");
    }
}

drogon::Task<dto::BaseApiResponse> RoleService::deleteRole(
    const std::string &roleId, const utils::AuditIdentity &identity) {
    if (!identity.hasUser()) {
        co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    }
    if (roleId.empty()) {
        co_return failure(constants::ERR_VALIDATION, "Role id is required.");
    }
    try {
        auto db = drogon::app().getDbClient();
        CoroMapper<Roles> mapper(db);
        auto role = co_await mapper.findOne(
            Criteria(Roles::Cols::_id, CompareOperator::EQ, roleId) && roleScope(identity.tenantId));

        CoroMapper<Users> usersMapper(db);
        const auto users = co_await usersMapper.findBy(userScope(identity.tenantId));
        for (const auto &user : users) {
            if (referencesRole(user.getValueOfRoles(), roleId)) {
                co_return failure(constants::ERR_DUPLICATE_RESOURCE,
                    "Role is currently assigned to one or more users and cannot be deleted.");
            }
        }

        CoroMapper<UserGroups> groupsMapper(db);
        const auto groups = co_await groupsMapper.findBy(groupScope(identity.tenantId));
        for (const auto &group : groups) {
            if (referencesRole(group.getValueOfRoles(), roleId)) {
                co_return failure(constants::ERR_DUPLICATE_RESOURCE,
                    "Role is currently assigned to one or more user groups and cannot be deleted.");
            }
        }

        co_await mapper.deleteBy(
            Criteria(Roles::Cols::_id, CompareOperator::EQ, role.getValueOfId()) && roleScope(identity.tenantId));

        dto::BaseApiResponse response;
        response.success = true;
        response.result["id"] = roleId;
        response.result["deleted"] = true;
        co_return response;
    } catch (const UnexpectedRows &) {
        co_return failure(constants::ERR_RESOURCE_NOT_FOUND, "Role not found.");
    } catch (const DrogonDbException &) {
        co_return failure(constants::ERR_DB_QUERY, "Failed to delete role.");
    }
}

drogon::Task<dto::BaseApiResponse> RoleService::create(const dto::RoleDto &roleDto) {
    co_return co_await create(roleDto, utils::AuditIdentity{roleDto.getPartnerId(), roleDto.getPartnerId().empty() ? "system" : roleDto.getPartnerId()});
}

drogon::Task<dto::BaseApiResponse> RoleService::update(const dto::RoleDto &roleDto, const std::string &roleId) {
    co_return co_await update(roleDto, roleId, utils::AuditIdentity{roleDto.getPartnerId(), roleDto.getPartnerId().empty() ? "system" : roleDto.getPartnerId()});
}

drogon::Task<dto::BaseApiResponse> RoleService::deleteRole(const std::string &roleId) {
    co_return co_await deleteRole(roleId, utils::AuditIdentity{"", "system"});
}

} // namespace business_desk::domain_services
