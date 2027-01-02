//
// Payroll processing service: pre-payroll checklist, processing runs, proposed
// journal entries and ledger posting.
//
// The calculation follows templates/ProcessPayManager.cs (the legacy TopazERP
// payroll engine) with three deliberate corrections, each noted where it
// matters:
//   1. Graduated income tax applies each band's rate to the slice of taxable
//      income inside that band. The legacy loop ordered bands by rate and used
//      the remaining balance as the slice, which under-taxed high incomes.
//   2. Overtime is taxed once, as part of taxable income, instead of also being
//      charged a separate 5%/10% overtime deduction on top.
//   3. Re-processing a month soft deletes the previous live result set (the
//      legacy engine hard deleted every monthly row, including other periods).
//
// The itemised rows the legacy engine wrote into its Monthly* tables
// (MonthlyAllowance, MonthlyDeduction, ...) land in pay_monthly_ledger
// (migration 068), one typed row per line; the legacy monthly table names and
// Paymaster remain available as compatibility views over it and
// pay_monthly_results. Posting a run archives that month: the posted run's
// live rows are copied into pay_monthly_results_hist / pay_monthly_ledger_hist
// in the posting transaction (PostPayroll parity), and the float payout keeps
// the archive's payment state in step.
//

#include "PayrollProcessingService.h"
#include "PayrollProcessingInternal.h"
#include "PayrollScheduleInternal.h"
#include "PayrollSpecialEarningsInternal.h"

#include "domain_services/gl/JournalService.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace business_desk::domain_services {
namespace {

using drogon::orm::DbClientPtr;
using drogon::orm::Result;
using drogon::orm::Row;

dto::BaseApiResponse fail(const std::string &code, const std::string &message) {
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

std::string trim(const std::string &text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  const auto last = text.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? std::string{}
                                    : text.substr(first, last - first + 1);
}

std::string column(const Row &row, const std::string &name) {
  return row[name].isNull() ? std::string() : row[name].as<std::string>();
}

double number(const Row &row, const std::string &name) {
  const auto text = column(row, name);
  if (text.empty())
    return 0.0;
  try {
    return std::stod(text);
  } catch (...) {
    return 0.0;
  }
}

std::string bodyText(const Json::Value &b, const char *key) {
  return b.isMember(key) && b[key].isString() ? b[key].asString()
                                              : std::string();
}

int bodyInt(const Json::Value &b, const char *key, int fallback) {
  if (!b.isMember(key))
    return fallback;
  if (b[key].isInt())
    return b[key].asInt();
  if (b[key].isString()) {
    try {
      return std::stoi(b[key].asString());
    } catch (...) {
      return fallback;
    }
  }
  return fallback;
}

double round2(double value) { return std::round(value * 100.0) / 100.0; }

// Two-decimal money text for numeric(18,2) columns and journal amounts.
std::string money(double value) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(2) << value;
  return out.str();
}

// Truncates to at most `limit` bytes without cutting a UTF-8 sequence.
std::string utf8Clamp(const std::string &value, std::size_t limit) {
  if (value.size() <= limit)
    return value;
  std::size_t end = limit;
  while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80)
    --end;
  return value.substr(0, end);
}

std::string jsonText(const Json::Value &value) {
  Json::StreamWriterBuilder builder;
  builder["indentation"] = "";
  return Json::writeString(builder, value);
}

// The pay_process_runs.checklist column is constrained to a jsonb array, but
// the checklist itself serialises as an object. Wrap it in a single-element
// array for storage; the run-detail read unwraps it back to the object.
std::string jsonTextChecklistArray(const Json::Value &value) {
  Json::Value wrapped(Json::arrayValue);
  wrapped.append(value);
  return jsonText(wrapped);
}

Json::Value moneyValue(double value) {
  return Json::Value(round2(value));
}

std::string monthName(int month) {
  static const char *names[] = {"January",   "February", "March",    "April",
                                "May",       "June",     "July",     "August",
                                "September", "October",  "November", "December"};
  return month >= 1 && month <= 12 ? names[month - 1] : "Period";
}

std::string periodLabel(int month, int year) {
  return monthName(month) + " " + std::to_string(year);
}

// ---------------------------------------------------------------------------
// SQL helpers
// ---------------------------------------------------------------------------

template <typename Db, std::size_t... I>
drogon::Task<Result> execPack(Db db, const std::string &sql,
                              const std::vector<std::string> &p,
                              std::index_sequence<I...>) {
  co_return co_await db->execSqlCoro(sql, p[I]...);
}

// Binds exactly N parameters. Plain function, not a coroutine: it only returns
// the task that execPack builds.
template <typename Db, std::size_t N>
drogon::Task<Result> execFixed(Db db, const std::string &sql,
                               const std::vector<std::string> &p) {
  return execPack(db, sql, p, std::make_index_sequence<N>{});
}

// Picks the arity at run time from a table. This is deliberately not a
// coroutine with a switch of co_return co_await arms: GCC 11 hits an internal
// compiler error (morph_fn_to_coro) when the checklist coroutine is compiled
// with that shape.
template <typename Db, std::size_t... N>
drogon::Task<Result> execByArity(Db db, const std::string &sql,
                                 const std::vector<std::string> &p,
                                 std::index_sequence<N...>) {
  using Runner = drogon::Task<Result> (*)(Db, const std::string &,
                                          const std::vector<std::string> &);
  static constexpr Runner runners[] = {&execFixed<Db, N>...};
  if (p.size() >= sizeof...(N))
    throw std::runtime_error("Too many SQL parameters in payroll query.");
  return runners[p.size()](db, sql, p);
}

template <typename Db>
drogon::Task<Result> exec(Db db, const std::string &sql,
                          const std::vector<std::string> &p) {
  return execByArity(db, sql, p, std::make_index_sequence<16>{});
}

// ---------------------------------------------------------------------------
// Pre-payroll checklist
// ---------------------------------------------------------------------------

struct Check {
  std::string key;
  std::string label;
  std::string status; // pass | warning | blocked
  std::string detail;
  std::string actionPath;
  std::string actionLabel;
};

struct Step {
  std::string key;
  std::string title;
  std::string description;
  std::string icon;
  std::vector<Check> checks;
};

struct Checklist {
  std::vector<Step> steps;
  int month = 0;
  int year = 0;
  int daysInPeriod = 0;
  int employees = 0;
  int skipped = 0;
  int blockers = 0;
  int warnings = 0;
  int passing = 0;
  double projectedGross = 0;
  double projectedNet = 0;
  double floatBalance = 0;
  bool floatCovered = false;
  bool hasFloat = false;
  std::string floatCurrency;
  std::string previousRunId;
  int previousAttempt = 0;
  std::string previousCompletedAt;
  std::string previousStatus;
  int mappedAccounts = 0;
  std::string payMonthName;
  bool canProcess = false;

  [[nodiscard]] Json::Value toJson() const {
    Json::Value out;
    out["period"]["month"] = month;
    out["period"]["year"] = year;
    out["period"]["label"] = periodLabel(month, year);
    out["period"]["daysInPeriod"] = daysInPeriod;
    out["period"]["payMonth"] = payMonthName;
    out["totals"]["employees"] = employees;
    out["totals"]["skipped"] = skipped;
    out["totals"]["blockers"] = blockers;
    out["totals"]["warnings"] = warnings;
    out["totals"]["passed"] = passing;
    out["totals"]["checks"] = static_cast<int>(passing + warnings + blockers);
    out["totals"]["mappedPostingAccounts"] = mappedAccounts;
    out["projection"]["gross"] = moneyValue(projectedGross);
    out["projection"]["net"] = moneyValue(projectedNet);
    out["float"]["balance"] = moneyValue(floatBalance);
    out["float"]["currencyCode"] = floatCurrency;
    out["float"]["exists"] = hasFloat;
    out["float"]["covered"] = floatCovered;
    out["previousRun"]["exists"] = !previousRunId.empty();
    out["previousRun"]["id"] = previousRunId;
    out["previousRun"]["attempt"] = previousAttempt;
    out["previousRun"]["completedAt"] = previousCompletedAt;
    out["previousRun"]["status"] = previousStatus;
    out["canProcess"] = canProcess;
    out["steps"] = Json::arrayValue;
    for (const auto &step : steps) {
      Json::Value s;
      s["key"] = step.key;
      s["title"] = step.title;
      s["description"] = step.description;
      s["icon"] = step.icon;
      s["checks"] = Json::arrayValue;
      for (const auto &check : step.checks) {
        Json::Value c;
        c["key"] = check.key;
        c["label"] = check.label;
        c["status"] = check.status;
        c["detail"] = check.detail;
        c["actionPath"] = check.actionPath;
        c["actionLabel"] = check.actionLabel;
        s["checks"].append(c);
      }
      out["steps"].append(s);
    }
    return out;
  }
};

Check makeCheck(const std::string &key, const std::string &label,
                const std::string &status, const std::string &detail,
                const std::string &actionPath = std::string(),
                const std::string &actionLabel = std::string()) {
  Check c;
  c.key = key;
  c.label = label;
  c.status = status;
  c.detail = detail;
  c.actionPath = actionPath;
  c.actionLabel = actionLabel;
  return c;
}

void tally(Checklist &checklist) {
  checklist.passing = 0;
  checklist.warnings = 0;
  checklist.blockers = 0;
  for (const auto &step : checklist.steps) {
    for (const auto &check : step.checks) {
      if (check.status == "blocked")
        ++checklist.blockers;
      else if (check.status == "warning")
        ++checklist.warnings;
      else
        ++checklist.passing;
    }
  }
  checklist.canProcess = checklist.blockers == 0 && checklist.employees > 0;
}

// Values read from the database for the checklist. Plain data, so the
// check-building code can run outside the coroutine.
struct ChecklistFacts {
  bool payMonthMatches = false;
  std::string payMonthDetail;
  bool hasDefaultStatus = false;
  std::string statusName;
  int missingSalary = 0;
  int missingBank = 0;
  int taxBands = 0;
  double taxMax = 0;
  int ssnitCovered = 0;
  int pendingLoans = 0;
  int pendingAdvances = 0;
  int daysRows = 0;
  int overtimeRows = 0;
  int bonusRows = 0;
  int onetimeDeductions = 0;
};

// Builds the pre-payroll steps from the facts the coroutine gathered. Plain
// function, not a coroutine: the check text is string work with no awaits.
Checklist buildChecklist(Checklist c, const ChecklistFacts &f) {
  // -------------------------------------------------------------------------
  // Step 1: period and calendar
  // -------------------------------------------------------------------------
  Step period;
  period.key = "period";
  period.title = "Pay period & calendar";
  period.description =
      "Confirm the pay month and the working days payroll will be prorated by.";
  period.icon = "calendar-days";
  period.checks.push_back(
      makeCheck("pay-month", "Pay month initialized",
                f.payMonthMatches ? "pass" : "blocked", f.payMonthDetail,
                "/payroll/setup/initialize-pay-month", "Initialize pay month"));
  period.checks.push_back(makeCheck(
      "pay-calendar", "Pay calendar days",
      c.daysInPeriod > 0 ? "pass" : "blocked",
      c.daysInPeriod > 0
          ? std::to_string(c.daysInPeriod) + " working days for " +
                periodLabel(c.month, c.year) + "."
          : "No pay calendar days are set for " + periodLabel(c.month, c.year) +
                "; proration cannot be calculated.",
      "/payroll/setup/pay-calendar", "Open pay calendar"));
  c.steps.push_back(period);

  // -------------------------------------------------------------------------
  // Step 2: employees and salary data
  // -------------------------------------------------------------------------
  Step workforce;
  workforce.key = "workforce";
  workforce.title = "Employees & salary data";
  workforce.description =
      "Payroll only calculates employees in the default employee status.";
  workforce.icon = "users";
  if (!f.hasDefaultStatus) {
    workforce.checks.push_back(makeCheck(
        "active-employees", "Employees on payroll", "blocked",
        "No default employee status is set, so payroll cannot tell who to pay.",
        "/payroll/setup/employee-status", "Set default status"));
  } else {
    const std::string statusName = f.statusName;
    workforce.checks.push_back(makeCheck(
        "active-employees", "Employees on payroll",
        c.employees > 0 ? "pass" : "blocked",
        c.employees > 0 ? std::to_string(c.employees) + " employee(s) in status " +
                              statusName + "."
                        : "No employees carry the default status " +
                              statusName + ".",
        "/payroll/people/employee-bio-data", "Review employees"));
  }
  workforce.checks.push_back(makeCheck(
      "salary-info", "Salary information",
      f.missingSalary == 0 ? "pass" : "warning",
      f.missingSalary == 0
          ? "Every active employee has salary information."
          : std::to_string(f.missingSalary) +
                " employee(s) have no monthly salary and will be skipped.",
      "/payroll/people/employee-salary-info-missing", "Fix missing salaries"));
  workforce.checks.push_back(makeCheck(
      "bank-details", "Payment details",
      f.missingBank == 0 ? "pass" : "warning",
      f.missingBank == 0
          ? "Every paid employee has bank and account details."
          : std::to_string(f.missingBank) +
                " employee(s) have no bank account; they can be calculated but "
                "not paid into a bank account.",
      "/payroll/people/employee-salary-info", "Review bank details"));
  c.steps.push_back(workforce);

  // -------------------------------------------------------------------------
  // Step 3: statutory setup
  // -------------------------------------------------------------------------
  Step statutory;
  statutory.key = "statutory";
  statutory.title = "Statutory setup";
  statutory.description =
      "Tax bands and SSNIT/pension contributions drive every deduction.";
  statutory.icon = "landmark";
  statutory.checks.push_back(makeCheck(
      "tax-table", "Income tax table",
      f.taxBands > 0 && f.taxMax > 0 ? "pass" : "blocked",
      f.taxBands > 0 && f.taxMax > 0
          ? std::to_string(f.taxBands) + " tax band(s) configured."
          : "The income tax table has no bands; PAYE cannot be calculated.",
      "/payroll/setup/tax-table", "Open tax table"));
  statutory.checks.push_back(makeCheck(
      "ssnit", "SSNIT & pension records",
      f.ssnitCovered == 0 ? "warning"
                        : (f.ssnitCovered < c.employees ? "warning" : "pass"),
      f.ssnitCovered == 0
          ? "No employee has an SSNIT record; statutory contributions will be "
            "zero."
          : std::to_string(f.ssnitCovered) + " employee(s) have SSNIT records" +
                (f.ssnitCovered < c.employees
                     ? " (" + std::to_string(c.employees - f.ssnitCovered) +
                           " without)."
                     : "."),
      "/payroll/people/employee-ssnit", "Review SSNIT"));
  c.steps.push_back(statutory);

  // -------------------------------------------------------------------------
  // Step 4: period entries and approvals
  // -------------------------------------------------------------------------
  Step entries;
  entries.key = "entries";
  entries.title = "Period entries & approvals";
  entries.description =
      "Days worked, overtime, one-time items and approvals feed this period.";
  entries.icon = "clipboard-check";
  entries.checks.push_back(makeCheck(
      "period-entries", "Period entries",
      "pass",
      std::to_string(f.daysRows) + " days-worked, " +
          std::to_string(f.overtimeRows) + " overtime and " +
          std::to_string(f.bonusRows) + " one-time earning row(s) for " +
          periodLabel(c.month, c.year) + ".",
      "/payroll/people/employee-days-worked", "Review entries"));
  entries.checks.push_back(makeCheck(
      "approvals", "Pending approvals",
      (f.pendingLoans + f.pendingAdvances) == 0 ? "pass" : "warning",
      (f.pendingLoans + f.pendingAdvances) == 0
          ? "No loan or salary advance approvals are outstanding."
          : std::to_string(f.pendingLoans) + " loan(s) and " +
                std::to_string(f.pendingAdvances) +
                " advance(s) are still pending and will not be deducted.",
      "/payroll/people/employee-loans", "Review approvals"));
  entries.checks.push_back(makeCheck(
      "onetime-deductions", "One-time deductions",
      "pass",
      std::to_string(f.onetimeDeductions) +
          " one-time deduction row(s) will be applied to this period.",
      "/payroll/people/onetime-deduction", "Review deductions"));
  c.steps.push_back(entries);

  // -------------------------------------------------------------------------
  // Step 5: float funding and payout readiness
  // -------------------------------------------------------------------------
  Step funding;
  funding.key = "funding";
  funding.title = "Salary float";
  funding.description =
      "Fund the float to pay net salaries straight into employee accounts.";
  funding.icon = "wallet";
  funding.checks.push_back(makeCheck(
      "float-account", "Float account",
      c.hasFloat ? "pass" : "warning",
      c.hasFloat ? "Float balance " + money(c.floatBalance) + " " +
                       (c.floatCurrency.empty() ? "" : c.floatCurrency) + "."
                 : "No float account yet; create one by funding it.",
      "/payroll/process/float-account", "Fund float"));
  funding.checks.push_back(makeCheck(
      "float-coverage", "Float covers net pay",
      c.floatCovered ? "pass" : "warning",
      c.floatCovered
          ? "Float covers the projected net pay of " + money(c.projectedNet) +
                "."
          : "Projected net pay is " + money(c.projectedNet) + "; fund " +
                money(std::max(0.0, c.projectedNet - c.floatBalance)) +
                " more to pay every employee from the float.",
      "/payroll/process/float-account", "Fund float"));
  c.steps.push_back(funding);

  // -------------------------------------------------------------------------
  // Step 6: posting accounts and run
  // -------------------------------------------------------------------------
  Step review;
  review.key = "review";
  review.title = "Posting & run";
  review.description =
      "Posting accounts turn the run into a balanced journal you confirm.";
  review.icon = "book-open";
  review.checks.push_back(makeCheck(
      "posting-accounts", "Payroll posting accounts",
      c.mappedAccounts >= 10 ? "pass" : "warning",
      std::to_string(c.mappedAccounts) +
          " of 11 payroll posting accounts are mapped. You can still process; "
          "posting needs every account the run uses.",
      "/payroll/process/posting-accounts", "Map accounts"));
  review.checks.push_back(makeCheck(
      "previous-run", "Previous results for this period",
      "pass",
      c.previousRunId.empty()
          ? "First run for " + periodLabel(c.month, c.year) + "."
          : "Run " + std::to_string(c.previousAttempt) + " for " +
                periodLabel(c.month, c.year) +
                " will be superseded: its live results are soft deleted and "
                "kept for audit.",
      "", ""));
  c.steps.push_back(review);

  tally(c);
  return c;
}

drogon::Task<Checklist> evaluateChecklist(const std::string &tenant,
                                          const std::string &unit, int month,
                                          int year) {
  Checklist c;
  c.month = month;
  c.year = year;
  auto db = drogon::app().getDbClient();

  const std::vector<std::string> periodParams{tenant, unit,
                                              std::to_string(month),
                                              std::to_string(year)};

  // Pay month singleton and calendar days for the selected period.
  const std::vector<std::string> args_557{tenant, unit};
  const auto payMonthRows = co_await exec(
      db,
      "SELECT month, year FROM pay_months WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false",
      args_557);
  bool payMonthMatches = false;
  std::string payMonthDetail =
      "Initialize the pay month before payroll can be calculated.";
  if (!payMonthRows.empty()) {
    const int storedMonth = payMonthRows[0]["month"].as<int>();
    const int storedYear = payMonthRows[0]["year"].as<int>();
    c.payMonthName = periodLabel(storedMonth, storedYear);
    payMonthMatches = storedMonth == month && storedYear == year;
    payMonthDetail = payMonthMatches
                         ? "Current pay month is " + c.payMonthName + "."
                         : "Current pay month is " + c.payMonthName +
                               "; change it to " + periodLabel(month, year) +
                               " before processing this period.";
  }

  const std::vector<std::string> args_577{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto calendarRows = co_await exec(
      db,
      "SELECT d.days::text AS days FROM pay_calendars p JOIN "
      "pay_calendar_details d ON d.tenant_id=p.tenant_id AND "
      "d.accounting_unit_id=p.accounting_unit_id AND "
      "d.pay_calendar_id=p.id AND d.is_deleted=false AND d.month=$3 "
      "WHERE p.tenant_id=$1 AND p.accounting_unit_id=$2 AND p.year=$4 AND "
      "p.is_deleted=false",
      args_577);
  if (!calendarRows.empty())
    c.daysInPeriod = std::stoi(column(calendarRows[0], "days"));

  // Employees on payroll use the business's default employee status, matching
  // the legacy ProcessPayroll(defaultStatusId) contract.
  const std::vector<std::string> args_591{tenant, unit};
  const auto statusRows = co_await exec(
      db,
      "SELECT id, name FROM pay_employee_statuses WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND is_default=true "
      "LIMIT 1",
      args_591);

  int employeeRows = 0;
  int missingSalary = 0;
  int missingBank = 0;
  double salaryTotal = 0;
  if (!statusRows.empty()) {
    const std::string statusId = column(statusRows[0], "id");
    const std::vector<std::string> args_604{tenant, unit, statusId};
    const auto counts = co_await exec(
        db,
        "SELECT count(*)::int AS employees, "
        "count(*) FILTER (WHERE si.id IS NULL OR si.monthly_salary <= 0)::int "
        "AS missing_salary, "
        "count(*) FILTER (WHERE si.id IS NOT NULL AND (si.bank_id IS NULL OR "
        "btrim(si.account_number)=''))::int AS missing_bank, "
        "COALESCE(SUM(si.monthly_salary),0)::text AS salary_total "
        "FROM hr_employee_biodata e LEFT JOIN pay_employee_salary_info si ON "
        "si.tenant_id=e.tenant_id AND "
        "si.accounting_unit_id=e.accounting_unit_id AND "
        "si.employee_id=e.id AND si.is_deleted=false "
        "WHERE e.tenant_id=$1 AND e.accounting_unit_id=$2 AND "
        "e.is_deleted=false AND e.status=$3::uuid",
        args_604);
    if (!counts.empty()) {
      employeeRows = counts[0]["employees"].as<int>();
      missingSalary = counts[0]["missing_salary"].as<int>();
      missingBank = counts[0]["missing_bank"].as<int>();
      salaryTotal = number(counts[0], "salary_total");
    }
    c.employees = std::max(0, employeeRows - missingSalary);
    c.skipped = missingSalary;
  }

  const std::vector<std::string> args_629{tenant, unit};
  const auto taxRows = co_await exec(
      db,
      "SELECT count(*)::int AS bands, "
      "COALESCE(MAX(upper_limit_of_amount),0)::text AS max_limit "
      "FROM pay_tax_tables WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "is_deleted=false",
      args_629);
  const int taxBands = taxRows.empty() ? 0 : taxRows[0]["bands"].as<int>();
  const double taxMax =
      taxRows.empty() ? 0.0 : number(taxRows[0], "max_limit");

  const std::vector<std::string> args_640{tenant, unit};
  const auto ssnitRows = co_await exec(
      db,
      "SELECT count(*)::int AS covered FROM pay_employee_ssnit WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false",
      args_640);
  const int ssnitCovered =
      ssnitRows.empty() ? 0 : ssnitRows[0]["covered"].as<int>();

  const std::vector<std::string> args_648{tenant, unit};
  const auto approvalRows = co_await exec(
      db,
      "SELECT "
      "(SELECT count(*) FROM pay_employee_loans WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND status='Pending')::int "
      "AS pending_loans, "
      "(SELECT count(*) FROM pay_employee_salary_advances WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND "
      "status='Pending')::int AS pending_advances",
      args_648);
  const int pendingLoans = approvalRows.empty()
                               ? 0
                               : approvalRows[0]["pending_loans"].as<int>();
  const int pendingAdvances =
      approvalRows.empty() ? 0 : approvalRows[0]["pending_advances"].as<int>();

  const auto entryRows = co_await exec(
      db,
      "SELECT "
      "(SELECT count(*) FROM pay_employee_days_worked WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND month=$3 AND "
      "year=$4)::int AS days_rows, "
      "(SELECT count(*) FROM pay_overtime_timesheets WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND month=$3 AND "
      "year=$4)::int AS overtime_rows, "
      "(SELECT count(*) FROM pay_bonus_onetime_allowances WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND "
      "month=$3 AND year=$4)::int AS bonus_rows, "
      "(SELECT count(*) FROM pay_employee_onetime_deductions WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND "
      "month=$3 AND year=$4)::int AS deduction_rows",
      periodParams);
  const int daysRows = entryRows.empty() ? 0
                                         : entryRows[0]["days_rows"].as<int>();
  const int overtimeRows =
      entryRows.empty() ? 0 : entryRows[0]["overtime_rows"].as<int>();
  const int bonusRows =
      entryRows.empty() ? 0 : entryRows[0]["bonus_rows"].as<int>();
  const int onetimeDeductions =
      entryRows.empty() ? 0 : entryRows[0]["deduction_rows"].as<int>();

  const auto runRows = co_await exec(
      db,
      "SELECT id, attempt, status, COALESCE(completed_at::text,'') AS "
      "completed_at, net_total::text AS net_total FROM pay_process_runs WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND month=$3 AND year=$4 AND "
      "is_deleted=false ORDER BY attempt DESC LIMIT 1",
      periodParams);
  if (!runRows.empty()) {
    c.previousRunId = column(runRows[0], "id");
    c.previousAttempt = runRows[0]["attempt"].as<int>();
    c.previousCompletedAt = column(runRows[0], "completed_at");
    c.previousStatus = column(runRows[0], "status");
    c.projectedNet = number(runRows[0], "net_total");
  }

  const std::vector<std::string> args_704{tenant, unit};
  const auto floatRows = co_await exec(
      db,
      "SELECT a.balance::text AS balance, COALESCE(c.code,'') AS currency_code "
      "FROM pay_float_accounts a LEFT JOIN core_currencies c ON "
      "c.id=a.currency_id WHERE a.tenant_id=$1 AND "
      "a.accounting_unit_id=$2 AND a.is_deleted=false LIMIT 1",
      args_704);
  if (!floatRows.empty()) {
    c.hasFloat = true;
    c.floatBalance = number(floatRows[0], "balance");
    c.floatCurrency = column(floatRows[0], "currency_code");
  }

  const std::vector<std::string> args_717{tenant, unit};
  const auto postingRows = co_await exec(
      db,
      "SELECT count(*) FILTER (WHERE salary_expense_account_id IS NOT NULL)"
      "::int + count(*) FILTER (WHERE allowance_expense_account_id IS NOT NULL)"
      "::int + count(*) FILTER (WHERE "
      "employer_contribution_expense_account_id IS NOT NULL)::int + "
      "count(*) FILTER (WHERE paye_payable_account_id IS NOT NULL)::int + "
      "count(*) FILTER (WHERE ssnit_payable_account_id IS NOT NULL)::int + "
      "count(*) FILTER (WHERE pension_payable_account_id IS NOT NULL)::int + "
      "count(*) FILTER (WHERE deductions_payable_account_id IS NOT NULL)::int "
      "+ count(*) FILTER (WHERE loans_receivable_account_id IS NOT NULL)::int "
      "+ count(*) FILTER (WHERE advances_receivable_account_id IS NOT NULL)"
      "::int + count(*) FILTER (WHERE net_pay_payable_account_id IS NOT NULL)"
      "::int + count(*) FILTER (WHERE float_clearing_account_id IS NOT NULL)"
      "::int AS mapped FROM pay_posting_accounts WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false",
      args_717);
  c.mappedAccounts = postingRows.empty() ? 0 : postingRows[0]["mapped"].as<int>();

  if (c.projectedNet <= 0)
    c.projectedNet = round2(salaryTotal * 0.85);
  c.projectedGross = round2(salaryTotal);
  c.floatCovered = c.hasFloat && c.floatBalance + 0.004 >= c.projectedNet;

  ChecklistFacts facts;
  facts.payMonthMatches = payMonthMatches;
  facts.payMonthDetail = payMonthDetail;
  facts.hasDefaultStatus = !statusRows.empty();
  facts.statusName = statusRows.empty() ? std::string()
                                       : column(statusRows[0], "name");
  facts.missingSalary = missingSalary;
  facts.missingBank = missingBank;
  facts.taxBands = taxBands;
  facts.taxMax = taxMax;
  facts.ssnitCovered = ssnitCovered;
  facts.pendingLoans = pendingLoans;
  facts.pendingAdvances = pendingAdvances;
  facts.daysRows = daysRows;
  facts.overtimeRows = overtimeRows;
  facts.bonusRows = bonusRows;
  facts.onetimeDeductions = onetimeDeductions;
  co_return buildChecklist(std::move(c), facts);
}

std::string firstBlocker(const Checklist &checklist) {
  for (const auto &step : checklist.steps)
    for (const auto &check : step.checks)
      if (check.status == "blocked")
        return check.label + ": " + check.detail;
  return "Pre-payroll checks are incomplete.";
}

// ---------------------------------------------------------------------------
// Payroll calculation
// ---------------------------------------------------------------------------

struct TaxBand {
  double upperLimit = 0;
  double rate = 0;
};

// Graduated PAYE: each band's rate applies to the slice of chargeable income
// between the previous band's limit and this band's limit. Fixes the legacy
// loop that ordered bands by rate and taxed the remaining balance.
double graduatedTax(double taxableIncome, std::vector<TaxBand> bands) {
  std::sort(bands.begin(), bands.end(),
            [](const TaxBand &a, const TaxBand &b) {
              return a.upperLimit < b.upperLimit;
            });
  double tax = 0;
  double previousLimit = 0;
  for (const auto &band : bands) {
    if (taxableIncome <= previousLimit)
      break;
    const double slice = std::min(taxableIncome, band.upperLimit) - previousLimit;
    if (slice > 0)
      tax += slice * band.rate / 100.0;
    previousLimit = std::max(previousLimit, band.upperLimit);
    if (taxableIncome <= band.upperLimit)
      break;
  }
  return round2(tax);
}

struct AllowanceInput {
  double amount = 0;
  bool taxable = false;
  bool isMonthly = false;
  bool ssf = false;
  bool providentFund = false;
  int allowanceDays = 0;
  bool fixedAmount = false;
  double rateAmount = 0;
  double percentageBasic = 0;
  double maximumAmount = 0;
  bool prorate = false;
  std::string typeId;
  std::string typeName;
};

struct OvertimeInput {
  double hours = 0;
  double minutes = 0;
  bool taxable = false;
  // Rate configuration for the employee's category, when one exists.
  bool hasRate = false;
  double factor = 1.0;
  double maximumAmount = 0;
  std::string typeId;
  std::string typeName;
};

// Itemised monthly lines. The legacy ProcessPayManager wrote one row per
// allowance/deduction/relief/loan/advance/bonus in its Monthly* tables; these
// carry the same rows into pay_monthly_ledger (migration 068) so the monthly
// reports can rebuild every line instead of only the summary totals.
struct BikItem {
  std::string typeId;
  std::string typeName;
  double amount = 0;
};

struct ReliefItem {
  std::string typeId;
  std::string typeName;
  double amount = 0;
};

struct DeductionItem {
  std::string typeId;
  std::string typeName;
  double amount = 0;
  double employerAmount = 0;
};

struct OnetimeDeductionItem {
  std::string typeId;
  std::string typeName;
  double amount = 0;
};

struct LoanItem {
  std::string loanId;
  std::string loanTypeId;
  std::string loanTypeName;
  std::string scheduleId;
  std::string scheduleDate;
  double amount = 0;
  double openingBalance = 0;
  double closingBalance = 0;
  double monthlyPayment = 0;
  double principalPayment = 0;
  double interestPayment = 0;
  double principalBalance = 0;
  double interestPlusPrincipalBalance = 0;
  int period = 0;
};

struct AdvanceItem {
  std::string loanTypeId;
  std::string loanTypeName;
  std::string loanDate;
  double amount = 0;
};

struct BonusItem {
  std::string earningTypeId;
  std::string earningTypeName;
  double amount = 0;
  bool taxable = false;
  bool ssf = false;
  bool providentFund = false;
  int allowanceDays = 0;
};

// One pay_monthly_ledger row. The wide column set mirrors the union of the
// legacy Monthly* tables; entry_type says which legacy table the row belongs
// to, and the compatibility views filter on it.
struct LedgerEntry {
  std::string entryType;
  std::string entryTypeId;
  std::string entryTypeName;
  std::string description;
  double amount = 0;
  double employerAmount = 0;
  bool taxable = false;
  bool ssf = false;
  bool providentFund = false;
  int allowanceDays = 0;
  bool isMonthly = false;
  bool isSpecialEarning = false;
  double overtimeHours = 0;
  int loanPeriod = 0;
  double openingBalance = 0;
  double closingBalance = 0;
  double monthlyPayment = 0;
  double principalPayment = 0;
  double interestPayment = 0;
  double principalBalance = 0;
  double interestPlusPrincipalBalance = 0;
  std::string scheduleDate;
  std::string employeeLoanId;
  std::string scheduleId;
  std::string loanTypeId;
  std::string loanDate;
  int sortOrder = 0;
};

struct EmployeeCalc {
  std::string employeeId;
  std::string employeeIdentifier;
  std::string employeeName;
  std::string categoryName;
  std::string departmentName;
  std::string categoryId;
  std::string currencyId;
  std::string bankId;
  std::string bankBranchId;
  std::string bankName;
  std::string bankBranchName;
  std::string accountNumber;
  double monthlySalary = 0;
  double dailyHours = 0;
  double workedDays = -1; // -1 when no days-worked row exists
  double workedHours = 0;
  double workedMinutes = 0;
  bool paysGraduatedTax = true;
  bool paysWithholdingTax = false;
  double withholdingTaxRate = 0;
  bool paySsnit = false;
  bool payPf = false;
  bool paySecondPf = false;
  bool paySuperannuation = false;
  double ssnitEmployeePct = 0;
  double ssnitEmployerPct = 0;
  double pfEmployeePct = 0;
  double pfEmployerPct = 0;
  double secondPfEmployeePct = 0;
  double superEmployeePct = 0;
  double superEmployerPct = 0;
  std::vector<AllowanceInput> allowances;
  std::vector<OvertimeInput> overtime;
  std::vector<BikItem> biks;
  std::vector<ReliefItem> reliefItems;
  std::vector<DeductionItem> deductions;
  std::vector<OnetimeDeductionItem> onetimeDeductions;
  std::vector<LoanItem> loans;
  std::vector<AdvanceItem> advances;
  std::vector<BonusItem> bonuses;
  double oneTimeTaxable = 0;
  double oneTimeNonTaxable = 0;
  double benefitsInKind = 0;
  double reliefs = 0;
  double otherDeductions = 0;
  double loanDeduction = 0;
  double advanceDeduction = 0;
};

Json::Value ledgerEntryJson(const EmployeeCalc &employee,
                            const LedgerEntry &entry) {
  Json::Value j;
  j["employeeId"] = employee.employeeId;
  j["employeeIdentifier"] = employee.employeeIdentifier;
  j["employeeName"] = employee.employeeName;
  j["categoryName"] = employee.categoryName;
  j["departmentName"] = employee.departmentName;
  j["entryType"] = entry.entryType;
  j["entryTypeId"] = entry.entryTypeId;
  j["entryTypeName"] = entry.entryTypeName;
  j["description"] = entry.description;
  j["amount"] = moneyValue(entry.amount);
  j["employerAmount"] = moneyValue(entry.employerAmount);
  j["taxable"] = entry.taxable;
  j["ssf"] = entry.ssf;
  j["providentFund"] = entry.providentFund;
  j["allowanceDays"] = entry.allowanceDays;
  j["isMonthly"] = entry.isMonthly;
  j["isSpecialEarning"] = entry.isSpecialEarning;
  j["overtimeHours"] = moneyValue(entry.overtimeHours);
  j["loanPeriod"] = entry.loanPeriod;
  j["openingBalance"] = moneyValue(entry.openingBalance);
  j["closingBalance"] = moneyValue(entry.closingBalance);
  j["monthlyPayment"] = moneyValue(entry.monthlyPayment);
  j["principalPayment"] = moneyValue(entry.principalPayment);
  j["interestPayment"] = moneyValue(entry.interestPayment);
  j["principalBalance"] = moneyValue(entry.principalBalance);
  j["interestPlusPrincipalBalance"] =
      moneyValue(entry.interestPlusPrincipalBalance);
  j["scheduleDate"] = entry.scheduleDate;
  j["employeeLoanId"] = entry.employeeLoanId;
  j["scheduleId"] = entry.scheduleId;
  j["loanTypeId"] = entry.loanTypeId;
  j["loanDate"] = entry.loanDate;
  j["currencyId"] = employee.currencyId;
  j["sortOrder"] = entry.sortOrder;
  return j;
}


std::string employeeName(const Row &row) {
  std::string name;
  for (const char *key : {"last_name", "first_name", "other_name"}) {
    const auto part = trim(column(row, key));
    if (part.empty())
      continue;
    if (!name.empty())
      name += " ";
    name += part;
  }
  return name;
}

// Chargeable income = basic + taxable allowances + taxable overtime + taxable
// benefits in kind - employee SSNIT/PF/superannuation - tax reliefs.
struct ComputedPay {
  double daysWorked = 0;
  double basic = 0;
  double taxableAllowances = 0;
  double nonTaxableAllowances = 0;
  double overtime = 0;
  double taxableOvertime = 0;
  double benefitsInKind = 0;
  double reliefs = 0;
  double ssnitEmployee = 0;
  double ssnitEmployer = 0;
  double pfEmployee = 0;
  double pfEmployer = 0;
  double secondPfEmployee = 0;
  double superEmployee = 0;
  double superEmployer = 0;
  double taxableIncome = 0;
  double incomeTax = 0;
  double otherDeductions = 0;
  double loanDeduction = 0;
  double advanceDeduction = 0;
  double totalStatutory = 0;
  double totalDeductions = 0;
  double gross = 0;
  double net = 0;
  double employerCost = 0;
};

double prorate(double monthlySalary, double daysWorked, int daysInPeriod) {
  if (daysInPeriod <= 0 || daysWorked <= 0)
    return 0;
  if (daysWorked / daysInPeriod > 1)
    return monthlySalary;
  return monthlySalary * daysWorked / daysInPeriod;
}

double allowanceAmount(const AllowanceInput &allowance, double basic,
                       int daysInPeriod) {
  double amount = allowance.amount;
  if (allowance.fixedAmount && allowance.rateAmount > 0)
    amount = allowance.rateAmount;
  if (!allowance.fixedAmount && allowance.percentageBasic > 0)
    amount = basic * allowance.percentageBasic / 100.0;
  if (allowance.prorate && daysInPeriod > 0)
    amount = amount * std::min(1.0, static_cast<double>(allowance.allowanceDays) /
                                       daysInPeriod);
  if (allowance.maximumAmount > 0 && amount > allowance.maximumAmount)
    amount = allowance.maximumAmount;
  return round2(std::max(0.0, amount));
}

// Overtime is paid at the employee's hourly rate times the configured rate
// factor for their category (1x when the business has not set one), capped by
// the rate's maximum. The legacy code multiplied by an "overtime days" prorate
// and then levied a separate 5%/10% overtime tax; this engine taxes overtime
// once inside taxable income instead (see the file header).
double overtimeAmount(const OvertimeInput &entry, double basic,
                      double dailyHours, int daysInPeriod) {
  const double hours = entry.hours + entry.minutes / 60.0;
  if (hours <= 0)
    return 0;
  double hourly = 0;
  if (daysInPeriod > 0 && dailyHours > 0)
    hourly = basic / (daysInPeriod * dailyHours);
  else if (daysInPeriod > 0)
    hourly = basic / daysInPeriod / 8.0;
  double amount = hourly * hours * (entry.hasRate ? entry.factor : 1.0);
  if (entry.maximumAmount > 0 && amount > entry.maximumAmount)
    amount = entry.maximumAmount;
  return round2(std::max(0.0, amount));
}

Json::Value linesFor(const EmployeeCalc &employee, const ComputedPay &pay,
                     int month, int year) {
  Json::Value lines(Json::objectValue);
  lines["allowances"] = Json::arrayValue;
  for (const auto &allowance : employee.allowances) {
    Json::Value item;
    item["name"] = allowance.typeName;
    item["amount"] = moneyValue(allowance.amount);
    item["taxable"] = allowance.taxable;
    lines["allowances"].append(item);
  }
  lines["benefitsInKind"] = moneyValue(pay.benefitsInKind);
  lines["overtime"] = moneyValue(pay.overtime);
  lines["reliefs"] = moneyValue(pay.reliefs);
  lines["loanDeduction"] = moneyValue(pay.loanDeduction);
  lines["advanceDeduction"] = moneyValue(pay.advanceDeduction);
  lines["otherDeductions"] = moneyValue(pay.otherDeductions);
  lines["period"] = periodLabel(month, year);
  return lines;
}

} // namespace

// ---------------------------------------------------------------------------
// Processing run (interactive and scheduled)
// ---------------------------------------------------------------------------

namespace payroll_internal {

drogon::Task<dto::BaseApiResponse> processRun(
    const std::string &tenant, const std::string &unit,
    const std::string &actorUserId, int month, int year,
    const std::string &triggerSource, const std::string &scheduleId,
    const std::string &notes, bool enforceChecklist) {
  if (!uuid(tenant) || !uuid(unit))
    co_return fail("validation_error", "Select a business before processing.");
  if (month < 1 || month > 12 || year < 1900 || year > 2999)
    co_return fail("validation_error", "Select a valid payroll period.");

  auto db = drogon::app().getDbClient();
  auto checklist = co_await evaluateChecklist(tenant, unit, month, year);
  if (checklist.employees <= 0)
    co_return fail("validation_error",
                   "No employees are eligible for payroll in " +
                       periodLabel(month, year) + ".");
  if (checklist.daysInPeriod <= 0)
    co_return fail("validation_error",
                   "No pay calendar defines the days in " +
                       periodLabel(month, year) +
                       ". Set the pay calendar before processing.");
  // A schedule with require_checklist=false deliberately runs anyway; the
  // blockers stay on the run's checklist so the state is never hidden.
  std::string runNotes = notes;
  if (!checklist.canProcess) {
    if (enforceChecklist)
      co_return fail("validation_error", firstBlocker(checklist));
    if (!runNotes.empty())
      runNotes += " | ";
    runNotes += "Processed with " + std::to_string(checklist.blockers) +
                " blocking checklist item(s) bypassed.";
  }
  const int daysInPeriod = checklist.daysInPeriod;
  const int skippedCount = checklist.skipped;

  // Tax bands are loaded once and applied in memory per employee.
  const std::vector<std::string> args_1168{tenant, unit};
  const auto bandRows = co_await exec(
      db,
      "SELECT upper_limit_of_amount::text AS lim, rate::text AS rate FROM "
      "pay_tax_tables WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "is_deleted=false ORDER BY upper_limit_of_amount",
      args_1168);
  std::vector<TaxBand> bands;
  for (const auto &row : bandRows)
    bands.push_back({number(row, "lim"), number(row, "rate")});

  const std::vector<std::string> args_1178{tenant, unit};
  const auto statusRows = co_await exec(
      db,
      "SELECT id FROM pay_employee_statuses WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND is_default=true LIMIT 1",
      args_1178);
  if (statusRows.empty())
    co_return fail("validation_error", "Set a default employee status first.");
  const std::string statusId = column(statusRows[0], "id");

  // Base pay inputs: employee, salary info, days worked and SSNIT setup.
  const std::vector<std::string> args_1188{tenant, unit, std::to_string(month), std::to_string(year), statusId};
  const auto baseRows = co_await exec(
      db,
      "SELECT e.id::text AS employee_id, e.employee_identifier, "
      "e.last_name, e.first_name, COALESCE(e.other_name,'') AS other_name, "
      "COALESCE(e.category_name,'') AS category_name, "
      "COALESCE(e.department_name,'') AS department_name, "
      "COALESCE(e.category_id::text,'') AS category_id, "
      "COALESCE(si.currency_id::text,'') AS currency_id, "
      "COALESCE(si.bank_id::text,'') AS bank_id, "
      "COALESCE(si.bank_branch_id::text,'') AS bank_branch_id, "
      "COALESCE(b.name,'') AS bank_name, COALESCE(bb.name,'') AS bank_branch_name, "
      "COALESCE(si.account_number,'') AS account_number, "
      "si.monthly_salary::text AS monthly_salary, si.daily_hours::text AS "
      "daily_hours, si.pays_graduated_tax, si.pays_withholding_tax, "
      "si.withholding_tax_rate::text AS withholding_tax_rate, "
      "COALESCE(dw.days,-1)::text AS worked_days, "
      "COALESCE(dw.hours,0)::text AS worked_hours, "
      "COALESCE(dw.minutes,0)::text AS worked_minutes, "
      "COALESCE(ss.pay_social_security_fund,false) AS pay_ssnit, "
      "COALESCE(ss.pay_provident_fund,false) AS pay_pf, "
      "COALESCE(ss.pay_second_provident_fund,false) AS pay_second_pf, "
      "COALESCE(ss.pay_super_annuation,false) AS pay_super, "
      "COALESCE(ss.social_security_fund_employee_contribution,0)::text AS "
      "ssnit_employee_pct, "
      "COALESCE(ss.social_security_fund_employer_contribution,0)::text AS "
      "ssnit_employer_pct, "
      "COALESCE(ss.provident_fund_employee_contribution,0)::text AS "
      "pf_employee_pct, "
      "COALESCE(ss.provident_fund_employer_contribution,0)::text AS "
      "pf_employer_pct, "
      "COALESCE(ss.second_provident_fund_employee_contribution,0)::text AS "
      "second_pf_employee_pct, "
      "COALESCE(ss.super_annuation_employee_contribution,0)::text AS "
      "super_employee_pct, "
      "COALESCE(ss.super_annuation_employer_contribution,0)::text AS "
      "super_employer_pct "
      "FROM hr_employee_biodata e JOIN pay_employee_salary_info si ON "
      "si.tenant_id=e.tenant_id AND "
      "si.accounting_unit_id=e.accounting_unit_id AND si.employee_id=e.id AND "
      "si.is_deleted=false LEFT JOIN core_banks b ON b.id=si.bank_id "
      "LEFT JOIN core_bank_branches bb ON bb.id=si.bank_branch_id "
      "LEFT JOIN pay_employee_days_worked dw ON dw.tenant_id=e.tenant_id AND "
      "dw.accounting_unit_id=e.accounting_unit_id AND dw.employee_id=e.id AND "
      "dw.is_deleted=false AND dw.month=$3 AND dw.year=$4 "
      "LEFT JOIN pay_employee_ssnit ss ON ss.tenant_id=e.tenant_id AND "
      "ss.accounting_unit_id=e.accounting_unit_id AND ss.employee_id=e.id AND "
      "ss.is_deleted=false "
      "WHERE e.tenant_id=$1 AND e.accounting_unit_id=$2 AND e.is_deleted=false "
      "AND e.status=$5::uuid AND si.monthly_salary > 0 "
      "ORDER BY e.last_name, e.first_name, e.id",
      args_1188);

  std::vector<EmployeeCalc> employees;
  std::map<std::string, std::size_t> index;
  for (const auto &row : baseRows) {
    EmployeeCalc e;
    e.employeeId = column(row, "employee_id");
    e.employeeIdentifier = column(row, "employee_identifier");
    e.employeeName = employeeName(row);
    e.categoryName = column(row, "category_name");
    e.departmentName = column(row, "department_name");
    e.categoryId = column(row, "category_id");
    e.currencyId = column(row, "currency_id");
    e.bankId = column(row, "bank_id");
    e.bankBranchId = column(row, "bank_branch_id");
    e.bankName = column(row, "bank_name");
    e.bankBranchName = column(row, "bank_branch_name");
    e.accountNumber = column(row, "account_number");
    e.monthlySalary = number(row, "monthly_salary");
    e.dailyHours = number(row, "daily_hours");
    e.workedDays = number(row, "worked_days");
    e.workedHours = number(row, "worked_hours");
    e.workedMinutes = number(row, "worked_minutes");
    e.paysGraduatedTax = row["pays_graduated_tax"].as<bool>();
    e.paysWithholdingTax = row["pays_withholding_tax"].as<bool>();
    e.withholdingTaxRate = number(row, "withholding_tax_rate");
    e.paySsnit = row["pay_ssnit"].as<bool>();
    e.payPf = row["pay_pf"].as<bool>();
    e.paySecondPf = row["pay_second_pf"].as<bool>();
    e.paySuperannuation = row["pay_super"].as<bool>();
    e.ssnitEmployeePct = number(row, "ssnit_employee_pct");
    e.ssnitEmployerPct = number(row, "ssnit_employer_pct");
    e.pfEmployeePct = number(row, "pf_employee_pct");
    e.pfEmployerPct = number(row, "pf_employer_pct");
    e.secondPfEmployeePct = number(row, "second_pf_employee_pct");
    e.superEmployeePct = number(row, "super_employee_pct");
    e.superEmployerPct = number(row, "super_employer_pct");
    index[e.employeeId] = employees.size();
    employees.push_back(std::move(e));
  }
  if (employees.empty())
    co_return fail("validation_error",
                   "No employees are eligible for payroll in " +
                       periodLabel(month, year) + ".");

  // Recurring allowances, with the rate row that matches the employee category.
  const std::vector<std::string> args_1284{tenant, unit};
  const auto allowanceRows = co_await exec(
      db,
      "SELECT a.employee_id::text AS employee_id, a.amount::text AS amount, "
      "a.taxable, a.is_monthly, a.ssf, a.provident_fund, a.allowance_days, "
      "a.allowance_type_id::text AS allowance_type_id, "
      "COALESCE(t.name,'') AS allowance_type_name, "
      "COALESCE(r.fixed_amount,false) AS fixed_amount, "
      "COALESCE(r.amount,0)::text AS rate_amount, "
      "COALESCE(r.percentage_basic,0)::text AS percentage_basic, "
      "COALESCE(r.maximum_amount,0)::text AS maximum_amount, "
      "COALESCE(r.prorate,false) AS prorate "
      "FROM pay_employee_allowances a JOIN hr_employee_biodata e ON "
      "e.id=a.employee_id AND e.tenant_id=a.tenant_id "
      "LEFT JOIN pay_allowance_types t ON t.id=a.allowance_type_id AND "
      "t.tenant_id=a.tenant_id AND t.accounting_unit_id=a.accounting_unit_id "
      "AND t.is_deleted=false "
      "LEFT JOIN LATERAL (SELECT r.* FROM pay_allowance_rates r WHERE "
      "r.tenant_id=a.tenant_id AND r.accounting_unit_id=a.accounting_unit_id "
      "AND r.allowance_type_id=a.allowance_type_id AND r.is_deleted=false AND "
      "(r.employee_category_id IS NULL OR r.employee_category_id=e.category_id) "
      "ORDER BY r.employee_category_id NULLS LAST LIMIT 1) r ON true "
      "WHERE a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.is_deleted=false "
      "AND a.is_monthly=true",
      args_1284);
  for (const auto &row : allowanceRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    AllowanceInput a;
    a.amount = number(row, "amount");
    a.taxable = row["taxable"].as<bool>();
    a.isMonthly = row["is_monthly"].as<bool>();
    a.allowanceDays = row["allowance_days"].as<int>();
    a.fixedAmount = row["fixed_amount"].as<bool>();
    a.rateAmount = number(row, "rate_amount");
    a.percentageBasic = number(row, "percentage_basic");
    a.maximumAmount = number(row, "maximum_amount");
    a.prorate = row["prorate"].as<bool>();
    a.ssf = row["ssf"].as<bool>();
    a.providentFund = row["provident_fund"].as<bool>();
    a.typeId = column(row, "allowance_type_id");
    a.typeName = column(row, "allowance_type_name");
    employees[it->second].allowances.push_back(a);
  }

  // One-time and bonus earnings for this period.
  const std::vector<std::string> args_1330{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto bonusRows = co_await exec(
      db,
      "SELECT b.employee_id::text AS employee_id, b.amount::text AS amount, "
      "b.percentage::text AS percentage, b.is_fixed_amount, b.is_taxable, "
      "b.is_ssf, b.is_pf, b.allowance_days, "
      "b.allowance_type_id::text AS earning_type_id, "
      "COALESCE(t.name,'') AS earning_type_name "
      "FROM pay_bonus_onetime_allowances b "
      "LEFT JOIN pay_allowance_types t ON t.id=b.allowance_type_id AND "
      "t.tenant_id=b.tenant_id AND t.accounting_unit_id=b.accounting_unit_id "
      "AND t.is_deleted=false "
      "WHERE b.tenant_id=$1 AND "
      "b.accounting_unit_id=$2 AND b.is_deleted=false AND b.month=$3 AND "
      "b.year=$4",
      args_1330);
  for (const auto &row : bonusRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    const double basic = e.monthlySalary;
    const double amount =
        row["is_fixed_amount"].as<bool>()
            ? number(row, "amount")
            : basic * number(row, "percentage") / 100.0;
    if (row["is_taxable"].as<bool>())
      e.oneTimeTaxable += amount;
    else
      e.oneTimeNonTaxable += amount;
    BonusItem item;
    item.earningTypeId = column(row, "earning_type_id");
    item.earningTypeName = column(row, "earning_type_name");
    item.amount = round2(amount);
    item.taxable = row["is_taxable"].as<bool>();
    item.ssf = row["is_ssf"].as<bool>();
    item.providentFund = row["is_pf"].as<bool>();
    item.allowanceDays = row["allowance_days"].as<int>();
    e.bonuses.push_back(item);
  }

  // Benefits in kind only enter the tax base (they are not cash pay).
  const std::vector<std::string> args_1371{tenant, unit};
  const auto bikRows = co_await exec(
      db,
      "SELECT k.employee_id::text AS employee_id, k.amount::text AS amount, "
      "k.benefit_in_kind_type_id::text AS benefit_in_kind_type_id, "
      "t.name AS benefit_in_kind_type_name, t.taxable "
      "FROM pay_employee_benefits_in_kind k JOIN pay_bik_types t ON "
      "t.id=k.benefit_in_kind_type_id AND t.is_deleted=false "
      "WHERE k.tenant_id=$1 AND k.accounting_unit_id=$2 AND k.is_deleted=false",
      args_1371);
  for (const auto &row : bikRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end() || !row["taxable"].as<bool>())
      continue;
    auto &e = employees[it->second];
    e.benefitsInKind += number(row, "amount");
    BikItem item;
    item.typeId = column(row, "benefit_in_kind_type_id");
    item.typeName = column(row, "benefit_in_kind_type_name");
    item.amount = round2(number(row, "amount"));
    e.biks.push_back(item);
  }

  const std::vector<std::string> args_1393{tenant, unit};
  const auto reliefRows = co_await exec(
      db,
      "SELECT r.employee_id::text AS employee_id, r.amount::text AS amount, "
      "r.relief_type_id::text AS relief_type_id, "
      "COALESCE(t.name,'') AS relief_type_name "
      "FROM pay_employee_reliefs r "
      "LEFT JOIN pay_tax_reliefs t ON t.id=r.relief_type_id AND "
      "t.tenant_id=r.tenant_id AND t.accounting_unit_id=r.accounting_unit_id "
      "AND t.is_deleted=false "
      "WHERE r.tenant_id=$1 AND r.accounting_unit_id=$2 AND r.is_deleted=false",
      args_1393);
  for (const auto &row : reliefRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    e.reliefs += number(row, "amount");
    ReliefItem item;
    item.typeId = column(row, "relief_type_id");
    item.typeName = column(row, "relief_type_name");
    item.amount = round2(number(row, "amount"));
    e.reliefItems.push_back(item);
  }

  const std::vector<std::string> args_1417{tenant, unit};
  const auto deductionRows = co_await exec(
      db,
      "SELECT d.employee_id::text AS employee_id, d.amount::text AS amount, "
      "d.employer_amount::text AS employer_amount, "
      "d.deduction_type_id::text AS deduction_type_id, "
      "COALESCE(t.name,'') AS deduction_type_name "
      "FROM pay_employee_deductions d "
      "LEFT JOIN pay_deduction_types t ON t.id=d.deduction_type_id AND "
      "t.tenant_id=d.tenant_id AND t.accounting_unit_id=d.accounting_unit_id "
      "AND t.is_deleted=false "
      "WHERE d.tenant_id=$1 AND d.accounting_unit_id=$2 AND d.is_deleted=false",
      args_1417);
  for (const auto &row : deductionRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    e.otherDeductions += number(row, "amount");
    DeductionItem item;
    item.typeId = column(row, "deduction_type_id");
    item.typeName = column(row, "deduction_type_name");
    item.amount = round2(number(row, "amount"));
    item.employerAmount = round2(number(row, "employer_amount"));
    e.deductions.push_back(item);
  }

  const std::vector<std::string> args_1443{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto onetimeDeductionRows = co_await exec(
      db,
      "SELECT o.employee_id::text AS employee_id, o.amount::text AS amount, "
      "o.percentage::text AS percentage, o.is_fixed_amount, "
      "o.deduction_type_id::text AS deduction_type_id, "
      "COALESCE(t.name,'') AS deduction_type_name "
      "FROM pay_employee_onetime_deductions o "
      "LEFT JOIN pay_deduction_types t ON t.id=o.deduction_type_id AND "
      "t.tenant_id=o.tenant_id AND t.accounting_unit_id=o.accounting_unit_id "
      "AND t.is_deleted=false "
      "WHERE o.tenant_id=$1 AND "
      "o.accounting_unit_id=$2 AND o.is_deleted=false AND o.month=$3 AND "
      "o.year=$4",
      args_1443);
  for (const auto &row : onetimeDeductionRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    const double amount =
        row["is_fixed_amount"].as<bool>()
            ? number(row, "amount")
            : e.monthlySalary * number(row, "percentage") / 100.0;
    e.otherDeductions += amount;
    OnetimeDeductionItem item;
    item.typeId = column(row, "deduction_type_id");
    item.typeName = column(row, "deduction_type_name");
    item.amount = round2(amount);
    e.onetimeDeductions.push_back(item);
  }

  // Approved loan recoveries, capped by the outstanding balance.
  const std::vector<std::string> args_1475{tenant, unit};
  const auto loanRows = co_await exec(
      db,
      "SELECT l.employee_id::text AS employee_id, l.id::text AS loan_id, "
      "l.loan_type_id::text AS loan_type_id, "
      "COALESCE(lt.name,'') AS loan_type_name, "
      "l.monthly_deduction::text AS monthly_deduction, "
      "l.current_balance::text AS current_balance, "
      "l.next_deduction::text AS next_deduction, "
      "COALESCE(s.id::text,'') AS schedule_id, "
      "COALESCE(s.schedule_date::text,'') AS schedule_date, "
      "COALESCE(s.monthly_payment,0)::text AS schedule_monthly_payment, "
      "COALESCE(s.principal_payment,0)::text AS principal_payment, "
      "COALESCE(s.interest_payment,0)::text AS interest_payment, "
      "COALESCE(s.principal_balance,0)::text AS principal_balance, "
      "COALESCE(s.interest_plus_principal_balance,0)::text AS "
      "interest_plus_principal_balance "
      "FROM pay_employee_loans l "
      "JOIN pay_loan_types lt ON lt.id=l.loan_type_id AND "
      "lt.tenant_id=l.tenant_id AND lt.accounting_unit_id=l.accounting_unit_id "
      "AND lt.is_deleted=false "
      "LEFT JOIN LATERAL (SELECT s.* FROM pay_loan_repayment_schedules s "
      "WHERE s.tenant_id=l.tenant_id AND s.employee_loan_id=l.id AND "
      "s.period=l.next_deduction AND s.is_deleted=false "
      "ORDER BY s.created_at LIMIT 1) s ON true "
      "WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND "
      "l.is_deleted=false AND l.is_approved=true AND l.status='Approved'",
      args_1475);
  for (const auto &row : loanRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    const double monthly = number(row, "monthly_deduction");
    const double balance = number(row, "current_balance");
    const double amount = std::min(monthly, balance);
    e.loanDeduction += amount;
    const double scheduleClosing =
        number(row, "interest_plus_principal_balance");
    LoanItem item;
    item.loanId = column(row, "loan_id");
    item.loanTypeId = column(row, "loan_type_id");
    item.loanTypeName = column(row, "loan_type_name");
    item.scheduleId = column(row, "schedule_id");
    item.scheduleDate = column(row, "schedule_date");
    item.amount = round2(amount);
    item.openingBalance = round2(balance);
    item.closingBalance = round2(scheduleClosing > 0
                                    ? scheduleClosing
                                    : std::max(0.0, balance - amount));
    item.monthlyPayment = round2(number(row, "schedule_monthly_payment") > 0
                                     ? number(row, "schedule_monthly_payment")
                                     : monthly);
    item.principalPayment = round2(number(row, "principal_payment"));
    item.interestPayment = round2(number(row, "interest_payment"));
    item.principalBalance = round2(number(row, "principal_balance"));
    item.interestPlusPrincipalBalance = round2(scheduleClosing);
    item.period = static_cast<int>(number(row, "next_deduction"));
    e.loans.push_back(item);
  }

  const std::vector<std::string> args_1535{tenant, unit};
  const auto advanceRows = co_await exec(
      db,
      "SELECT a.employee_id::text AS employee_id, a.amount::text AS amount, "
      "a.loan_date::text AS loan_date, "
      "a.loan_type_id::text AS loan_type_id, "
      "COALESCE(lt.name,'') AS loan_type_name "
      "FROM pay_employee_salary_advances a "
      "LEFT JOIN pay_loan_types lt ON lt.id=a.loan_type_id AND "
      "lt.tenant_id=a.tenant_id AND lt.accounting_unit_id=a.accounting_unit_id "
      "AND lt.is_deleted=false "
      "WHERE a.tenant_id=$1 AND "
      "a.accounting_unit_id=$2 AND a.is_deleted=false AND a.is_approved=true "
      "AND a.is_paid=false",
      args_1535);
  for (const auto &row : advanceRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &e = employees[it->second];
    e.advanceDeduction += number(row, "amount");
    AdvanceItem item;
    item.loanTypeId = column(row, "loan_type_id");
    item.loanTypeName = column(row, "loan_type_name");
    item.loanDate = column(row, "loan_date");
    item.amount = round2(number(row, "amount"));
    e.advances.push_back(item);
  }

  // Overtime for the period.
  const std::vector<std::string> args_1564{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto overtimeRows = co_await exec(
      db,
      "SELECT t.employee_id::text AS employee_id, "
      "t.overtime_hours::text AS hours, t.overtime_minutes::text AS minutes, "
      "t.taxable, t.overtime_type_id::text AS overtime_type_id, "
      "COALESCE(ot.name,'') AS overtime_type_name, "
      "COALESCE(r.is_factor,false) AS is_factor, "
      "COALESCE(r.factor,0)::text AS factor, "
      "COALESCE(r.maximum_amount,0)::text AS maximum_amount, "
      "(r.id IS NOT NULL) AS has_rate "
      "FROM pay_overtime_timesheets t "
      "LEFT JOIN pay_overtime_types ot ON ot.id=t.overtime_type_id AND "
      "ot.tenant_id=t.tenant_id AND ot.accounting_unit_id=t.accounting_unit_id "
      "AND ot.is_deleted=false "
      "JOIN hr_employee_biodata e ON e.id=t.employee_id AND "
      "e.tenant_id=t.tenant_id "
      "LEFT JOIN LATERAL (SELECT rr.* FROM pay_overtime_rates rr WHERE "
      "rr.tenant_id=t.tenant_id AND "
      "rr.accounting_unit_id=t.accounting_unit_id AND "
      "rr.overtime_type_id=t.overtime_type_id AND rr.is_deleted=false AND "
      "(rr.employee_category_id IS NULL OR rr.employee_category_id=e.category_id) "
      "ORDER BY rr.employee_category_id NULLS LAST LIMIT 1) r ON true "
      "WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND "
      "t.is_deleted=false AND t.month=$3 AND t.year=$4",
      args_1564);
  for (const auto &row : overtimeRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    OvertimeInput entry;
    entry.hours = number(row, "hours");
    entry.minutes = number(row, "minutes");
    entry.taxable = row["taxable"].as<bool>();
    entry.hasRate = row["has_rate"].as<bool>();
    entry.factor = row["is_factor"].as<bool>() ? number(row, "factor") : 1.0;
    if (entry.factor <= 0)
      entry.factor = 1.0;
    entry.maximumAmount = number(row, "maximum_amount");
    entry.typeId = column(row, "overtime_type_id");
    entry.typeName = column(row, "overtime_type_name");
    employees[it->second].overtime.push_back(entry);
  }

  // Assemble the result rows.
  Json::Value results(Json::arrayValue);
  Json::Value ledgerRows(Json::arrayValue);
  double totalGross = 0, totalAllowances = 0, totalTaxable = 0, totalTax = 0;
  double totalSsnitEmployee = 0, totalSsnitEmployer = 0, totalPf = 0;
  double totalDeductions = 0, totalNet = 0, totalEmployerCost = 0;

  for (const auto &employee : employees) {
    ComputedPay pay;
    pay.daysWorked =
        employee.workedDays >= 0
            ? (employee.dailyHours > 0
                   ? employee.workedDays +
                         employee.workedHours / employee.dailyHours +
                         employee.workedMinutes / (employee.dailyHours * 60.0)
                   : employee.workedDays)
            : static_cast<double>(daysInPeriod);
    pay.basic = prorate(employee.monthlySalary, pay.daysWorked, daysInPeriod);
    pay.basic = round2(pay.basic);

    for (const auto &allowance : employee.allowances) {
      const double amount =
          allowanceAmount(allowance, pay.basic, daysInPeriod);
      if (allowance.taxable)
        pay.taxableAllowances += amount;
      else
        pay.nonTaxableAllowances += amount;
    }
    pay.taxableAllowances = round2(pay.taxableAllowances + employee.oneTimeTaxable);
    pay.nonTaxableAllowances =
        round2(pay.nonTaxableAllowances + employee.oneTimeNonTaxable);
    pay.benefitsInKind = round2(employee.benefitsInKind);
    pay.reliefs = round2(employee.reliefs);
    pay.otherDeductions = round2(employee.otherDeductions);
    pay.loanDeduction = round2(employee.loanDeduction);
    pay.advanceDeduction = round2(employee.advanceDeduction);

    for (const auto &entry : employee.overtime) {
      const double amount =
          overtimeAmount(entry, pay.basic, employee.dailyHours, daysInPeriod);
      pay.overtime += amount;
      if (entry.taxable)
        pay.taxableOvertime += amount;
    }
    pay.overtime = round2(pay.overtime);
    pay.taxableOvertime = round2(pay.taxableOvertime);

    if (employee.paySsnit) {
      pay.ssnitEmployee = round2(pay.basic * employee.ssnitEmployeePct / 100.0);
      pay.ssnitEmployer = round2(pay.basic * employee.ssnitEmployerPct / 100.0);
    }
    if (employee.payPf) {
      pay.pfEmployee = round2(pay.basic * employee.pfEmployeePct / 100.0);
      pay.pfEmployer = round2(pay.basic * employee.pfEmployerPct / 100.0);
    }
    if (employee.paySecondPf)
      pay.secondPfEmployee =
          round2(pay.basic * employee.secondPfEmployeePct / 100.0);
    if (employee.paySuperannuation) {
      pay.superEmployee =
          round2(pay.basic * employee.superEmployeePct / 100.0);
      pay.superEmployer =
          round2(pay.basic * employee.superEmployerPct / 100.0);
    }

    pay.taxableIncome = round2(std::max(
        0.0, pay.basic + pay.taxableAllowances + pay.taxableOvertime +
                 pay.benefitsInKind - pay.ssnitEmployee - pay.pfEmployee -
                 pay.secondPfEmployee - pay.superEmployee - pay.reliefs));

    if (employee.paysWithholdingTax)
      pay.incomeTax = round2(pay.basic * employee.withholdingTaxRate / 100.0);
    else if (employee.paysGraduatedTax)
      pay.incomeTax = graduatedTax(pay.taxableIncome, bands);

    pay.gross = round2(pay.basic + pay.taxableAllowances +
                       pay.nonTaxableAllowances + pay.overtime);
    pay.totalStatutory = round2(pay.ssnitEmployee + pay.pfEmployee +
                                pay.secondPfEmployee + pay.superEmployee +
                                pay.incomeTax);

    // Deductions can never take net pay below zero. Statutory deductions are
    // never reduced; recoveries (loans/advances) are scaled first and other
    // deductions last, so the journal always balances against net pay.
    double recoveries = pay.loanDeduction + pay.advanceDeduction;
    if (pay.totalStatutory + recoveries > pay.gross) {
      const double room = std::max(0.0, pay.gross - pay.totalStatutory);
      if (recoveries > 0) {
        const double scale = room / recoveries;
        pay.loanDeduction = round2(pay.loanDeduction * scale);
        pay.advanceDeduction = round2(pay.advanceDeduction * scale);
      }
      recoveries = pay.loanDeduction + pay.advanceDeduction;
      pay.otherDeductions = 0;
    } else if (pay.totalStatutory + recoveries + pay.otherDeductions >
               pay.gross) {
      pay.otherDeductions = round2(
          std::max(0.0, pay.gross - pay.totalStatutory - recoveries));
    }
    pay.totalDeductions = round2(pay.totalStatutory + pay.otherDeductions +
                                 pay.loanDeduction + pay.advanceDeduction);
    pay.net = round2(std::max(0.0, pay.gross - pay.totalDeductions));
    pay.employerCost = round2(pay.gross + pay.ssnitEmployer + pay.pfEmployer +
                              pay.superEmployer);

    // ------------------------------------------------------------------
    // Itemised monthly ledger rows (migration 068). These are the rows the
    // legacy ProcessPayManager wrote one table at a time into the Monthly*
    // tables; entry_type says which legacy table each row belongs to.
    // ------------------------------------------------------------------
    int sortOrder = 0;
    auto pushLedger = [&](LedgerEntry entry) {
      entry.sortOrder = sortOrder++;
      ledgerRows.append(ledgerEntryJson(employee, entry));
    };
    auto legacyName = [](const std::string &name, const char *fallback) {
      return name.empty() ? std::string(fallback) : name;
    };

    for (const auto &allowance : employee.allowances) {
      const double amount = allowanceAmount(allowance, pay.basic, daysInPeriod);
      if (amount <= 0)
        continue;
      LedgerEntry e;
      e.entryType = "allowance";
      e.entryTypeId = allowance.typeId;
      e.entryTypeName = legacyName(allowance.typeName, "Allowance");
      e.description = e.entryTypeName;
      e.amount = round2(amount);
      e.taxable = allowance.taxable;
      e.ssf = allowance.ssf;
      e.providentFund = allowance.providentFund;
      e.allowanceDays = allowance.allowanceDays;
      e.isMonthly = allowance.isMonthly;
      pushLedger(e);
    }
    for (const auto &bonus : employee.bonuses) {
      LedgerEntry e;
      e.entryType = "bonus";
      e.entryTypeId = bonus.earningTypeId;
      e.entryTypeName = legacyName(bonus.earningTypeName, "Bonus");
      e.description = e.entryTypeName;
      e.amount = bonus.amount;
      e.taxable = bonus.taxable;
      e.ssf = bonus.ssf;
      e.providentFund = bonus.providentFund;
      e.allowanceDays = bonus.allowanceDays;
      e.isSpecialEarning = true;
      pushLedger(e);
    }
    for (const auto &entry : employee.overtime) {
      const double hours = entry.hours + entry.minutes / 60.0;
      const double amount =
          overtimeAmount(entry, pay.basic, employee.dailyHours, daysInPeriod);
      if (amount <= 0)
        continue;
      LedgerEntry e;
      e.entryType = "overtime";
      e.entryTypeId = entry.typeId;
      e.entryTypeName = legacyName(entry.typeName, "Overtime");
      e.description = e.entryTypeName;
      e.amount = round2(amount);
      e.taxable = entry.taxable;
      e.overtimeHours = round2(hours);
      pushLedger(e);
    }
    for (const auto &bik : employee.biks) {
      LedgerEntry e;
      e.entryType = "benefit_in_kind";
      e.entryTypeId = bik.typeId;
      e.entryTypeName = legacyName(bik.typeName, "Benefits in kind");
      e.description = e.entryTypeName;
      e.amount = bik.amount;
      pushLedger(e);
    }
    for (const auto &relief : employee.reliefItems) {
      LedgerEntry e;
      e.entryType = "relief";
      e.entryTypeId = relief.typeId;
      e.entryTypeName = legacyName(relief.typeName, "Tax relief");
      e.description = e.entryTypeName;
      e.amount = relief.amount;
      pushLedger(e);
    }
    // Recoveries and voluntary deductions are scaled when the gross cannot
    // cover them; the ledger rows must keep summing to the summary columns,
    // so the same scale is applied to the itemised rows.
    const double rawLoan = employee.loanDeduction;
    const double loanScale =
        rawLoan > 0 && pay.loanDeduction < rawLoan ? pay.loanDeduction / rawLoan
                                                   : 1.0;
    for (const auto &loan : employee.loans) {
      LedgerEntry e;
      e.entryType = "loan_deduction";
      e.employeeLoanId = loan.loanId;
      e.scheduleId = loan.scheduleId;
      e.loanTypeId = loan.loanTypeId;
      e.entryTypeName = legacyName(loan.loanTypeName, "Loan");
      e.description = e.entryTypeName;
      e.amount = round2(loan.amount * loanScale);
      e.loanPeriod = loan.period;
      e.openingBalance = loan.openingBalance;
      e.closingBalance =
          loanScale < 1.0
              ? round2(std::max(0.0, loan.openingBalance - e.amount))
              : loan.closingBalance;
      e.monthlyPayment = loan.monthlyPayment;
      e.principalPayment = loan.principalPayment;
      e.interestPayment = loan.interestPayment;
      e.principalBalance = loan.principalBalance;
      e.interestPlusPrincipalBalance = loan.interestPlusPrincipalBalance;
      e.scheduleDate = loan.scheduleDate;
      pushLedger(e);
    }
    const double rawAdvance = employee.advanceDeduction;
    const double advanceScale =
        rawAdvance > 0 && pay.advanceDeduction < rawAdvance
            ? pay.advanceDeduction / rawAdvance
            : 1.0;
    for (const auto &advance : employee.advances) {
      LedgerEntry e;
      e.entryType = "salary_advance";
      e.loanTypeId = advance.loanTypeId;
      e.entryTypeName = legacyName(advance.loanTypeName, "Salary advance");
      e.description = e.entryTypeName;
      e.amount = round2(advance.amount * advanceScale);
      e.loanDate = advance.loanDate;
      pushLedger(e);
    }
    const double rawOther =
        employee.otherDeductions > 0 ? employee.otherDeductions : 1.0;
    const double otherScale =
        employee.otherDeductions > 0 && pay.otherDeductions < rawOther
            ? pay.otherDeductions / employee.otherDeductions
            : 1.0;
    for (const auto &deduction : employee.deductions) {
      LedgerEntry e;
      e.entryType = "deduction";
      e.entryTypeId = deduction.typeId;
      e.entryTypeName = legacyName(deduction.typeName, "Deduction");
      e.description = e.entryTypeName;
      e.amount = round2(deduction.amount * otherScale);
      e.employerAmount = round2(deduction.employerAmount * otherScale);
      pushLedger(e);
    }
    for (const auto &deduction : employee.onetimeDeductions) {
      LedgerEntry e;
      e.entryType = "onetime_deduction";
      e.entryTypeId = deduction.typeId;
      e.entryTypeName = legacyName(deduction.typeName, "One-time deduction");
      e.description = e.entryTypeName;
      e.amount = round2(deduction.amount * otherScale);
      pushLedger(e);
    }
    if (pay.ssnitEmployee > 0 || pay.ssnitEmployer > 0) {
      LedgerEntry e;
      e.entryType = "ssnit";
      e.entryTypeName = "Social security";
      e.description = "Social security (employee)";
      e.amount = pay.ssnitEmployee;
      e.employerAmount = pay.ssnitEmployer;
      e.ssf = true;
      pushLedger(e);
    }
    if (pay.pfEmployee > 0 || pay.pfEmployer > 0) {
      LedgerEntry e;
      e.entryType = "provident_fund";
      e.entryTypeName = "Provident fund";
      e.description = "Provident fund (employee)";
      e.amount = pay.pfEmployee;
      e.employerAmount = pay.pfEmployer;
      e.providentFund = true;
      pushLedger(e);
    }
    if (pay.secondPfEmployee > 0) {
      LedgerEntry e;
      e.entryType = "second_provident_fund";
      e.entryTypeName = "Second provident fund";
      e.description = "Second provident fund (employee)";
      e.amount = pay.secondPfEmployee;
      e.providentFund = true;
      pushLedger(e);
    }
    if (pay.superEmployee > 0 || pay.superEmployer > 0) {
      LedgerEntry e;
      e.entryType = "super_annuation";
      e.entryTypeName = "Superannuation";
      e.description = "Superannuation (employee)";
      e.amount = pay.superEmployee;
      e.employerAmount = pay.superEmployer;
      e.providentFund = true;
      pushLedger(e);
    }
    if (pay.incomeTax > 0) {
      LedgerEntry e;
      e.entryType = "irs_tax";
      e.entryTypeName = "Income tax";
      e.description = "Income tax";
      e.amount = pay.incomeTax;
      pushLedger(e);
    }
    if (pay.totalDeductions > 0) {
      LedgerEntry e;
      e.entryType = "cumulative_deduction";
      e.entryTypeName = "Cumulative deduction";
      e.description = "Total deductions";
      e.amount = pay.totalDeductions;
      pushLedger(e);
    }

    Json::Value row;
    row["employeeId"] = employee.employeeId;
    row["employeeIdentifier"] = employee.employeeIdentifier;
    row["employeeName"] = employee.employeeName;
    row["categoryName"] = employee.categoryName;
    row["departmentName"] = employee.departmentName;
    row["daysWorked"] = moneyValue(pay.daysWorked);
    row["daysInPeriod"] = daysInPeriod;
    row["basicSalary"] = moneyValue(pay.basic);
    row["taxableAllowances"] = moneyValue(pay.taxableAllowances);
    row["nonTaxableAllowances"] = moneyValue(pay.nonTaxableAllowances);
    row["overtimeAmount"] = moneyValue(pay.overtime);
    row["benefitsInKind"] = moneyValue(pay.benefitsInKind);
    row["grossPay"] = moneyValue(pay.gross);
    row["taxableIncome"] = moneyValue(pay.taxableIncome);
    row["reliefsApplied"] = moneyValue(pay.reliefs);
    row["ssnitEmployee"] = moneyValue(pay.ssnitEmployee);
    row["ssnitEmployer"] = moneyValue(pay.ssnitEmployer);
    row["pfEmployee"] = moneyValue(pay.pfEmployee);
    row["pfEmployer"] = moneyValue(pay.pfEmployer);
    row["secondPfEmployee"] = moneyValue(pay.secondPfEmployee);
    row["superEmployee"] = moneyValue(pay.superEmployee);
    row["superEmployer"] = moneyValue(pay.superEmployer);
    row["incomeTax"] = moneyValue(pay.incomeTax);
    row["loanDeduction"] = moneyValue(pay.loanDeduction);
    row["advanceDeduction"] = moneyValue(pay.advanceDeduction);
    row["otherDeductions"] = moneyValue(pay.otherDeductions);
    row["totalStatutory"] = moneyValue(pay.totalStatutory);
    row["totalDeductions"] = moneyValue(pay.totalDeductions);
    row["netPay"] = moneyValue(pay.net);
    row["employerCost"] = moneyValue(pay.employerCost);
    row["currencyId"] = employee.currencyId;
    row["bankId"] = employee.bankId;
    row["bankBranchId"] = employee.bankBranchId;
    row["bankName"] = employee.bankName;
    row["bankBranchName"] = employee.bankBranchName;
    row["accountNumber"] = employee.accountNumber;
    row["lines"] = linesFor(employee, pay, month, year);
    results.append(row);

    totalGross += pay.gross;
    totalAllowances += pay.taxableAllowances + pay.nonTaxableAllowances;
    totalTaxable += pay.taxableIncome;
    totalTax += pay.incomeTax;
    totalSsnitEmployee += pay.ssnitEmployee;
    totalSsnitEmployer += pay.ssnitEmployer;
    totalPf += pay.pfEmployee + pay.pfEmployer + pay.secondPfEmployee +
               pay.superEmployee + pay.superEmployer;
    totalDeductions += pay.totalDeductions;
    totalNet += pay.net;
    totalEmployerCost += pay.employerCost;
  }

  try {
    auto tx = co_await db->newTransactionCoro();
    {
      const std::vector<std::string> args{tenant + "|" + unit + "|" +
                                          std::to_string(year) + "|" +
                                          std::to_string(month)};
      co_await exec(tx, "SELECT pg_advisory_xact_lock(hashtextextended($1,0))",
                    args);
    }
    {
      const std::vector<std::string> args{};
      co_await exec(tx, "SET LOCAL lock_timeout='10s'", args);
    }

    // Next attempt number for the period (re-processing is allowed).
    const std::vector<std::string> attemptArgs{tenant, unit,
                                               std::to_string(month),
                                               std::to_string(year)};
    const auto attemptRows = co_await exec(
        tx,
        "SELECT COALESCE(MAX(attempt),0)+1 AS next_attempt, "
        "COALESCE((SELECT id::text FROM pay_process_runs r2 WHERE "
        "r2.tenant_id=$1 AND r2.accounting_unit_id=$2 AND r2.month=$3 AND "
        "r2.year=$4 AND r2.is_deleted=false ORDER BY r2.attempt DESC LIMIT 1),"
        "'') AS previous_run FROM pay_process_runs WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND month=$3 AND year=$4",
        attemptArgs);
    const int attempt =
        attemptRows.empty() ? 1 : attemptRows[0]["next_attempt"].as<int>();
    const std::string previousRunId =
        attemptRows.empty() ? std::string() : column(attemptRows[0], "previous_run");

    // Salaries already disbursed from the float must not be recalculated away:
    // the paid lines carry the float transaction that settled them.
    const auto paidRows = co_await exec(
        tx,
        "SELECT count(*)::int AS paid FROM pay_monthly_results WHERE "
        "tenant_id=$1 AND accounting_unit_id=$2 AND month=$3 AND year=$4 AND "
        "is_deleted=false AND payment_status='paid'",
        attemptArgs);
    if (!paidRows.empty() && paidRows[0]["paid"].as<int>() > 0) {
      tx->rollback();
      co_return fail("conflict",
                     "Salaries for " + periodLabel(month, year) +
                         " have already been paid from the payroll float. "
                         "Reverse the payout in the ledger before "
                         "re-processing this month.");
    }

    // InitPayroll parity: the previous live result set for this month is soft
    // deleted (never the rows of another period, and never the audit history).
    const std::vector<std::string> clearArgs{tenant, unit, std::to_string(month),
                                             std::to_string(year),
                                             actorUserId.empty()
                                                 ? std::string()
                                                 : actorUserId};
    co_await exec(
        tx,
        "UPDATE pay_monthly_results SET is_deleted=true, deleted_at=now(), "
        "deleted_by_user_id=NULLIF($5,'')::uuid WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND month=$3 AND year=$4 AND is_deleted=false",
        clearArgs);
    // Same for the itemised ledger rows of the previous live runs (068).
    co_await exec(
        tx,
        "UPDATE pay_monthly_ledger SET is_deleted=true, deleted_at=now(), "
        "deleted_by_user_id=NULLIF($5,'')::uuid WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND month=$3 AND year=$4 AND is_deleted=false",
        clearArgs);

    const std::vector<std::string> insertRunArgs{
        tenant,
        unit,
        std::to_string(month),
        std::to_string(year),
        std::to_string(attempt),
        triggerSource,
        scheduleId,
        previousRunId,
        // The checklist column is constrained to a jsonb array; store the
        // checklist object as a single-element array (unwrapped on read).
        jsonTextChecklistArray(checklist.toJson()),
        utf8Clamp(runNotes, 500),
        actorUserId.empty() ? std::string() : actorUserId};
    const auto runRows = co_await exec(
        tx,
        "INSERT INTO pay_process_runs(tenant_id,accounting_unit_id,month,year,"
        "attempt,status,trigger_source,schedule_id,previous_run_id,checklist,"
        "notes,created_by_user_id) VALUES($1,$2,$3::int,$4::int,$5::int,"
        "'processing',NULLIF($6,'')::varchar,NULLIF($7,'')::uuid,NULLIF($8,'')::uuid,"
        "$9::jsonb,$10,NULLIF($11,'')::uuid) RETURNING id::text AS id, "
        "started_at::text AS started_at",
        insertRunArgs);
    const std::string runId = column(runRows[0], "id");

    // One JSON parameter carries every result row; jsonb_to_recordset keeps the
    // insert a single statement without a wide parameter ladder per employee.
    const std::vector<std::string> resultArgs{
        jsonText(results),
        tenant,
        unit,
        runId,
        std::to_string(month),
        std::to_string(year),
        actorUserId};
    co_await exec(
        tx,
        "INSERT INTO pay_monthly_results(tenant_id,accounting_unit_id,"
        "process_run_id,employee_id,employee_identifier,employee_name,"
        "category_name,department_name,month,year,days_worked,days_in_period,"
        "basic_salary,taxable_allowances,non_taxable_allowances,"
        "overtime_amount,benefits_in_kind,gross_pay,taxable_income,"
        "reliefs_applied,ssnit_employee,ssnit_employer,"
        "provident_fund_employee,provident_fund_employer,"
        "second_provident_fund_employee,super_annuation_employee,"
        "super_annuation_employer,income_tax,loan_deduction,"
        "salary_advance_deduction,other_deductions,total_statutory,"
        "total_deductions,net_pay,employer_cost,currency_id,bank_id,"
        "bank_branch_id,bank_name,bank_branch_name,account_number,lines,"
        "created_by_user_id) SELECT $2::uuid,$3::uuid,$4::uuid,"
        "(v.\"employeeId\")::uuid,v.\"employeeIdentifier\",v.\"employeeName\","
        "v.\"categoryName\",v.\"departmentName\",$5::int,$6::int,"
        "v.\"daysWorked\",v.\"daysInPeriod\",v.\"basicSalary\","
        "v.\"taxableAllowances\",v.\"nonTaxableAllowances\","
        "v.\"overtimeAmount\",v.\"benefitsInKind\",v.\"grossPay\","
        "v.\"taxableIncome\",v.\"reliefsApplied\",v.\"ssnitEmployee\","
        "v.\"ssnitEmployer\",v.\"pfEmployee\",v.\"pfEmployer\","
        "v.\"secondPfEmployee\",v.\"superEmployee\",v.\"superEmployer\","
        "v.\"incomeTax\",v.\"loanDeduction\",v.\"advanceDeduction\","
        "v.\"otherDeductions\",v.\"totalStatutory\",v.\"totalDeductions\","
        "v.\"netPay\",v.\"employerCost\","
        "NULLIF(v.\"currencyId\",'')::uuid,NULLIF(v.\"bankId\",'')::uuid,"
        "NULLIF(v.\"bankBranchId\",'')::uuid,v.\"bankName\","
        "v.\"bankBranchName\",v.\"accountNumber\",v.lines,"
        "NULLIF($7,'')::uuid FROM jsonb_to_recordset($1::jsonb) AS v("
        "\"employeeId\" text,\"employeeIdentifier\" text,\"employeeName\" text,"
        "\"categoryName\" text,\"departmentName\" text,\"daysWorked\" numeric,"
        "\"daysInPeriod\" int,\"basicSalary\" numeric,"
        "\"taxableAllowances\" numeric,\"nonTaxableAllowances\" numeric,"
        "\"overtimeAmount\" numeric,\"benefitsInKind\" numeric,"
        "\"grossPay\" numeric,\"taxableIncome\" numeric,"
        "\"reliefsApplied\" numeric,\"ssnitEmployee\" numeric,"
        "\"ssnitEmployer\" numeric,\"pfEmployee\" numeric,"
        "\"pfEmployer\" numeric,\"secondPfEmployee\" numeric,"
        "\"superEmployee\" numeric,\"superEmployer\" numeric,"
        "\"incomeTax\" numeric,\"loanDeduction\" numeric,"
        "\"advanceDeduction\" numeric,\"otherDeductions\" numeric,"
        "\"totalStatutory\" numeric,\"totalDeductions\" numeric,"
        "\"netPay\" numeric,\"employerCost\" numeric,"
        "\"currencyId\" text,\"bankId\" text,\"bankBranchId\" text,"
        "\"bankName\" text,\"bankBranchName\" text,\"accountNumber\" text,"
        "lines jsonb)",
        resultArgs);

    // Itemised monthly ledger rows (migration 068): the rows the legacy
    // ProcessPayManager wrote into its Monthly* tables, one insert statement
    // for the whole run. Written inside the same transaction as the summary
    // rows so a run is always all-or-nothing.
    if (ledgerRows.size() > 0) {
      const std::vector<std::string> ledgerArgs{
          jsonText(ledgerRows), tenant, unit, runId, std::to_string(month),
          std::to_string(year), actorUserId};
      co_await exec(
          tx,
          "INSERT INTO pay_monthly_ledger(tenant_id,accounting_unit_id,"
          "process_run_id,employee_id,employee_identifier,employee_name,"
          "category_name,department_name,month,year,entry_type,entry_type_id,"
          "entry_type_name,description,amount,employer_amount,taxable,ssf,"
          "provident_fund,allowance_days,is_monthly,is_special_earning,"
          "overtime_hours,loan_period,opening_balance,closing_balance,"
          "monthly_payment,principal_payment,interest_payment,"
          "principal_balance,interest_plus_principal_balance,schedule_date,"
          "employee_loan_id,employee_loan_repayment_schedule_id,loan_type_id,"
          "loan_date,currency_id,sort_order,created_by_user_id) "
          "SELECT $2::uuid,$3::uuid,$4::uuid,(v.\"employeeId\")::uuid,"
          "v.\"employeeIdentifier\",v.\"employeeName\",v.\"categoryName\","
          "v.\"departmentName\",$5::int,$6::int,v.\"entryType\","
          "NULLIF(v.\"entryTypeId\",'')::uuid,v.\"entryTypeName\","
          "v.\"description\",v.\"amount\",v.\"employerAmount\",v.\"taxable\","
          "v.\"ssf\",v.\"providentFund\",v.\"allowanceDays\",v.\"isMonthly\","
          "v.\"isSpecialEarning\",v.\"overtimeHours\",v.\"loanPeriod\","
          "v.\"openingBalance\",v.\"closingBalance\",v.\"monthlyPayment\","
          "v.\"principalPayment\",v.\"interestPayment\",v.\"principalBalance\","
          "v.\"interestPlusPrincipalBalance\",NULLIF(v.\"scheduleDate\",'')::date,"
          "NULLIF(v.\"employeeLoanId\",'')::uuid,"
          "NULLIF(v.\"scheduleId\",'')::uuid,NULLIF(v.\"loanTypeId\",'')::uuid,"
          "NULLIF(v.\"loanDate\",'')::date,NULLIF(v.\"currencyId\",'')::uuid,"
          "v.\"sortOrder\",NULLIF($7,'')::uuid FROM jsonb_to_recordset($1::jsonb) "
          "AS v(\"employeeId\" text,\"employeeIdentifier\" text,"
          "\"employeeName\" text,\"categoryName\" text,\"departmentName\" text,"
          "\"entryType\" text,\"entryTypeId\" text,\"entryTypeName\" text,"
          "\"description\" text,\"amount\" numeric,\"employerAmount\" numeric,"
          "\"taxable\" boolean,\"ssf\" boolean,\"providentFund\" boolean,"
          "\"allowanceDays\" int,\"isMonthly\" boolean,"
          "\"isSpecialEarning\" boolean,\"overtimeHours\" numeric,"
          "\"loanPeriod\" int,\"openingBalance\" numeric,"
          "\"closingBalance\" numeric,\"monthlyPayment\" numeric,"
          "\"principalPayment\" numeric,\"interestPayment\" numeric,"
          "\"principalBalance\" numeric,\"interestPlusPrincipalBalance\" numeric,"
          "\"scheduleDate\" text,\"employeeLoanId\" text,\"scheduleId\" text,"
          "\"loanTypeId\" text,\"loanDate\" text,\"currencyId\" text,"
          "\"sortOrder\" int)",
          ledgerArgs);
    }

    const std::vector<std::string> finalArgs{runId,
                                             std::to_string(skippedCount)};
    co_await exec(
        tx,
        "UPDATE pay_process_runs r SET employee_count=s.n, "
        "skipped_count=$2::int, gross_total=s.gross, "
        "allowances_total=s.allowances, taxable_total=s.taxable, "
        "tax_total=s.tax, ssnit_employee_total=s.ssnit_employee, "
        "ssnit_employer_total=s.ssnit_employer, provident_fund_total=s.pf, "
        "deductions_total=s.deductions, net_total=s.net, "
        "employer_cost_total=s.employer_cost, status='processed', "
        "completed_at=now() FROM (SELECT count(*)::int AS n, "
        "COALESCE(SUM(gross_pay),0) AS gross, "
        "COALESCE(SUM(taxable_allowances+non_taxable_allowances),0) AS "
        "allowances, COALESCE(SUM(taxable_income),0) AS taxable, "
        "COALESCE(SUM(income_tax),0) AS tax, "
        "COALESCE(SUM(ssnit_employee),0) AS ssnit_employee, "
        "COALESCE(SUM(ssnit_employer),0) AS ssnit_employer, "
        "COALESCE(SUM(provident_fund_employee+provident_fund_employer+"
        "second_provident_fund_employee+super_annuation_employee+"
        "super_annuation_employer),0) AS pf, "
        "COALESCE(SUM(total_deductions),0) AS deductions, "
        "COALESCE(SUM(net_pay),0) AS net, "
        "COALESCE(SUM(employer_cost),0) AS employer_cost FROM "
        "pay_monthly_results WHERE process_run_id=$1::uuid AND "
        "is_deleted=false) s WHERE r.id=$1::uuid",
        finalArgs);

    const std::vector<std::string> args_2203{runId};
    const auto finalRun = co_await exec(
        tx,
        "SELECT id::text AS id, attempt, status, employee_count, "
        "gross_total::text AS gross_total, net_total::text AS net_total, "
        "tax_total::text AS tax_total, ssnit_employee_total::text AS "
        "ssnit_employee_total, ssnit_employer_total::text AS "
        "ssnit_employer_total, deductions_total::text AS deductions_total, "
        "employer_cost_total::text AS employer_cost_total, "
        "started_at::text AS started_at, completed_at::text AS completed_at, "
        "COALESCE(failure_reason,'') AS failure_reason FROM pay_process_runs "
        "WHERE id=$1::uuid",
        args_2203);
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit the payroll run.");

    dto::BaseApiResponse r;
    r.success = true;
    r.result["run"] = Json::Value(Json::objectValue);
    if (!finalRun.empty()) {
      const auto &row = finalRun[0];
      auto &run = r.result["run"];
      run["id"] = column(row, "id");
      run["attempt"] = row["attempt"].as<int>();
      run["status"] = column(row, "status");
      run["month"] = month;
      run["year"] = year;
      run["employeeCount"] = row["employee_count"].as<int>();
      run["grossTotal"] = moneyValue(number(row, "gross_total"));
      run["netTotal"] = moneyValue(number(row, "net_total"));
      run["taxTotal"] = moneyValue(number(row, "tax_total"));
      run["ssnitEmployeeTotal"] = moneyValue(number(row, "ssnit_employee_total"));
      run["ssnitEmployerTotal"] = moneyValue(number(row, "ssnit_employer_total"));
      run["deductionsTotal"] = moneyValue(number(row, "deductions_total"));
      run["employerCostTotal"] = moneyValue(number(row, "employer_cost_total"));
      run["startedAt"] = column(row, "started_at");
      run["completedAt"] = column(row, "completed_at");
    }
    r.result["employees"] = Json::arrayValue;
    for (const auto &employee : employees) {
      Json::Value item;
      item["employeeId"] = employee.employeeId;
      item["employeeName"] = employee.employeeName;
      r.result["employees"].append(item);
    }
    r.result["previousRunId"] = previousRunId;
    r.result["totals"]["gross"] = moneyValue(totalGross);
    r.result["totals"]["allowances"] = moneyValue(totalAllowances);
    r.result["totals"]["taxable"] = moneyValue(totalTaxable);
    r.result["totals"]["tax"] = moneyValue(totalTax);
    r.result["totals"]["ssnitEmployee"] = moneyValue(totalSsnitEmployee);
    r.result["totals"]["ssnitEmployer"] = moneyValue(totalSsnitEmployer);
    r.result["totals"]["pension"] = moneyValue(totalPf);
    r.result["totals"]["deductions"] = moneyValue(totalDeductions);
    r.result["totals"]["net"] = moneyValue(totalNet);
    r.result["totals"]["employerCost"] = moneyValue(totalEmployerCost);
    r.result["message"] =
        "Payroll processed for " + periodLabel(month, year) + ". Review the "
        "proposed journal entries before posting.";
    co_return r;
  } catch (const std::exception &e) {
    LOG_ERROR << "Payroll processing failed for unit=" << unit << " "
              << month << "/" << year << ": " << e.what();
    co_return fail("database_error",
                   "Payroll processing failed. Apply migrations 067 and 068 "
                   "and retry.");
  }
}

} // namespace payroll_internal

// ---------------------------------------------------------------------------
// Posting accounts
// ---------------------------------------------------------------------------

namespace {

struct AccountSpec {
  const char *key;
  const char *column;
  const char *label;
};

const AccountSpec kAccountSpecs[] = {
    {"salaryExpense", "salary_expense_account_id", "Salary expense"},
    {"allowanceExpense", "allowance_expense_account_id",
     "Allowances & overtime expense"},
    {"employerContributionExpense", "employer_contribution_expense_account_id",
     "Employer contribution expense"},
    {"payePayable", "paye_payable_account_id", "PAYE payable"},
    {"ssnitPayable", "ssnit_payable_account_id", "SSNIT payable"},
    {"pensionPayable", "pension_payable_account_id", "Pension payable"},
    {"deductionsPayable", "deductions_payable_account_id",
     "Other deductions payable"},
    {"loansReceivable", "loans_receivable_account_id",
     "Staff loans receivable"},
    {"advancesReceivable", "advances_receivable_account_id",
     "Salary advances receivable"},
    {"netPayPayable", "net_pay_payable_account_id", "Net pay payable"},
    {"floatClearing", "float_clearing_account_id", "Float clearing"}};

Json::Value accountSpecsJson() {
  Json::Value list(Json::arrayValue);
  for (const auto &spec : kAccountSpecs) {
    Json::Value item;
    item["key"] = spec.key;
    item["label"] = spec.label;
    list.append(item);
  }
  return list;
}

// Loads the live payroll posting-account mapping for a business.
drogon::Task<Json::Value> loadPostingAccounts(const DbClientPtr &db,
                                              const std::string &tenant,
                                              const std::string &unit) {
  const std::vector<std::string> params{tenant, unit};
  const auto rows = co_await exec(
      db,
      "SELECT id::text AS id, "
      "COALESCE(salary_expense_account_id::text,'') AS salary_expense, "
      "COALESCE(allowance_expense_account_id::text,'') AS allowance_expense, "
      "COALESCE(employer_contribution_expense_account_id::text,'') AS "
      "employer_contribution_expense, "
      "COALESCE(paye_payable_account_id::text,'') AS paye_payable, "
      "COALESCE(ssnit_payable_account_id::text,'') AS ssnit_payable, "
      "COALESCE(pension_payable_account_id::text,'') AS pension_payable, "
      "COALESCE(deductions_payable_account_id::text,'') AS deductions_payable, "
      "COALESCE(loans_receivable_account_id::text,'') AS loans_receivable, "
      "COALESCE(advances_receivable_account_id::text,'') AS "
      "advances_receivable, "
      "COALESCE(net_pay_payable_account_id::text,'') AS net_pay_payable, "
      "COALESCE(float_clearing_account_id::text,'') AS float_clearing, "
      "version FROM pay_posting_accounts WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false LIMIT 1",
      params);
  Json::Value out(Json::objectValue);
  Json::Value accounts(Json::objectValue);
  for (const auto &spec : kAccountSpecs)
    accounts[spec.key] = "";
  out["id"] = "";
  out["version"] = 1;
  out["accounts"] = accounts;
  if (rows.empty())
    co_return out;
  out["id"] = column(rows[0], "id");
  out["version"] = rows[0]["version"].as<int>();
  const char *columns[] = {"salary_expense",
                           "allowance_expense",
                           "employer_contribution_expense",
                           "paye_payable",
                           "ssnit_payable",
                           "pension_payable",
                           "deductions_payable",
                           "loans_receivable",
                           "advances_receivable",
                           "net_pay_payable",
                           "float_clearing"};
  for (std::size_t i = 0; i < std::size(kAccountSpecs); ++i)
    out["accounts"][kAccountSpecs[i].key] = column(rows[0], columns[i]);
  co_return out;
}

struct AccountInfo {
  std::string name;
  std::string number;
  std::string currencyId;
  std::string status;
  bool manualPostable = false;
  bool control = false;
};

drogon::Task<std::map<std::string, AccountInfo>>
loadAccountInfo(const DbClientPtr &db, const std::string &tenant,
                const std::string &unit, const Json::Value &ids) {
  std::map<std::string, AccountInfo> out;
  if (!ids.isArray() || ids.empty())
    co_return out;
  const std::vector<std::string> params{tenant, unit, jsonText(ids)};
  const auto rows = co_await exec(
      db,
      "SELECT id::text AS id, account_name, "
      "COALESCE(account_number,'') AS account_number, "
      "COALESCE(currency_id::text,'') AS currency_id, status, "
      "allow_manual_posting, is_control_account FROM gl_accounts WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND id IN "
      "(SELECT value::uuid FROM jsonb_array_elements_text($3::jsonb) AS "
      "t(value))",
      params);
  for (const auto &row : rows) {
    AccountInfo info;
    info.name = column(row, "account_name");
    info.number = column(row, "account_number");
    info.currencyId = column(row, "currency_id");
    info.status = column(row, "status");
    info.manualPostable = row["allow_manual_posting"].as<bool>();
    info.control = row["is_control_account"].as<bool>();
    out[column(row, "id")] = info;
  }
  co_return out;
}

// ---------------------------------------------------------------------------
// Proposed journal entries
// ---------------------------------------------------------------------------

struct LineSpec {
  std::string key;
  std::string label;
  std::string accountId;
  std::string description;
  double debit = 0;
  double credit = 0;
};

struct Proposal {
  bool ok = false;
  std::string error;
  Json::Value run;
  Json::Value lines;
  Json::Value required;
  Json::Value missing;
  std::string postingDate;
  std::string periodId;
  double debitTotal = 0;
  double creditTotal = 0;
};

std::string lastDayOfMonth(int month, int year) {
  static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int day = days[month - 1];
  if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
    day = 29;
  std::ostringstream out;
  out << std::setfill('0') << std::setw(4) << year << "-" << std::setw(2)
      << month << "-" << std::setw(2) << day;
  return out.str();
}

std::string todayUtc() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t when = std::chrono::system_clock::to_time_t(now);
  std::tm parts{};
#ifdef _WIN32
  gmtime_s(&parts, &when);
#else
  gmtime_r(&when, &parts);
#endif
  std::ostringstream out;
  out << std::setfill('0') << std::setw(4) << (parts.tm_year + 1900) << "-"
      << std::setw(2) << (parts.tm_mon + 1) << "-" << std::setw(2)
      << parts.tm_mday;
  return out.str();
}

bool validDate(const std::string &text) {
  static const std::regex p("^[0-9]{4}-[0-9]{2}-[0-9]{2}$");
  if (!std::regex_match(text, p))
    return false;
  const int year = std::stoi(text.substr(0, 4));
  const int month = std::stoi(text.substr(5, 2));
  const int day = std::stoi(text.substr(8, 2));
  return year >= 1900 && year <= 2999 && month >= 1 && month <= 12 &&
         day >= 1 && day <= 31;
}

drogon::Task<Proposal> buildProposal(const DbClientPtr &db,
                                     const std::string &tenant,
                                     const std::string &unit,
                                     const std::string &runId,
                                     const std::string &requestedDate) {
  Proposal proposal;
  const std::vector<std::string> runParams{tenant, unit, runId};
  const auto runRows = co_await exec(
      db,
      "SELECT id::text AS id, month, year, attempt, status, "
      "COALESCE(journal_batch_id::text,'') AS journal_batch_id, "
      "COALESCE(posted_at::text,'') AS posted_at, employee_count, "
      "gross_total::text AS gross_total, net_total::text AS net_total, "
      "tax_total::text AS tax_total, employer_cost_total::text AS "
      "employer_cost_total, deductions_total::text AS deductions_total, "
      "COALESCE(completed_at::text,'') AS completed_at FROM pay_process_runs "
      "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
      "is_deleted=false",
      runParams);
  if (runRows.empty()) {
    proposal.error = "Payroll run not found.";
    co_return proposal;
  }
  const auto &row = runRows[0];
  const int month = row["month"].as<int>();
  const int year = row["year"].as<int>();
  const std::string status = column(row, "status");
  proposal.run["id"] = column(row, "id");
  proposal.run["month"] = month;
  proposal.run["year"] = year;
  proposal.run["period"] = periodLabel(month, year);
  proposal.run["attempt"] = row["attempt"].as<int>();
  proposal.run["status"] = status;
  proposal.run["employeeCount"] = row["employee_count"].as<int>();
  proposal.run["grossTotal"] = moneyValue(number(row, "gross_total"));
  proposal.run["netTotal"] = moneyValue(number(row, "net_total"));
  proposal.run["taxTotal"] = moneyValue(number(row, "tax_total"));
  proposal.run["deductionsTotal"] = moneyValue(number(row, "deductions_total"));
  proposal.run["employerCostTotal"] = moneyValue(number(row, "employer_cost_total"));
  proposal.run["completedAt"] = column(row, "completed_at");
  proposal.run["journalBatchId"] = column(row, "journal_batch_id");
  proposal.run["postedAt"] = column(row, "posted_at");
  if (status != "processed" && status != "posted") {
    proposal.error = "Only a calculated payroll run can be posted.";
    co_return proposal;
  }

  const auto totalsRows = co_await exec(
      db,
      "SELECT COALESCE(SUM(basic_salary),0)::text AS basic, "
      "COALESCE(SUM(taxable_allowances+non_taxable_allowances+overtime_amount)"
      ",0)::text AS allowances, "
      "COALESCE(SUM(ssnit_employer+provident_fund_employer+"
      "super_annuation_employer),0)::text AS employer, "
      "COALESCE(SUM(income_tax),0)::text AS tax, "
      "COALESCE(SUM(ssnit_employee+ssnit_employer),0)::text AS ssnit, "
      "COALESCE(SUM(provident_fund_employee+provident_fund_employer+"
      "second_provident_fund_employee+super_annuation_employee+"
      "super_annuation_employer),0)::text AS pension, "
      "COALESCE(SUM(other_deductions),0)::text AS other_deductions, "
      "COALESCE(SUM(loan_deduction),0)::text AS loans, "
      "COALESCE(SUM(salary_advance_deduction),0)::text AS advances, "
      "COALESCE(SUM(net_pay),0)::text AS net FROM pay_monthly_results WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND process_run_id=$3::uuid AND "
      "is_deleted=false",
      runParams);
  if (totalsRows.empty() || totalsRows[0]["net"].as<std::string>().empty()) {
    proposal.error = "This run has no live pay lines to post.";
    co_return proposal;
  }
  const auto &totals = totalsRows[0];

  const auto mapping = co_await loadPostingAccounts(db, tenant, unit);
  const auto &accounts = mapping["accounts"];

  std::vector<LineSpec> specs;
  const auto addSpec = [&](const char *key, const char *label,
                           const std::string &description, double debit,
                           double credit) {
    if (round2(debit) == 0 && round2(credit) == 0)
      return;
    LineSpec spec;
    spec.key = key;
    spec.label = label;
    spec.accountId = accounts[key].asString();
    spec.description = description;
    spec.debit = round2(debit);
    spec.credit = round2(credit);
    specs.push_back(spec);
  };
  const std::string period = periodLabel(month, year);
  addSpec("salaryExpense", "Salary expense", "Basic salaries " + period,
          number(totals, "basic"), 0);
  addSpec("allowanceExpense", "Allowances & overtime expense",
          "Allowances and overtime " + period, number(totals, "allowances"), 0);
  addSpec("employerContributionExpense", "Employer contribution expense",
          "Employer SSNIT, PF and superannuation " + period,
          number(totals, "employer"), 0);
  addSpec("payePayable", "PAYE payable", "PAYE withheld " + period, 0,
          number(totals, "tax"));
  addSpec("ssnitPayable", "SSNIT payable", "SSNIT employee and employer " + period,
          0, number(totals, "ssnit"));
  addSpec("pensionPayable", "Pension payable",
          "PF and superannuation " + period, 0, number(totals, "pension"));
  addSpec("deductionsPayable", "Other deductions payable",
          "Other payroll deductions " + period, 0,
          number(totals, "other_deductions"));
  addSpec("loansReceivable", "Staff loans receivable",
          "Staff loan recoveries " + period, 0, number(totals, "loans"));
  addSpec("advancesReceivable", "Salary advances receivable",
          "Salary advance recoveries " + period, 0, number(totals, "advances"));
  addSpec("netPayPayable", "Net pay payable", "Net salaries " + period, 0,
          number(totals, "net"));

  // Accounts needed by this run, plus the full mapping catalog for the UI.
  Json::Value required(Json::arrayValue);
  Json::Value missing(Json::arrayValue);
  Json::Value ids(Json::arrayValue);
  for (const auto &spec : specs) {
    Json::Value item;
    item["key"] = spec.key;
    item["label"] = spec.label;
    item["accountId"] = spec.accountId;
    item["mapped"] = !spec.accountId.empty();
    if (!spec.accountId.empty())
      ids.append(spec.accountId);
    required.append(item);
    if (spec.accountId.empty())
      missing.append(spec.label);
  }
  proposal.required = required;
  proposal.missing = missing;

  const auto info = co_await loadAccountInfo(db, tenant, unit, ids);
  Json::Value lines(Json::arrayValue);
  std::string currencyId;
  std::string problem;
  for (const auto &spec : specs) {
    Json::Value line;
    line["key"] = spec.key;
    line["label"] = spec.label;
    line["description"] = spec.description;
    line["debit"] = moneyValue(spec.debit);
    line["credit"] = moneyValue(spec.credit);
    line["accountId"] = spec.accountId;
    line["accountName"] = "";
    line["accountNumber"] = "";
    if (!spec.accountId.empty()) {
      const auto found = info.find(spec.accountId);
      if (found == info.end()) {
        problem = "One posting account is missing or deleted in this business.";
      } else {
        line["accountName"] = found->second.name;
        line["accountNumber"] = found->second.number;
        if (found->second.status != "active")
          problem = found->second.name + " is not an active account.";
        else if (!found->second.manualPostable || found->second.control)
          problem = found->second.name +
                    " does not allow manual posting as a payroll account.";
        if (!currencyId.empty() && found->second.currencyId != currencyId)
          problem = "Payroll posting accounts must share one currency.";
        if (currencyId.empty())
          currencyId = found->second.currencyId;
      }
    }
    lines.append(line);
    proposal.debitTotal += spec.debit;
    proposal.creditTotal += spec.credit;
  }
  proposal.debitTotal = round2(proposal.debitTotal);
  proposal.creditTotal = round2(proposal.creditTotal);
  proposal.lines = lines;

  if (!missing.empty()) {
    proposal.error = "Map the remaining payroll posting accounts before "
                     "posting this run.";
    co_return proposal;
  }
  if (!problem.empty()) {
    proposal.error = problem;
    co_return proposal;
  }
  if (std::fabs(proposal.debitTotal - proposal.creditTotal) > 1.0) {
    proposal.error = "The proposal does not balance. Re-process payroll before "
                     "posting.";
    co_return proposal;
  }
  if (currencyId.empty()) {
    proposal.error = "Payroll posting accounts must be posted in one currency.";
    co_return proposal;
  }

  // Posting date defaults to today inside the payroll month, or the month end
  // for a past period.
  const std::string monthEnd = lastDayOfMonth(month, year);
  const std::string today = todayUtc();
  std::string postingDate = requestedDate;
  if (postingDate.empty())
    postingDate = today >= monthEnd.substr(0, 8) + "01" &&
                          today <= monthEnd
                      ? today
                      : monthEnd;
  if (!validDate(postingDate)) {
    proposal.error = "Select a valid posting date.";
    co_return proposal;
  }
  const std::vector<std::string> args_2674{tenant, unit, postingDate};
  const auto periodRows = co_await exec(
      db,
      "SELECT id::text AS id, status, period_start_date::text AS begin_date, "
      "period_end_date::text AS end_date FROM gl_accounting_periods WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND "
      "$3::date BETWEEN period_start_date AND period_end_date ORDER BY period "
      "DESC LIMIT 1",
      args_2674);
  if (periodRows.empty()) {
    proposal.error = "No accounting period covers " + postingDate +
                     ". Create the period before posting payroll.";
    co_return proposal;
  }
  if (column(periodRows[0], "status") != "open") {
    proposal.error = "The accounting period for " + postingDate +
                     " is closed; posting payroll is blocked.";
    co_return proposal;
  }
  proposal.periodId = column(periodRows[0], "id");
  proposal.postingDate = postingDate;
  proposal.ok = true;
  co_return proposal;
}

} // namespace

// ---------------------------------------------------------------------------
// Public service entry points: postings
// ---------------------------------------------------------------------------

namespace {

drogon::Task<dto::BaseApiResponse>
postingAccountsResult(const std::string &tenant, const std::string &unit) {
  auto db = drogon::app().getDbClient();
  const auto mapping = co_await loadPostingAccounts(db, tenant, unit);
  const auto specs = accountSpecsJson();
  Json::Value accounts(Json::arrayValue);
  Json::Value ids(Json::arrayValue);
  for (const auto &spec : specs) {
    const auto id = mapping["accounts"][spec["key"].asString()].asString();
    if (!id.empty())
      ids.append(id);
  }
  const auto info = co_await loadAccountInfo(db, tenant, unit, ids);
  for (const auto &spec : specs) {
    const auto key = spec["key"].asString();
    const auto id = mapping["accounts"][key].asString();
    Json::Value item;
    item["key"] = key;
    item["label"] = spec["label"];
    item["accountId"] = id;
    item["accountName"] = "";
    item["accountNumber"] = "";
    item["mapped"] = !id.empty();
    if (!id.empty()) {
      const auto found = info.find(id);
      if (found != info.end()) {
        item["accountName"] = found->second.name;
        item["accountNumber"] = found->second.number;
      }
    }
    accounts.append(item);
  }
  dto::BaseApiResponse r;
  r.success = true;
  r.result["id"] = mapping["id"];
  r.result["version"] = mapping["version"];
  r.result["accounts"] = accounts;
  co_return r;
}

} // namespace

drogon::Task<dto::BaseApiResponse>
PayrollProcessingService::execute(std::string resource, std::string action,
                                  std::string id, Json::Value body,
                                  utils::AuditIdentity identity,
                                  std::string unitId) {
  if (!uuid(identity.tenantId) || !uuid(identity.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  if (!uuid(unitId))
    co_return fail("validation_error",
                   "Select a business before using payroll processing.");
  if (!body.isObject())
    body = Json::Value(Json::objectValue);

  if (resource == "schedules")
    co_return co_await payroll_schedules::execute(resource, action, id, body,
                                                  identity, unitId);
  if (resource == "special-earnings")
    co_return co_await payroll_special::execute(resource, action, id, body,
                                                identity, unitId);

  try {
    auto db = drogon::app().getDbClient();
    if (!(co_await unit_guard::activeUnitOwned(db, identity.tenantId, unitId,
                                               identity.userId)))
      co_return fail("forbidden", "This business is not available to you.");

    if (resource == "checklist") {
      const int month = bodyInt(body, "month", 0);
      const int year = bodyInt(body, "year", 0);
      if (month < 1 || month > 12 || year < 1900 || year > 2999)
        co_return fail("validation_error", "Select a valid payroll period.");
      const auto checklist =
          co_await evaluateChecklist(identity.tenantId, unitId, month, year);
      dto::BaseApiResponse r;
      r.success = true;
      r.result = checklist.toJson();
      co_return r;
    }

    if (resource == "posting-accounts") {
      if (action == "get")
        co_return co_await postingAccountsResult(identity.tenantId, unitId);
      if (action != "update" && action != "save")
        co_return fail("validation_error", "Invalid operation.");
      Json::Value accounts = body["accounts"];
      if (!accounts.isObject())
        co_return fail("validation_error", "Supply the posting accounts.");
      std::map<std::string, std::string> values;
      Json::Value ids(Json::arrayValue);
      for (const auto &spec : kAccountSpecs) {
        const auto key = std::string(spec.key);
        std::string value;
        if (accounts.isMember(key)) {
          if (!accounts[key].isString())
            co_return fail("validation_error", "Invalid posting account.");
          value = trim(accounts[key].asString());
          if (!value.empty() && !uuid(value))
            co_return fail("validation_error", "Invalid posting account.");
        }
        values[key] = value;
        if (!value.empty())
          ids.append(value);
      }
      if (ids.size() > 0) {
        const auto info = co_await loadAccountInfo(db, identity.tenantId, unitId,
                                                   ids);
        for (const auto &entry : values) {
          if (entry.second.empty())
            continue;
          const auto found = info.find(entry.second);
          if (found == info.end())
            co_return fail("validation_error",
                           "Every posting account must be a live GL account in "
                           "this business.");
          if (found->second.status != "active" ||
              !found->second.manualPostable || found->second.control)
            co_return fail("validation_error",
                           found->second.name +
                               " cannot be used for payroll posting.");
        }
      }
      auto tx = co_await db->newTransactionCoro();
      std::vector<std::string> params{identity.tenantId, unitId};
      std::string sql =
          "INSERT INTO pay_posting_accounts(tenant_id,accounting_unit_id,";
      std::string columns;
      for (const auto &spec : kAccountSpecs) {
        if (!columns.empty())
          columns += ",";
        columns += std::string(spec.column);
      }
      sql += columns + ",created_by_user_id,last_modified_by_user_id) VALUES(";
      sql += "$1,$2";
      int n = 3;
      for (const auto &spec : kAccountSpecs) {
        const auto value = values[spec.key];
        if (value.empty()) {
          sql += ",NULL";
        } else {
          sql += ",$" + std::to_string(n++) + "::uuid";
          params.push_back(value);
        }
      }
      params.push_back(identity.userId);
      sql += ",$" + std::to_string(n++) + "::uuid";
      params.push_back(identity.userId);
      sql += ",$" + std::to_string(n++) + "::uuid)";
      sql += " ON CONFLICT DO NOTHING RETURNING id";
      auto inserted = co_await exec(tx, sql, params);
      if (inserted.empty()) {
        std::vector<std::string> updateParams{identity.tenantId, unitId};
        std::string update =
            "UPDATE pay_posting_accounts SET last_modified_at=now(),"
            "last_modified_by_user_id=$3::uuid,version=version+1";
        int index = 4;
        for (const auto &spec : kAccountSpecs) {
          const auto value = values[spec.key];
          update += "," + std::string(spec.column) + "=";
          if (value.empty()) {
            update += "NULL";
          } else {
            update += "$" + std::to_string(index++) + "::uuid";
            updateParams.push_back(value);
          }
        }
        update += " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
                  "is_deleted=false";
        co_await exec(tx, update, updateParams);
      }
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to save posting accounts.");
      co_return co_await postingAccountsResult(identity.tenantId, unitId);
    }

    if (resource == "runs") {
      if (action == "list") {
        const int month = bodyInt(body, "month", 0);
        const int year = bodyInt(body, "year", 0);
        std::vector<std::string> params{identity.tenantId, unitId};
        std::string sql =
            "SELECT r.id::text AS id, r.month, r.year, r.attempt, r.status, "
            "r.trigger_source, r.employee_count, r.gross_total::text AS "
            "gross_total, r.net_total::text AS net_total, r.tax_total::text AS "
            "tax_total, r.deductions_total::text AS deductions_total, "
            "r.employer_cost_total::text AS employer_cost_total, "
            "COALESCE(r.completed_at::text,'') AS completed_at, "
            "COALESCE(r.posted_at::text,'') AS posted_at, "
            "COALESCE(j.batch_number,'') AS journal_number, "
            "COALESCE(r.failure_reason,'') AS failure_reason, "
            "COALESCE(r.notes,'') AS notes, r.checklist FROM pay_process_runs "
            "r LEFT JOIN gl_journal_batches j ON j.id=r.journal_batch_id WHERE "
            "r.tenant_id=$1 AND r.accounting_unit_id=$2 AND r.is_deleted=false";
        if (month >= 1 && month <= 12) {
          sql += " AND r.month=$" + std::to_string(params.size() + 1);
          params.push_back(std::to_string(month));
        }
        if (year >= 1900 && year <= 2999) {
          sql += " AND r.year=$" + std::to_string(params.size() + 1);
          params.push_back(std::to_string(year));
        }
        sql += " ORDER BY r.year DESC, r.month DESC, r.attempt DESC LIMIT 60";
        const auto rows = co_await exec(db, sql, params);
        dto::BaseApiResponse r;
        r.success = true;
        r.result["data"] = Json::arrayValue;
        for (const auto &row : rows) {
          Json::Value item;
          item["id"] = column(row, "id");
          item["month"] = row["month"].as<int>();
          item["year"] = row["year"].as<int>();
          item["period"] = periodLabel(row["month"].as<int>(),
                                       row["year"].as<int>());
          item["attempt"] = row["attempt"].as<int>();
          item["status"] = column(row, "status");
          item["triggerSource"] = column(row, "trigger_source");
          item["employeeCount"] = row["employee_count"].as<int>();
          item["grossTotal"] = moneyValue(number(row, "gross_total"));
          item["netTotal"] = moneyValue(number(row, "net_total"));
          item["taxTotal"] = moneyValue(number(row, "tax_total"));
          item["deductionsTotal"] = moneyValue(number(row, "deductions_total"));
          item["employerCostTotal"] = moneyValue(number(row, "employer_cost_total"));
          item["completedAt"] = column(row, "completed_at");
          item["postedAt"] = column(row, "posted_at");
          item["journalNumber"] = column(row, "journal_number");
          item["failureReason"] = column(row, "failure_reason");
          item["notes"] = column(row, "notes");
          r.result["data"].append(item);
        }
        r.result["totalCount"] = Json::UInt64(rows.size());
        co_return r;
      }

      if (action == "get") {
        if (!uuid(id))
          co_return fail("validation_error", "Invalid run ID.");
        const std::vector<std::string> params{identity.tenantId, unitId, id};
        const auto rows = co_await exec(
            db,
            "SELECT r.*, COALESCE(j.batch_number,'') AS journal_number FROM "
            "pay_process_runs r LEFT JOIN gl_journal_batches j ON "
            "j.id=r.journal_batch_id WHERE r.tenant_id=$1 AND "
            "r.accounting_unit_id=$2 AND r.id=$3::uuid AND r.is_deleted=false",
            params);
        if (rows.empty())
          co_return fail("not_found", "Payroll run not found.");
        const auto &row = rows[0];
        dto::BaseApiResponse r;
        r.success = true;
        auto &run = r.result["run"];
        run["id"] = column(row, "id");
        run["month"] = row["month"].as<int>();
        run["year"] = row["year"].as<int>();
        run["period"] = periodLabel(row["month"].as<int>(),
                                    row["year"].as<int>());
        run["attempt"] = row["attempt"].as<int>();
        run["status"] = column(row, "status");
        run["triggerSource"] = column(row, "trigger_source");
        run["employeeCount"] = row["employee_count"].as<int>();
        run["grossTotal"] = moneyValue(number(row, "gross_total"));
        run["netTotal"] = moneyValue(number(row, "net_total"));
        run["taxTotal"] = moneyValue(number(row, "tax_total"));
        run["deductionsTotal"] = moneyValue(number(row, "deductions_total"));
        run["employerCostTotal"] = moneyValue(number(row, "employer_cost_total"));
        run["completedAt"] = column(row, "completed_at");
        run["postedAt"] = column(row, "posted_at");
        run["journalNumber"] = column(row, "journal_number");
        run["journalBatchId"] = column(row, "journal_batch_id");
        run["notes"] = column(row, "notes");
        run["checklist"] = [&row]() {
          Json::Value parsed;
          Json::Reader reader;
          reader.parse(column(row, "checklist"), parsed);
          // The snapshot is stored as a single-element array (the column
          // requires jsonb_typeof = 'array'); unwrap it back to the object.
          if (parsed.isArray() && parsed.size() == 1)
            return parsed[0];
          return parsed;
        }();
        const auto lines = co_await exec(
            db,
            "SELECT id::text AS id, employee_id::text AS employee_id, "
            "employee_identifier, employee_name, category_name, "
            "department_name, basic_salary::text AS basic_salary, "
            "taxable_allowances::text AS taxable_allowances, "
            "non_taxable_allowances::text AS non_taxable_allowances, "
            "overtime_amount::text AS overtime_amount, gross_pay::text AS "
            "gross_pay, income_tax::text AS income_tax, "
            "ssnit_employee::text AS ssnit_employee, "
            "provident_fund_employee::text AS provident_fund_employee, "
            "loan_deduction::text AS loan_deduction, "
            "salary_advance_deduction::text AS salary_advance_deduction, "
            "other_deductions::text AS other_deductions, total_deductions::text "
            "AS total_deductions, net_pay::text AS net_pay, "
            "employer_cost::text AS employer_cost, payment_status, "
            "COALESCE(paid_at::text,'') AS paid_at, bank_name, account_number "
            "FROM pay_monthly_results WHERE tenant_id=$1 AND "
            "accounting_unit_id=$2 AND process_run_id=$3::uuid AND "
            "is_deleted=false ORDER BY employee_name, employee_identifier "
            "LIMIT 1000",
            params);
        r.result["employees"] = Json::arrayValue;
        for (const auto &line : lines) {
          Json::Value item;
          item["id"] = column(line, "id");
          item["employeeId"] = column(line, "employee_id");
          item["employeeIdentifier"] = column(line, "employee_identifier");
          item["employeeName"] = column(line, "employee_name");
          item["categoryName"] = column(line, "category_name");
          item["departmentName"] = column(line, "department_name");
          for (const char *key :
               {"basic_salary", "taxable_allowances", "non_taxable_allowances",
                "overtime_amount", "gross_pay", "income_tax", "ssnit_employee",
                "provident_fund_employee", "loan_deduction",
                "salary_advance_deduction", "other_deductions",
                "total_deductions", "net_pay", "employer_cost"}) {
            std::string camel;
            bool upper = false;
            for (const char *p = key; *p; ++p) {
              if (*p == '_') {
                upper = true;
                continue;
              }
              camel += upper ? static_cast<char>(std::toupper(
                                   static_cast<unsigned char>(*p)))
                             : *p;
              upper = false;
            }
            item[camel] = moneyValue(number(line, key));
          }
          item["paymentStatus"] = column(line, "payment_status");
          item["paidAt"] = column(line, "paid_at");
          item["bankName"] = column(line, "bank_name");
          item["accountNumber"] = column(line, "account_number");
          r.result["employees"].append(item);
        }
        // Itemised monthly ledger rows for this run (068): the line data the
        // legacy Monthly* tables carried, now one table filtered by run.
        const auto ledgerLines = co_await exec(
            db,
            "SELECT employee_id::text AS employee_id, entry_type, "
            "COALESCE(entry_type_id::text,'') AS entry_type_id, "
            "entry_type_name, description, amount::text AS amount, "
            "employer_amount::text AS employer_amount, taxable, ssf, "
            "provident_fund, allowance_days, is_monthly, is_special_earning, "
            "overtime_hours::text AS overtime_hours, loan_period, "
            "opening_balance::text AS opening_balance, closing_balance::text AS "
            "closing_balance, monthly_payment::text AS monthly_payment, "
            "principal_payment::text AS principal_payment, "
            "interest_payment::text AS interest_payment, "
            "principal_balance::text AS principal_balance, "
            "interest_plus_principal_balance::text AS "
            "interest_plus_principal_balance, "
            "COALESCE(schedule_date::text,'') AS schedule_date, "
            "COALESCE(employee_loan_id::text,'') AS employee_loan_id, "
            "COALESCE(loan_type_id::text,'') AS loan_type_id, "
            "COALESCE(loan_date::text,'') AS loan_date, sort_order "
            "FROM pay_monthly_ledger WHERE tenant_id=$1 AND "
            "accounting_unit_id=$2 AND process_run_id=$3::uuid AND "
            "is_deleted=false ORDER BY employee_id, sort_order LIMIT 5000",
            params);
        r.result["ledger"] = Json::arrayValue;
        for (const auto &line : ledgerLines) {
          Json::Value item;
          item["employeeId"] = column(line, "employee_id");
          item["entryType"] = column(line, "entry_type");
          item["entryTypeId"] = column(line, "entry_type_id");
          item["entryTypeName"] = column(line, "entry_type_name");
          item["description"] = column(line, "description");
          item["amount"] = moneyValue(number(line, "amount"));
          item["employerAmount"] = moneyValue(number(line, "employer_amount"));
          item["taxable"] = line["taxable"].as<bool>();
          item["ssf"] = line["ssf"].as<bool>();
          item["providentFund"] = line["provident_fund"].as<bool>();
          item["allowanceDays"] = line["allowance_days"].as<int>();
          item["isMonthly"] = line["is_monthly"].as<bool>();
          item["isSpecialEarning"] = line["is_special_earning"].as<bool>();
          item["overtimeHours"] = moneyValue(number(line, "overtime_hours"));
          item["loanPeriod"] = line["loan_period"].as<int>();
          item["openingBalance"] = moneyValue(number(line, "opening_balance"));
          item["closingBalance"] = moneyValue(number(line, "closing_balance"));
          item["monthlyPayment"] = moneyValue(number(line, "monthly_payment"));
          item["principalPayment"] =
              moneyValue(number(line, "principal_payment"));
          item["interestPayment"] = moneyValue(number(line, "interest_payment"));
          item["principalBalance"] = moneyValue(number(line, "principal_balance"));
          item["interestPlusPrincipalBalance"] =
              moneyValue(number(line, "interest_plus_principal_balance"));
          item["scheduleDate"] = column(line, "schedule_date");
          item["employeeLoanId"] = column(line, "employee_loan_id");
          item["loanTypeId"] = column(line, "loan_type_id");
          item["loanDate"] = column(line, "loan_date");
          item["sortOrder"] = line["sort_order"].as<int>();
          r.result["ledger"].append(item);
        }
        co_return r;
      }

      if (action == "preview") {
        if (!uuid(id))
          co_return fail("validation_error", "Invalid run ID.");
        const auto proposal = co_await buildProposal(
            db, identity.tenantId, unitId, id, bodyText(body, "postingDate"));
        dto::BaseApiResponse r;
        r.result["run"] = proposal.run;
        r.result["lines"] = proposal.lines;
        r.result["requiredAccounts"] = proposal.required;
        r.result["missingAccounts"] = proposal.missing;
        r.result["postingDate"] = proposal.postingDate;
        r.result["debitTotal"] = moneyValue(proposal.debitTotal);
        r.result["creditTotal"] = moneyValue(proposal.creditTotal);
        r.result["balanced"] =
            std::fabs(proposal.debitTotal - proposal.creditTotal) <= 1.0;
        r.result["canPost"] = proposal.ok;
        r.result["message"] = proposal.error;
        if (!proposal.error.empty() && proposal.run["status"].isString() &&
            proposal.run["status"].asString() == "posted")
          r.result["message"] = "This run is already posted.";
        r.success = true;
        co_return r;
      }

      if (action == "post") {
        if (!uuid(id))
          co_return fail("validation_error", "Invalid run ID.");
        const auto proposal = co_await buildProposal(
            db, identity.tenantId, unitId, id, bodyText(body, "postingDate"));
        if (!proposal.ok)
          co_return fail("validation_error",
                         proposal.error.empty()
                             ? "This run cannot be posted yet."
                             : proposal.error);
        if (!proposal.run["journalBatchId"].asString().empty())
          co_return fail("conflict", "This payroll run is already posted.");

        Json::Value payload;
        payload["accountingUnitId"] = unitId;
        payload["batchDate"] = proposal.postingDate;
        payload["description"] =
            "Payroll " + periodLabel(proposal.run["month"].asInt(),
                                     proposal.run["year"].asInt()) +
            " run " + std::to_string(proposal.run["attempt"].asInt());
        payload["periodId"] = proposal.periodId;
        payload["isMultiCurrency"] = false;
        Json::Value journalLines(Json::arrayValue);
        for (const auto &line : proposal.lines) {
          Json::Value journal;
          journal["accountId"] = line["accountId"];
          journal["debit"] = money(line["debit"].asDouble());
          journal["credit"] = money(line["credit"].asDouble());
          journal["description"] = line["description"];
          journal["transactionDate"] = proposal.postingDate;
          journalLines.append(journal);
        }

        // JournalService only accepts a local journal when every line uses the
        // business base currency at rate 1, so resolve both here.
        const std::vector<std::string> args_3164{identity.tenantId, unitId, jsonText(proposal.lines)};
        const auto currencyRows = co_await exec(
            db,
            "SELECT u.base_currency_id::text AS base_currency, "
            "COALESCE((SELECT a.currency_id::text FROM gl_accounts a WHERE "
            "a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.id=(SELECT "
            "(v->>'accountId')::uuid FROM jsonb_array_elements($3::jsonb) v "
            "LIMIT 1) AND a.is_deleted=false),'') AS line_currency FROM "
            "core_accounting_units u WHERE u.tenant_id=$1 AND u.id=$2::uuid AND "
            "u.is_deleted=false",
            args_3164);
        if (currencyRows.empty())
          co_return fail("validation_error",
                         "The business base currency could not be resolved.");
        const std::string baseCurrency =
            column(currencyRows[0], "base_currency");
        const std::string currencyId = column(currencyRows[0], "line_currency");
        if (currencyId.empty())
          co_return fail("validation_error",
                         "A payroll posting account is missing its currency.");
        if (currencyId != baseCurrency)
          co_return fail(
              "validation_error",
              "Payroll posting accounts must use the business base currency.");
        for (auto &line : journalLines) {
          line["currencyId"] = currencyId;
          line["exchangeRate"] = "1";
        }
        payload["lines"] = journalLines;

        auto posted =
            co_await JournalService::createAndPost(db, payload, identity);
        if (!posted.success)
          co_return fail(posted.error["code"].asString().empty()
                             ? "database_error"
                             : posted.error["code"].asString(),
                         posted.error["message"].asString());

        const std::string journalId = posted.result["id"].asString();
        auto tx = co_await db->newTransactionCoro();
        const std::vector<std::string> args_3203{identity.tenantId, unitId, id};
        const auto locked = co_await exec(
            tx,
            "SELECT status, COALESCE(journal_batch_id::text,'') AS "
            "journal_batch_id FROM pay_process_runs WHERE tenant_id=$1 AND "
            "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false FOR "
            "UPDATE",
            args_3203);
        if (locked.empty() || !column(locked[0], "journal_batch_id").empty()) {
          tx->rollback();
          co_return fail("conflict",
                         "This payroll run was posted by another request.");
        }
        const std::string snapshot = jsonText(proposal.lines);
        const std::vector<std::string> updateParams{
            identity.tenantId,
            unitId,
            id,
            journalId,
            snapshot,
            money(proposal.debitTotal),
            money(proposal.creditTotal),
            proposal.postingDate,
            identity.userId};
        co_await exec(
            tx,
            "UPDATE pay_process_runs SET status='posted', "
            "journal_batch_id=$4::uuid, posting_snapshot=$5::jsonb, "
            "posting_debit_total=$6::numeric, posting_credit_total=$7::numeric, "
            "posting_date=$8::date, posted_at=now(), "
            "posted_by_user_id=$9::uuid, last_modified_at=now(), "
            "last_modified_by_user_id=$9::uuid, version=version+1 WHERE "
            "tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid",
            updateParams);
        // PostPayroll parity: posting a month archives it. The posted run's
        // live summary and itemised ledger rows are copied into the Hist
        // tables in this same transaction, so the archive always matches
        // exactly what the journal posted and can never be rewritten by a
        // later re-process or payout edit. Archived rows keep the id of the
        // live row they came from (ON CONFLICT keeps a retried post a no-op).
        const std::vector<std::string> args_3242{identity.tenantId, unitId, id};
        co_await exec(
            tx,
            "INSERT INTO pay_monthly_results_hist SELECT * FROM "
            "pay_monthly_results WHERE tenant_id=$1 AND accounting_unit_id=$2 "
            "AND process_run_id=$3::uuid AND is_deleted=false ON CONFLICT "
            "(tenant_id, id) DO NOTHING",
            args_3242);
        const std::vector<std::string> args_3249{identity.tenantId, unitId, id};
        co_await exec(
            tx,
            "INSERT INTO pay_monthly_ledger_hist SELECT * FROM "
            "pay_monthly_ledger WHERE tenant_id=$1 AND accounting_unit_id=$2 "
            "AND process_run_id=$3::uuid AND is_deleted=false ON CONFLICT "
            "(tenant_id, id) DO NOTHING",
            args_3249);
        if (!(co_await utils::CommitTransaction{std::move(tx)}))
          co_return fail("database_error",
                         "Journal posted but the payroll run could not be "
                         "marked posted. Refresh the run before retrying.");
        dto::BaseApiResponse r;
        r.success = true;
        r.result["runId"] = id;
        r.result["journalBatchId"] = journalId;
        r.result["journalNumber"] = posted.result["batchNumber"];
        r.result["postingDate"] = proposal.postingDate;
        r.result["debitTotal"] = moneyValue(proposal.debitTotal);
        r.result["creditTotal"] = moneyValue(proposal.creditTotal);
        r.result["message"] = "Payroll posted to the General Ledger.";
        co_return r;
      }

      if (action == "create") {
        const int month = bodyInt(body, "month", 0);
        const int year = bodyInt(body, "year", 0);
        co_return co_await payroll_internal::processRun(
            identity.tenantId, unitId, identity.userId, month, year, "manual",
            std::string(), bodyText(body, "notes"));
      }

      co_return fail("validation_error", "Unknown payroll run operation.");
    }

    co_return fail("validation_error", "Unknown payroll processing resource.");
  } catch (const std::exception &e) {
    LOG_ERROR << "PayrollProcessingService failed for resource=" << resource
              << " action=" << action << " unit=" << unitId << ": "
              << e.what();
    co_return fail("database_error",
                   "Payroll processing service unavailable. Apply migration 067 "
                   "and retry.");
  }
}

drogon::Task<dto::BaseApiResponse>
PayrollProcessingService::triggerSchedule(const std::string &scheduleId,
                                          const utils::AuditIdentity &identity,
                                          const std::string &source) {
  co_return co_await payroll_schedules::trigger(scheduleId, identity, source);
}

drogon::Task<dto::BaseApiResponse> PayrollProcessingService::runDueSchedules() {
  co_return co_await payroll_schedules::runDue();
}

} // namespace business_desk::domain_services
