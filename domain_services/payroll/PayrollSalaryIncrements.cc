// Salary increment feature (migration 066), modelled on the legacy
// SalaryIncrease/*.cshtml views, salary-increase/*.js scripts and
// SalaryIncrementHistory.cs entity in templates/.
//
// Posting recalculates every increment from the authoritative salary rows
// inside one transaction, writes an audit batch plus history rows, and updates
// pay_employee_salary_info.previous_salary / monthly_salary together. Legacy
// percentage preview had an inconsistency: it increased monthly_salary by
// previousSalary * percentage / 100 but recorded incrementAmount as
// newSalary * percentage / 100. Here the recorded amount is always the actual
// difference (round2(previous_salary * percentage / 100)).

#include "PayrollSalaryIncrementInternal.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace business_desk::domain_services::payroll_increments {
namespace {

using drogon::orm::DbClientPtr;
using drogon::orm::Result;
using drogon::orm::Row;

dto::BaseApiResponse fail(const char *code, const std::string &message) {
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

double round2(double value) { return std::round(value * 100.0) / 100.0; }

std::string textField(const Json::Value &b, const char *key) {
  return b.isMember(key) && b[key].isString() ? trim(b[key].asString())
                                              : std::string();
}

bool numberField(const Json::Value &b, const char *key, double &out) {
  if (!b.isMember(key) || !b[key].isNumeric())
    return false;
  out = b[key].asDouble();
  return std::isfinite(out);
}

template <typename Db, std::size_t... I>
drogon::Task<Result> execPack(Db db, const std::string &sql,
                             const std::vector<std::string> &p,
                             std::index_sequence<I...>) {
  co_return co_await db->execSqlCoro(sql, p[I]...);
}

template <typename Db>
drogon::Task<Result> execOn(Db db, const std::string &sql,
                            const std::vector<std::string> &p) {
  switch (p.size()) {
  case 0: co_return co_await execPack(db, sql, p, std::make_index_sequence<0>{});
  case 1: co_return co_await execPack(db, sql, p, std::make_index_sequence<1>{});
  case 2: co_return co_await execPack(db, sql, p, std::make_index_sequence<2>{});
  case 3: co_return co_await execPack(db, sql, p, std::make_index_sequence<3>{});
  case 4: co_return co_await execPack(db, sql, p, std::make_index_sequence<4>{});
  case 5: co_return co_await execPack(db, sql, p, std::make_index_sequence<5>{});
  case 6: co_return co_await execPack(db, sql, p, std::make_index_sequence<6>{});
  case 7: co_return co_await execPack(db, sql, p, std::make_index_sequence<7>{});
  case 8: co_return co_await execPack(db, sql, p, std::make_index_sequence<8>{});
  case 9: co_return co_await execPack(db, sql, p, std::make_index_sequence<9>{});
  case 10: co_return co_await execPack(db, sql, p, std::make_index_sequence<10>{});
  case 11: co_return co_await execPack(db, sql, p, std::make_index_sequence<11>{});
  case 12: co_return co_await execPack(db, sql, p, std::make_index_sequence<12>{});
  case 13: co_return co_await execPack(db, sql, p, std::make_index_sequence<13>{});
  case 14: co_return co_await execPack(db, sql, p, std::make_index_sequence<14>{});
  case 15: co_return co_await execPack(db, sql, p, std::make_index_sequence<15>{});
  case 16: co_return co_await execPack(db, sql, p, std::make_index_sequence<16>{});
  case 17: co_return co_await execPack(db, sql, p, std::make_index_sequence<17>{});
  case 18: co_return co_await execPack(db, sql, p, std::make_index_sequence<18>{});
  case 19: co_return co_await execPack(db, sql, p, std::make_index_sequence<19>{});
  case 20: co_return co_await execPack(db, sql, p, std::make_index_sequence<20>{});
  default:
    throw std::runtime_error("Too many SQL parameters in salary increment query (" +
                             std::to_string(p.size()) + ", supported max 20).");
  }
}

drogon::Task<Result> exec(DbClientPtr db, const std::string &sql,
                          const std::vector<std::string> &p) {
  return execOn(std::move(db), sql, p);
}

drogon::Task<Result> exec(std::shared_ptr<drogon::orm::Transaction> tx,
                          const std::string &sql,
                          const std::vector<std::string> &p) {
  return execOn(std::move(tx), sql, p);
}

std::string employeeName(const Row &row, const char *first = "first_name",
                         const char *other = "other_name",
                         const char *last = "last_name") {
  std::string name;
  for (const char *key : {first, other, last}) {
    const auto part = row[key].as<std::string>();
    if (part.empty())
      continue;
    if (!name.empty())
      name += " ";
    name += part;
  }
  return name;
}

Json::Value batchRecord(const Row &row) {
  Json::Value item;
  item["id"] = row["id"].as<std::string>();
  item["version"] = row["version"].as<int>();
  item["mode"] = row["mode"].as<std::string>();
  item["salaryType"] = row["salary_type"].as<std::string>();
  item["isFixedAmount"] = row["is_fixed_amount"].as<bool>();
  item["amount"] = row["amount"].as<double>();
  item["percentage"] = row["percentage"].as<double>();
  item["employeeCount"] = row["employee_count"].as<int>();
  item["totalIncrement"] = row["total_increment"].as<double>();
  item["createdAt"] = row["created_at"].as<std::string>();
  for (const char *key : {"employee_category_id", "salary_grade_id",
                          "salary_notch_id"}) {
    const auto value = row[key].as<std::string>();
    const char *out = std::string(key) == "employee_category_id"
                          ? "employeeCategoryId"
                          : (std::string(key) == "salary_grade_id"
                                 ? "salaryGradeId"
                                 : "salaryNotchId");
    item[out] = value.empty() ? Json::Value() : Json::Value(value);
  }
  return item;
}

Json::Value historyRecord(const Row &row) {
  Json::Value item;
  item["id"] = row["id"].as<std::string>();
  item["version"] = row["version"].as<int>();
  item["batchId"] = row["batch_id"].as<std::string>();
  item["employeeId"] = row["employee_id"].as<std::string>();
  item["salaryInfoId"] = row["salary_info_id"].as<std::string>();
  item["employeeIdentifier"] = row["employee_identifier"].as<std::string>();
  item["employeeName"] = row["employee_name"].as<std::string>();
  item["mode"] = row["mode"].as<std::string>();
  item["salaryType"] = row["salary_type"].as<std::string>();
  item["isFixedAmount"] = row["is_fixed_amount"].as<bool>();
  item["amount"] = row["amount"].as<double>();
  item["percentage"] = row["percentage"].as<double>();
  item["previousSalary"] = row["previous_salary"].as<double>();
  item["currentSalary"] = row["current_salary"].as<double>();
  item["incrementAmount"] = row["increment_amount"].as<double>();
  item["createdAt"] = row["created_at"].as<std::string>();
  return item;
}

Json::Value candidateRecord(const Row &row) {
  Json::Value item;
  item["id"] = row["id"].as<std::string>();
  item["employeeId"] = row["employee_id"].as<std::string>();
  item["employeeIdentifier"] = row["employee_identifier"].as<std::string>();
  item["employeeName"] = employeeName(row);
  item["monthlySalary"] = row["monthly_salary"].as<double>();
  item["previousSalary"] = row["previous_salary"].as<double>();
  item["incrementAmount"] = 0;
  item["salaryType"] = row["salary_type"].as<std::string>();
  const auto categoryId = row["employee_category_id"].as<std::string>();
  item["employeeCategoryId"] =
      categoryId.empty() ? Json::Value() : Json::Value(categoryId);
  const auto gradeId = row["employee_salary_grade_id"].as<std::string>();
  item["employeeSalaryGradeId"] =
      gradeId.empty() ? Json::Value() : Json::Value(gradeId);
  const auto notchId = row["employee_salary_notch_id"].as<std::string>();
  item["employeeSalaryNotchId"] =
      notchId.empty() ? Json::Value() : Json::Value(notchId);
  const auto categoryName = row["category_name"].as<std::string>();
  item["employeeCategoryName"] =
      categoryName.empty() ? row["biodata_category_name"].as<std::string>()
                           : categoryName;
  const auto gradeName = row["grade_name"].as<std::string>();
  item["salaryGradeName"] = gradeName.empty()
                                ? row["biodata_grade_name"].as<std::string>()
                                : gradeName;
  const auto notchName = row["notch_name"].as<std::string>();
  item["salaryNotchName"] = notchName.empty()
                                ? row["biodata_notch_name"].as<std::string>()
                                : notchName;
  return item;
}

drogon::Task<dto::BaseApiResponse> listCandidates(
    const Json::Value &b, const utils::AuditIdentity &who,
    const std::string &unit) {
  dto::BaseApiResponse r;
  const auto mode = textField(b, "mode");
  const auto salaryType =
      textField(b, "salaryType").empty() ? "Salaried" : textField(b, "salaryType");
  const auto categoryId = textField(b, "categoryId");
  const auto gradeId = textField(b, "salaryGradeId");
  const auto notchId = textField(b, "salaryNotchId");

  if (salaryType != "Salaried" && salaryType != "Hourly")
    co_return fail("validation_error", "salaryType must be Salaried or Hourly.");
  if (mode == "by-category" && uuid(categoryId) == false)
    co_return fail("validation_error", "Select an employee category.");
  if (mode == "by-grade-notch" && (!uuid(gradeId) || !uuid(notchId)))
    co_return fail("validation_error", "Select a salary grade and notch.");
  if ((!categoryId.empty() && !uuid(categoryId)) ||
      (!gradeId.empty() && !uuid(gradeId)) ||
      (!notchId.empty() && !uuid(notchId)))
    co_return fail("validation_error", "Invalid setup reference.");

  // Legacy screens load employees only once their filter is chosen.
  Json::Value empty = Json::arrayValue;
  r.result["data"] = empty;
  r.result["totalCount"] = 0;
  r.success = true;
  if ((mode == "by-category" && categoryId.empty()) ||
      (mode == "by-grade-notch" && (gradeId.empty() || notchId.empty())))
    co_return r;

  std::string sql =
      "SELECT s.*, e.employee_identifier, e.first_name, e.other_name, "
      "e.last_name, e.category_name AS biodata_category_name, "
      "e.salary_grade_name AS biodata_grade_name, "
      "e.salary_notch_name AS biodata_notch_name, "
      "c.name AS category_name, g.name AS grade_name, n.notch AS notch_name "
      "FROM pay_employee_salary_info s "
      "JOIN hr_employee_biodata e ON e.id=s.employee_id AND "
      "e.tenant_id=s.tenant_id AND e.accounting_unit_id=s.accounting_unit_id "
      "AND e.is_deleted=false "
      "LEFT JOIN pay_employee_categories c ON c.id=s.employee_category_id "
      "AND c.is_deleted=false "
      "LEFT JOIN pay_salary_grades g ON g.id=s.employee_salary_grade_id "
      "AND g.is_deleted=false "
      "LEFT JOIN pay_salary_notches n ON n.id=s.employee_salary_notch_id "
      "AND n.is_deleted=false "
      "WHERE s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false "
      "AND s.salary_type=$3";
  std::vector<std::string> params{who.tenantId, unit, salaryType};
  // Employees classified before migration 063 carry only the stored biodata
  // name columns (category_name/salary_grade_name/salary_notch_name) with NULL
  // uuid refs, and the biodata screen still shows them under those names via
  // the catalogName fallback. Scope matching therefore accepts the uuid OR the
  // stored name, exactly like the display, so every employee the user sees in
  // a category is listed and postable here.
  if (mode == "by-category" || !categoryId.empty()) {
    params.push_back(categoryId);
    const auto n = std::to_string(params.size());
    sql += " AND (s.employee_category_id=$" + n + " OR e.category_id=$" + n +
           " OR lower(e.category_name)=lower((SELECT c2.name FROM "
           "pay_employee_categories c2 WHERE c2.id=$" + n + " AND "
           "c2.tenant_id=$1 AND c2.accounting_unit_id=$2 AND c2.is_deleted=false)))";
  }
  if (mode == "by-grade-notch" || !gradeId.empty()) {
    params.push_back(gradeId);
    const auto n = std::to_string(params.size());
    sql += " AND (s.employee_salary_grade_id=$" + n +
           " OR e.salary_grade_id=$" + n +
           " OR lower(e.salary_grade_name)=lower((SELECT g2.name FROM "
           "pay_salary_grades g2 WHERE g2.id=$" + n + " AND g2.tenant_id=$1 "
           "AND g2.accounting_unit_id=$2 AND g2.is_deleted=false)))";
  }
  if (mode == "by-grade-notch" || !notchId.empty()) {
    params.push_back(notchId);
    const auto n = std::to_string(params.size());
    sql += " AND (s.employee_salary_notch_id=$" + n +
           " OR e.salary_notch_id=$" + n +
           " OR lower(e.salary_notch_name)=lower((SELECT n2.notch FROM "
           "pay_salary_notches n2 WHERE n2.id=$" + n + " AND n2.tenant_id=$1 "
           "AND n2.accounting_unit_id=$2 AND n2.is_deleted=false)))";
  }
  sql += " ORDER BY lower(e.last_name), lower(e.first_name), s.id";
  auto db = drogon::app().getDbClient();
  auto rows = co_await exec(db, sql, params);
  r.result["data"] = Json::arrayValue;
  for (const auto &row : rows)
    r.result["data"].append(candidateRecord(row));
  r.result["totalCount"] = Json::UInt64(rows.size());
  co_return r;
}

drogon::Task<dto::BaseApiResponse> listBatches(
    const utils::AuditIdentity &who, const std::string &unit,
    const std::string &id) {
  dto::BaseApiResponse r;
  std::string sql =
      "SELECT * FROM pay_salary_increment_batches WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false";
  std::vector<std::string> params{who.tenantId, unit};
  if (!id.empty()) {
    sql += " AND id=$3";
    params.push_back(id);
  }
  sql += " ORDER BY created_at DESC, id";
  auto db = drogon::app().getDbClient();
  auto rows = co_await exec(db, sql, params);
  if (!id.empty() && rows.empty())
    co_return fail("not_found", "Salary increment batch not found.");
  r.result["data"] = Json::arrayValue;
  for (const auto &row : rows)
    r.result["data"].append(batchRecord(row));
  r.result["totalCount"] = Json::UInt64(rows.size());
  if (!id.empty())
    r.result = r.result["data"][0];
  r.success = true;
  co_return r;
}

drogon::Task<dto::BaseApiResponse> listHistory(
    const Json::Value &b, const utils::AuditIdentity &who,
    const std::string &unit, const std::string &id) {
  dto::BaseApiResponse r;
  std::string sql =
      "SELECT * FROM pay_salary_increment_history WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false";
  std::vector<std::string> params{who.tenantId, unit};
  auto addFilter = [&](const char *column, const std::string &value) {
    sql += std::string(" AND ") + column + "=$" +
           std::to_string(params.size() + 1);
    params.push_back(value);
  };
  if (!id.empty())
    addFilter("id", id);
  const auto batchId = textField(b, "batchId");
  if (uuid(batchId))
    addFilter("batch_id", batchId);
  const auto employeeId = textField(b, "employeeId");
  if (uuid(employeeId))
    addFilter("employee_id", employeeId);
  const auto mode = textField(b, "mode");
  if (mode == "across-board" || mode == "by-category" ||
      mode == "by-grade-notch")
    addFilter("mode", mode);
  sql += " ORDER BY created_at DESC, id";
  auto db = drogon::app().getDbClient();
  auto rows = co_await exec(db, sql, params);
  if (!id.empty() && rows.empty())
    co_return fail("not_found", "Salary increment history not found.");
  r.result["data"] = Json::arrayValue;
  for (const auto &row : rows)
    r.result["data"].append(historyRecord(row));
  r.result["totalCount"] = Json::UInt64(rows.size());
  if (!id.empty())
    r.result = r.result["data"][0];
  r.success = true;
  co_return r;
}

// Validated increment parameters shared by the preview checks and the batch.
struct IncrementSpec {
  std::string mode;
  std::string salaryType;
  bool isFixedAmount = true;
  double amount = 0;
  double percentage = 0;
  std::string categoryId;
  std::string gradeId;
  std::string notchId;
  // Live names of the selected scope refs, resolved at posting time so legacy
  // employees classified only by stored biodata names (pre-063 rows) match
  // the same scope as the candidate preview.
  std::string categoryName;
  std::string gradeName;
  std::string notchName;
};

bool parseSpec(const Json::Value &b, IncrementSpec &spec, std::string &err) {
  spec.mode = textField(b, "mode");
  if (spec.mode != "across-board" && spec.mode != "by-category" &&
      spec.mode != "by-grade-notch") {
    err = "Select a valid salary increase mode.";
    return false;
  }
  spec.salaryType = textField(b, "salaryType");
  if (spec.salaryType != "Salaried" && spec.salaryType != "Hourly") {
    err = "salaryType must be Salaried or Hourly.";
    return false;
  }
  if (!b.isMember("isFixedAmount") || !b["isFixedAmount"].isBool()) {
    err = "Select Fixed Amount or % of Basic.";
    return false;
  }
  spec.isFixedAmount = b["isFixedAmount"].asBool();
  if (spec.isFixedAmount) {
    if (!numberField(b, "amount", spec.amount) || spec.amount <= 0 ||
        spec.amount > 1000000000) {
      err = "Enter an amount greater than zero.";
      return false;
    }
  } else {
    if (!numberField(b, "percentage", spec.percentage) ||
        spec.percentage <= 0 || spec.percentage > 1000) {
      err = "Enter a percentage greater than zero and no more than 1000.";
      return false;
    }
  }
  spec.categoryId = textField(b, "categoryId");
  spec.gradeId = textField(b, "salaryGradeId");
  spec.notchId = textField(b, "salaryNotchId");
  if (spec.mode == "by-category" && !uuid(spec.categoryId)) {
    err = "Select an employee category.";
    return false;
  }
  if (spec.mode == "by-grade-notch" &&
      (!uuid(spec.gradeId) || !uuid(spec.notchId))) {
    err = "Select a salary grade and notch.";
    return false;
  }
  return true;
}

// The selected rows must still be in the preview scope of this business.
bool matchesScope(const IncrementSpec &spec, const Row &row) {
  const auto ieq = [](const std::string &a, const std::string &b) {
    if (a.size() != b.size())
      return false;
    for (std::size_t i = 0; i < a.size(); ++i)
      if (std::tolower(static_cast<unsigned char>(a[i])) !=
          std::tolower(static_cast<unsigned char>(b[i])))
        return false;
    return true;
  };
  if (row["salary_type"].as<std::string>() != spec.salaryType)
    return false;
  if (spec.mode == "by-category") {
    const bool inSalaryInfo =
        row["employee_category_id"].as<std::string>() == spec.categoryId;
    const bool inBiodata = row["biodata_category_id"].as<std::string>() ==
                           spec.categoryId;
    // Legacy rows are classified only by the stored biodata name (see
    // listCandidates); match the selected category's live name for them.
    const bool byName = !spec.categoryName.empty() &&
                        ieq(row["biodata_category_name"].as<std::string>(),
                            spec.categoryName);
    if (!inSalaryInfo && !inBiodata && !byName)
      return false;
  }
  if (spec.mode == "by-grade-notch") {
    const bool grade =
        row["employee_salary_grade_id"].as<std::string>() == spec.gradeId ||
        row["biodata_grade_id"].as<std::string>() == spec.gradeId ||
        (!spec.gradeName.empty() &&
         ieq(row["biodata_grade_name"].as<std::string>(), spec.gradeName));
    const bool notch =
        row["employee_salary_notch_id"].as<std::string>() == spec.notchId ||
        row["biodata_notch_id"].as<std::string>() == spec.notchId ||
        (!spec.notchName.empty() &&
         ieq(row["biodata_notch_name"].as<std::string>(), spec.notchName));
    if (!grade || !notch)
      return false;
  }
  return true;
}

drogon::Task<dto::BaseApiResponse> processIncrement(
    const Json::Value &b, const utils::AuditIdentity &who,
    const std::string &unit) {
  dto::BaseApiResponse r;
  IncrementSpec spec;
  std::string err;
  if (!parseSpec(b, spec, err))
    co_return fail("validation_error", err.c_str());
  if (!b.isMember("salaryData") || !b["salaryData"].isArray() ||
      b["salaryData"].empty())
    co_return fail("validation_error", "Select at least one employee.");
  if (b["salaryData"].size() > 500)
    co_return fail("validation_error", "A batch can include at most 500 employees.");

  // Validate live setup references for the selected mode inside the business
  // and resolve their names for the stored-name scope match (see
  // listCandidates).
  if (spec.mode == "by-category" || spec.mode == "by-grade-notch") {
    auto dbCheck = drogon::app().getDbClient();
    // Flat await on purpose (see unit_guard): helper Tasks that await other
    // helper Tasks crash the mock runtime used by the users tests.
    auto resolveRef = [&](const char *table, const std::string &ref,
                          const char *nameColumn) -> drogon::Task<std::string> {
      const std::string sql = std::string("SELECT ") + nameColumn + " FROM " +
                              table +
                              " WHERE tenant_id=$1 AND accounting_unit_id=$2 "
                              "AND id=$3 AND is_deleted=false";
      auto found = co_await dbCheck->execSqlCoro(sql, who.tenantId, unit, ref);
      co_return found.empty() ? std::string{}
                              : found[0][nameColumn].as<std::string>();
    };
    if (spec.mode == "by-category") {
      spec.categoryName = co_await resolveRef("pay_employee_categories",
                                              spec.categoryId, "name");
      if (spec.categoryName.empty())
        co_return fail("validation_error", "Employee category must belong to the selected business.");
    }
    if (spec.mode == "by-grade-notch") {
      spec.gradeName =
          co_await resolveRef("pay_salary_grades", spec.gradeId, "name");
      if (spec.gradeName.empty())
        co_return fail("validation_error", "Salary grade must belong to the selected business.");
      spec.notchName =
          co_await resolveRef("pay_salary_notches", spec.notchId, "notch");
      if (spec.notchName.empty())
        co_return fail("validation_error", "Salary notch must belong to the selected business.");
    }
  }

  auto db = drogon::app().getDbClient();
  auto tx = co_await db->newTransactionCoro();
  const std::vector<std::string> noParams{};
  co_await exec(tx, "SET LOCAL lock_timeout='5s'", noParams);
  co_await exec(tx, "SET LOCAL statement_timeout='15s'", noParams);

  struct Prepared {
    std::string salaryInfoId;
    std::string employeeId;
    std::string employeeIdentifier;
    std::string employeeName;
    double previousSalary = 0;
    double incrementAmount = 0;
    double currentSalary = 0;
  };
  std::vector<Prepared> prepared;
  std::set<std::string> seenEmployees;
  double totalIncrement = 0;

  for (const auto &entry : b["salaryData"]) {
    if (!entry.isObject()) {
      tx->rollback();
      co_return fail("validation_error", "Each salary row must be an object.");
    }
    const auto salaryInfoId = textField(entry, "id");
    const auto employeeId = textField(entry, "employeeId");
    if ((salaryInfoId.empty() && !uuid(employeeId)) ||
        (!salaryInfoId.empty() && !uuid(salaryInfoId))) {
      tx->rollback();
      co_return fail("validation_error", "Invalid employee reference in salaryData.");
    }

    std::string sql =
        "SELECT s.*, e.employee_identifier, e.first_name, e.other_name, "
        "e.last_name, e.category_id AS biodata_category_id, "
        "e.salary_grade_id AS biodata_grade_id, "
        "e.salary_notch_id AS biodata_notch_id, "
        "e.category_name AS biodata_category_name, "
        "e.salary_grade_name AS biodata_grade_name, "
        "e.salary_notch_name AS biodata_notch_name "
        "FROM pay_employee_salary_info s "
        "JOIN hr_employee_biodata e ON e.id=s.employee_id AND "
        "e.tenant_id=s.tenant_id AND e.accounting_unit_id=s.accounting_unit_id "
        "AND e.is_deleted=false "
        "WHERE s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false ";
    std::vector<std::string> params{who.tenantId, unit};
    if (!salaryInfoId.empty()) {
      sql += "AND s.id=$3 FOR UPDATE OF s";
      params.push_back(salaryInfoId);
    } else {
      sql += "AND s.employee_id=$3 FOR UPDATE OF s";
      params.push_back(employeeId);
    }
    auto rows = co_await exec(tx, sql, params);
    if (rows.empty()) {
      tx->rollback();
      co_return fail("not_found", "Employee salary info not found in this business.");
    }
    const auto &row = rows[0];
    const auto id = row["id"].as<std::string>();
    const auto empId = row["employee_id"].as<std::string>();
    const auto identifier = row["employee_identifier"].as<std::string>();
    if (!seenEmployees.insert(empId).second) {
      tx->rollback();
      co_return fail("validation_error", "Employee " + identifier +
                                             " appears more than once in the batch.");
    }
    if (!matchesScope(spec, row)) {
      tx->rollback();
      co_return fail("validation_error", "Employee " + identifier +
                                             " is outside the selected preview scope.");
    }
    // Round the stored salary to cents before deriving anything: the frontend
    // preview computes from the rounded value too (salary-increments.ts), and
    // the history CHECK current_salary = previous_salary + increment_amount
    // then holds exactly for numeric(18,4) salaries with sub-cent digits.
    const double previous = round2(row["monthly_salary"].as<double>());
    double submittedPrevious = 0;
    if (numberField(entry, "previousSalary", submittedPrevious) &&
        std::fabs(submittedPrevious - previous) > 0.01) {
      tx->rollback();
      co_return fail("conflict", "Salary for " + identifier +
                                     " changed since the preview. Reload employees and try again.");
    }
    const double increment =
        spec.isFixedAmount ? round2(spec.amount)
                           : round2(previous * spec.percentage / 100.0);
    if (increment <= 0) {
      tx->rollback();
      co_return fail("validation_error", "Increment for " + identifier +
                                             " must be greater than zero.");
    }
    double submittedIncrement = 0;
    if (numberField(entry, "incrementAmount", submittedIncrement) &&
        std::fabs(submittedIncrement - increment) > 0.01) {
      tx->rollback();
      co_return fail("conflict", "Previewed increment for " + identifier +
                                     " no longer matches the current salary. Reload and preview again.");
    }
    Prepared item;
    item.salaryInfoId = id;
    item.employeeId = empId;
    item.employeeIdentifier = identifier;
    item.employeeName = employeeName(row);
    item.previousSalary = previous;
    item.incrementAmount = increment;
    // previous and increment are both rounded to cents, so the sum is exact
    // and satisfies the migration CHECK by construction.
    item.currentSalary = previous + increment;
    prepared.push_back(std::move(item));
    totalIncrement = round2(totalIncrement + increment);
  }

  const std::vector<std::string> batchParams{
      who.tenantId, unit, spec.mode, spec.salaryType,
      spec.isFixedAmount ? "true" : "false",
      decimalText(spec.isFixedAmount ? spec.amount : 0),
      decimalText(spec.isFixedAmount ? 0 : spec.percentage),
      spec.categoryId.empty() ? std::string{} : spec.categoryId,
      spec.gradeId.empty() ? std::string{} : spec.gradeId,
      spec.notchId.empty() ? std::string{} : spec.notchId,
      std::to_string(prepared.size()), decimalText(totalIncrement), who.userId};
  auto batchRows = co_await exec(
      tx,
      "INSERT INTO pay_salary_increment_batches(tenant_id,accounting_unit_id,"
      "mode,salary_type,is_fixed_amount,amount,percentage,"
      "employee_category_id,salary_grade_id,salary_notch_id,"
      "employee_count,total_increment,created_by_user_id) "
      // NULLIF hides the parameter from PostgreSQL's target-column type
      // inference, so the uuid columns need explicit casts (same pattern as
      // DmDocuments/DmEnterprise); untyped params default to text and the
      // insert aborts with 'uuid but expression is of type text'.
      "VALUES($1,$2,$3,$4,$5,$6,$7,NULLIF($8,'')::uuid,NULLIF($9,'')::uuid,"
      "NULLIF($10,'')::uuid,$11,$12,$13) RETURNING *",
      batchParams);
  const auto batchId = batchRows[0]["id"].as<std::string>();

  Json::Value history = Json::arrayValue;
  for (const auto &item : prepared) {
    const std::vector<std::string> updateParams{
        decimalText(item.previousSalary), decimalText(item.currentSalary),
        who.userId, who.tenantId, unit, item.salaryInfoId};
    co_await exec(
        tx,
        "UPDATE pay_employee_salary_info SET previous_salary=$1,"
        "monthly_salary=$2,last_modified_at=now(),"
        "last_modified_by_user_id=$3,version=version+1 "
        "WHERE tenant_id=$4 AND accounting_unit_id=$5 AND id=$6",
        updateParams);

    const std::vector<std::string> insertParams{
        who.tenantId, unit, batchId, item.employeeId, item.salaryInfoId,
        item.employeeIdentifier, item.employeeName, spec.mode,
        spec.salaryType, spec.isFixedAmount ? "true" : "false",
        decimalText(spec.isFixedAmount ? spec.amount : 0),
        decimalText(spec.isFixedAmount ? 0 : spec.percentage),
        decimalText(item.previousSalary), decimalText(item.currentSalary),
        decimalText(item.incrementAmount), who.userId};
    auto inserted = co_await exec(
        tx,
        "INSERT INTO pay_salary_increment_history(tenant_id,accounting_unit_id,"
        "batch_id,employee_id,salary_info_id,employee_identifier,employee_name,"
        "mode,salary_type,is_fixed_amount,amount,percentage,previous_salary,"
        "current_salary,increment_amount,created_by_user_id) "
        "VALUES($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14,$15,$16) "
        "RETURNING *",
        insertParams);
    history.append(historyRecord(inserted[0]));
  }

  if (!(co_await utils::CommitTransaction{std::move(tx)}))
    co_return fail("database_error", "Unable to post the salary increment.");

  r.result["batchId"] = batchId;
  r.result["processedCount"] = Json::UInt64(prepared.size());
  r.result["totalIncrement"] = totalIncrement;
  r.result["data"] = history;
  r.success = true;
  co_return r;
}

} // namespace

bool isIncrementResource(const std::string &resource) {
  return resource == "salary-increments" ||
         resource == "salary-increment-candidates" ||
         resource == "salary-increment-batches" ||
         resource == "salary-increment-history";
}

drogon::Task<dto::BaseApiResponse> execute(const std::string &resource,
                                           const std::string &action,
                                           const std::string &id,
                                           const Json::Value &body,
                                           const utils::AuditIdentity &who,
                                           const std::string &unit) {
  dto::BaseApiResponse r;
  if (resource == "salary-increment-candidates") {
    if (action != "list")
      co_return fail("validation_error", "Invalid salary increment operation.");
    co_return co_await listCandidates(body, who, unit);
  }
  if (resource == "salary-increment-batches") {
    if (action != "list" && action != "get")
      co_return fail("validation_error", "Invalid salary increment operation.");
    co_return co_await listBatches(who, unit, action == "get" ? id : "");
  }
  if (resource == "salary-increment-history" || resource == "salary-increments") {
    if (action == "list" || action == "get")
      co_return co_await listHistory(body, who, unit, action == "get" ? id : "");
    if (resource == "salary-increments" && action == "create")
      co_return co_await processIncrement(body, who, unit);
    co_return fail("validation_error", "Invalid salary increment operation.");
  }
  co_return fail("validation_error", "Unknown payroll setup resource.");
}

} // namespace business_desk::domain_services::payroll_increments
