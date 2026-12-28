//
// Created by Emmanuel Addo-Odame on 15/10/2026.
//

#include "PayrollService.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <vector>

namespace business_desk::domain_services {
namespace {

using drogon::orm::DbClientPtr;
using drogon::orm::Result;
using drogon::orm::Row;

dto::BaseApiResponse fail(const char *code, const char *message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}

bool uuid(const std::string &s) {
  static const std::regex p(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, p) &&
         s != "00000000-0000-0000-0000-000000000000";
}

std::string trim(std::string text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  const auto last = text.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? std::string{}
                                    : text.substr(first, last - first + 1);
}

std::string decimalText(double value) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(6) << value;
  auto text = out.str();
  const auto dot = text.find('.');
  if (dot != std::string::npos) {
    const auto last = text.find_last_not_of('0');
    text = text.substr(0, last == dot ? dot : last + 1);
  }
  return text;
}

std::string jsonText(const Json::Value &value) {
  Json::StreamWriterBuilder builder;
  builder["indentation"] = "";
  return Json::writeString(builder, value);
}

Json::Value parseJson(const std::string &text) {
  Json::Value value;
  if (text.empty())
    return value;
  Json::Reader reader;
  reader.parse(text, value);
  return value;
}

enum class Kind { Str, Bool, Int, Dec, Uuid };

struct Field {
  const char *key;
  const char *column;
  Kind kind;
  bool required = false;
  bool nullable = false;
  double min = 0;
  double max = 0;
  size_t maxLen = 200;
};

struct Resource {
  const char *name;
  const char *table;
  const char *orderBy;
  std::vector<Field> fields;
  const char *parentKey = nullptr;
  const char *parentColumn = nullptr;
  const char *parentTable = nullptr;
};

const std::vector<Resource> &resources() {
  static const std::vector<Resource> list = {
      {"employee-categories", "pay_employee_categories", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160}}},
      {"employee-ranks", "pay_employee_ranks", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160}}},
      {"employee-statuses", "pay_employee_statuses", "is_default DESC,lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"isDefault", "is_default", Kind::Bool}}},
      {"loan-types", "pay_loan_types", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"chargeInterest", "charge_interest", Kind::Bool}}},
      {"gratuities", "pay_gratuities", "min_years,max_years,id",
       {{"minYears", "min_years", Kind::Dec, true, false, 0, 100, 0},
        {"maxYears", "max_years", Kind::Dec, true, false, 0, 100, 0},
        {"factor", "factor", Kind::Dec, true, false, 0, 100000, 0}}},
      {"tax-reliefs", "pay_tax_reliefs", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"amount", "amount", Kind::Dec, true, false, 0, 1000000000000, 0}}},
      {"tax-tables", "pay_tax_tables", "upper_limit_of_amount,id",
       {{"rate", "rate", Kind::Dec, true, false, 0, 100, 0},
        {"upperLimitOfAmount", "upper_limit_of_amount", Kind::Dec, true, false,
         0, 100000000000000000000000000000000000000000000000000000000000000.00,
         0}}},
      {"allowance-types", "pay_allowance_types", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"allowanceDays", "allowance_days", Kind::Int, false, false, 0,
         2147483647, 0},
        {"expenseAccountId", "expense_account_id", Kind::Uuid, false, true, 0,
         0, 0},
        {"taxable", "taxable", Kind::Bool}}},
      {"allowance-rates", "pay_allowance_rates", "id",
       {{"allowanceTypeId", "allowance_type_id", Kind::Uuid, true, false, 0,
         0, 0},
        {"employeeCategoryId", "employee_category_id", Kind::Uuid, false, true,
         0, 0, 0},
        {"fixedAmount", "fixed_amount", Kind::Bool},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"percentageBasic", "percentage_basic", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"maximumAmount", "maximum_amount", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"prorate", "prorate", Kind::Bool},
        {"applyBackpay", "apply_backpay", Kind::Bool}},
       "allowanceTypeId", "allowance_type_id", "pay_allowance_types"},
      {"deduction-types", "pay_deduction_types", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"accountId", "account_id", Kind::Uuid, false, true, 0, 0, 0}}},
      {"deduction-rates", "pay_deduction_rates", "id",
       {{"deductionTypeId", "deduction_type_id", Kind::Uuid, true, false, 0,
         0, 0},
        {"employeeCategoryId", "employee_category_id", Kind::Uuid, false, true,
         0, 0, 0},
        {"fixedAmount", "fixed_amount", Kind::Bool},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"percentageBasic", "percentage_basic", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"maximumAmount", "maximum_amount", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"prorate", "prorate", Kind::Bool}},
       "deductionTypeId", "deduction_type_id", "pay_deduction_types"},
      {"overtime-types", "pay_overtime_types", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"taxable", "taxable", Kind::Bool}}},
      {"overtime-rates", "pay_overtime_rates", "id",
       {{"overtimeTypeId", "overtime_type_id", Kind::Uuid, true, false, 0, 0,
         0},
        {"employeeCategoryId", "employee_category_id", Kind::Uuid, false, true,
         0, 0, 0},
        {"fixedAmount", "fixed_amount", Kind::Bool},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"percentageBasic", "percentage_basic", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"isFactor", "is_factor", Kind::Bool},
        {"factor", "factor", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"maximumAmount", "maximum_amount", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"annualHours", "annual_hours", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"percentageLimitOfBasic", "percentage_limit_of_basic", Kind::Dec, false,
         false, 0, 1000000000000, 0},
        {"prorate", "prorate", Kind::Bool}},
       "overtimeTypeId", "overtime_type_id", "pay_overtime_types"},
      {"bik-types", "pay_bik_types", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"expenseAccountId", "expense_account_id", Kind::Uuid, false, true, 0,
         0, 0},
        {"taxable", "taxable", Kind::Bool}}},
      {"bik-rates", "pay_bik_rates", "id",
       {{"bikTypeId", "bik_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"employeeCategoryId", "employee_category_id", Kind::Uuid, false, true,
         0, 0, 0},
        {"allowanceTypeId", "allowance_type_id", Kind::Uuid, false, true, 0, 0,
         0},
        {"fixedAmount", "fixed_amount", Kind::Bool},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"percentageBasic", "percentage_basic", Kind::Dec, false, false, 0,
         1000000000000, 0},
        {"maximumAmount", "maximum_amount", Kind::Dec, false, false, 0,
         1000000000000, 0}},
       "bikTypeId", "bik_type_id", "pay_bik_types"},
      {"salary-grades", "pay_salary_grades", "numerical_order,lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160},
        {"numericalOrder", "numerical_order", Kind::Int, false, false, 0,
         2147483647, 0}}},
      {"salary-notches", "pay_salary_notches", "numerical_order,id",
       {{"salaryGradeId", "salary_grade_id", Kind::Uuid, true, false, 0, 0, 0},
        {"notch", "notch", Kind::Str, true, false, 0, 0, 80},
        {"salary", "salary", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"numericalOrder", "numerical_order", Kind::Int, false, false, 0,
         2147483647, 0}},
       "salaryGradeId", "salary_grade_id", "pay_salary_grades"},
      {"pay-calendars", "pay_calendars", "year,id",
       {{"year", "year", Kind::Int, true, false, 1900, 2999, 0}}},
      {"pay-calendar-details", "pay_calendar_details", "month,id",
       {{"payCalendarId", "pay_calendar_id", Kind::Uuid, true, false, 0, 0, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"days", "days", Kind::Int, false, false, 0, 2147483647, 0}},
       "payCalendarId", "pay_calendar_id", "pay_calendars"},
  };
  return list;
}

const Resource *findResource(const std::string &name) {
  for (const auto &resource : resources())
    if (name == resource.name)
      return &resource;
  return nullptr;
}

bool validate(const Resource &res, Json::Value &b, bool create,
              std::string &err) {
  if (!b.isObject()) {
    err = "Provide the payroll setup fields.";
    return false;
  }
  for (const auto &key : b.getMemberNames()) {
    if (key == "version")
      continue;
    bool known = false;
    for (const auto &f : res.fields)
      if (key == f.key)
        known = true;
    if (!known) {
      err = "Unknown field: " + key;
      return false;
    }
  }
  for (const auto &f : res.fields) {
    const bool present = b.isMember(f.key) && !b[f.key].isNull();
    if (create && f.required && !present) {
      err = std::string(f.key) + " is required.";
      return false;
    }
    if (!present)
      continue;
    const Json::Value &v = b[f.key];
    switch (f.kind) {
    case Kind::Str: {
      if (!v.isString()) {
        err = std::string(f.key) + " must be text.";
        return false;
      }
      auto text = trim(v.asString());
      if (f.required && text.empty()) {
        err = std::string(f.key) + " is required.";
        return false;
      }
      if (text.size() > f.maxLen) {
        err = std::string(f.key) + " must contain at most " +
              std::to_string(f.maxLen) + " characters.";
        return false;
      }
      if (text.find('\0') != std::string::npos) {
        err = std::string(f.key) + " contains an invalid character.";
        return false;
      }
      b[f.key] = text;
      break;
    }
    case Kind::Bool:
      if (!v.isBool()) {
        err = std::string(f.key) + " must be true or false.";
        return false;
      }
      break;
    case Kind::Int: {
      if (!v.isInt() || v.asInt() < static_cast<int>(f.min) ||
          v.asInt() > static_cast<int>(f.max)) {
        err = std::string(f.key) + " must be a whole number between " +
              std::to_string(static_cast<int>(f.min)) + " and " +
              std::to_string(static_cast<int>(f.max)) + ".";
        return false;
      }
      break;
    }
    case Kind::Dec: {
      if (!v.isNumeric() || v.asDouble() < f.min || v.asDouble() > f.max) {
        err = std::string(f.key) + " must be a number between " +
              decimalText(f.min) + " and " + decimalText(f.max) + ".";
        return false;
      }
      break;
    }
    case Kind::Uuid: {
      if (v.isNull()) {
        b[f.key] = Json::nullValue;
        break;
      }
      if (!v.isString()) {
        err = std::string(f.key) + " must be a valid reference.";
        return false;
      }
      if (v.asString().empty()) {
        b[f.key] = Json::nullValue;
        break;
      }
      if (!uuid(v.asString())) {
        err = std::string(f.key) + " must be a valid reference.";
        return false;
      }
      break;
    }
    }
  }

  // Cross-field rules. Only checked when the fields arrive in the same
  // request; partial updates are still guarded by the database CHECKs.
  const std::string resName = res.name;
  auto present = [&b](const char *key) {
    return b.isMember(key) && b[key].isNumeric();
  };
  if (resName == "gratuities" && present("minYears") && present("maxYears") &&
      b["maxYears"].asDouble() < b["minYears"].asDouble()) {
    err = "maxYears must be greater than or equal to minYears.";
    return false;
  }
  // Legacy rate grids lock % of basic and maximum amount when Fixed Amount is
  // ticked, so a fixed row never carries either of them.
  const bool isRateGrid = resName == "allowance-rates" ||
                          resName == "deduction-rates" ||
                          resName == "overtime-rates" || resName == "bik-rates";
  if (isRateGrid && b.isMember("fixedAmount") && b["fixedAmount"].isBool() &&
      b["fixedAmount"].asBool()) {
    for (const char *key : {"percentageBasic", "maximumAmount"}) {
      if (present(key) && b[key].asDouble() != 0) {
        err = "A fixed amount cannot also use % of basic or maximum amount.";
        return false;
      }
    }
  }
  return true;
}

std::string sqlValue(const Field &f, const Json::Value &v) {
  switch (f.kind) {
  case Kind::Str:
    return v.asString();
  case Kind::Bool:
    return v.asBool() ? "true" : "false";
  case Kind::Int:
    return std::to_string(v.asInt());
  case Kind::Dec:
    return decimalText(v.asDouble());
  case Kind::Uuid:
    return v.asString();
  }
  return std::string();
}

Json::Value record(const Resource &res, const Row &row) {
  Json::Value r;
  r["id"] = row["id"].as<std::string>();
  r["version"] = row["version"].as<int>();
  for (const auto &f : res.fields) {
    const auto &cell = row[f.column];
    switch (f.kind) {
    case Kind::Str:
      r[f.key] = cell.as<std::string>();
      break;
    case Kind::Bool:
      r[f.key] = cell.as<bool>();
      break;
    case Kind::Int:
      r[f.key] = cell.as<int>();
      break;
    case Kind::Dec:
      r[f.key] = cell.as<double>();
      break;
    case Kind::Uuid: {
      const auto value = cell.as<std::string>();
      if (value.empty())
        r[f.key] = Json::Value();
      else
        r[f.key] = value;
      break;
    }
    }
  }
  return r;
}

// Drogon's coroutine SQL API binds arguments individually. This helper keeps
// the dynamic setup queries readable while staying on the supported API.
drogon::Task<Result> exec(DbClientPtr db, const std::string &sql,
                          const std::vector<std::string> &p) {
  if (p.size() == 0)
    co_return co_await db->execSqlCoro(sql);
  if (p.size() == 1)
    co_return co_await db->execSqlCoro(sql, p[0]);
  if (p.size() == 2)
    co_return co_await db->execSqlCoro(sql, p[0], p[1]);
  if (p.size() == 3)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2]);
  if (p.size() == 4)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3]);
  if (p.size() == 5)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4]);
  if (p.size() == 6)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5]);
  if (p.size() == 7)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6]);
  if (p.size() == 8)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7]);
  if (p.size() == 9)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8]);
  if (p.size() == 10)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9]);
  if (p.size() == 11)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10]);
  if (p.size() == 12)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11]);
  if (p.size() == 13)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12]);
  if (p.size() == 14)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13]);
  co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                     p[6], p[7], p[8], p[9], p[10], p[11], p[12],
                                     p[13], p[14]);
}

drogon::Task<bool> exists(DbClientPtr db, const std::string &sql,
                          std::vector<std::string> params) {
  auto rows = co_await exec(db, sql, params);
  co_return !rows.empty();
}

// Reference checks mirror the legacy "cannot be deleted, referenced by other
// records" behaviour for setups that other payroll or HR data points at.
drogon::Task<std::string> referenceCheck(DbClientPtr db,
                                         const std::string &resource,
                                         const std::string &tenant,
                                         const std::string &id) {
  auto live = " AND is_deleted=false";
  if (resource == "employee-categories") {
    const std::vector<std::string> tables = {
        "pay_allowance_rates", "pay_deduction_rates", "pay_overtime_rates",
        "pay_bik_rates"};
    for (const auto &table : tables) {
      if (co_await exists(db,
                          "SELECT id FROM " + table +
                              " WHERE tenant_id=$1 AND employee_category_id=$2" +
                              live,
                          {tenant, id}))
        co_return "Employee category is referenced by a payroll rate.";
    }
    if (co_await exists(db,
                        "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 "
                        "AND category_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Employee category is referenced by employee biodata.";
  } else if (resource == "employee-ranks") {
    if (co_await exists(db,
                        "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 "
                        "AND rank_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Employee rank is referenced by employee biodata.";
  } else if (resource == "salary-grades") {
    if (co_await exists(db,
                        "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 "
                        "AND salary_grade_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Salary grade is referenced by employee biodata.";
    if (co_await exists(db,
                        "SELECT id FROM pay_salary_notches WHERE tenant_id=$1 "
                        "AND salary_grade_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Salary grade has notches.";
  } else if (resource == "salary-notches") {
    if (co_await exists(db,
                        "SELECT id FROM hr_employee_biodata WHERE tenant_id=$1 "
                        "AND salary_notch_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Salary notch is referenced by employee biodata.";
  } else if (resource == "allowance-types") {
    if (co_await exists(db,
                        "SELECT id FROM pay_allowance_rates WHERE tenant_id=$1 "
                        "AND allowance_type_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Allowance type has rates.";
    if (co_await exists(db,
                        "SELECT id FROM pay_bik_rates WHERE tenant_id=$1 AND "
                        "allowance_type_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Allowance type is referenced by a benefit in kind rate.";
  } else if (resource == "deduction-types") {
    if (co_await exists(db,
                        "SELECT id FROM pay_deduction_rates WHERE tenant_id=$1 "
                        "AND deduction_type_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Deduction type has rates.";
  } else if (resource == "overtime-types") {
    if (co_await exists(db,
                        "SELECT id FROM pay_overtime_rates WHERE tenant_id=$1 "
                        "AND overtime_type_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Overtime type has rates.";
  } else if (resource == "bik-types") {
    if (co_await exists(db,
                        "SELECT id FROM pay_bik_rates WHERE tenant_id=$1 AND "
                        "bik_type_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Benefit in kind type has rates.";
  } else if (resource == "pay-calendars") {
    if (co_await exists(db,
                        "SELECT id FROM pay_calendar_details WHERE tenant_id=$1 "
                        "AND pay_calendar_id=$2" +
                            live,
                        {tenant, id}))
      co_return "Pay calendar has month details.";
  }
  co_return std::string();
}

drogon::Task<dto::BaseApiResponse> run(DbClientPtr db, const Resource &res,
                                      std::string action, std::string id,
                                      const Json::Value &b,
                                      const utils::AuditIdentity &who) {
  dto::BaseApiResponse r;

  if (action == "list") {
    std::string sql =
        "SELECT * FROM " + std::string(res.table) +
        " WHERE tenant_id=$1 AND is_deleted=false";
    std::vector<std::string> params{who.tenantId};
    if (res.parentKey != nullptr && b.isMember(res.parentKey) &&
        b[res.parentKey].isString() && !b[res.parentKey].asString().empty()) {
      sql += " AND " + std::string(res.parentColumn) + "=$2";
      params.push_back(b[res.parentKey].asString());
    }
    sql += " ORDER BY " + std::string(res.orderBy);
    auto rows = co_await exec(db, sql, params);
    r.result["data"] = Json::arrayValue;
    for (const auto &row : rows)
      r.result["data"].append(record(res, row));
    r.result["totalCount"] = Json::UInt64(rows.size());
    r.success = true;
    co_return r;
  }

  if (action == "get") {
    auto rows = co_await exec(db, 
        "SELECT * FROM " + std::string(res.table) +
            " WHERE tenant_id=$1 AND id=$2 AND is_deleted=false",
        std::vector<std::string>{who.tenantId, id});
    if (rows.empty())
      co_return fail("not_found", "Payroll setup record not found.");
    r.result = record(res, rows[0]);
    r.success = true;
    co_return r;
  }

  if (action == "create") {
    if (res.parentKey != nullptr) {
      const auto parentId = b[res.parentKey].asString();
      auto parent = co_await exec(db,
          "SELECT id FROM " + std::string(res.parentTable) +
              " WHERE tenant_id=$1 AND id=$2 AND is_deleted=false",
          std::vector<std::string>{who.tenantId, parentId});
      if (parent.empty())
        co_return fail("validation_error", "Select a valid parent record.");
    }
    if (res.name == std::string("employee-statuses") &&
        b.isMember("isDefault") && b["isDefault"].asBool()) {
      co_await exec(db,
          "UPDATE pay_employee_statuses SET is_default=false WHERE "
          "tenant_id=$1 AND is_deleted=false",
          std::vector<std::string>{who.tenantId});
    }
    std::string columns = "tenant_id";
    std::string values = "$1";
    std::vector<std::string> params{who.tenantId};
    int n = 2;
    for (const auto &f : res.fields) {
      if (!b.isMember(f.key))
        continue;
      columns += "," + std::string(f.column);
      if (f.kind == Kind::Uuid &&
          (b[f.key].isNull() || b[f.key].asString().empty())) {
        values += ",NULL";
      } else {
        values += ",$" + std::to_string(n++);
        params.push_back(sqlValue(f, b[f.key]));
      }
    }
    columns += ",created_by_user_id";
    values += ",$" + std::to_string(n++);
    params.push_back(who.userId);
    auto inserted = co_await exec(db, 
        "INSERT INTO " + std::string(res.table) + " (" + columns +
            ") VALUES (" + values + ") RETURNING *",
        params);
    r.result = record(res, inserted[0]);
    r.success = true;
    co_return r;
  }

  // update / delete: lock the target row
  auto rows = co_await exec(db, 
      "SELECT * FROM " + std::string(res.table) +
          " WHERE tenant_id=$1 AND id=$2 AND is_deleted=false FOR UPDATE",
      std::vector<std::string>{who.tenantId, id});
  if (rows.empty())
    co_return fail("not_found", "Payroll setup record not found.");
  if (b.isMember("version") && b["version"].isInt() &&
      rows[0]["version"].as<int>() != b["version"].asInt())
    co_return fail("conflict", "Record changed. Reload before retrying.");

  if (action == "delete") {
    const auto refs = co_await referenceCheck(db, res.name, who.tenantId, id);
    if (!refs.empty())
      co_return fail("conflict", refs.c_str());
    co_await exec(db, 
        "UPDATE " + std::string(res.table) +
            " SET is_deleted=true,deleted_at=now(),deleted_by_user_id=$3,"
            "last_modified_at=now(),last_modified_by_user_id=$3,"
            "version=version+1 WHERE tenant_id=$1 AND id=$2 AND "
            "is_deleted=false",
        std::vector<std::string>{who.tenantId, id, who.userId});
    r.result["id"] = id;
    r.result["isDeleted"] = true;
    r.success = true;
    co_return r;
  }

  // update
  if (res.name == std::string("employee-statuses") &&
      b.isMember("isDefault") && b["isDefault"].asBool()) {
    co_await exec(db, 
        "UPDATE pay_employee_statuses SET is_default=false WHERE "
        "tenant_id=$1 AND is_deleted=false AND id<>$2",
        std::vector<std::string>{who.tenantId, id});
  }

  std::string sets;
  std::vector<std::string> params{who.tenantId, id};
  int n = 3;
  for (const auto &f : res.fields) {
    if (!b.isMember(f.key))
      continue;
    if (!sets.empty())
      sets += ",";
    if (f.kind == Kind::Uuid &&
        (b[f.key].isNull() || b[f.key].asString().empty())) {
      sets += std::string(f.column) + "=NULL";
    } else {
      sets += std::string(f.column) + "=$" + std::to_string(n++);
      params.push_back(sqlValue(f, b[f.key]));
    }
  }
  if (sets.empty())
    co_return fail("validation_error", "Nothing to update.");
  sets += ",last_modified_at=now()";
  if (!who.userId.empty()) {
    sets += ",last_modified_by_user_id=$" + std::to_string(n++);
    params.push_back(who.userId);
  }
  sets += ",version=version+1";
  auto updated = co_await exec(db, 
      "UPDATE " + std::string(res.table) + " SET " + sets +
          " WHERE tenant_id=$1 AND id=$2 AND is_deleted=false RETURNING *",
      params);
  r.result = record(res, updated[0]);
  r.success = true;
  co_return r;
}

// ---------------------------------------------------------------------------
// Lookup payloads used by the compound legacy grids
// ---------------------------------------------------------------------------

drogon::Task<Json::Value> accountOptions(DbClientPtr db,
                                         const std::string &tenant) {
  auto rows = co_await exec(db, 
      "SELECT id,account_name,account_number FROM gl_accounts WHERE "
      "tenant_id=$1 AND is_deleted=false ORDER BY account_number,id",
      std::vector<std::string>{tenant});
  Json::Value list = Json::arrayValue;
  for (const auto &row : rows) {
    Json::Value item;
    item["id"] = row["id"].as<std::string>();
    item["accountName"] = row["account_name"].as<std::string>();
    item["accountNumber"] = row["account_number"].as<std::string>();
    list.append(item);
  }
  co_return list;
}

drogon::Task<Json::Value> employeeCategoryOptions(DbClientPtr db,
                                                  const std::string &tenant) {
  auto rows = co_await exec(db, 
      "SELECT id,name FROM pay_employee_categories WHERE tenant_id=$1 AND "
      "is_deleted=false ORDER BY lower(name),id",
      std::vector<std::string>{tenant});
  Json::Value list = Json::arrayValue;
  for (const auto &row : rows) {
    Json::Value item;
    item["id"] = row["id"].as<std::string>();
    item["name"] = row["name"].as<std::string>();
    list.append(item);
  }
  co_return list;
}

drogon::Task<Json::Value> allowanceTypeOptions(DbClientPtr db,
                                               const std::string &tenant) {
  auto rows = co_await exec(db, 
      "SELECT id,name FROM pay_allowance_types WHERE tenant_id=$1 AND "
      "is_deleted=false ORDER BY lower(name),id",
      std::vector<std::string>{tenant});
  Json::Value list = Json::arrayValue;
  for (const auto &row : rows) {
    Json::Value item;
    item["id"] = row["id"].as<std::string>();
    item["name"] = row["name"].as<std::string>();
    list.append(item);
  }
  co_return list;
}

Json::Value rateRecord(const Row &row, const char *parentNameColumn,
                       const char *categoryNameColumn,
                       const char *allowanceNameColumn) {
  Json::Value item;
  item["id"] = row["id"].as<std::string>();
  item["version"] = row["version"].as<int>();
  item["fixedAmount"] = row["fixed_amount"].as<bool>();
  item["amount"] = row["amount"].as<double>();
  item["percentageBasic"] = row["percentage_basic"].as<double>();
  item["maximumAmount"] = row["maximum_amount"].as<double>();
  const auto categoryId = row["employee_category_id"].as<std::string>();
  if (!categoryId.empty())
    item["employeeCategoryId"] = categoryId;
  const auto category = row[categoryNameColumn].as<std::string>();
  if (!category.empty())
    item["employeeCategoryName"] = category;
  const std::string parentColumn = parentNameColumn;
  if (parentColumn == "allowance_type_name") {
    item["allowanceTypeId"] = row["allowance_type_id"].as<std::string>();
    item["allowanceTypeName"] = row[parentNameColumn].as<std::string>();
  } else if (parentColumn == "deduction_type_name") {
    item["deductionTypeId"] = row["deduction_type_id"].as<std::string>();
    item["deductionTypeName"] = row[parentNameColumn].as<std::string>();
  } else if (parentColumn == "overtime_type_name") {
    item["overtimeTypeId"] = row["overtime_type_id"].as<std::string>();
  } else if (parentColumn == "bik_type_name") {
    item["bikTypeId"] = row["bik_type_id"].as<std::string>();
  }
  if (std::string(allowanceNameColumn) == "allowance_type_name") {
    const auto allowance = row[allowanceNameColumn].as<std::string>();
    if (!allowance.empty())
      item["allowanceTypeName"] = allowance;
  }
  return item;
}

drogon::Task<dto::BaseApiResponse> runCompoundList(const std::string &resource,
                                                  const utils::AuditIdentity &who) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "allowance-types") {
    auto types = co_await exec(db, 
        "SELECT * FROM pay_allowance_types WHERE tenant_id=$1 AND "
        "is_deleted=false ORDER BY lower(name),id",
        std::vector<std::string>{who.tenantId});
    auto rates = co_await exec(db, 
        "SELECT r.*, t.name AS allowance_type_name, c.name AS "
        "employee_category_name FROM pay_allowance_rates r JOIN "
        "pay_allowance_types t ON t.id=r.allowance_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.is_deleted=false",
        std::vector<std::string>{who.tenantId});
    Json::Value grouped = Json::arrayValue;
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["allowance_type_id"].as<std::string>();
      if (!byType.count(typeId)) {
        byType[typeId] = Json::arrayValue;
      }
      byType[typeId].append(rateRecord(row, "allowance_type_name",
                                      "employee_category_name",
                                      "allowance_type_name"));
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : types) {
      auto item = record(*findResource("allowance-types"), row);
      const auto typeId = row["id"].as<std::string>();
      item["allowanceRates"] = byType.count(typeId) ? byType[typeId]
                                                    : Json::arrayValue;
      list.append(item);
    }
    r.result["allowanceTypes"] = list;
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId);
  } else if (resource == "deduction-types") {
    auto types = co_await exec(db, 
        "SELECT * FROM pay_deduction_types WHERE tenant_id=$1 AND "
        "is_deleted=false ORDER BY lower(name),id",
        std::vector<std::string>{who.tenantId});
    auto rates = co_await exec(db, 
        "SELECT r.*, t.name AS deduction_type_name, c.name AS "
        "employee_category_name FROM pay_deduction_rates r JOIN "
        "pay_deduction_types t ON t.id=r.deduction_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.is_deleted=false",
        std::vector<std::string>{who.tenantId});
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["deduction_type_id"].as<std::string>();
      if (!byType.count(typeId))
        byType[typeId] = Json::arrayValue;
      byType[typeId].append(rateRecord(row, "deduction_type_name",
                                       "employee_category_name",
                                       "deduction_type_name"));
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : types) {
      auto item = record(*findResource("deduction-types"), row);
      const auto typeId = row["id"].as<std::string>();
      item["rates"] = byType.count(typeId) ? byType[typeId] : Json::arrayValue;
      list.append(item);
    }
    r.result["deductionTypes"] = list;
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId);
  } else if (resource == "overtime-types") {
    auto types = co_await exec(db, 
        "SELECT * FROM pay_overtime_types WHERE tenant_id=$1 AND "
        "is_deleted=false ORDER BY lower(name),id",
        std::vector<std::string>{who.tenantId});
    auto rates = co_await exec(db, 
        "SELECT r.*, t.name AS overtime_type_name, c.name AS "
        "employee_category_name FROM pay_overtime_rates r JOIN "
        "pay_overtime_types t ON t.id=r.overtime_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.is_deleted=false",
        std::vector<std::string>{who.tenantId});
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["overtime_type_id"].as<std::string>();
      if (!byType.count(typeId))
        byType[typeId] = Json::arrayValue;
      Json::Value item = rateRecord(row, "overtime_type_name",
                                    "employee_category_name",
                                    "overtime_type_name");
      item["isFactor"] = row["is_factor"].as<bool>();
      item["factor"] = row["factor"].as<double>();
      item["annualHours"] = row["annual_hours"].as<double>();
      item["percentageLimitOfBasic"] =
          row["percentage_limit_of_basic"].as<double>();
      item["prorate"] = row["prorate"].as<bool>();
      byType[typeId].append(item);
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : types) {
      auto item = record(*findResource("overtime-types"), row);
      const auto typeId = row["id"].as<std::string>();
      item["rates"] = byType.count(typeId) ? byType[typeId] : Json::arrayValue;
      list.append(item);
    }
    r.result["overtimeTypes"] = list;
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId);
  } else if (resource == "bik-types") {
    auto types = co_await exec(db, 
        "SELECT * FROM pay_bik_types WHERE tenant_id=$1 AND is_deleted=false "
        "ORDER BY lower(name),id",
        std::vector<std::string>{who.tenantId});
    auto rates = co_await exec(db, 
        "SELECT r.*, t.name AS bik_type_name, c.name AS "
        "employee_category_name, a.name AS allowance_type_name FROM "
        "pay_bik_rates r JOIN pay_bik_types t ON r.bik_type_id=t.id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false LEFT JOIN "
        "pay_allowance_types a ON a.id=r.allowance_type_id AND "
        "a.is_deleted=false WHERE r.tenant_id=$1 AND r.is_deleted=false",
        std::vector<std::string>{who.tenantId});
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["bik_type_id"].as<std::string>();
      if (!byType.count(typeId))
        byType[typeId] = Json::arrayValue;
      Json::Value item = rateRecord(row, "bik_type_name",
                                    "employee_category_name",
                                    "allowance_type_name");
      const auto allowanceId = row["allowance_type_id"].as<std::string>();
      if (!allowanceId.empty())
        item["allowanceTypeId"] = allowanceId;
      byType[typeId].append(item);
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : types) {
      auto item = record(*findResource("bik-types"), row);
      const auto typeId = row["id"].as<std::string>();
      item["bikRates"] = byType.count(typeId) ? byType[typeId]
                                             : Json::arrayValue;
      list.append(item);
    }
    r.result["bikTypes"] = list;
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId);
    r.result["allowanceTypes"] = co_await allowanceTypeOptions(db, who.tenantId);
  }
  r.success = true;
  co_return r;
}

drogon::Task<dto::BaseApiResponse> runNestedList(const std::string &resource,
                                                const utils::AuditIdentity &who) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "salary-grades") {
    auto grades = co_await exec(db, 
        "SELECT * FROM pay_salary_grades WHERE tenant_id=$1 AND "
        "is_deleted=false ORDER BY numerical_order,lower(name),id",
        std::vector<std::string>{who.tenantId});
    auto notches = co_await exec(db, 
        "SELECT s.*, g.name AS salary_grade_name FROM pay_salary_notches s "
        "JOIN pay_salary_grades g ON g.id=s.salary_grade_id AND "
        "g.is_deleted=false WHERE s.tenant_id=$1 AND s.is_deleted=false "
        "ORDER BY s.numerical_order,s.id",
        std::vector<std::string>{who.tenantId});
    std::map<std::string, Json::Value> byGrade;
    for (const auto &row : notches) {
      const auto gradeId = row["salary_grade_id"].as<std::string>();
      if (!byGrade.count(gradeId))
        byGrade[gradeId] = Json::arrayValue;
      Json::Value item;
      item["id"] = row["id"].as<std::string>();
      item["version"] = row["version"].as<int>();
      item["salaryGradeId"] = gradeId;
      item["salaryGradeName"] = row["salary_grade_name"].as<std::string>();
      item["notch"] = row["notch"].as<std::string>();
      item["salary"] = row["salary"].as<double>();
      item["numericalOrder"] = row["numerical_order"].as<int>();
      byGrade[gradeId].append(item);
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : grades) {
      auto item = record(*findResource("salary-grades"), row);
      const auto gradeId = row["id"].as<std::string>();
      item["salaryNotches"] =
          byGrade.count(gradeId) ? byGrade[gradeId] : Json::arrayValue;
      list.append(item);
    }
    r.result = list;
  } else if (resource == "pay-calendars") {
    auto calendars = co_await exec(db, 
        "SELECT * FROM pay_calendars WHERE tenant_id=$1 AND is_deleted=false "
        "ORDER BY year,id",
        std::vector<std::string>{who.tenantId});
    auto details = co_await exec(db, 
        "SELECT d.* FROM pay_calendar_details d JOIN pay_calendars c ON "
        "c.id=d.pay_calendar_id AND c.is_deleted=false WHERE d.tenant_id=$1 "
        "AND d.is_deleted=false ORDER BY d.month,d.id",
        std::vector<std::string>{who.tenantId});
    std::map<std::string, Json::Value> byCalendar;
    for (const auto &row : details) {
      const auto calendarId = row["pay_calendar_id"].as<std::string>();
      if (!byCalendar.count(calendarId))
        byCalendar[calendarId] = Json::arrayValue;
      Json::Value item;
      item["id"] = row["id"].as<std::string>();
      item["version"] = row["version"].as<int>();
      item["payCalendarId"] = calendarId;
      item["year"] = row["year"].as<int>();
      item["month"] = row["month"].as<int>();
      item["days"] = row["days"].as<int>();
      byCalendar[calendarId].append(item);
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : calendars) {
      auto item = record(*findResource("pay-calendars"), row);
      const auto calendarId = row["id"].as<std::string>();
      item["payCalendarDetails"] = byCalendar.count(calendarId)
                                      ? byCalendar[calendarId]
                                      : Json::arrayValue;
      list.append(item);
    }
    r.result = list;
  }
  r.success = true;
  co_return r;
}

// ---------------------------------------------------------------------------
// Singleton and history resources
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse> runSpecial(const std::string &resource,
                                             const std::string &action,
                                             const std::string &id,
                                             Json::Value &b,
                                             const utils::AuditIdentity &who) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "irs-signature") {
    auto tx = co_await db->newTransactionCoro();
    auto rows = co_await exec(tx, 
        "SELECT * FROM pay_irs_signatures WHERE tenant_id=$1 AND "
        "is_deleted=false LIMIT 1 FOR UPDATE",
        std::vector<std::string>{who.tenantId});
    if (action == "get" || action == "list") {
      if (!rows.empty()) {
        Json::Value item;
        item["id"] = rows[0]["id"].as<std::string>();
        item["version"] = rows[0]["version"].as<int>();
        item["name"] = rows[0]["name"].as<std::string>();
        item["title"] = rows[0]["title"].as<std::string>();
        r.result = item;
      }
      r.success = true;
      co_return r;
    }
    std::string name = b.get("name", "").asString();
    std::string title = b.get("title", "").asString();
    name = trim(name);
    title = trim(title);
    if (name.size() > 200 || title.size() > 200)
      co_return fail("validation_error", "Name and title must be 200 characters or fewer.");
    if (!rows.empty()) {
      auto updated = co_await exec(tx, 
          "UPDATE pay_irs_signatures SET name=$3,title=$4,last_modified_at="
          "now(),last_modified_by_user_id=$5,version=version+1 WHERE "
          "tenant_id=$1 AND id=$2 RETURNING *",
          std::vector<std::string>{who.tenantId, rows[0]["id"].as<std::string>(),
                                   name, title, who.userId});
      r.result["id"] = updated[0]["id"].as<std::string>();
      r.result["version"] = updated[0]["version"].as<int>();
      r.result["name"] = updated[0]["name"].as<std::string>();
      r.result["title"] = updated[0]["title"].as<std::string>();
    } else {
      auto inserted = co_await exec(tx, 
          "INSERT INTO pay_irs_signatures(tenant_id,name,title,created_by_user_"
          "id) VALUES($1,$2,$3,$4) RETURNING *",
          std::vector<std::string>{who.tenantId, name, title, who.userId});
      r.result["id"] = inserted[0]["id"].as<std::string>();
      r.result["version"] = inserted[0]["version"].as<int>();
      r.result["name"] = inserted[0]["name"].as<std::string>();
      r.result["title"] = inserted[0]["title"].as<std::string>();
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to save the IRS signature.");
    r.success = true;
    co_return r;
  }

  if (resource == "pay-month") {
    auto tx = co_await db->newTransactionCoro();
    auto rows = co_await exec(tx, 
        "SELECT * FROM pay_months WHERE tenant_id=$1 AND is_deleted=false "
        "LIMIT 1 FOR UPDATE",
        std::vector<std::string>{who.tenantId});
    if (action == "get" || action == "list") {
      if (!rows.empty()) {
        Json::Value item;
        item["id"] = rows[0]["id"].as<std::string>();
        item["version"] = rows[0]["version"].as<int>();
        item["month"] = rows[0]["month"].as<int>();
        item["year"] = rows[0]["year"].as<int>();
        r.result = item;
      }
      r.success = true;
      co_return r;
    }
    auto inserted = co_await exec(tx, 
        rows.empty()
            ? "INSERT INTO pay_months(tenant_id,month,year,created_by_user_id) "
              "VALUES($1,$2,$3,$4) RETURNING *"
            : "UPDATE pay_months SET month=$2,year=$3,last_modified_at=now(),"
              "last_modified_by_user_id=$4,version=version+1 WHERE "
              "tenant_id=$1 RETURNING *",
        rows.empty() ? std::vector<std::string>{who.tenantId,
                                                std::to_string(b["month"].asInt()),
                                                std::to_string(b["year"].asInt()),
                                                who.userId}
                     : std::vector<std::string>{who.tenantId,
                                                std::to_string(b["month"].asInt()),
                                                std::to_string(b["year"].asInt()),
                                                who.userId});
    r.result["id"] = inserted[0]["id"].as<std::string>();
    r.result["version"] = inserted[0]["version"].as<int>();
    r.result["month"] = inserted[0]["month"].as<int>();
    r.result["year"] = inserted[0]["year"].as<int>();
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to initialize the pay month.");
    r.success = true;
    co_return r;
  }

  // tax-table-history
  if (resource == "tax-table-history") {
    auto tx = co_await db->newTransactionCoro();
    if (action == "list") {
      auto rows = co_await exec(tx, 
          "SELECT * FROM pay_tax_table_history WHERE tenant_id=$1 AND "
          "is_deleted=false ORDER BY created_at DESC,id",
          std::vector<std::string>{who.tenantId});
      Json::Value list = Json::arrayValue;
      for (const auto &row : rows) {
        Json::Value item;
        item["id"] = row["id"].as<std::string>();
        item["version"] = row["version"].as<int>();
        item["title"] = row["title"].as<std::string>();
        item["createdAt"] = row["created_at"].as<std::string>();
        item["taxTableList"] = parseJson(row["tax_tables"].as<std::string>());
        list.append(item);
      }
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to read tax table history.");
      r.result = list;
      r.success = true;
      co_return r;
    }
    if (action == "save" || action == "create") {
      const auto title = trim(b.get("title", "").asString());
      if (title.empty())
        co_return fail("validation_error", "Title is required.");
      if (title.size() > 200)
        co_return fail("validation_error", "Title must be 200 characters or fewer.");
      auto current = co_await exec(tx, 
          "SELECT rate,upper_limit_of_amount FROM pay_tax_tables WHERE "
          "tenant_id=$1 AND is_deleted=false ORDER BY upper_limit_of_amount,id",
          std::vector<std::string>{who.tenantId});
      Json::Value snapshot = Json::arrayValue;
      for (const auto &row : current) {
        Json::Value item;
        item["rate"] = row["rate"].as<double>();
        item["upperLimitOfAmount"] =
            row["upper_limit_of_amount"].as<double>();
        snapshot.append(item);
      }
      auto inserted = co_await exec(tx, 
          "INSERT INTO pay_tax_table_history(tenant_id,title,tax_tables,"
          "created_by_user_id) VALUES($1,$2,$3::jsonb,$4) RETURNING *",
          std::vector<std::string>{who.tenantId, title, jsonText(snapshot),
                                   who.userId});
      r.result["id"] = inserted[0]["id"].as<std::string>();
      r.result["title"] = inserted[0]["title"].as<std::string>();
      r.result["taxTableList"] = snapshot;
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to save tax table history.");
      r.success = true;
      co_return r;
    }
    if (action == "restore") {
      auto rows = co_await exec(tx, 
          "SELECT * FROM pay_tax_table_history WHERE tenant_id=$1 AND id=$2 "
          "AND is_deleted=false FOR UPDATE",
          std::vector<std::string>{who.tenantId, id});
      if (rows.empty()) {
        tx->rollback();
        co_return fail("not_found", "Tax table history not found.");
      }
      const auto snapshot = parseJson(rows[0]["tax_tables"].as<std::string>());
      co_await exec(tx, 
          "DELETE FROM pay_tax_tables WHERE tenant_id=$1 AND is_deleted=false",
          std::vector<std::string>{who.tenantId});
      for (const auto &item : snapshot) {
        co_await exec(tx, 
            "INSERT INTO pay_tax_tables(tenant_id,rate,upper_limit_of_amount,"
            "created_by_user_id) VALUES($1,$2,$3,$4)",
            std::vector<std::string>{
                who.tenantId, decimalText(item["rate"].asDouble()),
                decimalText(item["upperLimitOfAmount"].asDouble()), who.userId});
      }
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to restore tax table history.");
      r.result["restored"] = true;
      r.success = true;
      co_return r;
    }
    if (action == "delete") {
      auto rows = co_await exec(tx, 
          "SELECT id FROM pay_tax_table_history WHERE tenant_id=$1 AND id=$2 "
          "AND is_deleted=false FOR UPDATE",
          std::vector<std::string>{who.tenantId, id});
      if (rows.empty()) {
        tx->rollback();
        co_return fail("not_found", "Tax table history not found.");
      }
      co_await exec(tx, 
          "UPDATE pay_tax_table_history SET is_deleted=true,deleted_at=now(),"
          "deleted_by_user_id=$3,version=version+1 WHERE tenant_id=$1 AND "
          "id=$2",
          std::vector<std::string>{who.tenantId, id, who.userId});
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to delete tax table history.");
      r.result["id"] = id;
      r.result["isDeleted"] = true;
      r.success = true;
      co_return r;
    }
    tx->rollback();
    co_return fail("validation_error", "Invalid tax table history operation.");
  }

  co_return fail("validation_error", "Unknown payroll setup resource.");
}

} // namespace

drogon::Task<dto::BaseApiResponse>
PayrollService::execute(std::string resource, std::string action,
                        std::string id, Json::Value body,
                        utils::AuditIdentity identity) {
  if (!uuid(identity.tenantId) || !uuid(identity.userId))
    co_return fail("unauthorized", "Tenant authentication required.");

  const Resource *res = findResource(resource);
  const bool special =
      resource == "irs-signature" || resource == "pay-month" ||
      resource == "tax-table-history";
  if (!special && res == nullptr)
    co_return fail("validation_error", "Unknown payroll setup resource.");

  static const std::set<std::string> actions = {"list",  "get",    "create",
                                                "update", "delete", "save",
                                                "restore"};
  if (!actions.count(action))
    co_return fail("validation_error", "Invalid operation.");
  const bool needsId = action == "get" || action == "update" ||
                       action == "delete" || action == "restore";
  if (needsId && !uuid(id))
    co_return fail("validation_error", "Invalid record ID.");

  if (!body.isObject())
    body = Json::Value(Json::objectValue);

  // The pay-month singleton validates its own fields inside runSpecial.
  if (resource == "pay-month" && (action == "save" || action == "create")) {
    if (!body["month"].isInt() || body["month"].asInt() < 1 ||
        body["month"].asInt() > 12 || !body["year"].isInt() ||
        body["year"].asInt() < 1900 || body["year"].asInt() > 2999)
      co_return fail("validation_error", "Select a valid month and year.");
  } else if (resource == "irs-signature" &&
             (action == "save" || action == "create")) {
    for (const auto &key : body.getMemberNames()) {
      if (key != "name" && key != "title")
        co_return fail("validation_error", "Unknown or server-owned field.");
      if (!body[key].isString())
        co_return fail("validation_error", "Name and title must be text.");
    }
  } else if (!special) {
    std::string err;
    if (!validate(*res, body, action == "create", err))
      co_return fail("validation_error", err.c_str());
  }

  try {
    auto db = drogon::app().getDbClient();
    if (action == "list" &&
        (resource == "allowance-types" || resource == "deduction-types" ||
         resource == "overtime-types" || resource == "bik-types"))
      co_return co_await runCompoundList(resource, identity);
    if (action == "list" &&
        (resource == "salary-grades" || resource == "pay-calendars"))
      co_return co_await runNestedList(resource, identity);
    if (special)
      co_return co_await runSpecial(resource, action, id, body, identity);

    if (action == "list" || action == "get")
      co_return co_await run(db, *res, action, id, body, identity);

    auto tx = co_await db->newTransactionCoro();
    co_await exec(tx, "SET LOCAL lock_timeout='5s'", std::vector<std::string>{});
    co_await exec(tx, "SET LOCAL statement_timeout='15s'",
                 std::vector<std::string>{});
    auto r = co_await run(tx, *res, action, id, body, identity);
    if (!r.success) {
      tx->rollback();
      co_return r;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit payroll setup changes.");
    co_return r;
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict", "A setup with these values already exists.");
  } catch (const std::exception &) {
    co_return fail(
        "database_error",
        "Payroll setup service unavailable. Apply migration 059 and retry.");
  }
}

} // namespace business_desk::domain_services
