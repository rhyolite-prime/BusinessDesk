#include "EmployeeService.h"
#include "EmployeeFields.h"
#include "constants/TenantConstants.h"
#include "domain_services/permissions/PermissionService.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <unordered_set>

namespace business_desk::domain_services {
namespace {
using drogon::orm::DbClientPtr;
using employee_fields::fields;

dto::BaseApiResponse fail(const char *code, const std::string &message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}

bool uuid(const std::string &s) {
  static const std::regex re(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, re) &&
         s != "00000000-0000-0000-0000-000000000000";
}

std::string trim(const std::string &s) {
  const auto a = s.find_first_not_of(" \t\r\n");
  const auto b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool text(const std::string &s, unsigned max) {
  return s.find('\0') == std::string::npos &&
         std::count_if(s.begin(), s.end(), [](unsigned char c) {
           return (c & 0xc0) != 0x80;
         }) <= max;
}

bool date(const std::string &s) {
  if (!std::regex_match(s, std::regex(R"(^[12][0-9]{3}-[0-9]{2}-[0-9]{2}$)")))
    return false;
  const int y = std::stoi(s.substr(0, 4));
  const int m = std::stoi(s.substr(5, 2));
  const int d = std::stoi(s.substr(8, 2));
  return y >= 1900 &&
         std::chrono::year_month_day{std::chrono::year{y},
                                     std::chrono::month{unsigned(m)},
                                     std::chrono::day{unsigned(d)}}
             .ok();
}

std::string validate(Json::Value &b, bool update) {
  if (!b.isObject())
    return "Expected an employee object.";
  std::set<std::string> allowed;
  for (const auto &f : fields)
    allowed.insert(f.key);
  allowed.insert("accountingUnitId");
  if (update)
    allowed.insert("version");
  for (const auto &key : b.getMemberNames())
    if (!allowed.count(key))
      return "Unknown or server-owned field: " + key;
  if (!b.isMember("accountingUnitId") || !b["accountingUnitId"].isString() ||
      !uuid(trim(b["accountingUnitId"].asString())))
    return "accountingUnitId: select the active business.";
  auto unit = trim(b["accountingUnitId"].asString());
  std::transform(unit.begin(), unit.end(), unit.begin(), [](unsigned char c) {
    return std::tolower(c);
  });
  b["accountingUnitId"] = unit;
  if (update &&
      (!b["version"].isInt() || b["version"].asInt() < 1 ||
       b["version"].asInt() == 2147483647))
    return "A valid record version is required.";

  // A blank identifier on create is an explicit request for server allocation.
  // Updates remain full replacements and must retain/supply the existing ID.
  if (!update &&
      (!b.isMember("employeeIdentifier") || b["employeeIdentifier"].isNull() ||
       (b["employeeIdentifier"].isString() &&
        trim(b["employeeIdentifier"].asString()).empty()))) {
    b["employeeIdentifier"] = "";
  }

  for (const auto &f : fields) {
    const std::string key = f.key, kind = f.kind;
    auto &v = b[key];
    if (kind == "uuid" && !f.required &&
        (v.isNull() || (v.isString() && trim(v.asString()).empty()))) {
      v = Json::nullValue;
      continue;
    }
    if (kind == "array") {
      if (v.isNull())
        v = Json::arrayValue;
      if (!v.isArray() || v.size() > 50)
        return key + ": use up to 50 text items.";
      for (auto &item : v) {
        if (!item.isString())
          return key + ": text items required.";
        const auto s = trim(item.asString());
        if (s.empty() || !text(s, 200))
          return key + ": items must contain 1-200 characters.";
        item = s;
      }
      continue;
    }
    if (kind == "int") {
      if (v.isNull())
        v = 0;
      if (!v.isInt() || v.asInt() < 0 || v.asInt() > 366)
        return key + ": invalid integer range.";
      continue;
    }
    if (kind == "decimal") {
      if (v.isNull())
        v = "0";
      if (!v.isString())
        return key + ": use an exact non-negative decimal string.";
      auto s = trim(v.asString());
      const std::string pattern =
          key == "medicalExpensesLimit"
              ? R"(^(0|[1-9][0-9]{0,13})(\.[0-9]{1,6})?$)"
              : R"(^(0|[1-9][0-9]{0,3})(\.[0-9]{1,3})?$)";
      if (!std::regex_match(s, std::regex(pattern)))
        return key + ": invalid decimal precision.";
      if ((key == "height" && std::stod(s) > 3) ||
          (key == "weight" && std::stod(s) > 1000))
        return key + ": value is out of range.";
      v = s;
      continue;
    }
    if (kind == "text" && !f.required && v.isNull())
      v = "";
    if (!v.isString())
      return key + ": text is required.";
    auto s = trim(v.asString());
    if (key == "employeeIdentifier" && !update && s.empty()) {
      // The service allocates this value transactionally after all references
      // have been validated. An empty create value is therefore valid here.
      v = "";
      continue;
    }
    if (kind == "uuid") {
      if (!uuid(s))
        return key + ": a live setup UUID is required.";
      std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return std::tolower(c);
      });
    } else if (kind == "date") {
      if (!date(s))
        return key + ": use a valid ISO date (1900-2999).";
    } else {
      if (!text(s, f.max) || (f.required && s.empty()))
        return key + ": check required text and maximum length.";
      if ((key == "personalEmail" || key == "companyEmail") && !s.empty() &&
          !std::regex_match(s, std::regex(R"(^[^\s@]+@[^\s@]+\.[^\s@]+$)")))
        return key + ": invalid email address.";
      if (key == "employeePhoto" && !s.empty() &&
          !(s.starts_with("/") && !s.starts_with("//")) &&
          !s.starts_with("https://"))
        return "employeePhoto: use a relative path or HTTPS URL.";
    }
    // A manually supplied identifier remains supported for older API clients;
    // the employee form sends blank and uses the system-number allocator.
    if (key == "employeeIdentifier" && update && s.empty())
      return key + ": Employee ID is required.";
    v = s;
  }
  if (b["dateAppointed"].asString() < b["dateOfBirth"].asString())
    return "Date appointed cannot precede date of birth.";
  const auto today = std::chrono::year_month_day(
      std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
  const auto dob = b["dateOfBirth"].asString();
  if (std::chrono::year_month_day{
          std::chrono::year{std::stoi(dob.substr(0, 4))},
          std::chrono::month{unsigned(std::stoi(dob.substr(5, 2)))},
          std::chrono::day{unsigned(std::stoi(dob.substr(8, 2)))}} > today)
    return "Date of birth cannot be in the future.";
  return {};
}

Json::Value parse(const std::string &s) {
  Json::Value v;
  Json::Reader r;
  if (!r.parse(s, v))
    throw std::runtime_error("Invalid database JSON");
  return v;
}

// Resolve a setup name inside the selected tenant and business. Table names
// are internal constants, never request input.
drogon::Task<std::string> referenceName(DbClientPtr db, const std::string &table,
                                        const std::string &tenant,
                                        const std::string &unit,
                                        const std::string &id,
                                        const std::string &gradeId = {}) {
  const std::string label = gradeId.empty() ? "name" : "notch";
  std::string sql = "SELECT " + label + " FROM " + table +
                    " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3 "
                    "AND is_deleted=false";
  if (!gradeId.empty())
    sql += " AND salary_grade_id=$4";
  if (gradeId.empty()) {
    auto rows = co_await db->execSqlCoro(sql, tenant, unit, id);
    if (rows.empty())
      co_return "";
    co_return rows[0][label].as<std::string>();
  }
  auto rows = co_await db->execSqlCoro(sql, tenant, unit, id, gradeId);
  if (rows.empty())
    co_return "";
  co_return rows[0][label].as<std::string>();
}

// Validate supplied references before allocating an Employee ID. The derived
// names are written to the existing compatibility columns; clients never submit them.
drogon::Task<std::string> resolveReferences(DbClientPtr db, Json::Value &b,
                                            const utils::AuditIdentity &who,
                                            const std::string &unit) {
  struct Reference {
    const char *key;
    const char *table;
    const char *nameKey;
    const char *label;
  };
  static const Reference references[] = {
      {"departmentId", "core_departments", "departmentName", "department"},
      {"categoryId", "pay_employee_categories", "categoryName", "category"},
      {"salaryGradeId", "pay_salary_grades", "salaryGradeName", "salary grade"},
      {"rankId", "pay_employee_ranks", "rankName", "rank"},
  };
  const auto unassigned = [](const Json::Value &value) {
    return value.isNull() ||
           (value.isString() && trim(value.asString()).empty());
  };
  for (const auto &reference : references) {
    if (unassigned(b[reference.key])) {
      // The compatibility name columns are non-nullable; an unassigned
      // reference therefore has an empty derived name and a NULL UUID.
      b[reference.nameKey] = "";
      continue;
    }
    const auto name = co_await referenceName(
        db, reference.table, who.tenantId, unit, b[reference.key].asString());
    if (name.empty())
      co_return std::string(reference.key) +
             ": select a live " + reference.label +
             " in the selected business.";
    b[reference.nameKey] = name;
  }
  if (unassigned(b["salaryNotchId"])) {
    b["salaryNotchName"] = "";
  } else {
    if (unassigned(b["salaryGradeId"]))
      co_return "salaryNotchId: select a salary grade before choosing a notch.";
    const auto notch = co_await referenceName(
        db, "pay_salary_notches", who.tenantId, unit,
        b["salaryNotchId"].asString(), b["salaryGradeId"].asString());
    if (notch.empty())
      co_return "salaryNotchId: select a notch belonging to the selected salary grade "
                "in the selected business.";
    b["salaryNotchName"] = notch;
  }

  if (b["status"].isNull() || b["status"].asString().empty()) {
    b["statusName"] = "";
  } else {
    const auto status = co_await referenceName(
        db, "pay_employee_statuses", who.tenantId, unit,
        b["status"].asString());
    if (status.empty())
      co_return "status: select a live employee status in the selected business.";
    b["statusName"] = status;
  }
  co_return "";
}

struct NumberFormat {
  std::string value;
  std::string error;
};

template <typename Row>
NumberFormat formatEmployeeNumber(const Row &number, int64_t counter) {
  if (counter < 1 || counter > 2147483647)
    return {"", "Employee numbering is exhausted."};
  const auto padding = number["padding"].template as<int>();
  if (padding < 0 || padding > 18)
    return {"", "Invalid employee-number padding."};
  auto digits = std::to_string(counter);
  if (digits.size() < static_cast<size_t>(padding))
    digits.insert(0, padding - digits.size(), '0');
  const auto pattern = number["format_pattern"].template as<std::string>();
  std::string formatted;
  int numberTokens = 0;
  for (size_t i = 0; i < pattern.size();) {
    if (pattern[i] == '{') {
      const auto end = pattern.find('}', i);
      if (end == std::string::npos)
        return {"", "Invalid employee-number format."};
      const auto token = pattern.substr(i, end - i + 1);
      if (token == "{NO}") {
        formatted += digits;
        ++numberTokens;
      } else if (token == "{PREFIX}") {
        formatted += number["prefix"].template as<std::string>();
      } else if (token == "{SUFFIX}") {
        formatted += number["suffix"].template as<std::string>();
      } else {
        return {"", "Invalid employee-number format token."};
      }
      i = end + 1;
    } else {
      if (pattern[i] == '}')
        return {"", "Invalid employee-number format."};
      formatted += pattern[i++];
    }
  }
  formatted = trim(formatted);
  if (numberTokens != 1 || formatted.empty() || !text(formatted, 20) ||
      formatted.find('\0') != std::string::npos)
    return {"", "Employee ID must use {NO} once and fit 20 characters."};
  return {formatted, {}};
}

drogon::Task<int64_t> reserveEmployeeCounter(DbClientPtr db,
                                             const std::string &tenant,
                                             const std::string &unit,
                                             const std::string &systemNumberId,
                                             const std::string &user) {
  // Idempotently initialize a business counter from the tenant high-water mark.
  co_await db->execSqlCoro(
      "INSERT INTO core_unit_system_counters "
      "(tenant_id,accounting_unit_id,system_number_id,last_no,created_by,updated_by) "
      "SELECT $1::uuid,$2::uuid,$3::uuid,s.last_no,$4::uuid,$4::uuid "
      "FROM core_system_numbers s WHERE s.id=$3::uuid "
      "ON CONFLICT (tenant_id,accounting_unit_id,system_number_id) DO NOTHING",
      tenant, unit, systemNumberId, user);
  auto rows = co_await db->execSqlCoro(
      "UPDATE core_unit_system_counters SET last_no=last_no+1,updated_at=now(),"
      "updated_by=$4::uuid WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid "
      "AND system_number_id=$3::uuid AND last_no<2147483647 RETURNING last_no",
      tenant, unit, systemNumberId, user);
  if (rows.empty())
    co_return -1;
  const auto next = rows[0]["last_no"].as<int64_t>();
  co_await db->execSqlCoro(
      "UPDATE core_system_numbers SET last_no=GREATEST(last_no,$2::int),"
      "last_modified_at=now(),last_modified_by_user_id=$3::uuid WHERE id=$1::uuid",
      systemNumberId, static_cast<int>(next), user);
  co_return next;
}

// Preview and allocation share the configured format and collision rules. The
// preview never inserts/increments a counter; allocation runs in the create
// transaction and rolls back if the employee insert fails.
drogon::Task<dto::BaseApiResponse> employeeNumber(DbClientPtr db,
                                                  const utils::AuditIdentity &who,
                                                  const std::string &unit,
                                                  bool reserve) {
  auto ready = co_await db->execSqlCoro(
      "SELECT to_regclass('core_system_numbers') IS NOT NULL AND "
      "to_regclass('core_unit_system_counters') IS NOT NULL AND "
      "to_regclass('hr_employee_biodata') IS NOT NULL AS ready");
  if (ready.empty() || !ready[0]["ready"].as<bool>())
    co_return fail("employee_numbering",
                   "Apply the employee system-number schema before creating employees.");
  auto numbers = co_await db->execSqlCoro(
      "SELECT id,prefix,suffix,format_pattern,padding,last_no FROM core_system_numbers "
      "WHERE tenant_id=$1 AND module_id=9 AND lower(key)='employee-id' AND "
      "is_deleted=false "
      "ORDER BY id" + std::string(reserve ? " FOR UPDATE" : ""),
      who.tenantId);
  if (numbers.size() != 1)
    co_return fail("employee_numbering",
                   "Configure exactly one live employee-id entry in tenant System numbers.");
  const auto &number = numbers.front();
  const auto systemNumberId = number["id"].as<std::string>();

  if (reserve) {
    // Validate the format before consuming the first counter value.
    const auto initialLast = number["last_no"].as<int64_t>();
    const auto initial = formatEmployeeNumber(number, initialLast + 1);
    if (!initial.error.empty())
      co_return fail("employee_numbering", initial.error);
    for (int attempt = 0; attempt < 10000; ++attempt) {
      const auto next = co_await reserveEmployeeCounter(
          db, who.tenantId, unit, systemNumberId, who.userId);
      if (next < 0)
        co_return fail("employee_numbering", "Employee numbering is exhausted.");
      const auto formatted = formatEmployeeNumber(number, next);
      if (!formatted.error.empty())
        co_return fail("employee_numbering", formatted.error);
      auto reserved = co_await db->execSqlCoro(
          "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 AND "
          "accounting_unit_id=$3 AND lower(btrim(employee_identifier))=lower($2) "
          "LIMIT 1",
          who.tenantId, formatted.value, unit);
      if (reserved.empty()) {
        dto::BaseApiResponse result;
        result.success = true;
        result.result["employeeIdentifier"] = formatted.value;
        result.result["sequenceId"] = systemNumberId;
        result.result["nextNo"] = Json::Int64(next);
        co_return result;
      }
    }
    co_return fail("employee_numbering",
                   "No available Employee ID within the search limit. Check the counter.");
  }

  auto counters = co_await db->execSqlCoro(
      "SELECT last_no FROM core_unit_system_counters WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND system_number_id=$3",
      who.tenantId, unit, systemNumberId);
  const auto last = counters.empty() ? number["last_no"].as<int64_t>()
                                     : counters[0]["last_no"].as<int64_t>();
  if (last < 0 || last >= 2147483647)
    co_return fail("employee_numbering", "Employee numbering is exhausted or invalid.");
  const auto limit = last > 2147483647 - 10000 ? 2147483647 : last + 10000;
  for (int64_t next = last + 1; next <= limit; ++next) {
    const auto formatted = formatEmployeeNumber(number, next);
    if (!formatted.error.empty())
      co_return fail("employee_numbering", formatted.error);
    auto reserved = co_await db->execSqlCoro(
        "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 AND "
        "accounting_unit_id=$3 AND lower(btrim(employee_identifier))=lower($2) "
        "LIMIT 1",
        who.tenantId, formatted.value, unit);
    if (reserved.empty()) {
      dto::BaseApiResponse result;
      result.success = true;
      result.result["employeeIdentifier"] = formatted.value;
      co_return result;
    }
  }
  co_return fail("employee_numbering",
                 "No available Employee ID within the search limit. Check the counter.");
}

std::string catalogName(const char *alias, const char *table,
                        const char *idColumn, const char *storedColumn,
                        const char *labelColumn = "name") {
  const std::string a = alias, t = table;
  return "COALESCE((SELECT " + a + "." + labelColumn + " FROM " + t + " " + a +
         " WHERE " + a + ".tenant_id=e.tenant_id AND " + a +
         ".accounting_unit_id=e.accounting_unit_id AND " + a + ".id=e." +
         idColumn + " AND " + a + ".is_deleted=false),e." + storedColumn +
         ",'')";
}

std::string select(bool full) {
  std::string expr = "jsonb_build_object(";
  bool first = true;
  auto add = [&](const std::string &key, const std::string &value) {
    if (!first)
      expr += ",";
    expr += "'" + key + "'," + value;
    first = false;
  };
  add("id", "e.id");
  add("version", "e.version");
  add("accountingUnitId", "e.accounting_unit_id");
  const std::set<std::string> summary{
      "employeeIdentifier", "firstName", "otherName", "lastName", "status"};
  for (const auto &f : fields) {
    if (!full && !summary.count(f.key))
      continue;
    add(f.key, "e." + std::string(f.column) +
                   (std::string(f.kind) == "decimal" ? "::text" : ""));
  }
  // Names are derived from live setup rows on reads as well as writes. Stored
  // names remain a fallback for legacy rows whose references are not mapped.
  add("departmentName",
      catalogName("d", "core_departments", "department_id", "department_name"));
  add("categoryName", catalogName("c", "pay_employee_categories", "category_id",
                                  "category_name"));
  add("statusName",
      "COALESCE((SELECT s.name FROM pay_employee_statuses s WHERE "
      "s.tenant_id=e.tenant_id AND s.accounting_unit_id=e.accounting_unit_id "
      "AND s.id=e.status AND s.is_deleted=false),'')");
  if (full) {
    add("salaryGradeName",
        catalogName("g", "pay_salary_grades", "salary_grade_id",
                    "salary_grade_name"));
    add("salaryNotchName",
        catalogName("n", "pay_salary_notches", "salary_notch_id",
                    "salary_notch_name", "notch"));
    add("rankName", catalogName("r", "pay_employee_ranks", "rank_id", "rank_name"));
    add("createdAt", "e.created_at");
    add("createdByUserId", "e.created_by_user_id");
    add("lastModifiedAt", "e.last_modified_at");
    add("lastModifiedByUserId", "e.last_modified_by_user_id");
  }
  expr += ")";
  return "SELECT (" + expr + ")::text AS record FROM hr_employee_biodata e";
}

drogon::Task<dto::BaseApiResponse> run(DbClientPtr db, std::string op,
                                       std::string id, Json::Value b, int page,
                                       int size, std::string query,
                                       utils::AuditIdentity who) {
  const bool write = op == "create" || op == "update" || op == "delete";
  const bool preview = op == "next-number";
  if (write) {
    co_await db->execSqlCoro("SET LOCAL lock_timeout='5s'");
    co_await db->execSqlCoro("SET LOCAL statement_timeout='15s'");
  }
  const std::string actorSql =
      "SELECT u.is_tenant_admin_user FROM users u JOIN tenants t ON "
      "t.id=u.tenant_id AND t.is_deleted=false AND t.is_active=true WHERE "
      "u.id=$1 AND u.tenant_id=$2 AND u.is_deleted=false AND u.is_active=true "
      "AND u.is_locked_out=false AND u.is_host_admin_user=false" +
      std::string(write ? " FOR SHARE OF u,t" : "");
  auto actor = co_await db->execSqlCoro(actorSql, who.userId, who.tenantId);
  if (actor.empty())
    co_return fail("forbidden", "A live tenant user is required.");

  bool canWrite = actor[0]["is_tenant_admin_user"].as<bool>();
  std::unordered_set<std::string> grants;
  if (!canWrite && op != "options") {
    grants = co_await PermissionService::getUserPermissions(who.userId);
    canWrite = grants.count("*") || grants.count("employees.manage") ||
               grants.count("employees.write");
  }
  if (preview && !canWrite)
    co_return fail("forbidden",
                   "Employee write permission is required to preview an Employee ID.");
  if (op != "options" && !preview && !canWrite) {
    if (write || !grants.count("employees.read"))
      co_return fail("forbidden", "Employee biodata permission or tenant "
                                  "administrator access required.");
  }

  const std::string unit = b.get("accountingUnitId", "").asString();
  if (!uuid(unit))
    co_return fail("validation_error", "Accounting unit scope is required.");
  if (!co_await unit_guard::activeUnitOwned(db, who.tenantId, unit, who.userId))
    co_return fail("forbidden",
                   "The selected business is not available to this user.");
  if (preview) {
    auto result = co_await employeeNumber(db, who, unit, false);
    co_return result;
  }

  dto::BaseApiResponse r;
  const int64_t limit = size, offset = (int64_t(page) - 1) * size;
  if (op == "list" || op == "options") {
    const std::string filter =
        " WHERE e.tenant_id=$1 AND e.accounting_unit_id=$3 AND "
        "e.is_deleted=false AND "
        "(strpos(lower(e.employee_identifier),lower($2))>0 OR "
        "strpos(lower(concat_ws(' ',e.first_name,NULLIF(e.other_name,''),e.last_name)),lower($2))>0 OR "
        "strpos(lower(e.department_name),lower($2))>0)";
    auto totals = co_await db->execSqlCoro(
        "SELECT count(*) AS total FROM hr_employee_biodata e" + filter,
        who.tenantId, query, unit);
    const std::string projection =
        op == "options"
            ? R"sql(SELECT jsonb_build_object(
                'id',e.id,'employeeIdentifier',e.employee_identifier,
                'name',concat_ws(' ',e.first_name,NULLIF(e.other_name,''),e.last_name),
                'status',e.status,
                'statusName',COALESCE((SELECT s.name FROM pay_employee_statuses s
                  WHERE s.tenant_id=e.tenant_id
                    AND s.accounting_unit_id=e.accounting_unit_id
                    AND s.id=e.status AND s.is_deleted=false),'')
                ,'accountingUnitId',e.accounting_unit_id)::text AS record
                FROM hr_employee_biodata e)sql"
            : select(false);
    auto rows = co_await db->execSqlCoro(
        projection + filter +
            " ORDER BY lower(e.last_name),lower(e.first_name),e.id LIMIT "
            "$4::bigint OFFSET $5::bigint",
        who.tenantId, query, unit, limit, offset);
    if (op == "list")
      r.result["capabilities"]["canWrite"] = canWrite;
    r.result["data"] = Json::arrayValue;
    for (const auto &row : rows)
      r.result["data"].append(parse(row["record"].as<std::string>()));
    r.result["totalCount"] = Json::Int64(totals[0]["total"].as<int64_t>());
  } else if (op == "get") {
    auto rows = co_await db->execSqlCoro(
        select(true) +
            " WHERE e.tenant_id=$1 AND e.id=$2 AND e.accounting_unit_id=$3 AND "
            "e.is_deleted=false",
        who.tenantId, id, unit);
    if (rows.empty())
      co_return fail("not_found", "Employee not found.");
    r.result = parse(rows[0]["record"].as<std::string>());
  } else {
    if (op != "create") {
      auto current = co_await db->execSqlCoro(
          "SELECT version,employee_identifier FROM hr_employee_biodata WHERE "
          "tenant_id=$1 AND id=$2 AND accounting_unit_id=$3 AND "
          "is_deleted=false FOR UPDATE",
          who.tenantId, id, unit);
      if (current.empty())
        co_return fail("not_found", "Employee not found.");
      if (current[0]["version"].as<int>() != b["version"].asInt())
        co_return fail("conflict", "Employee changed. Reload before saving.");
      if (op == "delete" ||
          current[0]["employee_identifier"].as<std::string>() !=
              b["employeeIdentifier"].asString()) {
        auto used = co_await db->execSqlCoro(
            "SELECT id FROM gl_payment_vouchers WHERE tenant_id=$1 AND "
            "employee_id=$2 AND is_deleted=false UNION ALL SELECT id FROM "
            "gl_imprests WHERE tenant_id=$1 AND employee_id=$2 AND "
            "is_deleted=false LIMIT 1",
            who.tenantId, id);
        if (!used.empty())
          co_return fail("conflict",
                         "A live voucher or imprest prevents deleting this "
                         "employee or changing the identifier.");
      }
    }
    if (op == "delete") {
      co_await db->execSqlCoro(
          "UPDATE hr_employee_biodata SET is_deleted=true,deleted_at=now(),"
          "deleted_by_user_id=$3,last_modified_at=now(),last_modified_by_user_id=$3,"
          "version=version+1 WHERE tenant_id=$1 AND id=$2 AND accounting_unit_id=$4 "
          "AND is_deleted=false",
          who.tenantId, id, who.userId, unit);
      r.result["id"] = id;
    } else {
      // Names are derived only after every selected setup row has been proven
      // to belong to this tenant/business. No public userId is accepted here;
      // updates omit user_id from the assignment list, preserving the HR link.
      const auto referenceError = co_await resolveReferences(db, b, who, unit);
      if (!referenceError.empty())
        co_return fail("validation_error", referenceError);
      const bool automatic = op == "create" && b["employeeIdentifier"].asString().empty();
      if (automatic) {
        auto allocated = co_await employeeNumber(db, who, unit, true);
        if (!allocated.success)
          co_return allocated;
        b["employeeIdentifier"] = allocated.result["employeeIdentifier"];
      }

      Json::Value record;
      std::string columns, values, assignments;
      for (const auto &f : fields) {
        record[f.column] = b[f.key];
        if (!columns.empty()) {
          columns += ",";
          values += ",";
          assignments += ",";
        }
        columns += f.column;
        values += "p." + std::string(f.column);
        assignments += std::string(f.column) + "=p." + f.column;
      }
      for (const auto &[column, key] :
           std::vector<std::pair<std::string, std::string>>{
               {"department_name", "departmentName"},
               {"category_name", "categoryName"},
               {"salary_grade_name", "salaryGradeName"},
               {"salary_notch_name", "salaryNotchName"},
               {"rank_name", "rankName"}}) {
        record[column] = b[key];
        columns += "," + column;
        values += ",p." + column;
        assignments += "," + column + "=p." + column;
      }
      record["accounting_unit_id"] = unit;
      columns += ",accounting_unit_id";
      values += ",p.accounting_unit_id";
      const std::string payload =
          Json::writeString(Json::StreamWriterBuilder{}, record);
      if (op == "create") {
        auto inserted = co_await db->execSqlCoro(
            "INSERT INTO hr_employee_biodata(tenant_id,created_by_user_id," +
                columns + ") SELECT $1::uuid,$2::uuid," + values +
                " FROM jsonb_populate_record(NULL::hr_employee_biodata,$3::jsonb) p "
                "RETURNING id",
            who.tenantId, who.userId, payload);
        if (inserted.empty())
          co_return fail("database_error", "Employee could not be created.");
        id = inserted[0]["id"].as<std::string>();
      } else {
        co_await db->execSqlCoro(
            "UPDATE hr_employee_biodata e SET " + assignments +
                ",last_modified_at=now(),last_modified_by_user_id=$3,version=e.version+1 "
                "FROM jsonb_populate_record(NULL::hr_employee_biodata,$4::jsonb) p "
                "WHERE e.tenant_id=$1 AND e.id=$2 AND e.accounting_unit_id=$5 "
                "AND e.is_deleted=false",
            who.tenantId, id, who.userId, payload, unit);
      }
      auto saved = co_await db->execSqlCoro(
          select(true) +
              " WHERE e.tenant_id=$1 AND e.id=$2 AND e.accounting_unit_id=$3 "
              "AND e.is_deleted=false",
          who.tenantId, id, unit);
      if (saved.empty())
        co_return fail("database_error", "Employee could not be reloaded.");
      r.result = parse(saved[0]["record"].as<std::string>());
    }
  }
  r.success = true;
  co_return r;
}
} // namespace

drogon::Task<dto::BaseApiResponse>
EmployeeService::execute(std::string op, std::string id, Json::Value body,
                         int page, int size, std::string query,
                         utils::AuditIdentity who) {
  if (!uuid(who.tenantId) || !uuid(who.userId) ||
      who.tenantId == constants::kHostTenantId)
    co_return fail("unauthorized", "Tenant sign-in required.");
  const std::set<std::string> ops{"list",   "get",    "options", "next-number",
                                  "create", "update", "delete"};
  if (!ops.count(op) || page < 1 || page > 1000000 || size < 1 || size > 100 ||
      !text(query, 200) ||
      ((op == "get" || op == "update" || op == "delete") && !uuid(id)))
    co_return fail("validation_error",
                   "Invalid operation, ID, paging or search.");
  if (op == "next-number") {
    if (!body.isObject())
      co_return fail("validation_error", "Expected an accounting unit.");
    for (const auto &key : body.getMemberNames())
      if (key != "accountingUnitId")
        co_return fail("validation_error", "Unknown or server-owned field: " + key);
  }
  if (op == "create" || op == "update") {
    const auto error = validate(body, op == "update");
    if (!error.empty())
      co_return fail("validation_error", error);
  }
  const auto deleteShape =
      body.isObject() &&
      (body.getMemberNames() == std::vector<std::string>{"version"} ||
       body.getMemberNames() ==
           std::vector<std::string>{"accountingUnitId", "version"});
  if (op == "delete" &&
      (!deleteShape || !body["version"].isInt() || body["version"].asInt() < 1 ||
       body["version"].asInt() == 2147483647))
    co_return fail("validation_error", "A record version is required to delete.");
  try {
    auto db = drogon::app().getDbClient();
    if (op == "get" || op == "list" || op == "options" ||
        op == "next-number")
      co_return co_await run(db, op, id, body, page, size, query, who);
    auto tx = co_await db->newTransactionCoro();
    dto::BaseApiResponse result;
    try {
      result = co_await run(tx, op, id, body, page, size, query, who);
    } catch (...) {
      tx->rollback();
      throw;
    }
    if (!result.success) {
      tx->rollback();
      co_return result;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit employee changes.");
    co_return result;
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict",
                   "Employee identifier is reserved or a setup reference conflicts.");
  } catch (const std::exception &) {
    co_return fail("database_error",
                   "Employee service unavailable. Verify migrations 019 and 063 are installed.");
  }
}
} // namespace business_desk::domain_services
