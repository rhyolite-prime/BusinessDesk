#include "utils/TenantAuthLookup.h"
//
// Created by Emmanuel Addo-Odame on 17/10/2026.
//
#include "UserService.h"
#include "domain_services/auth/TotpService.h"
#include "Users.h"
#include "Tenants.h"
#include "Roles.h"
#include <unordered_set>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>
#include <bcrypt.h>
#include "UserGroups.h"
#include <drogon/orm/CoroMapper.h>
#include <jwt-cpp/jwt.h>

#include "constants/ErrorCodes.h"
#include "constants/TenantConstants.h"
#include "domain_services/permissions/PermissionService.h"
#include "utils/AuditUtil.h"

using namespace drogon::orm;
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
Criteria userScope(const std::string &tenantId) {
    const auto scope = tenantId.empty()
        ? (Criteria(Users::Cols::_tenant_id, CompareOperator::IsNull) ||
           Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId)))
        : Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, tenantId);
    // Keep deletion independent of activation: inactive, non-deleted users
    // remain manageable, but deleted users never enter a service query.
    return scope && Criteria(Users::Cols::_is_deleted, CompareOperator::EQ, false);
}
Criteria roleScope(const std::string &tenantId) {
    if (tenantId.empty()) {
        return Criteria(drogon_model::BusinessDesk::Roles::Cols::_tenant_id, CompareOperator::IsNull) ||
               Criteria(drogon_model::BusinessDesk::Roles::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId));
    }
    return Criteria(drogon_model::BusinessDesk::Roles::Cols::_tenant_id, CompareOperator::EQ, tenantId);
}
Criteria groupScope(const std::string &tenantId) {
    const auto scope = tenantId.empty()
        ? (Criteria(UserGroups::Cols::_tenant_id, CompareOperator::IsNull) ||
           Criteria(UserGroups::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId)))
        : Criteria(UserGroups::Cols::_tenant_id, CompareOperator::EQ, tenantId);
    return scope && Criteria(UserGroups::Cols::_is_deleted, CompareOperator::EQ, false);
}
std::string normalize(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}
bool containsIgnoreCase(const std::string &haystack, const std::string &needle) {
    if (needle.empty()) return true;
    return normalize(haystack).find(normalize(needle)) != std::string::npos;
}
std::vector<std::string> parseReferenceIds(const std::string &raw) {
    std::vector<std::string> ids;
    if (raw.empty()) return ids;
    Json::Value parsed;
    Json::Reader reader;
    if (!reader.parse(raw, parsed) || !parsed.isArray()) return ids;
    std::unordered_set<std::string> seen;
    for (const auto &item : parsed) {
        std::string id;
        if (item.isString()) id = item.asString();
        else if (item.isObject() && item["id"].isString()) id = item["id"].asString();
        if (!id.empty() && seen.insert(id).second) ids.push_back(id);
    }
    return ids;
}
Json::Value parseStringArray(const std::string &raw) {
    Json::Value out(Json::arrayValue);
    if (raw.empty()) return out;
    Json::Value parsed;
    Json::Reader reader;
    if (!reader.parse(raw, parsed) || !parsed.isArray()) return out;
    for (const auto &item : parsed) {
        if (item.isString() && !item.asString().empty()) out.append(item.asString());
    }
    return out;
}
std::string serializeIdArray(const std::vector<std::string> &ids) {
    Json::Value arr(Json::arrayValue);
    std::unordered_set<std::string> seen;
    for (const auto &id : ids) {
        if (!id.empty() && seen.insert(id).second) arr.append(id);
    }
    Json::FastWriter writer;
    return writer.write(arr);
}
std::string generateUsernameSlug(const std::string &firstName, const std::string &lastName) {
    auto clean = [](const std::string &s) {
        std::string out;
        for (unsigned char c : s) {
            if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
            else if ((c == ' ' || c == '-' || c == '_') && !out.empty() && out.back() != '_') out.push_back('_');
        }
        while (!out.empty() && out.back() == '_') out.pop_back();
        return out;
    };
    std::string a = clean(firstName), b = clean(lastName);
    if (a.empty() && b.empty()) return {};
    std::string slug = a.empty() ? b : (b.empty() ? a : a + "_" + b);
    if (slug.size() > 88) slug.resize(88);
    return slug;
}
drogon::Task<bool> validGroupReferences(const dto::UserGroupDto &input, const std::string &selfId,
                                        const std::string &tenantId, std::vector<dto::RoleItem> *resolvedRoles = nullptr) {
    auto db = drogon::app().getDbClient();
    try {
        CoroMapper<UserGroups> groups(db);
        std::unordered_set<std::string> seen;
        if (!selfId.empty()) seen.insert(selfId);
        auto parent = input.getParentId();
        while (!parent.empty()) {
            if (!seen.insert(parent).second) co_return false;
            auto group = co_await groups.findOne(
                Criteria(UserGroups::Cols::_id, CompareOperator::EQ, parent) && groupScope(tenantId));
            parent = group.getValueOfParentId();
        }
        using Role = drogon_model::BusinessDesk::Roles;
        CoroMapper<Role> roles(db);
        std::unordered_set<std::string> seenRoles;
        for (const auto &role : input.getRoles()) {
            if (role.id.empty()) co_return false;
            auto found = co_await roles.findOne(
                Criteria(Role::Cols::_id, CompareOperator::EQ, role.id) && roleScope(tenantId));
            if (resolvedRoles && seenRoles.insert(role.id).second) {
                resolvedRoles->push_back(dto::RoleItem{found.getValueOfId(), found.getValueOfName()});
            }
        }
        co_return true;
    } catch (const UnexpectedRows &) { co_return false; }
}
drogon::Task<bool> validUserAssignments(const dto::UserDto &dto, const std::string &tenantId) {
    auto db = drogon::app().getDbClient();
    try {
        if (dto.hasRoleIds()) {
            using Role = drogon_model::BusinessDesk::Roles;
            CoroMapper<Role> roles(db);
            for (const auto &roleId : dto.getRoleIds()) {
                if (roleId.empty()) co_return false;
                co_await roles.findOne(Criteria(Role::Cols::_id, CompareOperator::EQ, roleId) && roleScope(tenantId));
            }
        }
        if (dto.hasUserGroupIds()) {
            CoroMapper<UserGroups> groups(db);
            for (const auto &groupId : dto.getUserGroupIds()) {
                if (groupId.empty()) co_return false;
                co_await groups.findOne(Criteria(UserGroups::Cols::_id, CompareOperator::EQ, groupId) && groupScope(tenantId));
            }
        }
        co_return true;
    } catch (const UnexpectedRows &) { co_return false; }
}
// One issuer for both credential flows; claim names match the JWT filters.
drogon::Task<dto::BaseApiResponse> issueToken(Users user, bool host,
                                              std::string tenantName = "", bool secondFactorVerified = false) {
    const auto config = drogon::app().getCustomConfig()["JwtBearer"];
    const auto key = config["JwtSecurityKey"].asString();
    const auto issuer = config["JwtIssuer"].asString();
    const int lifetime = config.get("JwtExpirationTime", 3600).asInt();
    if (key.empty() || issuer.empty() || lifetime <= 0) {
        LOG_ERROR << "Authentication unavailable: configure custom_config.JwtBearer.JwtSecurityKey, JwtIssuer and a positive JwtExpirationTime.";
        co_return failure(constants::ERR_INTERNAL, "JWT configuration is invalid.");
    }
    auto permissions = co_await PermissionService::getUserPermissions(user.getValueOfId());
    Json::Value array(Json::arrayValue);
    for (const auto &permission : permissions) array.append(permission);
    const auto now = std::chrono::system_clock::now();
    auto builder = jwt::create().set_issuer(issuer).set_type("JWT")
        .set_subject(user.getValueOfId()).set_issued_at(now)
        .set_expires_at(now + std::chrono::seconds(lifetime));
    if (!config["JwtAudience"].asString().empty())
        builder.set_audience(config["JwtAudience"].asString());
    if (host) {
        builder.set_payload_claim("hostUserId", jwt::claim(user.getValueOfId()))
            .set_payload_claim("hostUserEmail", jwt::claim(user.getValueOfEmail()))
            .set_payload_claim("hostUserName", jwt::claim(user.getValueOfUsername().empty() ? user.getValueOfEmail() : user.getValueOfUsername()));
    } else {
        builder.set_payload_claim("mfa", jwt::claim(picojson::value(secondFactorVerified)))
            .set_payload_claim("tenantId", jwt::claim(user.getValueOfTenantId()))
            .set_payload_claim("tenantName", jwt::claim(tenantName))
            .set_payload_claim("tenantUserId", jwt::claim(user.getValueOfId()))
            .set_payload_claim("tenantUserEmail", jwt::claim(user.getValueOfEmail()));
    }
    dto::BaseApiResponse response;
    response.result["token"] = builder.sign(jwt::algorithm::hs256{key});
    user.setLastActive(trantor::Date::now());
    utils::applyUpdateAudit(user, utils::AuditIdentity{user.getValueOfTenantId(), user.getValueOfId()});
    CoroMapper<Users> mapper(drogon::app().getDbClient());
    co_await mapper.update(user);
    response.success = true;
    response.message = "Authentication successful";
    response.result["expiresIn"] = lifetime;
    response.result["permissions"] = array;
    response.result["userId"] = user.getValueOfId();
    response.result["username"] = user.getValueOfUsername();
    response.result["email"] = user.getValueOfEmail();
    response.result["fullName"] = user.getValueOfFirstName() + " " + user.getValueOfLastName();
    if (!host) response.result["tenantId"] = user.getValueOfTenantId();
    co_return response;
}
}


  drogon::Task<dto::BaseApiResponse> UserService::getAllUsers(int pageNo, int pageSize, const std::string &tenantId, const std::string &query, const std::string &roleId, const std::string &status) {

        auto dbClient = drogon::app().getDbClient();
        auto mp = CoroMapper<Users>(dbClient);

      pageNo = std::max(pageNo, 1);
      pageSize = std::clamp(pageSize, 1, 200);
      Criteria searchCriteria = userScope(tenantId);

      dto::BaseApiResponse response;

      try {
        using Role = drogon_model::BusinessDesk::Roles;
        CoroMapper<Role> roleMapper(dbClient);
        CoroMapper<UserGroups> groupMapper(dbClient);
        auto scopedRoles = co_await roleMapper.findBy(roleScope(tenantId));
        auto scopedGroups = co_await groupMapper.findBy(groupScope(tenantId));

        std::unordered_map<std::string, Role> roleMap;
        for (const auto &r : scopedRoles) roleMap[r.getValueOfId()] = r;

        struct GroupInfo {
            std::string id;
            std::string title;
            std::vector<std::string> roleIds;
        };
        std::unordered_map<std::string, GroupInfo> groupMap;
        for (const auto &g : scopedGroups) {
            groupMap[g.getValueOfId()] = GroupInfo{g.getValueOfId(), g.getValueOfTitle(), parseReferenceIds(g.getValueOfRoles())};
        }

        const bool hasMemoryFilter = !query.empty() || !roleId.empty() || !status.empty();
        size_t totalCount = 0;
        std::vector<Users> pagedUsers;

        if (!hasMemoryFilter) {
            totalCount = co_await mp.count(searchCriteria);
            if (totalCount == 0) {
                response.success = true;
                response.result["data"] = Json::arrayValue;
                response.result["totalCount"] = 0;
                response.result["pageNo"] = pageNo;
                response.result["pageSize"] = pageSize;
                response.result["totalPages"] = 0;
                response.result["lowerBound"] = 0;
                response.result["upperBound"] = 0;
                co_return response;
            }
            const size_t offset = static_cast<size_t>(pageNo - 1) * pageSize;
            pagedUsers = co_await mp.orderBy(Users::Cols::_id).limit(pageSize).offset(offset).findBy(searchCriteria);
        } else {
            auto allUsers = co_await mp.orderBy(Users::Cols::_id).findBy(searchCriteria);
            std::string statusNorm = normalize(status);
            std::vector<Users> filtered;
            for (const auto &u : allUsers) {
                std::string fullName = u.getValueOfFirstName() + " " + u.getValueOfLastName();
                if (!query.empty() &&
                    !containsIgnoreCase(u.getValueOfFirstName(), query) &&
                    !containsIgnoreCase(u.getValueOfLastName(), query) &&
                    !containsIgnoreCase(fullName, query) &&
                    !containsIgnoreCase(u.getValueOfEmail(), query) &&
                    !containsIgnoreCase(u.getValueOfUsername(), query)) {
                    continue;
                }
                if (!statusNorm.empty()) {
                    const bool isActive = u.getValueOfIsActive();
                    const bool isLocked = u.getValueOfIsLockedOut();
                    if (statusNorm == "active" && (!isActive || isLocked)) continue;
                    if (statusNorm == "inactive" && (isActive || isLocked)) continue;
                    if (statusNorm == "locked" && !isLocked) continue;
                }
                if (!roleId.empty()) {
                    bool matchedRole = false;
                    for (const auto &rid : parseReferenceIds(u.getValueOfRoles())) {
                        if (rid == roleId) { matchedRole = true; break; }
                    }
                    if (!matchedRole) {
                        for (const auto &gid : parseReferenceIds(u.getValueOfUserGroups())) {
                            auto git = groupMap.find(gid);
                            if (git != groupMap.end()) {
                                for (const auto &grid : git->second.roleIds) {
                                    if (grid == roleId) { matchedRole = true; break; }
                                }
                            }
                            if (matchedRole) break;
                        }
                    }
                    if (!matchedRole) continue;
                }
                filtered.push_back(u);
            }
            totalCount = filtered.size();
            if (totalCount == 0) {
                response.success = true;
                response.result["data"] = Json::arrayValue;
                response.result["totalCount"] = 0;
                response.result["pageNo"] = pageNo;
                response.result["pageSize"] = pageSize;
                response.result["totalPages"] = 0;
                response.result["lowerBound"] = 0;
                response.result["upperBound"] = 0;
                co_return response;
            }
            const size_t offset = static_cast<size_t>(pageNo - 1) * pageSize;
            for (size_t i = offset; i < filtered.size() && pagedUsers.size() < static_cast<size_t>(pageSize); ++i) {
                pagedUsers.push_back(filtered[i]);
            }
        }

        const size_t offset = static_cast<size_t>(pageNo - 1) * pageSize;
        response.success = true;
        response.result["totalCount"] = (Json::UInt64)totalCount;
        response.result["pageNo"] = pageNo;
        response.result["pageSize"] = pageSize;
        response.result["totalPages"] = (int)((totalCount + pageSize - 1) / pageSize);
        response.result["lowerBound"] = pagedUsers.empty() ? Json::UInt64(0) : Json::UInt64(offset + 1);
        response.result["upperBound"] = pagedUsers.empty() ? Json::UInt64(0) : Json::UInt64(offset + pagedUsers.size());

        Json::Value data = Json::arrayValue;

        for (const auto &user : pagedUsers) {
          Json::Value userJson = user.toJson();
          Json::Value item;
          item["id"] = userJson["id"];
          item["firstName"] = userJson["first_name"];
          item["lastName"] = userJson["last_name"];
          item["fullName"] = user.getValueOfFirstName() + (user.getValueOfLastName().empty() ? "" : " " + user.getValueOfLastName());
          item["email"] = userJson["email"];
          item["username"] = userJson["username"];
          item["phoneNumber"] = userJson["phone_number"];
          item["country"] = userJson["country"];
          item["profileImageUrl"] = userJson["profile_image"];
          item["isLockedOut"] = userJson["is_locked_out"];
          item["isActive"] = userJson["is_active"];
          item["isHostAdminUser"] = userJson["is_host_admin_user"];
          item["isTenantAdminUser"] = userJson["is_tenant_admin_user"];
          item["lastActive"] = userJson["last_active"];
          item["createdAt"] = userJson["created_at"];
          item["lastModifiedAt"] = userJson["last_modified_at"];
          item["updatedAt"] = userJson["last_modified_at"]; // Legacy response alias.

          Json::Value roleIdsJson(Json::arrayValue), rolesJson(Json::arrayValue);
          for (const auto &rid : parseReferenceIds(user.getValueOfRoles())) {
              roleIdsJson.append(rid);
              auto rit = roleMap.find(rid);
              if (rit != roleMap.end()) {
                  Json::Value rObj;
                  rObj["id"] = rit->second.getValueOfId();
                  rObj["name"] = rit->second.getValueOfName();
                  rolesJson.append(rObj);
              }
          }
          Json::Value groupIdsJson(Json::arrayValue), groupsJson(Json::arrayValue);
          for (const auto &gid : parseReferenceIds(user.getValueOfUserGroups())) {
              groupIdsJson.append(gid);
              auto git = groupMap.find(gid);
              if (git != groupMap.end()) {
                  Json::Value gObj;
                  gObj["id"] = git->second.id;
                  gObj["title"] = git->second.title;
                  groupsJson.append(gObj);
              }
          }
          item["roleIds"] = roleIdsJson;
          item["roles"] = rolesJson;
          item["userGroupIds"] = groupIdsJson;
          item["userGroups"] = groupsJson;

          data.append(item);
        }
        response.result["data"] = data;

      } catch (const drogon::orm::DrogonDbException &e) {
        response.success = false;
        response.error["code"] = constants::ERR_DB_QUERY;
        response.error["message"] = "Database error while fetching users.";
        response.error["detail"] = e.base().what();
      }
    co_return response;


    }


    drogon::Task<dto::BaseApiResponse> UserService::createUser(const dto::UserDto &dto, const utils::AuditIdentity &identity) {

    auto dbClient = drogon::app().getDbClient();
    CoroMapper<Users> mp(dbClient);

    if (!identity.hasUser()) co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    if (dto.getEmail().empty() || dto.getPassword().empty())
        co_return failure(constants::ERR_VALIDATION, "Email and password are required.");
    if (!co_await validUserAssignments(dto, identity.tenantId))
        co_return failure(constants::ERR_VALIDATION, "Role or user group does not exist in this scope.");

    Users newUser;
    newUser.setFirstName(dto.getFirstName());
    newUser.setLastName(dto.getLastName());
    std::string standardEmail = dto.getEmail();
    std::transform(standardEmail.begin(), standardEmail.end(),
                   standardEmail.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    newUser.setEmail(standardEmail);
    std::string resolvedUsername = normalize(dto.getUsername());
    if (resolvedUsername.empty()) {
        resolvedUsername = generateUsernameSlug(dto.getFirstName(), dto.getLastName());
        if (!resolvedUsername.empty()) {
            std::string candidate = resolvedUsername;
            for (int suffix = 2; suffix < 1000; ++suffix) {
                if (co_await mp.count(userScope(identity.tenantId) &&
                    Criteria(Users::Cols::_username, CompareOperator::EQ, candidate)) == 0) {
                    resolvedUsername = candidate;
                    break;
                }
                candidate = resolvedUsername + "_" + std::to_string(suffix);
            }
        }
    }
    if (resolvedUsername.empty()) newUser.setUsernameToNull();
    else newUser.setUsername(resolvedUsername);

    if (!identity.tenantId.empty()) newUser.setTenantId(identity.tenantId);
    else newUser.setTenantIdToNull();
    newUser.setIsHostAdminUser(identity.tenantId.empty());
    newUser.setIsTenantAdminUser(false);
    newUser.setPhoneNumber(dto.getPhoneNumber());
    newUser.setCountry(dto.getCountry());
    newUser.setPasswordHash(bcrypt::generateHash(dto.getPassword()));
    newUser.setRoles(dto.hasRoleIds() ? serializeIdArray(dto.getRoleIds()) : "[]");
    newUser.setUserGroups(dto.hasUserGroupIds() ? serializeIdArray(dto.getUserGroupIds()) : "[]");
    newUser.setIsActive(dto.hasIsActive() ? dto.getIsActive() : true);
    newUser.setIsLockedOut(false);
    newUser.setIsDeleted(false);

    dto::BaseApiResponse response;
    try {

      auto identifiers = Criteria(Users::Cols::_email, CompareOperator::EQ, standardEmail);
      if (!resolvedUsername.empty()) identifiers = identifiers ||
          Criteria(Users::Cols::_username, CompareOperator::EQ, resolvedUsername);
      auto duplicate = userScope(identity.tenantId) && identifiers;
      if (co_await mp.count(duplicate))
          co_return failure(constants::ERR_DUPLICATE_RESOURCE, "Email or username already exists.");
      utils::applyCreateAudit(newUser, identity);
      Users publication = co_await mp.insert(newUser);
      response.success = true;
      response.message = "User created successfully";
      response.result["id"] = publication.getValueOfId();
      response.result["username"] = publication.getValueOfUsername();
    } catch (const UniqueViolation &) {
      co_return failure(constants::ERR_DUPLICATE_RESOURCE, "Email or username already exists.");
    } catch (const drogon::orm::DrogonDbException &e) {
      response.success = false;
      response.message = "Database error while creating user";
      response.error["code"] = constants::ERR_DB_QUERY;
    }
    co_return response;

    }


    drogon::Task<dto::BaseApiResponse> UserService::updateUser(const dto::UserDto &dto, const std::string &userId, const utils::AuditIdentity &identity) {

    auto dbClient = drogon::app().getDbClient();
    CoroMapper<Users> mp(dbClient);

    dto::BaseApiResponse response;

    try {

      if (!identity.hasUser()) co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
      if (!co_await validUserAssignments(dto, identity.tenantId))
          co_return failure(constants::ERR_VALIDATION, "Role or user group does not exist in this scope.");
      Criteria criteria = userScope(identity.tenantId) && Criteria(Users::Cols::_id, CompareOperator::EQ, userId);

      Users user = co_await mp.findOne(criteria);

      if (!dto.getFirstName().empty()) {
        user.setFirstName(dto.getFirstName());
      }

      if (!dto.getLastName().empty()) {
        user.setLastName(dto.getLastName());
      }

      if (!dto.getEmail().empty()) {
        std::string standardEmail = dto.getEmail();
        std::transform(standardEmail.begin(), standardEmail.end(),
                       standardEmail.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        user.setEmail(standardEmail);
      }

      if (!dto.getPhoneNumber().empty()) {
        user.setPhoneNumber(dto.getPhoneNumber());
      }

      if (!dto.getCountry().empty()) {
        user.setCountry(dto.getCountry());
      }

      if (!dto.getUsername().empty()) {
        user.setUsername(normalize(dto.getUsername()));
      }

      if (!dto.getPassword().empty()) {
        user.setPasswordHash(bcrypt::generateHash(dto.getPassword()));
      }

      if (dto.hasIsActive()) {
        if (userId == identity.userId && !dto.getIsActive()) {
            co_return failure(constants::ERR_VALIDATION, "Cannot deactivate your own account.");
        }
        user.setIsActive(dto.getIsActive());
      }

      if (dto.hasRoleIds()) {
        user.setRoles(serializeIdArray(dto.getRoleIds()));
      }

      if (dto.hasUserGroupIds()) {
        user.setUserGroups(serializeIdArray(dto.getUserGroupIds()));
      }

      utils::applyUpdateAudit(user, identity);
      auto identifiers = Criteria(Users::Cols::_email, CompareOperator::EQ, user.getValueOfEmail());
      if (!user.getValueOfUsername().empty()) identifiers = identifiers ||
          Criteria(Users::Cols::_username, CompareOperator::EQ, user.getValueOfUsername());
      auto duplicate = userScope(identity.tenantId) &&
          Criteria(Users::Cols::_id, CompareOperator::NE, userId) && identifiers;
      if (co_await mp.count(duplicate))
          co_return failure(constants::ERR_DUPLICATE_RESOURCE, "Email or username already exists.");
      co_await mp.update(user);

      response.success = true;
      response.message = "User updated successfully";
    } catch (const UnexpectedRows &) {
      co_return failure(constants::ERR_RESOURCE_NOT_FOUND, "User not found.");
    } catch (const UniqueViolation &) {
      co_return failure(constants::ERR_DUPLICATE_RESOURCE, "Email or username already exists.");
    } catch (const DrogonDbException &e) {
      response.success = false;
      response.message = "Database error while updating user";
      response.error["code"] = constants::ERR_DB_QUERY;
      response.error["detail"] = e.base().what();
    }

    co_return response;

    }

    drogon::Task<dto::BaseApiResponse> UserService::deleteUser(const std::string &userId, const utils::AuditIdentity &identity) {
        if (!identity.hasUser()) co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
        if (userId == identity.userId) co_return failure(constants::ERR_VALIDATION, "Cannot delete your own account.");
        try {
            CoroMapper<Users> mapper(drogon::app().getDbClient());
            auto user = co_await mapper.findOne(userScope(identity.tenantId) && Criteria(Users::Cols::_id, CompareOperator::EQ, userId));
            // Retain the row and its references; stamp the actor and deletion time.
            user.setIsDeleted(true);
            user.setIsActive(false);
            user.setIsLockedOut(true);
            utils::applyDeleteAudit(user, identity);
            utils::applyUpdateAudit(user, identity);
            co_await mapper.update(user);
            dto::BaseApiResponse response;
            response.success = true;
            response.result["id"] = userId;
            response.result["deleted"] = true;
            co_return response;
        } catch (const UnexpectedRows &) {
            co_return failure(constants::ERR_RESOURCE_NOT_FOUND, "User not found.");
        } catch (const DrogonDbException &) {
            co_return failure(constants::ERR_DB_QUERY, "Failed to delete user.");
        }
    }

    drogon::Task<dto::BaseApiResponse> UserService::getAllUserGroups(int pageNo, int pageSize, const std::string &tenantId, const std::string &query) {

      auto dbClient = drogon::app().getDbClient();
      auto mp = CoroMapper<UserGroups>(dbClient);

      if (!tenantId.empty()) { /* tenant-scoped groups supported via migration 045 */ }
      pageNo = std::max(pageNo, 1);
      pageSize = std::clamp(pageSize, 1, 200);
      Criteria searchCriteria = groupScope(tenantId);

      dto::BaseApiResponse response;
      try {
        auto allGroups = co_await mp.orderBy(UserGroups::Cols::_title).findBy(searchCriteria);
        std::vector<UserGroups> matched;
        for (const auto &g : allGroups) {
            if (!query.empty() &&
                !containsIgnoreCase(g.getValueOfTitle(), query) &&
                !containsIgnoreCase(g.getValueOfDescription(), query)) {
                continue;
            }
            matched.push_back(g);
        }

        const size_t totalCount = matched.size();
        if (totalCount == 0) {
          response.success = true;
          response.result["data"] = Json::arrayValue;
          response.result["totalCount"] = 0;
          response.result["pageNo"] = pageNo;
          response.result["pageSize"] = pageSize;
          response.result["totalPages"] = 0;
          response.result["lowerBound"] = 0;
          response.result["upperBound"] = 0;
          co_return response;
        }

        const size_t offset = static_cast<size_t>(pageNo - 1) * pageSize;
        std::vector<UserGroups> groups;
        for (size_t i = offset; i < matched.size() && groups.size() < static_cast<size_t>(pageSize); ++i) {
            groups.push_back(matched[i]);
        }

        using Role = drogon_model::BusinessDesk::Roles;
        CoroMapper<Role> roleMapper(dbClient);
        auto scopedRoles = co_await roleMapper.findBy(roleScope(tenantId));
        std::unordered_map<std::string, Role> roleMap;
        for (const auto &r : scopedRoles) roleMap[r.getValueOfId()] = r;

        CoroMapper<Users> userMapper(dbClient);
        auto scopedUsers = co_await userMapper.findBy(userScope(tenantId));
        std::unordered_map<std::string, int> activeCounts, blockedCounts;
        for (const auto &u : scopedUsers) {
            const bool active = u.getValueOfIsActive() && !u.getValueOfIsLockedOut();
            for (const auto &gid : parseReferenceIds(u.getValueOfUserGroups())) {
                if (active) activeCounts[gid]++;
                else blockedCounts[gid]++;
            }
        }

        response.success = true;
        response.result["totalCount"] = (Json::UInt64)totalCount;
        response.result["pageNo"] = pageNo;
        response.result["pageSize"] = pageSize;
        response.result["totalPages"] = (int)((totalCount + pageSize - 1) / pageSize);
        response.result["lowerBound"] = groups.empty() ? Json::UInt64(0) : Json::UInt64(offset + 1);
        response.result["upperBound"] = groups.empty() ? Json::UInt64(0) : Json::UInt64(offset + groups.size());

        Json::Value data = Json::arrayValue;
        for (const auto &group : groups) {
          Json::Value groupJson = group.toJson();
          Json::Value item;
          const std::string gid = group.getValueOfId();
          item["id"] = groupJson["id"];
          item["title"] = groupJson["title"];
          item["description"] = groupJson["description"];
          item["parentId"] = groupJson["parent_id"];

          Json::Value rolesOut(Json::arrayValue);
          std::unordered_set<std::string> uniquePerms;
          for (const auto &rid : parseReferenceIds(group.getValueOfRoles())) {
              auto rit = roleMap.find(rid);
              if (rit != roleMap.end()) {
                  Json::Value rObj;
                  rObj["id"] = rit->second.getValueOfId();
                  rObj["name"] = rit->second.getValueOfName();
                  rObj["description"] = rit->second.getValueOfDescription();
                  Json::Value permsArr = parseStringArray(rit->second.getValueOfPermissions());
                  rObj["permissions"] = permsArr;
                  for (const auto &p : permsArr) {
                      if (p.isString()) uniquePerms.insert(p.asString());
                  }
                  rolesOut.append(rObj);
              }
          }
          item["roles"] = rolesOut;
          item["permissionCount"] = static_cast<Json::UInt64>(uniquePerms.size());
          item["activeUsers"] = activeCounts[gid];
          item["blockedUsers"] = blockedCounts[gid];
          item["createdAt"] = groupJson["created_at"];
          item["lastModifiedAt"] = groupJson["last_modified_at"];

          data.append(item);
        }
        response.result["data"] = data;

      } catch (const DrogonDbException &e) {
        response.success = false;
        response.error["code"] = constants::ERR_DB_QUERY;
        response.error["message"] = "Database error while fetching user groups.";
        response.error["detail"] = e.base().what();
      }
      co_return response;

    }

    drogon::Task<dto::BaseApiResponse> UserService::createUserGroup(const dto::UserGroupDto &dto, const utils::AuditIdentity &identity) {

    if (!identity.hasUser())
        co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    auto dbClient = drogon::app().getDbClient();
    auto mp = CoroMapper<UserGroups>(dbClient);

    dto::BaseApiResponse response;
    try {
      if (dto.getTitle().empty()) co_return failure(constants::ERR_VALIDATION, "Group title is required.");
      auto existing = co_await mp.findBy(groupScope(identity.tenantId));
      const std::string targetTitle = normalize(dto.getTitle());
      for (const auto &g : existing) {
          if (normalize(g.getValueOfTitle()) == targetTitle) {
              co_return failure(constants::ERR_DUPLICATE_RESOURCE, "User group with this name already exists");
          }
      }

      std::vector<dto::RoleItem> resolvedRoles;
      if (!(co_await validGroupReferences(dto, "", identity.tenantId, &resolvedRoles)))
          co_return failure(constants::ERR_VALIDATION, "Invalid group parent, cycle, or role.");
      UserGroups group;
      group.setTitle(dto.getTitle());
      group.setDescription(dto.getDescription());
      if (!identity.tenantId.empty()) group.setTenantId(identity.tenantId);
      else group.setTenantIdToNull();

      if (dto.hasParentId() && !dto.getParentId().empty()) {
        group.setParentId(dto.getParentId());
      }

      if (dto.hasRoles() && !resolvedRoles.empty()) {
        Json::Value rolesJson = Json::arrayValue;
        for (const auto &item : resolvedRoles) {
          Json::Value r;
          r["id"] = item.id;
          r["name"] = item.name;
          rolesJson.append(r);
        }
        Json::FastWriter writer;
        group.setRoles(writer.write(rolesJson));
      } else {
        group.setRoles("[]");
      }

      group.setActiveUsers(0);
      group.setBlockedUsers(0);
      auto now = trantor::Date::now();
      group.setCreatedAt(now);

      utils::applyCreateAudit(group, identity);
      group.setIsDeleted(false);
      auto inserted = co_await mp.insert(group);

      response.success = true;
      response.message = "User group created successfully";
      response.result["userGroupId"] = inserted.getValueOfId();
      response.result["id"] = inserted.getValueOfId();

    } catch (const UniqueViolation &) {
      co_return failure(constants::ERR_DUPLICATE_RESOURCE, "User group with this name already exists");
    } catch (const DrogonDbException &e) {
      response.success = false;
      response.message = "Failed to create user group";
      response.error["code"] = constants::ERR_DB_QUERY;
      response.error["detail"] = e.base().what();
    }
    co_return response;


    }

    drogon::Task<dto::BaseApiResponse> UserService::updateUserGroup(const dto::UserGroupDto &dto, const std::string &userGroupId, const utils::AuditIdentity &identity) {

    if (!identity.hasUser())
        co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
    auto dbClient = drogon::app().getDbClient();
    auto mp = CoroMapper<UserGroups>(dbClient);

    dto::BaseApiResponse response;
    try {
      auto group = co_await mp.findOne(
          Criteria(UserGroups::Cols::_id, CompareOperator::EQ, userGroupId) &&
          groupScope(identity.tenantId));

      std::vector<dto::RoleItem> resolvedRoles;
      if (!(co_await validGroupReferences(dto, userGroupId, identity.tenantId, &resolvedRoles)))
          co_return failure(constants::ERR_VALIDATION, "Invalid group parent, cycle, or role.");
      if (!dto.getTitle().empty() &&
          normalize(dto.getTitle()) != normalize(group.getValueOfTitle())) {
        auto existing = co_await mp.findBy(groupScope(identity.tenantId));
        const std::string targetTitle = normalize(dto.getTitle());
        for (const auto &g : existing) {
            if (g.getValueOfId() != userGroupId && normalize(g.getValueOfTitle()) == targetTitle) {
                co_return failure(constants::ERR_DUPLICATE_RESOURCE, "User group with this name already exists");
            }
        }
        group.setTitle(dto.getTitle());
      } else if (!dto.getTitle().empty()) {
        group.setTitle(dto.getTitle());
      }

      if (dto.hasRoles()) {
        if (!resolvedRoles.empty()) {
          Json::Value rolesJson = Json::arrayValue;
          for (const auto &item : resolvedRoles) {
            Json::Value r;
            r["id"] = item.id;
            r["name"] = item.name;
            rolesJson.append(r);
          }
          Json::FastWriter writer;
          group.setRoles(writer.write(rolesJson));
        } else {
          group.setRoles("[]");
        }
      }

      if (dto.hasParentId()) {
        if (!dto.getParentId().empty()) {
          group.setParentId(dto.getParentId());
        } else {
          group.setParentIdToNull();
        }
      }

      if (dto.hasDescription()) {
        group.setDescription(dto.getDescription());
      }
      utils::applyUpdateAudit(group, identity);
      co_await mp.update(group);

      response.success = true;
      response.message = "User group updated successfully";

    } catch (const UnexpectedRows &e) {
      response.success = false;
      response.message = "User group not found";
      response.error["code"] = constants::ERR_RESOURCE_NOT_FOUND;
    } catch (const UniqueViolation &) {
      co_return failure(constants::ERR_DUPLICATE_RESOURCE, "User group with this name already exists");
    } catch (const DrogonDbException &e) {
      response.success = false;
      response.message = "Failed to update user group";
      response.error["code"] = constants::ERR_DB_QUERY;
      response.error["detail"] = e.base().what();
    }
    co_return response;


    }


    drogon::Task<dto::BaseApiResponse> UserService::deleteUserGroup(const std::string &userGroupId, const utils::AuditIdentity &identity) {
        if (!identity.hasUser())
            co_return failure(constants::ERR_UNAUTHORIZED, "Authenticated identity required.");
        try {
            CoroMapper<UserGroups> mapper(drogon::app().getDbClient());
            auto group = co_await mapper.findOne(Criteria(UserGroups::Cols::_id, CompareOperator::EQ, userGroupId) &&
                groupScope(identity.tenantId));
            if (co_await mapper.count(Criteria(UserGroups::Cols::_parent_id, CompareOperator::EQ, userGroupId) &&
                groupScope(identity.tenantId)))
                co_return failure(constants::ERR_VALIDATION, "Remove child groups first.");
            group.setIsDeleted(true);
            utils::applyDeleteAudit(group, identity);
            utils::applyUpdateAudit(group, identity);
            co_await mapper.update(group);
            dto::BaseApiResponse response;
            response.success = true;
            response.result["id"] = userGroupId;
            response.result["deleted"] = true;
            co_return response;
        } catch (const UnexpectedRows &) {
            co_return failure(constants::ERR_RESOURCE_NOT_FOUND, "User group not found.");
        } catch (const DrogonDbException &) {
            co_return failure(constants::ERR_DB_QUERY, "Failed to delete user group.");
        }
    }

    drogon::Task<dto::BaseApiResponse> UserService::validateUserPasskeys(const dto::PasskeyLoginDto &) {
        // No challenge store, RP/origin policy or registration ceremony exists yet.
        // Signature verification alone is replayable and must never mint a JWT.
        co_return failure(constants::ERR_UNSUPPORTED_OPERATION,
            "Passkey authentication requires a server-verified WebAuthn challenge ceremony; use password sign-in.");
    }

drogon::Task<dto::BaseApiResponse> UserService::verifyTenantSecondFactor(std::string challengeId, std::string code) {
    const char* stage = "totp_verify";
    try {
        auto verified = co_await TotpService::verify(std::move(challengeId), std::move(code));
        if (verified.userId.empty()) co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS,
            "Invalid or expired authentication challenge/code. Sign in again if needed.");
        stage = "user_lookup";
        CoroMapper<Users> users(drogon::app().getDbClient());
        auto user = co_await users.findOne(Criteria(Users::Cols::_id, CompareOperator::EQ, verified.userId) &&
            Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, verified.tenantId) &&
            Criteria(Users::Cols::_is_deleted, CompareOperator::EQ, false) &&
            Criteria(Users::Cols::_is_active, CompareOperator::EQ, true) &&
            Criteria(Users::Cols::_is_locked_out, CompareOperator::EQ, false) &&
            Criteria(Users::Cols::_is_host_admin_user, CompareOperator::EQ, false));
        stage = "tenant_lookup";
        const auto tenant = co_await utils::tenant_auth::findActive(drogon::app().getDbClient(), verified.tenantId);
        if (!tenant) co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Account is no longer available.");
        stage = "token_and_permissions";
        auto result = co_await issueToken(user, false, tenant->name, true);
        result.result["requiresTwoFactorAuth"] = true;
        co_return result;
    } catch (const UnexpectedRows &) {
        co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Account is no longer available.");
    } catch (const DrogonDbException &e) {
        // A real database failure (schema mismatch, constraint, connection) must be
        // logged with its stage so the root cause is diagnosable. The client still
        // receives a sanitized response; never leak internal SQL details.
        LOG_ERROR << "Two-factor authentication unavailable: database failure at stage=" << stage
                  << ": " << e.base().what();
        co_return failure(constants::ERR_DB_QUERY, "Authentication service unavailable.");
    } catch (const std::exception &e) {
        // Surfaces masked failures such as a rotated custom_config.TOTP_KEY, which
        // makes crypto::open fail GCM authentication for secrets enrolled under the
        // previous key. Log the actual cause; the client response stays sanitized.
        LOG_ERROR << "Two-factor authentication unavailable: configuration/processing failure at stage=" << stage
                  << ": " << e.what();
        co_return failure(constants::ERR_INTERNAL, "Authentication service unavailable.");
    }
}

namespace {
drogon::Task<dto::BaseApiResponse> authenticate(const dto::SigninDto &input, bool host) {
    if (input.getUsernameOrEmail().empty() || input.getPassword().empty() ||
        (!host && input.getAccountId().empty()) || (host && !input.getAccountId().empty()))
        co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Invalid credentials.");
    const char* stage = "tenant_lookup";
    try {
        auto db = drogon::app().getDbClient();
        std::string tenantId, tenantName;
        bool requiresTwoFactorAuth = false;
        if (!host) {
            const auto tenant = co_await utils::tenant_auth::findActive(db, input.getAccountId(), true);
            if (!tenant || tenant->id == constants::kHostTenantId)
                co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Invalid credentials.");
            requiresTwoFactorAuth = tenant->requireTwoFactorAuth;
            tenantId = tenant->id;
            tenantName = tenant->name;
        }
        stage = "user_lookup";
        CoroMapper<Users> mapper(db);
        const auto login = normalize(input.getUsernameOrEmail());
        auto criteria = userScope(tenantId) &&
            (Criteria(Users::Cols::_username, CompareOperator::EQ, login) ||
             Criteria(Users::Cols::_email, CompareOperator::EQ, login)) &&
            Criteria(Users::Cols::_is_active, CompareOperator::EQ, true) &&
            Criteria(Users::Cols::_is_locked_out, CompareOperator::EQ, false) &&
            Criteria(Users::Cols::_is_host_admin_user, CompareOperator::EQ, host);
        auto user = co_await mapper.findOne(criteria);
        // The bootstrap host administrator belongs to the protected default tenant.
        // Keep legacy NULL-tenant host users compatible, but never admit arbitrary
        // tenant users to the host scope.
        if (host && !user.getValueOfTenantId().empty()) {
            const auto tenant = co_await utils::tenant_auth::findActive(db, user.getValueOfTenantId());
            if (!tenant) co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Invalid credentials.");
        }
        stage = "password_verification";
        if (user.getValueOfPasswordHash().empty() ||
            !bcrypt::validatePassword(input.getPassword(), user.getValueOfPasswordHash()))
            co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Invalid credentials.");
        if (!host && requiresTwoFactorAuth) {
            stage = "two_factor_challenge";
            co_return co_await TotpService::begin(user.getValueOfId(), tenantId, input.getAccountId()+"/"+user.getValueOfUsername(), user.getValueOfPasswordHash());
        }
        stage = "token_and_permissions";
        auto result = co_await issueToken(user, host, tenantName);
        result.result["requiresTwoFactorAuth"] = false;
        co_return result;
    } catch (const UnexpectedRows &) {
        co_return failure(constants::ERR_AUTH_INVALID_CREDENTIALS, "Invalid credentials.");
    } catch (const DrogonDbException &) {
        LOG_ERROR << "Authentication unavailable: database failure at stage=" << stage;
        co_return failure(constants::ERR_DB_QUERY, "Authentication service unavailable.");
    } catch (const std::exception &) {
        LOG_ERROR << "Authentication unavailable: configuration/processing failure at stage=" << stage;
        co_return failure(constants::ERR_INTERNAL, "Authentication service unavailable.");
    }
}
}
drogon::Task<dto::BaseApiResponse> UserService::validateHostUserCredentials(const dto::SigninDto &input) {
    co_return co_await authenticate(input, true);
}
drogon::Task<dto::BaseApiResponse> UserService::validateTenantUserCredentials(const dto::SigninDto &input) {
    co_return co_await authenticate(input, false);
}
}
