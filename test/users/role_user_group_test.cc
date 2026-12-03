#include "controllers/RoleController.h"
#include "controllers/UserController.h"
#include "controllers/UserGroupController.h"
#include "domain_services/permissions/PermissionService.h"
#include "domain_services/roles/RoleService.h"
#include "domain_services/users/UserService.h"
#include "Roles.h"
#include "Tenants.h"
#include "UserGroups.h"
#include "Users.h"
#include <fstream>
#include <json/json.h>
#include <sstream>
#include <unordered_set>

using namespace business_desk;
using namespace drogon_model::BusinessDesk;
using namespace drogon::orm;

void check(bool ok, const char *name);

namespace {
drogon::HttpRequestPtr makeReq(bool host, const std::string &tenantId, const std::string &userId,
                               std::initializer_list<const char *> permissions) {
    auto req = std::make_shared<drogon::HttpRequest>();
    auto attrs = req->attributes();
    if (host) {
        attrs->insert("hostUserId", userId);
    } else {
        attrs->insert("tenantId", tenantId);
        attrs->insert("tenantUserId", userId);
    }
    std::unordered_set<std::string> list;
    for (const auto *p : permissions) list.insert(p);
    attrs->insert("permissions", list);
    return req;
}

void setJsonBody(const drogon::HttpRequestPtr &req, const Json::Value &body) {
    req->json = std::make_shared<Json::Value>(body);
}
}

void checkRoleAndUserGroupManagement() {
    CoroMapper<Roles>::rows.clear();
    CoroMapper<UserGroups>::rows.clear();
    CoroMapper<Users>::rows.clear();
    CoroMapper<Tenants>::rows.clear();

    // 1. Validate config.json parses with JsonCpp and contains 7 PermissionGroups + AdminPermissions.
    {
        std::ifstream f("config.json");
        check(f.is_open(), "config.json readable");
        std::ostringstream ss;
        ss << f.rdbuf();
        Json::CharReaderBuilder rb;
        rb["allowComments"] = true;
        rb["allowTrailingCommas"] = true;
        Json::Value root;
        std::string errs;
        std::istringstream iss(ss.str());
        check(Json::parseFromStream(rb, iss, &root, &errs), "config.json valid JSONC");
        const auto &cc = root["custom_config"];
        check(cc["PermissionGroups"].isArray() && cc["PermissionGroups"].size() == 7, "config.json has 7 PermissionGroups");
        check(cc["AdminPermissions"].isArray() && cc["AdminPermissions"].size() == 7, "config.json has 7 AdminPermissions");
    }

    const std::string tenantA = "11111111-1111-4111-8111-111111111111";
    const std::string tenantB = "22222222-2222-4222-8222-222222222222";
    const std::string actorA = "33333333-3333-4333-8333-333333333333";
    const std::string actorB = "44444444-4444-4444-8444-444444444444";

    {
        Tenants tA;
        tA.setId(tenantA);
        tA.setTenancyName("acme");
        tA.setName("Acme Corp");
        tA.setIsActive(true);
        tA.setIsDeleted(false);
        CoroMapper<Tenants>::rows.push_back(tA);
    }

    domain_services::RoleService roleService;
    domain_services::UserService userService;
    RoleController roleCtrl;
    UserGroupController groupCtrl;
    UserController userCtrl;

    // 2. Permissions catalog fallback returns 7 modules.
    auto permsResp = roleCtrl.listTenantPermissions(
        makeReq(false, tenantA, actorA, {"user_management.roles.view"})).get();
    check(permsResp->status == 200 && permsResp->body["success"].asBool(), "GET /api/v1/permissions succeeds");
    check(permsResp->body["result"]["data"].isArray() && permsResp->body["result"]["data"].size() == 7, "permissions catalog has 7 groups");

    // 3. RoleController CRUD + duplicate + tenant isolation.
    Json::Value createRoleBody;
    createRoleBody["name"] = "Accountant";
    createRoleBody["description"] = "Handles journals and vouchers";
    createRoleBody["permissions"] = Json::arrayValue;
    createRoleBody["permissions"].append("journals.view");
    createRoleBody["permissions"].append("journals.create");
    createRoleBody["permissions"].append("vouchers.view");
    auto roleReq = makeReq(false, tenantA, actorA, {"user_management.roles.create", "user_management.roles.view", "user_management.roles.update", "user_management.roles.delete"});
    setJsonBody(roleReq, createRoleBody);
    auto createdRole = roleCtrl.createTenantRole(roleReq).get();
    check(createdRole->status == 201 && createdRole->body["success"].asBool(), "POST /api/v1/roles creates role");
    const std::string roleAId = createdRole->body["result"]["id"].asString();
    check(!roleAId.empty(), "created role id present");

    // Case-insensitive duplicate rejected in same tenant, allowed in tenantB.
    createRoleBody["name"] = "accountant";
    setJsonBody(roleReq, createRoleBody);
    check(roleCtrl.createTenantRole(roleReq).get()->status == 409, "case-insensitive duplicate role returns 409");

    auto roleReqB = makeReq(false, tenantB, actorB, {"user_management.manage"});
    setJsonBody(roleReqB, createRoleBody);
    auto createdRoleB = roleCtrl.createTenantRole(roleReqB).get();
    check(createdRoleB->status == 201, "same role name allowed in tenant B");
    const std::string roleBId = createdRoleB->body["result"]["id"].asString();

    // Update role permissions.
    Json::Value updateRoleBody;
    updateRoleBody["permissions"] = Json::arrayValue;
    updateRoleBody["permissions"].append("journals.view");
    updateRoleBody["permissions"].append("reports.financial.view");
    setJsonBody(roleReq, updateRoleBody);
    check(roleCtrl.updateTenantRole(roleReq, roleAId).get()->status == 200, "PUT /api/v1/roles/{id} updates role");
    check(roleCtrl.updateTenantRole(roleReq, roleBId).get()->status == 404, "cross-tenant role update returns 404");

    auto rolesList = roleCtrl.listTenantRoles(roleReq).get();
    check(rolesList->status == 200 && rolesList->body["result"]["totalCount"].asUInt64() == 1, "tenant role list isolated");
    check(rolesList->body["result"]["data"][0]["permissions"].size() == 2, "updated permissions persisted");

    // 4. Tenant-scoped UserGroups CRUD + role assignment + permissionCount.
    auto groupReq = makeReq(false, tenantA, actorA, {"user_management.user_groups.view", "user_management.user_groups.create", "user_management.user_groups.update", "user_management.user_groups.delete"});
    Json::Value createGroupBody;
    createGroupBody["title"] = "Finance Approvers";
    createGroupBody["description"] = "Reviews and posts vouchers";
    createGroupBody["roleIds"] = Json::arrayValue;
    createGroupBody["roleIds"].append(roleAId);
    setJsonBody(groupReq, createGroupBody);
    auto createdGroup = groupCtrl.createTenantUserGroup(groupReq).get();
    check(createdGroup->status == 201 && createdGroup->body["success"].asBool(), "POST /api/v1/user-groups creates tenant group");
    const std::string groupAId = createdGroup->body["result"]["id"].asString();

    // Cannot assign foreign tenant's role to tenantA's group.
    Json::Value badGroupBody;
    badGroupBody["title"] = "Invalid Cross Tenant";
    badGroupBody["roleIds"] = Json::arrayValue;
    badGroupBody["roleIds"].append(roleBId);
    setJsonBody(groupReq, badGroupBody);
    check(groupCtrl.createTenantUserGroup(groupReq).get()->status == 400, "cross-tenant role assignment to group rejected");

    // Role in use by group cannot be deleted.
    check(roleCtrl.deleteTenantRole(roleReq, roleAId).get()->status == 409, "role assigned to group cannot be deleted");

    // 5. User creation with roleIds, userGroupIds, isActive, and auto-generated username.
    auto userReq = makeReq(false, tenantA, actorA, {"user_management.users.view", "user_management.users.create", "user_management.users.update", "user_management.users.delete"});
    Json::Value createUserBody;
    createUserBody["firstName"] = "Ama";
    createUserBody["lastName"] = "Mensah";
    createUserBody["email"] = "ama@acme.test";
    createUserBody["password"] = "StrongPass123";
    createUserBody["roleIds"] = Json::arrayValue;
    createUserBody["roleIds"].append(roleAId);
    createUserBody["userGroupIds"] = Json::arrayValue;
    createUserBody["userGroupIds"].append(groupAId);
    createUserBody["isActive"] = true;
    setJsonBody(userReq, createUserBody);
    auto createdUser = userCtrl.createTenantUser(userReq).get();
    check(createdUser->status == 201 && createdUser->body["success"].asBool(), "POST /api/v1/users with roleIds/userGroupIds succeeds");
    check(createdUser->body["result"]["username"].asString() == "ama_mensah", "username auto-generated from first and last name");
    const std::string userAId = createdUser->body["result"]["id"].asString();

    // Verify PermissionService resolves permissions from both direct role and group in tenant scope.
    auto effPerms = domain_services::PermissionService::getUserPermissions(userAId).get();
    check(effPerms.size() == 2, "PermissionService resolves tenant user permissions from tenant group and role");

    // Verify UserGroup list hydrates roles, permissionCount, and activeUsers.
    auto groupList = groupCtrl.listTenantUserGroups(groupReq).get();
    check(groupList->status == 200 && groupList->body["result"]["totalCount"].asUInt64() == 1, "GET /api/v1/user-groups returns tenant group");
    const auto &gRow = groupList->body["result"]["data"][0];
    check(gRow["permissionCount"].asUInt64() == 2, "user group permissionCount calculated");
    check(gRow["activeUsers"].asInt() == 1, "user group activeUsers counted from live users");
    check(gRow["roles"].size() == 1 && gRow["roles"][0]["name"].asString() == "Accountant", "user group roles hydrated");

    // Verify Users list hydrates roles, userGroups, fullName, and supports roleId/status filters.
    userReq->parameters["roleId"] = roleAId;
    userReq->parameters["status"] = "active";
    auto userList = userCtrl.listTenantUsers(userReq).get();
    userReq->parameters.clear();
    check(userList->status == 200 && userList->body["result"]["totalCount"].asUInt64() == 1, "GET /api/v1/users filters by roleId and status");
    const auto &uRow = userList->body["result"]["data"][0];
    check(uRow["fullName"].asString() == "Ama Mensah", "user fullName hydrated");
    check(uRow["roles"].size() == 1 && uRow["userGroups"].size() == 1, "user roles and userGroups hydrated");

    // Self-deactivation prevented.
    auto selfReq = makeReq(false, tenantA, userAId, {"user_management.users.update"});
    Json::Value deactivateSelf;
    deactivateSelf["isActive"] = false;
    setJsonBody(selfReq, deactivateSelf);
    check(userCtrl.updateTenantUser(selfReq, userAId).get()->status == 400, "cannot deactivate own account");

    // Admin deactivates user, clears roles & groups, deletes group, then deletes unused role.
    Json::Value clearAndDeactivate;
    clearAndDeactivate["isActive"] = false;
    clearAndDeactivate["roleIds"] = Json::arrayValue;
    clearAndDeactivate["userGroupIds"] = Json::arrayValue;
    setJsonBody(userReq, clearAndDeactivate);
    check(userCtrl.updateTenantUser(userReq, userAId).get()->status == 200, "admin can deactivate user and clear roles/groups");

    check(groupCtrl.deleteTenantUserGroup(groupReq, groupAId).get()->status == 200, "DELETE /api/v1/user-groups/{id} soft-deletes group");
    check(roleCtrl.deleteTenantRole(roleReq, roleAId).get()->status == 200, "DELETE /api/v1/roles/{id} deletes unused role");

    // 6. Legacy tenant admin with empty role permissions still resolves '*' and accesses all 4 endpoints,
    // while a regular non-admin user without permissions gets 403.
    {
        Roles emptyAdminRole;
        emptyAdminRole.setId("55555555-5555-4555-8555-555555555555");
        emptyAdminRole.setTenantId(tenantA);
        emptyAdminRole.setName("Tenant administrator");
        emptyAdminRole.setPermissions("[]");
        CoroMapper<Roles>::rows.push_back(emptyAdminRole);

        Users legacyAdmin;
        legacyAdmin.setId("66666666-6666-4666-8666-666666666666");
        legacyAdmin.setTenantId(tenantA);
        legacyAdmin.setEmail("legacy-admin@acme.test");
        legacyAdmin.setUsername("legacy_admin");
        legacyAdmin.setIsHostAdminUser(false);
        legacyAdmin.setIsTenantAdminUser(true);
        legacyAdmin.setIsActive(true);
        legacyAdmin.setIsLockedOut(false);
        legacyAdmin.setIsDeleted(false);
        legacyAdmin.setRoles("[\"55555555-5555-4555-8555-555555555555\"]");
        CoroMapper<Users>::rows.push_back(legacyAdmin);

        auto auth = domain_services::PermissionService::resolveRequestAuthorization(
            legacyAdmin.getValueOfId(), tenantA, false, true).get();
        check(auth.authenticated && auth.permissions.count("*") == 1,
              "tenant admin with empty legacy role receives wildcard permission");

        auto legacyReq = makeReq(false, tenantA, legacyAdmin.getValueOfId(), {"*"});
        check(roleCtrl.listTenantPermissions(legacyReq).get()->status == 200, "tenant admin GET /api/v1/permissions");
        check(roleCtrl.listTenantRoles(legacyReq).get()->status == 200, "tenant admin GET /api/v1/roles");
        check(groupCtrl.listTenantUserGroups(legacyReq).get()->status == 200, "tenant admin GET /api/v1/user-groups");
        check(userCtrl.listTenantUsers(legacyReq).get()->status == 200, "tenant admin GET /api/v1/users");

        auto noPermReq = makeReq(false, tenantA, userAId, {});
        check(userCtrl.listTenantUsers(noPermReq).get()->status == 403, "unprivileged user still gets 403 on GET /api/v1/users");
    }

    CoroMapper<Roles>::rows.clear();
    CoroMapper<UserGroups>::rows.clear();
    CoroMapper<Users>::rows.clear();
    CoroMapper<Tenants>::rows.clear();
}
