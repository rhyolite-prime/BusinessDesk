#include "utils/TenantAuthLookup.h"
#include "PermissionService.h"
#include "Users.h"
#include "Roles.h"
#include "UserGroups.h"
#include "constants/TenantConstants.h"
#include <drogon/orm/CoroMapper.h>
#include <stdexcept>

namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;
using drogon_model::BusinessDesk::Users;
using drogon_model::BusinessDesk::UserGroups;
using drogon_model::BusinessDesk::Roles;

Criteria liveUser(const std::string &userId) {
    return Criteria(Users::Cols::_id, CompareOperator::EQ, userId) &&
        Criteria(Users::Cols::_is_deleted, CompareOperator::EQ, false) &&
        Criteria(Users::Cols::_is_active, CompareOperator::EQ, true) &&
        Criteria(Users::Cols::_is_locked_out, CompareOperator::EQ, false);
}

Json::Value array(const std::string &value) {
    if (value.empty()) return Json::Value(Json::arrayValue);
    Json::Value parsed;
    Json::Reader reader;
    if (!reader.parse(value, parsed) || !parsed.isArray())
        throw std::runtime_error("Invalid authorization data");
    return parsed;
}

std::string referenceId(const Json::Value &reference) {
    std::string id;
    if (reference.isString()) id = reference.asString();
    else if (reference.isObject() && reference["id"].isString()) id = reference["id"].asString();
    if (id.empty()) throw std::runtime_error("Invalid authorization reference");
    return id;
}

drogon::Task<std::unordered_set<std::string>> permissionsFor(const Users &user) {
    auto db = drogon::app().getDbClient();
    std::unordered_set<std::string> roleIds;
    for (const auto &reference : array(user.getValueOfRoles())) roleIds.insert(referenceId(reference));

    CoroMapper<UserGroups> groups(db);
    for (const auto &reference : array(user.getValueOfUserGroups())) {
        try {
            auto group = co_await groups.findOne(
                Criteria(UserGroups::Cols::_id, CompareOperator::EQ, referenceId(reference)) &&
                Criteria(UserGroups::Cols::_is_deleted, CompareOperator::EQ, false));
            const auto groupTenant = group.getValueOfTenantId();
            const auto userTenant = user.getValueOfTenantId();
            if (!groupTenant.empty()) {
                const bool hostUser = userTenant.empty() || userTenant == constants::kHostTenantId;
                const bool sameTenant = hostUser ? (groupTenant == constants::kHostTenantId) : (groupTenant == userTenant);
                if (!sameTenant) continue;
            }
            for (const auto &role : array(group.getValueOfRoles())) roleIds.insert(referenceId(role));
        } catch (const UnexpectedRows &) {
            // A removed/deleted membership grants nothing. Other DB failures must
            // propagate, never produce a partially resolved authorization result.
        }
    }

    std::unordered_set<std::string> permissions;
    if (!user.getValueOfIsHostAdminUser() && user.getValueOfIsTenantAdminUser() &&
        !user.getValueOfTenantId().empty() && user.getValueOfTenantId() != constants::kHostTenantId) {
        permissions.insert("*");
    }
    CoroMapper<Roles> roles(db);
    for (const auto &id : roleIds) {
        try {
            const auto scope = user.getValueOfTenantId().empty()
                ? Criteria(Roles::Cols::_tenant_id, CompareOperator::IsNull)
                : Criteria(Roles::Cols::_tenant_id, CompareOperator::EQ, user.getValueOfTenantId());
            // Roles has no is_deleted column in the current schema.
            auto role = co_await roles.findOne(Criteria(Roles::Cols::_id, CompareOperator::EQ, id) && scope);
            for (const auto &permission : array(role.getValueOfPermissions())) {
                if (!permission.isString() || permission.asString().empty())
                    throw std::runtime_error("Invalid authorization permission");
                permissions.insert(permission.asString());
            }
        } catch (const UnexpectedRows &) {
            // Missing or cross-tenant roles grant nothing.
        }
    }
    co_return permissions;
}

drogon::Task<RequestAuthorization> authorizeUser(const Users &user, bool enforceMfa = false, bool secondFactorVerified = false) {
    RequestAuthorization result;
    const auto tenantId = user.getValueOfTenantId();
    if (!tenantId.empty()) {
        try {
            const auto tenant = co_await utils::tenant_auth::findActive(drogon::app().getDbClient(), tenantId);
            if (!tenant) co_return result;
            if (enforceMfa && tenant->requireTwoFactorAuth && !secondFactorVerified) co_return result;
            result.accountId = tenant->accountId;
            result.tenantName = tenant->name;
        } catch (const UnexpectedRows &) { co_return result; }
    }
    result.permissions = co_await permissionsFor(user);
    result.userId = user.getValueOfId();
    result.tenantId = tenantId;
    result.userEmail = user.getValueOfEmail();
    result.username = user.getValueOfUsername().empty() ? user.getValueOfEmail() : user.getValueOfUsername();
    result.authenticated = true;
    co_return result;
}
}

drogon::Task<RequestAuthorization> PermissionService::resolveRequestAuthorization(
    std::string userId, std::string tenantId, bool host, bool secondFactorVerified) {
    if (userId.empty() || (!host && (tenantId.empty() || tenantId == constants::kHostTenantId)) ||
        (host && !tenantId.empty()))
        co_return RequestAuthorization{};
    auto criteria = liveUser(userId) && Criteria(Users::Cols::_is_host_admin_user, CompareOperator::EQ, host);
    if (host) {
        criteria = criteria && (Criteria(Users::Cols::_tenant_id, CompareOperator::IsNull) ||
            Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, std::string(constants::kHostTenantId)));
    } else criteria = criteria && Criteria(Users::Cols::_tenant_id, CompareOperator::EQ, tenantId);
    try {
        CoroMapper<Users> users(drogon::app().getDbClient());
        auto user = co_await users.findOne(criteria);
        co_return co_await authorizeUser(user, !host, secondFactorVerified);
    } catch (const UnexpectedRows &) { co_return RequestAuthorization{}; }
}

drogon::Task<std::unordered_set<std::string>> PermissionService::getUserPermissions(const std::string &userId) {
    try {
        CoroMapper<Users> users(drogon::app().getDbClient());
        auto user = co_await users.findOne(liveUser(userId));
        auto result = co_await authorizeUser(user);
        co_return result.permissions;
    } catch (const UnexpectedRows &) { co_return std::unordered_set<std::string>{}; }
}

bool PermissionService::hasPermission(const drogon::HttpRequestPtr &req, const std::string &requiredPermission) {
    if (!req || !req->attributes()->find("permissions")) return false;
    const auto &permissions = req->attributes()->get<std::unordered_set<std::string>>("permissions");
    return permissions.find("*") != permissions.end() ||
           permissions.find(requiredPermission) != permissions.end();
}

Json::Value PermissionService::getAllPermissionGroups() {
    const auto config = drogon::app().getCustomConfig();
    if (config.isMember("PermissionGroups") && config["PermissionGroups"].isArray() && !config["PermissionGroups"].empty()) {
        return config["PermissionGroups"];
    }
    auto makePerm = [](const char *sys, const char *friendly, const char *desc) {
        Json::Value p(Json::objectValue);
        p["systemName"] = sys;
        p["friendlyName"] = friendly;
        p["description"] = desc;
        return p;
    };
    auto makeGroup = [](const char *sys, const char *friendly, const char *desc, std::initializer_list<Json::Value> subs) {
        Json::Value g(Json::objectValue);
        g["systemName"] = sys;
        g["friendlyName"] = friendly;
        g["description"] = desc;
        Json::Value arr(Json::arrayValue);
        for (const auto &s : subs) arr.append(s);
        g["subPermissions"] = arr;
        return g;
    };
    Json::Value defaults(Json::arrayValue);
    defaults.append(makeGroup("user_management.manage", "User Management & Access Control",
        "Manage system roles, hierarchical user groups, and staff user accounts.", {
        makePerm("user_management.roles.view", "View Roles", "Browse roles and inspect assigned permission policies."),
        makePerm("user_management.roles.create", "Create Roles", "Define new system roles and assign modular permissions."),
        makePerm("user_management.roles.update", "Update Roles", "Modify existing role metadata and security permissions."),
        makePerm("user_management.roles.delete", "Delete Roles", "Remove unused roles from the workspace."),
        makePerm("user_management.user_groups.view", "View User Groups", "Browse organizational user groups and role mappings."),
        makePerm("user_management.user_groups.create", "Create User Groups", "Create functional teams and parent-child group trees."),
        makePerm("user_management.user_groups.update", "Update User Groups", "Update group hierarchy and assigned security roles."),
        makePerm("user_management.user_groups.delete", "Delete User Groups", "Archive leaf user groups with no active child groups."),
        makePerm("user_management.users.view", "View Users", "View staff accounts, group memberships, roles, and statuses."),
        makePerm("user_management.users.create", "Create Users", "Create staff accounts and assign groups or direct roles."),
        makePerm("user_management.users.update", "Update Users", "Edit user profiles, active status, groups, and roles."),
        makePerm("user_management.users.delete", "Delete Users", "Deactivate and soft-delete staff user accounts."),
    }));
    defaults.append(makeGroup("gl.manage", "General Ledger & Chart of Accounts",
        "Configure accounting units, chart of accounts, controls, and fiscal periods.", {
        makePerm("gl.accounts.view", "View Chart of Accounts", "Inspect account groups, controls, and GL detail accounts."),
        makePerm("gl.accounts.create", "Create GL Accounts", "Add account controls and detail ledger accounts."),
        makePerm("gl.accounts.update", "Update GL Accounts", "Modify GL account configuration and active status."),
        makePerm("gl.accounts.delete", "Delete GL Accounts", "Archive unused chart of account entries."),
        makePerm("gl.accounting_units.manage", "Manage Accounting Units", "Configure branches, base currencies, and fiscal calendar."),
        makePerm("gl.accounting_periods.manage", "Manage Accounting Periods", "Open, close, and lock fiscal accounting periods."),
    }));
    defaults.append(makeGroup("journals.manage", "Journals & Ledger Postings",
        "Draft, validate, review, and post multi-line general ledger journal batches.", {
        makePerm("journals.view", "View Journal History", "Browse posted and draft journal entries and audit trails."),
        makePerm("journals.create", "Create Journal Entries", "Draft and validate multi-currency journal batches."),
        makePerm("journals.post", "Post Journal Entries", "Approve and post balanced journals to the ledger."),
        makePerm("journals.delete", "Delete Draft Journals", "Remove unposted draft journal batches."),
    }));
    defaults.append(makeGroup("vouchers.manage", "Vouchers, Payables & Withholding",
        "Manage supplier payments, employee advances, customer receipts, and WHT/VAT settlements.", {
        makePerm("vouchers.view", "View Vouchers & Registers", "Inspect voucher history and unpaid/paid withholding registers."),
        makePerm("vouchers.create", "Create Vouchers", "Prepare payment, receipt, and withholding vouchers."),
        makePerm("vouchers.post", "Post & Settle Vouchers", "Approve, post, and settle voucher obligations."),
        makePerm("vouchers.withholding.manage", "Manage Withholding Vouchers", "Generate WHT and VAT withholding payment vouchers."),
    }));
    defaults.append(makeGroup("treasury.manage", "Banking, Budgets, Imprest & Petty Cash",
        "Control bank accounts, budgets, accountable imprests, and petty cash.", {
        makePerm("bank_accounts.manage", "Manage Bank Accounts", "Configure bank GL links and reconciliation accounts."),
        makePerm("budgets.manage", "Manage Budgets", "Create and adjust departmental and annual budgets."),
        makePerm("imprest.manage", "Manage Accountable Imprest", "Issue, retire, refund, and write off staff imprests."),
        makePerm("petty_cash.manage", "Manage Petty Cash", "Record petty cash transactions and manage recipients."),
    }));
    defaults.append(makeGroup("shared_config.manage", "Shared Configuration & Master Data",
        "Maintain company profile, cost centers, parties, currencies, and numbering.", {
        makePerm("shared_config.company_profile.manage", "Manage Company Profile", "Update organization details, logo, and default currency."),
        makePerm("shared_config.cost_centers.manage", "Manage Cost Centers", "Organize hierarchical cost centers and departments."),
        makePerm("shared_config.parties.manage", "Manage Customers, Suppliers & Employees", "Maintain customer, supplier, and employee directories."),
        makePerm("shared_config.system_numbers.manage", "Manage System Numbers", "Configure document numbering patterns and sequences."),
    }));
    defaults.append(makeGroup("reports.manage", "Financial Reports & Settings",
        "Generate financial statements, export audit reports, and manage workspace preferences.", {
        makePerm("reports.financial.view", "View Financial Reports", "Run trial balance, income statement, and balance sheet."),
        makePerm("reports.export", "Export Financial Reports", "Download financial and audit statements as CSV or PDF."),
        makePerm("settings.preferences.manage", "Manage Preferences", "Configure tenant accounting and localization preferences."),
        makePerm("settings.account.view", "View Account & Subscription", "Inspect active module subscriptions and billing details."),
    }));
    return defaults;
}
}
