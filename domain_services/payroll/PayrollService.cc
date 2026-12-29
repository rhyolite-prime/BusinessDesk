//
// Created by Emmanuel Addo-Odame on 15/10/2026.
//

#include "PayrollService.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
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

// Strict UTF-8 check (rejects overlong forms, surrogates and values above
// U+10FFFF). Request bytes go straight into text parameters, and PostgreSQL
// rejects anything else with "invalid byte sequence", so bad input is turned
// into a validation error before it reaches the database.
bool validUtf8(const std::string &s) {
  const auto n = s.size();
  std::size_t i = 0;
  while (i < n) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      ++i;
      continue;
    }
    std::size_t len = 0;
    unsigned cp = 0;
    if (c >= 0xC2 && c <= 0xDF) {
      len = 2;
      cp = c & 0x1F;
    } else if (c >= 0xE0 && c <= 0xEF) {
      len = 3;
      cp = c & 0x0F;
    } else if (c >= 0xF0 && c <= 0xF4) {
      len = 4;
      cp = c & 0x07;
    } else {
      return false;
    }
    if (i + len > n)
      return false;
    for (std::size_t k = 1; k < len; ++k) {
      const auto cc = static_cast<unsigned char>(s[i + k]);
      if ((cc & 0xC0) != 0x80)
        return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    if ((len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) ||
        (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)))
      return false;
    i += len;
  }
  return true;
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

enum class Kind { Str, Bool, Int, Dec, Uuid, Date };

// Employee-record dates travel as ISO YYYY-MM-DD text (the legacy grids used
// the same shape). Reject impossible calendar dates before they reach SQL.
bool validDate(const std::string &s) {
  static const std::regex p("^(\\d{4})-(\\d{2})-(\\d{2})$");
  std::smatch m;
  if (!std::regex_match(s, m, p))
    return false;
  const int year = std::stoi(m[1].str());
  const int month = std::stoi(m[2].str());
  const int day = std::stoi(m[3].str());
  if (year < 1900 || year > 2999 || month < 1 || month > 12 || day < 1)
    return false;
  static const int daysInMonth[] = {31, 28, 31, 30, 31, 30,
                                    31, 31, 30, 31, 30, 31};
  int limit = daysInMonth[month - 1];
  if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
    limit = 29;
  return day <= limit;
}

std::string addMonths(const std::string &isoDate, int months) {
  int year = std::stoi(isoDate.substr(0, 4)) + (months / 12);
  int month = std::stoi(isoDate.substr(5, 2)) + (months % 12);
  while (month > 12) {
    month -= 12;
    ++year;
  }
  while (month < 1) {
    month += 12;
    --year;
  }
  static const int daysInMonth[] = {31, 28, 31, 30, 31, 30,
                                    31, 31, 30, 31, 30, 31};
  int limit = daysInMonth[month - 1];
  if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
    limit = 29;
  const int day = std::min(std::stoi(isoDate.substr(8, 2)), limit);
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", year, month, day);
  return buffer;
}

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
      {"salary-grades", "pay_salary_grades", "lower(name),id",
       {{"name", "name", Kind::Str, true, false, 0, 0, 160}}},
      {"salary-notches", "pay_salary_notches", "created_at,id",
       {{"salaryGradeId", "salary_grade_id", Kind::Uuid, true, false, 0, 0, 0},
        {"notch", "notch", Kind::Str, true, false, 0, 0, 80},
        {"salary", "salary", Kind::Dec, false, false, 0, 1000000000000, 0}},
       "salaryGradeId", "salary_grade_id", "pay_salary_grades"},
      {"pay-calendars", "pay_calendars", "year,id",
       {{"year", "year", Kind::Int, true, false, 1900, 2999, 0}}},
      {"pay-calendar-details", "pay_calendar_details", "month,id",
       {{"payCalendarId", "pay_calendar_id", Kind::Uuid, true, false, 0, 0, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"days", "days", Kind::Int, false, false, 0, 2147483647, 0}},
       "payCalendarId", "pay_calendar_id", "pay_calendars"},
      // Employee records (065). Employee and setup-type names are not stored;
      // the people list joins derive them at read time.
      {"employee-salary-info", "pay_employee_salary_info",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"employeeCategoryId", "employee_category_id", Kind::Uuid, false, true, 0, 0, 0},
        {"employeeSalaryGradeId", "employee_salary_grade_id", Kind::Uuid, false, true, 0, 0, 0},
        {"employeeSalaryNotchId", "employee_salary_notch_id", Kind::Uuid, false, true, 0, 0, 0},
        {"bankId", "bank_id", Kind::Uuid, false, true, 0, 0, 0},
        {"bankBranchId", "bank_branch_id", Kind::Uuid, false, true, 0, 0, 0},
        {"currencyId", "currency_id", Kind::Uuid, false, true, 0, 0, 0},
        {"salaryType", "salary_type", Kind::Str, false, false, 0, 0, 50},
        {"payType", "pay_type", Kind::Str, false, false, 0, 0, 50},
        {"dailyHours", "daily_hours", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"previousSalary", "previous_salary", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"monthlySalary", "monthly_salary", Kind::Dec, true, false, 0, 1000000000000, 0},
        {"currentHourlyRate", "current_hourly_rate", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"accountNumber", "account_number", Kind::Str, true, false, 0, 0, 150},
        {"paysGraduatedTax", "pays_graduated_tax", Kind::Bool},
        {"paysWithHoldingTax", "pays_withholding_tax", Kind::Bool},
        {"withHoldingTaxRate", "withholding_tax_rate", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"vacationDaysPaid", "vacation_days_paid", Kind::Dec, false, false, 0, 1000000000000, 0}}},
      {"employee-days-worked", "pay_employee_days_worked",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"days", "days", Kind::Int, false, false, 0, 600, 0},
        {"hours", "hours", Kind::Dec, false, false, 0, 600, 0},
        {"minutes", "minutes", Kind::Dec, false, false, 0, 60, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0}}},
      {"employee-allowances", "pay_employee_allowances",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"allowanceTypeId", "allowance_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"taxable", "taxable", Kind::Bool},
        {"isMonthly", "is_monthly", Kind::Bool},
        {"ssf", "ssf", Kind::Bool},
        {"providentFund", "provident_fund", Kind::Bool},
        {"allowanceDays", "allowance_days", Kind::Int, false, false, 0, 2147483647, 0}}},
      {"employee-deductions", "pay_employee_deductions",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"deductionTypeId", "deduction_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"employerAmount", "employer_amount", Kind::Dec, false, false, 0, 1000000000000, 0}}},
      {"employee-benefits-in-kind", "pay_employee_benefits_in_kind",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"benefitInKindTypeId", "benefit_in_kind_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0}}},
      {"employee-ssnit", "pay_employee_ssnit",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"socialSecurityNo", "social_security_no", Kind::Str, false, false, 0, 0, 100},
        {"socialSecurityFundEmployerContribution", "social_security_fund_employer_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"socialSecurityFundEmployeeContribution", "social_security_fund_employee_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"superAnnuationEmployerContribution", "super_annuation_employer_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"superAnnuationEmployeeContribution", "super_annuation_employee_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"providentFundEmployeeContribution", "provident_fund_employee_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"providentFundEmployerContribution", "provident_fund_employer_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"secondProvidentFundEmployeeContribution", "second_provident_fund_employee_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"secondProvidentFundEmployerContribution", "second_provident_fund_employer_contribution", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"paySocialSecurityFund", "pay_social_security_fund", Kind::Bool},
        {"payProvidentFund", "pay_provident_fund", Kind::Bool},
        {"paySecondProvidentFund", "pay_second_provident_fund", Kind::Bool},
        {"paySuperAnnuation", "pay_super_annuation", Kind::Bool}}},
      {"employee-overtime", "pay_overtime_timesheets",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0},
        {"jobDescription", "job_description", Kind::Str, false, false, 0, 0, 350},
        {"overtimeTypeId", "overtime_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"overtimeHours", "overtime_hours", Kind::Dec, false, false, 0, 10000, 0},
        {"overtimeMinutes", "overtime_minutes", Kind::Dec, false, false, 0, 60, 0},
        {"taxable", "taxable", Kind::Bool}}},
      {"employee-reliefs", "pay_employee_reliefs",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"reliefTypeId", "relief_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0}}},
      {"employee-loans", "pay_employee_loans", "r.loan_date DESC,r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"loanDate", "loan_date", Kind::Date, true, false, 0, 0, 0},
        {"deductionStarts", "deduction_starts", Kind::Date, true, false, 0, 0, 0},
        {"loanTypeId", "loan_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"nextDeduction", "next_deduction", Kind::Int, false, false, 0, 2147483647, 0},
        {"amount", "amount", Kind::Dec, true, false, 0, 1000000000000, 0},
        {"duration", "duration", Kind::Int, true, false, 1, 2147483647, 0},
        {"monthlyDeduction", "monthly_deduction", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"chargeInterest", "charge_interest", Kind::Bool},
        {"currentBalance", "current_balance", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"annualInterestRate", "annual_interest_rate", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"interestType", "interest_type", Kind::Str, false, false, 0, 0, 50},
        {"interestCharges", "interest_charges", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"isApproved", "is_approved", Kind::Bool},
        {"status", "status", Kind::Str, false, false, 0, 0, 20}}},
      {"employee-salary-advances", "pay_employee_salary_advances",
       "r.loan_date DESC,r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"loanDate", "loan_date", Kind::Date, true, false, 0, 0, 0},
        {"loanTypeId", "loan_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"amount", "amount", Kind::Dec, true, false, 0, 1000000000000, 0},
        {"isApproved", "is_approved", Kind::Bool},
        {"status", "status", Kind::Str, false, false, 0, 0, 20},
        {"isPaid", "is_paid", Kind::Bool}}},
      {"loan-repayment-schedules", "pay_loan_repayment_schedules",
       "r.schedule_date,r.period,r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"employeeLoanId", "employee_loan_id", Kind::Uuid, true, false, 0, 0, 0},
        {"scheduleDate", "schedule_date", Kind::Date, true, false, 0, 0, 0},
        {"period", "period", Kind::Int, false, false, 0, 2147483647, 0},
        {"monthlyPayment", "monthly_payment", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"principalPayment", "principal_payment", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"interestPayment", "interest_payment", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"principalBalance", "principal_balance", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"interestPlusPrincipalBalance", "interest_plus_principal_balance", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"isPaid", "is_paid", Kind::Bool}}},
      {"loan-amortization-history", "pay_loan_amortization_history",
       "r.created_at DESC,r.id",
       {{"amountPaid", "amount_paid", Kind::Dec, true, false, 0, 1000000000000, 0},
        {"employeeLoanId", "employee_loan_id", Kind::Uuid, false, true, 0, 0, 0},
        {"bankGlAccountId", "bank_gl_account_id", Kind::Uuid, false, true, 0, 0, 0},
        {"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"loanDate", "loan_date", Kind::Date, true, false, 0, 0, 0},
        {"deductionStarts", "deduction_starts", Kind::Date, true, false, 0, 0, 0},
        {"loanTypeId", "loan_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"loanAmount", "loan_amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"duration", "duration", Kind::Int, false, false, 0, 2147483647, 0},
        {"monthlyDeduction", "monthly_deduction", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"chargeInterest", "charge_interest", Kind::Bool},
        {"currentBalance", "current_balance", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"annualInterestRate", "annual_interest_rate", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"interestType", "interest_type", Kind::Str, false, false, 0, 0, 50},
        {"interestCharges", "interest_charges", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"isApproved", "is_approved", Kind::Bool},
        {"status", "status", Kind::Str, false, false, 0, 0, 20}}},
      {"bonus-onetime-allowances", "pay_bonus_onetime_allowances",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"allowanceTypeId", "allowance_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"isFixedAmount", "is_fixed_amount", Kind::Bool},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"percentage", "percentage", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"isTaxable", "is_taxable", Kind::Bool},
        {"isSSF", "is_ssf", Kind::Bool},
        {"isPF", "is_pf", Kind::Bool},
        {"allowanceDays", "allowance_days", Kind::Int, false, false, 0, 2147483647, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0}}},
      {"onetime-deductions", "pay_employee_onetime_deductions",
       "lower(e.last_name),lower(e.first_name),r.id",
       {{"employeeId", "employee_id", Kind::Uuid, true, false, 0, 0, 0},
        {"deductionTypeId", "deduction_type_id", Kind::Uuid, true, false, 0, 0, 0},
        {"isFixedAmount", "is_fixed_amount", Kind::Bool},
        {"percentage", "percentage", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"amount", "amount", Kind::Dec, false, false, 0, 1000000000000, 0},
        {"month", "month", Kind::Int, true, false, 1, 12, 0},
        {"year", "year", Kind::Int, true, false, 1900, 2999, 0}}},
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
      if (!validUtf8(v.asString())) {
        err = std::string(f.key) +
              " contains text that cannot be saved. Retype it and try again.";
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
    case Kind::Date: {
      if (!v.isString() || !validDate(trim(v.asString()))) {
        err = std::string(f.key) + " must be a valid date (YYYY-MM-DD).";
        return false;
      }
      b[f.key] = trim(v.asString());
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
  // Employee-record rules: the legacy loan form requires deductions to start
  // on or after the loan date, and the status/interest vocabularies are fixed.
  auto textIs = [&b](const char *key) {
    return b.isMember(key) && b[key].isString() ? b[key].asString()
                                                : std::string();
  };
  if (resName == "employee-loans" || resName == "loan-amortization-history") {
    const auto loanDate = textIs("loanDate");
    const auto starts = textIs("deductionStarts");
    if (!loanDate.empty() && !starts.empty() && starts < loanDate) {
      err = "Deduction start date must be on or after the loan date.";
      return false;
    }
    const auto interestType = textIs("interestType");
    if (!interestType.empty() &&
        interestType != "No Interest" && interestType != "Simple Interest" &&
        interestType != "Compound Interest") {
      err = "interestType must be No Interest, Simple Interest or Compound Interest.";
      return false;
    }
  }
  if (resName == "employee-loans") {
    const auto status = textIs("status");
    if (!status.empty() && status != "Pending" && status != "Approved" &&
        status != "Rejected" && status != "Completed") {
      err = "status must be Pending, Approved, Rejected or Completed.";
      return false;
    }
  }
  if (resName == "employee-salary-advances") {
    const auto status = textIs("status");
    if (!status.empty() && status != "Pending" && status != "Approved" &&
        status != "Rejected") {
      err = "status must be Pending, Approved or Rejected.";
      return false;
    }
  }
  // Bonus / one-time grids lock the percentage at zero for fixed amounts and
  // lock the amount at zero for percentage-of-basic rows.
  if ((resName == "bonus-onetime-allowances" ||
       resName == "onetime-deductions") &&
      b.isMember("isFixedAmount") && b["isFixedAmount"].isBool()) {
    const char *locked = b["isFixedAmount"].asBool() ? "percentage" : "amount";
    if (present(locked) && b[locked].asDouble() != 0) {
      err = b["isFixedAmount"].asBool()
                ? "A fixed amount cannot also use a percentage."
                : "A percentage row cannot also carry a fixed amount.";
      return false;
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
    case Kind::Date:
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
    case Kind::Date:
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
template <typename Db>
drogon::Task<Result> execOn(Db db, const std::string &sql,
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
  if (p.size() == 15)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14]);
  if (p.size() == 16)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15]);
  if (p.size() == 17)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16]);
  if (p.size() == 18)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17]);
  if (p.size() == 19)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18]);
  if (p.size() == 20)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19]);
  if (p.size() == 21)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20]);
  if (p.size() == 22)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21]);
  if (p.size() == 23)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22]);
  if (p.size() == 24)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23]);
  if (p.size() == 25)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24]);
  if (p.size() == 26)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25]);
  if (p.size() == 27)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26]);
  if (p.size() == 28)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26], p[27]);
  if (p.size() == 29)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26], p[27], p[28]);
  if (p.size() == 30)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26], p[27], p[28], p[29]);
  if (p.size() == 31)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26], p[27], p[28], p[29],
                                       p[30]);
  if (p.size() == 32)
    co_return co_await db->execSqlCoro(sql, p[0], p[1], p[2], p[3], p[4], p[5],
                                       p[6], p[7], p[8], p[9], p[10], p[11],
                                       p[12], p[13], p[14], p[15], p[16], p[17],
                                       p[18], p[19], p[20], p[21], p[22], p[23],
                                       p[24], p[25], p[26], p[27], p[28], p[29],
                                       p[30], p[31]);
  throw std::runtime_error("Too many SQL parameters in payroll query.");
}

// Plain overloads, not templates: the callers below then see concrete Result
// and bool types, so member access such as rows[0]["x"].as<T>() needs no
// `template` disambiguator.
drogon::Task<Result> exec(DbClientPtr db, const std::string &sql,
                          const std::vector<std::string> &p) {
  return execOn(std::move(db), sql, p);
}

drogon::Task<Result> exec(std::shared_ptr<drogon::orm::Transaction> tx, const std::string &sql,
                          const std::vector<std::string> &p) {
  return execOn(std::move(tx), sql, p);
}

drogon::Task<bool> exists(std::shared_ptr<drogon::orm::Transaction> tx, const std::string &sql,
                          std::vector<std::string> params) {
  auto rows = co_await exec(std::move(tx), sql, params);
  co_return !rows.empty();
}

std::string textField(const Json::Value &b, const char *key) {
  return b.isMember(key) && b[key].isString() ? b[key].asString() : std::string();
}

// Reference checks mirror the legacy "cannot be deleted, referenced by other
// records" behaviour for setups that other payroll or HR data points at. Both
// payroll rows and HR biodata (052 added accounting_unit_id) are checked inside
// the selected business.
drogon::Task<std::string> referenceCheck(std::shared_ptr<drogon::orm::Transaction> db,
                                         const std::string &resource,
                                         const std::string &tenant,
                                         const std::string &unit,
                                         const std::string &id) {
  const std::string live = " AND is_deleted=false";
  const auto inBusiness = [&](const char *table, const char *column) {
    return "SELECT id FROM " + std::string(table) +
           " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND " +
           std::string(column) + "=$3" + live;
  };
  const std::vector<std::string> businessScope{tenant, unit, id};

  if (resource == "employee-categories") {
    for (const char *table : {"pay_allowance_rates", "pay_deduction_rates",
                              "pay_overtime_rates", "pay_bik_rates"}) {
      if (co_await exists(db, inBusiness(table, "employee_category_id"),
                          businessScope))
        co_return "Employee category is referenced by a payroll rate.";
    }
    if (co_await exists(db, inBusiness("hr_employee_biodata", "category_id"),
                        businessScope))
      co_return "Employee category is referenced by employee biodata.";
    if (co_await exists(db, inBusiness("pay_employee_salary_info", "employee_category_id"),
                        businessScope))
      co_return "Employee category is referenced by employee salary info.";
  } else if (resource == "employee-ranks") {
    if (co_await exists(db, inBusiness("hr_employee_biodata", "rank_id"),
                        businessScope))
      co_return "Employee rank is referenced by employee biodata.";
  } else if (resource == "salary-grades") {
    if (co_await exists(db, inBusiness("hr_employee_biodata", "salary_grade_id"),
                        businessScope))
      co_return "Salary grade is referenced by employee biodata.";
    if (co_await exists(db, inBusiness("pay_salary_notches", "salary_grade_id"),
                        businessScope))
      co_return "Salary grade has notches.";
  } else if (resource == "salary-notches") {
    if (co_await exists(db, inBusiness("hr_employee_biodata", "salary_notch_id"),
                        businessScope))
      co_return "Salary notch is referenced by employee biodata.";
  } else if (resource == "allowance-types") {
    if (co_await exists(db, inBusiness("pay_allowance_rates", "allowance_type_id"),
                        businessScope))
      co_return "Allowance type has rates.";
    if (co_await exists(db, inBusiness("pay_bik_rates", "allowance_type_id"),
                        businessScope))
      co_return "Allowance type is referenced by a benefit in kind rate.";
    if (co_await exists(db, inBusiness("pay_employee_allowances", "allowance_type_id"),
                        businessScope))
      co_return "Allowance type is referenced by employee allowances.";
    if (co_await exists(db, inBusiness("pay_bonus_onetime_allowances", "allowance_type_id"),
                        businessScope))
      co_return "Allowance type is referenced by bonus and one-time allowances.";
  } else if (resource == "deduction-types") {
    if (co_await exists(db, inBusiness("pay_deduction_rates", "deduction_type_id"),
                        businessScope))
      co_return "Deduction type has rates.";
    if (co_await exists(db, inBusiness("pay_employee_deductions", "deduction_type_id"),
                        businessScope))
      co_return "Deduction type is referenced by employee deductions.";
    if (co_await exists(db, inBusiness("pay_employee_onetime_deductions", "deduction_type_id"),
                        businessScope))
      co_return "Deduction type is referenced by one-time deductions.";
  } else if (resource == "overtime-types") {
    if (co_await exists(db, inBusiness("pay_overtime_rates", "overtime_type_id"),
                        businessScope))
      co_return "Overtime type has rates.";
    if (co_await exists(db, inBusiness("pay_overtime_timesheets", "overtime_type_id"),
                        businessScope))
      co_return "Overtime type is referenced by employee overtime.";
  } else if (resource == "bik-types") {
    if (co_await exists(db, inBusiness("pay_bik_rates", "bik_type_id"),
                        businessScope))
      co_return "Benefit in kind type has rates.";
    if (co_await exists(db, inBusiness("pay_employee_benefits_in_kind", "benefit_in_kind_type_id"),
                        businessScope))
      co_return "Benefit in kind type is referenced by employee benefits.";
  } else if (resource == "loan-types") {
    if (co_await exists(db, inBusiness("pay_employee_loans", "loan_type_id"),
                        businessScope))
      co_return "Loan type is referenced by employee loans.";
    if (co_await exists(db, inBusiness("pay_employee_salary_advances", "loan_type_id"),
                        businessScope))
      co_return "Loan type is referenced by salary advances.";
    if (co_await exists(db, inBusiness("pay_loan_amortization_history", "loan_type_id"),
                        businessScope))
      co_return "Loan type is referenced by amortization history.";
  } else if (resource == "tax-reliefs") {
    if (co_await exists(db, inBusiness("pay_employee_reliefs", "relief_type_id"),
                        businessScope))
      co_return "Tax relief is referenced by employee reliefs.";
  } else if (resource == "pay-calendars") {
    if (co_await exists(db, inBusiness("pay_calendar_details", "pay_calendar_id"),
                        businessScope))
      co_return "Pay calendar has month details.";
  }
  co_return std::string();
}

// Foreign keys that point at another setup table or at the GL account list.
// The referenced row must be live and belong to the same tenant and business.
const char *referenceTable(const std::string &key) {
  static const std::map<std::string, const char *> tables = {
      {"expenseAccountId", "gl_accounts"},
      {"accountId", "gl_accounts"},
      {"employeeCategoryId", "pay_employee_categories"},
      {"allowanceTypeId", "pay_allowance_types"},
      {"deductionTypeId", "pay_deduction_types"},
      {"overtimeTypeId", "pay_overtime_types"},
      {"bikTypeId", "pay_bik_types"},
      {"salaryGradeId", "pay_salary_grades"},
      {"payCalendarId", "pay_calendars"},
      // Employee-record references (065). bankId/bankBranchId/currencyId are
      // tenant/global catalogues without accounting_unit_id and are checked
      // separately in referenceErrors below.
      {"employeeId", "hr_employee_biodata"},
      {"benefitInKindTypeId", "pay_bik_types"},
      {"reliefTypeId", "pay_tax_reliefs"},
      {"loanTypeId", "pay_loan_types"},
      {"employeeLoanId", "pay_employee_loans"},
      {"employeeCategoryId", "pay_employee_categories"},
      {"employeeSalaryGradeId", "pay_salary_grades"},
      {"employeeSalaryNotchId", "pay_salary_notches"},
  };
  const auto found = tables.find(key);
  return found == tables.end() ? nullptr : found->second;
}

// Must be a coroutine: exists() keeps a reference to its SQL text until the
// query runs. A plain function that returned exists(...) directly would leave
// that reference pointing at a temporary destroyed on return (use-after-free),
// which sent stray bytes to PostgreSQL ("invalid byte sequence").
drogon::Task<bool> referenceExists(std::shared_ptr<drogon::orm::Transaction> db, const char *table,
                                   const std::string &tenant,
                                   const std::string &unit,
                                   const std::string &id) {
  const std::string sql = "SELECT id FROM " + std::string(table) +
                          " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3 AND "
                          "is_deleted=false";
  std::vector<std::string> params{tenant, unit, id};
  co_return co_await exists(std::move(db), sql, std::move(params));
}

// Empty string when every reference in the payload resolves; otherwise the
// first field that does not belong to this business.
drogon::Task<std::string> referenceErrors(std::shared_ptr<drogon::orm::Transaction> db, const Resource &res,
                                          const Json::Value &b,
                                          const utils::AuditIdentity &who,
                                          const std::string &unit) {
  for (const auto &f : res.fields) {
    if (f.kind != Kind::Uuid || !b.isMember(f.key) || !b[f.key].isString() ||
        b[f.key].asString().empty())
      continue;
    const std::string key = f.key;
    const std::string targetId = b[f.key].asString();
    // Banks and branches are tenant catalogues (no accounting unit) and
    // currencies are a global catalogue; the salary-info form references
    // those instead of business-scoped setup rows.
    if (key == "bankId" || key == "bankBranchId" || key == "currencyId") {
      std::string sql;
      std::vector<std::string> params;
      if (key == "bankId") {
        sql = "SELECT id FROM core_banks WHERE tenant_id=$1 AND id=$2 AND "
              "is_deleted=false";
        params = {who.tenantId, targetId};
      } else if (key == "currencyId") {
        sql = "SELECT id FROM core_currencies WHERE id=$1 AND is_deleted=false";
        params = {targetId};
      } else {
        sql = "SELECT id FROM core_bank_branches WHERE tenant_id=$1 AND id=$2 "
              "AND is_deleted=false";
        params = {who.tenantId, targetId};
        if (b.isMember("bankId") && b["bankId"].isString() &&
            !b["bankId"].asString().empty()) {
          sql += " AND bank_id=$3";
          params.push_back(b["bankId"].asString());
        }
      }
      const bool found = co_await exists(db, sql, params);
      if (!found)
        co_return key + " must reference a record available to this business.";
      continue;
    }
    const char *table = referenceTable(f.key);
    if (table == nullptr)
      continue;
    // targetId is a named local, not a temporary, for the co_await below.
    const bool found = co_await referenceExists(db, table, who.tenantId, unit, targetId);
    if (!found)
      co_return std::string(f.key) +
          " must reference a record in the selected business.";
  }
  co_return std::string();
}

// Defined below run(): builds the repayment schedule when a loan is approved.
drogon::Task<void> generateRepaymentSchedule(
    std::shared_ptr<drogon::orm::Transaction> db,
    const utils::AuditIdentity &who, const std::string &unit, const Row &loan);

drogon::Task<dto::BaseApiResponse> run(std::shared_ptr<drogon::orm::Transaction> db, const Resource &res,
                                      std::string action, std::string id,
                                      const Json::Value &b,
                                      const utils::AuditIdentity &who,
                                      const std::string &unit) {
  // Argument vectors are named locals, never braced temporaries inside a
  // co_await expression: g++ rejects those ("array used as initializer") and
  // gcc 11 hits an internal compiler error while lowering the coroutine.
  dto::BaseApiResponse r;

  if (action == "list") {
    std::string sql = "SELECT * FROM " + std::string(res.table) +
                      " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
                      "is_deleted=false";
    std::vector<std::string> params{who.tenantId, unit};
    if (res.parentKey != nullptr && b.isMember(res.parentKey) &&
        b[res.parentKey].isString() && !b[res.parentKey].asString().empty()) {
      sql += " AND " + std::string(res.parentColumn) + "=$3";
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
    const std::string sql =
        "SELECT * FROM " + std::string(res.table) +
        " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3 AND "
        "is_deleted=false";
    const std::vector<std::string> params{who.tenantId, unit, id};
    auto rows = co_await exec(db, sql, params);
    if (rows.empty())
      co_return fail("not_found", "Payroll setup record not found.");
    r.result = record(res, rows[0]);
    r.success = true;
    co_return r;
  }

  if (action == "create") {
    const auto refError = co_await referenceErrors(db, res, b, who, unit);
    if (!refError.empty())
      co_return fail("validation_error", refError.c_str());
    if (res.name == std::string("employee-statuses") &&
        b.isMember("isDefault") && b["isDefault"].asBool()) {
      const std::string clearSql =
          "UPDATE pay_employee_statuses SET is_default=false WHERE "
          "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false";
      const std::vector<std::string> clearParams{who.tenantId, unit};
      co_await exec(db, clearSql, clearParams);
    }
    std::string columns = "tenant_id,accounting_unit_id";
    std::string values = "$1,$2";
    std::vector<std::string> params{who.tenantId, unit};
    int n = 3;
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
    const std::string insertSql = "INSERT INTO " + std::string(res.table) +
                                  " (" + columns + ") VALUES (" + values +
                                  ") RETURNING *";
    auto inserted = co_await exec(db, insertSql, params);
    if (res.name == std::string("employee-loans") &&
        textField(b, "status") == "Approved")
      co_await generateRepaymentSchedule(db, who, unit, inserted[0]);
    r.result = record(res, inserted[0]);
    r.success = true;
    co_return r;
  }

  // update / delete: lock the target row inside the business
  const std::string lockSql =
      "SELECT * FROM " + std::string(res.table) +
      " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3 AND "
      "is_deleted=false FOR UPDATE";
  const std::vector<std::string> lockParams{who.tenantId, unit, id};
  auto rows = co_await exec(db, lockSql, lockParams);
  if (rows.empty())
    co_return fail("not_found", "Payroll setup record not found.");
  if (b.isMember("version") && b["version"].isInt() &&
      rows[0]["version"].as<int>() != b["version"].asInt())
    co_return fail("conflict", "Record changed. Reload before retrying.");

  if (action == "delete") {
    const std::string resourceName = res.name;
    const auto refs = co_await referenceCheck(db, resourceName, who.tenantId, unit, id);
    if (!refs.empty())
      co_return fail("conflict", refs.c_str());
    const std::string deleteSql =
        "UPDATE " + std::string(res.table) +
        " SET is_deleted=true,deleted_at=now(),deleted_by_user_id=$4,"
        "last_modified_at=now(),last_modified_by_user_id=$4,"
        "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
        "id=$3 AND is_deleted=false";
    const std::vector<std::string> deleteParams{who.tenantId, unit, id, who.userId};
    co_await exec(db, deleteSql, deleteParams);
    r.result["id"] = id;
    r.result["isDeleted"] = true;
    r.success = true;
    co_return r;
  }

  // update
  const auto refError = co_await referenceErrors(db, res, b, who, unit);
  if (!refError.empty())
    co_return fail("validation_error", refError.c_str());
  if (res.name == std::string("employee-statuses") &&
      b.isMember("isDefault") && b["isDefault"].asBool()) {
    const std::string clearSql =
        "UPDATE pay_employee_statuses SET is_default=false WHERE "
        "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false "
        "AND id<>$3";
    const std::vector<std::string> clearParams{who.tenantId, unit, id};
    co_await exec(db, clearSql, clearParams);
  }

  std::string sets;
  std::vector<std::string> params{who.tenantId, unit, id};
  int n = 4;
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
  const std::string updateSql =
      "UPDATE " + std::string(res.table) + " SET " + sets +
      " WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3 AND "
      "is_deleted=false RETURNING *";
  auto updated = co_await exec(db, updateSql, params);
  // Approving a loan (transition into Approved) lays out its schedule. rows[0]
  // is the locked pre-update row, so re-saving an approved loan's terms does
  // not rebuild a schedule that payments may already have started against.
  if (res.name == std::string("employee-loans") &&
      textField(b, "status") == "Approved" &&
      rows[0]["status"].as<std::string>() != "Approved")
    co_await generateRepaymentSchedule(db, who, unit, updated[0]);
  r.result = record(res, updated[0]);
  r.success = true;
  co_return r;
}

// ---------------------------------------------------------------------------
// Employee records (065): joined lists, loan approval schedules, amortization
// ---------------------------------------------------------------------------

bool isPeopleResource(const std::string &name) {
  static const std::set<std::string> names = {
      "employee-salary-info",   "employee-days-worked", "employee-allowances",
      "employee-deductions",    "employee-benefits-in-kind", "employee-ssnit",
      "employee-overtime",      "employee-reliefs",     "employee-loans",
      "employee-salary-advances", "loan-repayment-schedules",
      "loan-amortization-history", "bonus-onetime-allowances",
      "onetime-deductions"};
  return names.count(name) != 0;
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
      size_t end = 0;
      const int value = std::stoi(b[key].asString(), &end);
      if (end == b[key].asString().size())
        return value;
    } catch (...) {
    }
  }
  return fallback;
}

double round2(double value) { return std::round(value * 100.0) / 100.0; }

// Approving a loan lays out its repayment schedule from the loan terms the
// legacy form calculated (monthly deduction, total interest charges). Simple
// interest is spread evenly; compound interest declines with the principal
// balance. Approval re-runs replace any unpaid rows so the schedule always
// matches the current terms.
drogon::Task<void> generateRepaymentSchedule(
    std::shared_ptr<drogon::orm::Transaction> db,
    const utils::AuditIdentity &who, const std::string &unit, const Row &loan) {
  const std::string loanId = loan["id"].as<std::string>();
  const std::string employeeId = loan["employee_id"].as<std::string>();
  const double principal = loan["amount"].as<double>();
  const int duration = loan["duration"].as<int>();
  if (loanId.empty() || employeeId.empty() || duration <= 0)
    co_return;
  double monthlyPayment = loan["monthly_deduction"].as<double>();
  const double interestCharges = loan["interest_charges"].as<double>();
  double totalOwed = loan["current_balance"].as<double>();
  if (totalOwed <= 0)
    totalOwed = principal + interestCharges;
  if (monthlyPayment <= 0)
    monthlyPayment = totalOwed / duration;
  const double interestTotal = std::max(0.0, totalOwed - principal);
  const bool chargeInterest = loan["charge_interest"].as<bool>();
  const std::string interestType = loan["interest_type"].as<std::string>();
  const double monthlyRate =
      chargeInterest ? loan["annual_interest_rate"].as<double>() / 100.0 / 12.0
                     : 0.0;
  const bool compound = chargeInterest &&
                        interestType == "Compound Interest" && monthlyRate > 0;
  const std::string deductionStarts =
      loan["deduction_starts"].as<std::string>();

  const std::vector<std::string> clearParams{who.tenantId, unit, loanId,
                                             who.userId};
  co_await exec(db,
                "UPDATE pay_loan_repayment_schedules SET is_deleted=true,"
                "deleted_at=now(),deleted_by_user_id=$4,last_modified_at=now(),"
                "last_modified_by_user_id=$4,version=version+1 WHERE "
                "tenant_id=$1 AND accounting_unit_id=$2 AND "
                "employee_loan_id=$3 AND is_deleted=false AND is_paid=false",
                clearParams);

  double remainingPrincipal = principal;
  double remainingTotal = totalOwed;
  for (int period = 1; period <= duration; ++period) {
    double interest = 0;
    if (compound)
      interest = remainingPrincipal * monthlyRate;
    else if (period == duration)
      interest = std::max(0.0, remainingTotal - remainingPrincipal);
    else
      interest = interestTotal / duration;
    double principalPart = 0;
    double payment = 0;
    if (period == duration) {
      principalPart = remainingPrincipal;
      payment = principalPart + interest;
    } else {
      payment = monthlyPayment;
      principalPart = payment - interest;
      if (principalPart < 0)
        principalPart = 0;
      if (principalPart > remainingPrincipal)
        principalPart = remainingPrincipal;
      payment = principalPart + interest;
    }
    remainingPrincipal = std::max(0.0, remainingPrincipal - principalPart);
    remainingTotal = std::max(0.0, remainingTotal - payment);
    const std::string scheduleDate = addMonths(deductionStarts, period - 1);
    const std::vector<std::string> params{
        who.tenantId, unit, employeeId, loanId, scheduleDate,
        std::to_string(period), decimalText(round2(payment)),
        decimalText(round2(principalPart)), decimalText(round2(interest)),
        decimalText(round2(remainingPrincipal)),
        decimalText(round2(remainingTotal)), who.userId};
    co_await exec(db,
                  "INSERT INTO pay_loan_repayment_schedules(tenant_id,"
                  "accounting_unit_id,employee_id,employee_loan_id,"
                  "schedule_date,period,monthly_payment,principal_payment,"
                  "interest_payment,principal_balance,"
                  "interest_plus_principal_balance,created_by_user_id) VALUES"
                  "($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12)",
                  params);
  }
}

// Employee-record lists derive employee and setup-type names by join (the
// legacy grids denormalised them onto each row). Supported filters, mirroring
// the legacy screens: employeeId, employeeLoanId, status, month, year.
drogon::Task<dto::BaseApiResponse> runPeopleList(const std::string &resource,
                                                 const Json::Value &b,
                                                 const utils::AuditIdentity &who,
                                                 const std::string &unit,
                                                 const std::string &onlyId) {
  dto::BaseApiResponse r;
  const Resource *res = findResource(resource);
  if (res == nullptr)
    co_return fail("validation_error", "Unknown payroll resource.");

  std::string typeJoin;
  std::string typeNameKey;
  std::string extraSelect;
  auto typeJoinFor = [&](const char *table, const char *column,
                         const char *alias, const char *key) {
    typeJoin = " LEFT JOIN " + std::string(table) + " " + alias +
               " ON " + alias + ".id=r." + column +
               " AND " + alias + ".is_deleted=false";
    extraSelect = ", " + std::string(alias) + ".name AS derived_type_name";
    typeNameKey = key;
  };
  if (resource == "employee-allowances" || resource == "bonus-onetime-allowances")
    typeJoinFor("pay_allowance_types", "allowance_type_id", "t",
                "allowanceTypeName");
  else if (resource == "employee-deductions" || resource == "onetime-deductions")
    typeJoinFor("pay_deduction_types", "deduction_type_id", "t",
                "deductionTypeName");
  else if (resource == "employee-benefits-in-kind")
    typeJoinFor("pay_bik_types", "benefit_in_kind_type_id", "t",
                "benefitInKindTypeName");
  else if (resource == "employee-reliefs")
    typeJoinFor("pay_tax_reliefs", "relief_type_id", "t", "reliefTypeName");
  else if (resource == "employee-overtime")
    typeJoinFor("pay_overtime_types", "overtime_type_id", "t",
                "overtimeTypeName");
  else if (resource == "employee-loans" || resource == "employee-salary-advances" ||
           resource == "loan-amortization-history")
    typeJoinFor("pay_loan_types", "loan_type_id", "t", "loanTypeName");
  else if (resource == "employee-salary-info") {
    typeJoin =
        " LEFT JOIN core_banks bk ON bk.id=r.bank_id AND bk.is_deleted=false"
        " LEFT JOIN core_bank_branches bb ON bb.id=r.bank_branch_id AND "
        "bb.is_deleted=false"
        " LEFT JOIN core_currencies cu ON cu.id=r.currency_id AND "
        "cu.is_deleted=false";
    extraSelect =
        ", bk.name AS bank_name, bb.name AS bank_branch_name, cu.name AS "
        "currency_name, cu.code AS currency_code";
  }

  std::string sql =
      "SELECT r.*, e.employee_identifier AS emp_identifier, e.first_name AS "
      "emp_first_name, e.other_name AS emp_other_name, e.last_name AS "
      "emp_last_name, e.department_name AS employee_department_name, "
      "e.category_name AS employee_category_name, e.salary_grade_name AS "
      "emp_salary_grade_name, e.salary_notch_name AS emp_salary_notch_name" +
      extraSelect + " FROM " + std::string(res->table) +
      " r JOIN hr_employee_biodata e ON e.id=r.employee_id AND "
      "e.tenant_id=r.tenant_id AND e.accounting_unit_id=r.accounting_unit_id "
      "AND e.is_deleted=false" +
      typeJoin +
      " WHERE r.tenant_id=$1 AND r.accounting_unit_id=$2 AND "
      "r.is_deleted=false";
  std::vector<std::string> params{who.tenantId, unit};
  auto addFilter = [&](const char *column, const std::string &value) {
    sql += " AND r." + std::string(column) + "=$" +
           std::to_string(params.size() + 1);
    params.push_back(value);
  };
  if (!onlyId.empty())
    addFilter("id", onlyId);
  const auto employeeId = bodyText(b, "employeeId");
  if (uuid(employeeId))
    addFilter("employee_id", employeeId);
  const auto employeeLoanId = bodyText(b, "employeeLoanId");
  if (uuid(employeeLoanId) &&
      (resource == "loan-repayment-schedules" ||
       resource == "loan-amortization-history"))
    addFilter("employee_loan_id", employeeLoanId);
  const auto status = bodyText(b, "status");
  if (!status.empty() &&
      (resource == "employee-loans" || resource == "employee-salary-advances" ||
       resource == "loan-amortization-history"))
    addFilter("status", status);
  const int month = bodyInt(b, "month", 0);
  if (month >= 1 && month <= 12 &&
      (resource == "employee-days-worked" || resource == "employee-overtime" ||
       resource == "bonus-onetime-allowances" || resource == "onetime-deductions"))
    addFilter("month", std::to_string(month));
  const int year = bodyInt(b, "year", 0);
  if (year >= 1900 && year <= 2999 &&
      (resource == "employee-days-worked" || resource == "employee-overtime" ||
       resource == "bonus-onetime-allowances" || resource == "onetime-deductions"))
    addFilter("year", std::to_string(year));
  sql += std::string(" ORDER BY ") + res->orderBy;

  auto db = drogon::app().getDbClient();
  auto rows = co_await exec(db, sql, params);
  Json::Value list = Json::arrayValue;
  for (const auto &row : rows) {
    Json::Value item = record(*res, row);
    item["employeeIdentifier"] = row["emp_identifier"].as<std::string>();
    std::string name;
    const std::string firstName = row["emp_first_name"].as<std::string>();
    const std::string otherName = row["emp_other_name"].as<std::string>();
    const std::string lastName = row["emp_last_name"].as<std::string>();
    for (const std::string &part : {firstName, otherName, lastName}) {
      if (part.empty())
        continue;
      if (!name.empty())
        name += " ";
      name += part;
    }
    item["employeeName"] = name;
    item["employeeDepartmentName"] =
        row["employee_department_name"].as<std::string>();
    item["employeeCategoryName"] =
        row["employee_category_name"].as<std::string>();
    item["salaryGradeName"] =
        row["emp_salary_grade_name"].as<std::string>();
    item["salaryNotchName"] = row["emp_salary_notch_name"].as<std::string>();
    item["createdAt"] = row["created_at"].as<std::string>();
    if (!typeNameKey.empty())
      item[typeNameKey] = row["derived_type_name"].as<std::string>();
    if (resource == "employee-salary-info") {
      item["bankName"] = row["bank_name"].as<std::string>();
      item["bankBranchName"] = row["bank_branch_name"].as<std::string>();
      item["currencyName"] = row["currency_name"].as<std::string>();
      item["currencyCode"] = row["currency_code"].as<std::string>();
    }
    list.append(item);
  }
  r.result["data"] = list;
  r.result["totalCount"] = Json::UInt64(rows.size());
  r.success = true;
  co_return r;
}

// Atomic amortization: records the payment in the history snapshot, reduces
// the loan balance (completing the loan when it clears) and marks covered
// schedule instalments paid, all in the caller's transaction.
drogon::Task<dto::BaseApiResponse> runAmortize(
    std::shared_ptr<drogon::orm::Transaction> db, const Json::Value &b,
    const utils::AuditIdentity &who, const std::string &unit) {
  dto::BaseApiResponse r;
  const std::string loanId = bodyText(b, "employeeLoanId");
  if (!uuid(loanId))
    co_return fail("validation_error", "Select a loan to amortize.");
  if (!b.isMember("amountPaid") || !b["amountPaid"].isNumeric() ||
      b["amountPaid"].asDouble() <= 0)
    co_return fail("validation_error", "Amount paid must be greater than zero.");
  const double amountPaid = round2(b["amountPaid"].asDouble());
  const std::string bankGlAccountId = bodyText(b, "bankGlAccountId");
  if (!bankGlAccountId.empty()) {
    if (!uuid(bankGlAccountId))
      co_return fail("validation_error", "bankGlAccountId must be a valid reference.");
    const bool found = co_await referenceExists(db, "gl_accounts", who.tenantId,
                                                unit, bankGlAccountId);
    if (!found)
      co_return fail("validation_error",
                     "bankGlAccountId must reference a GL account in the selected business.");
  }

  const std::vector<std::string> lockParams{who.tenantId, unit, loanId};
  auto rows = co_await exec(
      db,
      "SELECT * FROM pay_employee_loans WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND id=$3 AND is_deleted=false FOR UPDATE",
      lockParams);
  if (rows.empty())
    co_return fail("not_found", "Loan not found.");
  const Row loan = rows[0];
  if (loan["status"].as<std::string>() != "Approved")
    co_return fail("validation_error", "Only approved loans can be amortized.");
  const double balance = loan["current_balance"].as<double>();
  if (balance <= 0)
    co_return fail("validation_error",
                   "This loan has no outstanding balance. It cannot be amortized.");
  if (amountPaid > balance + 0.005)
    co_return fail("validation_error",
                   "Amount paid cannot exceed the outstanding balance.");
  const double newBalance = std::max(0.0, round2(balance - amountPaid));
  const std::string newStatus = newBalance <= 0.005 ? "Completed" : "Approved";
  const std::string employeeId = loan["employee_id"].as<std::string>();

  const std::vector<std::string> loanParams{who.tenantId, unit, loanId,
                                            decimalText(newBalance), newStatus,
                                            who.userId};
  co_await exec(db,
                "UPDATE pay_employee_loans SET current_balance=$4,status=$5,"
                "last_modified_at=now(),last_modified_by_user_id=$6,"
                "version=version+1 WHERE tenant_id=$1 AND "
                "accounting_unit_id=$2 AND id=$3 AND is_deleted=false",
                loanParams);

  // Mark fully covered instalments paid, oldest first.
  const std::vector<std::string> scheduleParams{who.tenantId, unit, loanId};
  auto schedules = co_await exec(
      db,
      "SELECT id,monthly_payment FROM pay_loan_repayment_schedules WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND employee_loan_id=$3 AND "
      "is_deleted=false AND is_paid=false ORDER BY period,schedule_date,id",
      scheduleParams);
  double remaining = amountPaid;
  for (const auto &schedule : schedules) {
    const double instalment = schedule["monthly_payment"].as<double>();
    if (instalment <= 0 || remaining + 0.005 < instalment)
      break;
    const std::string scheduleId = schedule["id"].as<std::string>();
    const std::vector<std::string> markParams{who.tenantId, unit, scheduleId,
                                              who.userId};
    co_await exec(db,
                  "UPDATE pay_loan_repayment_schedules SET is_paid=true,"
                  "last_modified_at=now(),last_modified_by_user_id=$4,"
                  "version=version+1 WHERE tenant_id=$1 AND "
                  "accounting_unit_id=$2 AND id=$3 AND is_deleted=false",
                  markParams);
    remaining = round2(remaining - instalment);
  }

  const std::vector<std::string> insertParams{
      who.tenantId, unit, decimalText(amountPaid), loanId,
      bankGlAccountId.empty() ? std::string() : bankGlAccountId, employeeId,
      loan["loan_date"].as<std::string>(),
      loan["deduction_starts"].as<std::string>(),
      loan["loan_type_id"].as<std::string>(),
      decimalText(loan["amount"].as<double>()),
      std::to_string(loan["duration"].as<int>()),
      decimalText(loan["monthly_deduction"].as<double>()),
      loan["charge_interest"].as<bool>() ? "true" : "false",
      decimalText(newBalance),
      decimalText(loan["annual_interest_rate"].as<double>()),
      loan["interest_type"].as<std::string>(),
      decimalText(loan["interest_charges"].as<double>()),
      loan["is_approved"].as<bool>() ? "true" : "false", newStatus,
      who.userId};
  auto inserted = co_await exec(
      db,
      "INSERT INTO pay_loan_amortization_history(tenant_id,accounting_unit_id,"
      "amount_paid,employee_loan_id,bank_gl_account_id,employee_id,loan_date,"
      "deduction_starts,loan_type_id,loan_amount,duration,monthly_deduction,"
      "charge_interest,current_balance,annual_interest_rate,interest_type,"
      "interest_charges,is_approved,status,created_by_user_id) VALUES($1,$2,"
      "$3,$4,NULLIF($5,'')::uuid,$6,$7,$8,$9,$10,$11,$12,$13,$14,$15,$16,$17,"
      "$18,$19,$20) RETURNING *",
      insertParams);
  r.result = record(*findResource("loan-amortization-history"), inserted[0]);
  r.result["loanStatus"] = newStatus;
  r.success = true;
  co_return r;
}

// ---------------------------------------------------------------------------
// Lookup payloads used by the compound legacy grids
// ---------------------------------------------------------------------------

drogon::Task<Json::Value> accountOptions(DbClientPtr db,
                                         const std::string &tenant,
                                         const std::string &unit) {
  const std::vector<std::string> args_811{tenant, unit};
  auto rows = co_await exec(
      db,
      "SELECT id,account_name,account_number FROM gl_accounts WHERE "
      "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false ORDER BY "
      "account_number,id",
      args_811);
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
                                                  const std::string &tenant,
                                                  const std::string &unit) {
  const std::vector<std::string> args_831{tenant, unit};
  auto rows = co_await exec(
      db,
      "SELECT id,name FROM pay_employee_categories WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
      args_831);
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
                                               const std::string &tenant,
                                               const std::string &unit) {
  const std::vector<std::string> args_849{tenant, unit};
  auto rows = co_await exec(
      db,
      "SELECT id,name FROM pay_allowance_types WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
      args_849);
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
                                                  const utils::AuditIdentity &who,
                                                  const std::string &unit) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "allowance-types") {
    const std::vector<std::string> args_907{who.tenantId, unit};
    auto types = co_await exec(
        db,
        "SELECT * FROM pay_allowance_types WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
        args_907);
    const std::vector<std::string> args_912{who.tenantId, unit};
    auto rates = co_await exec(
        db,
        "SELECT r.*, t.name AS allowance_type_name, c.name AS "
        "employee_category_name FROM pay_allowance_rates r JOIN "
        "pay_allowance_types t ON t.id=r.allowance_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.accounting_unit_id=$2 AND r.is_deleted=false",
        args_912);
    Json::Value grouped = Json::arrayValue;
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["allowance_type_id"].as<std::string>();
      if (!byType.count(typeId)) {
        byType[typeId] = Json::arrayValue;
      }
      Json::Value item = rateRecord(row, "allowance_type_name",
                                    "employee_category_name",
                                    "allowance_type_name");
      item["prorate"] = row["prorate"].as<bool>();
      item["applyBackpay"] = row["apply_backpay"].as<bool>();
      byType[typeId].append(item);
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
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId, unit);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId, unit);
  } else if (resource == "deduction-types") {
    const std::vector<std::string> args_948{who.tenantId, unit};
    auto types = co_await exec(
        db,
        "SELECT * FROM pay_deduction_types WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
        args_948);
    const std::vector<std::string> args_953{who.tenantId, unit};
    auto rates = co_await exec(
        db,
        "SELECT r.*, t.name AS deduction_type_name, c.name AS "
        "employee_category_name FROM pay_deduction_rates r JOIN "
        "pay_deduction_types t ON t.id=r.deduction_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.accounting_unit_id=$2 AND r.is_deleted=false",
        args_953);
    std::map<std::string, Json::Value> byType;
    for (const auto &row : rates) {
      const auto typeId = row["deduction_type_id"].as<std::string>();
      if (!byType.count(typeId))
        byType[typeId] = Json::arrayValue;
      Json::Value item = rateRecord(row, "deduction_type_name",
                                    "employee_category_name",
                                    "deduction_type_name");
      item["prorate"] = row["prorate"].as<bool>();
      byType[typeId].append(item);
    }
    Json::Value list = Json::arrayValue;
    for (const auto &row : types) {
      auto item = record(*findResource("deduction-types"), row);
      const auto typeId = row["id"].as<std::string>();
      item["rates"] = byType.count(typeId) ? byType[typeId] : Json::arrayValue;
      list.append(item);
    }
    r.result["deductionTypes"] = list;
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId, unit);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId, unit);
  } else if (resource == "overtime-types") {
    const std::vector<std::string> args_985{who.tenantId, unit};
    auto types = co_await exec(
        db,
        "SELECT * FROM pay_overtime_types WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
        args_985);
    const std::vector<std::string> args_990{who.tenantId, unit};
    auto rates = co_await exec(
        db,
        "SELECT r.*, t.name AS overtime_type_name, c.name AS "
        "employee_category_name FROM pay_overtime_rates r JOIN "
        "pay_overtime_types t ON t.id=r.overtime_type_id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false WHERE "
        "r.tenant_id=$1 AND r.accounting_unit_id=$2 AND r.is_deleted=false",
        args_990);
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
        co_await employeeCategoryOptions(db, who.tenantId, unit);
  } else if (resource == "bik-types") {
    const std::vector<std::string> args_1026{who.tenantId, unit};
    auto types = co_await exec(
        db,
        "SELECT * FROM pay_bik_types WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY lower(name),id",
        args_1026);
    const std::vector<std::string> args_1031{who.tenantId, unit};
    auto rates = co_await exec(
        db,
        "SELECT r.*, t.name AS bik_type_name, c.name AS "
        "employee_category_name, a.name AS allowance_type_name FROM "
        "pay_bik_rates r JOIN pay_bik_types t ON r.bik_type_id=t.id AND "
        "t.is_deleted=false LEFT JOIN pay_employee_categories c ON "
        "c.id=r.employee_category_id AND c.is_deleted=false LEFT JOIN "
        "pay_allowance_types a ON a.id=r.allowance_type_id AND "
        "a.is_deleted=false WHERE r.tenant_id=$1 AND "
        "r.accounting_unit_id=$2 AND r.is_deleted=false",
        args_1031);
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
    r.result["accountDetails"] = co_await accountOptions(db, who.tenantId, unit);
    r.result["employeeCategories"] =
        co_await employeeCategoryOptions(db, who.tenantId, unit);
    r.result["allowanceTypes"] =
        co_await allowanceTypeOptions(db, who.tenantId, unit);
  }
  r.success = true;
  co_return r;
}

drogon::Task<dto::BaseApiResponse> runNestedList(const std::string &resource,
                                                const utils::AuditIdentity &who,
                                                const std::string &unit) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "salary-grades") {
    const std::vector<std::string> args_1081{who.tenantId, unit};
    auto grades = co_await exec(
        db,
        "SELECT * FROM pay_salary_grades WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY "
        "lower(name),id",
        args_1081);
    const std::vector<std::string> args_1087{who.tenantId, unit};
    auto notches = co_await exec(
        db,
        "SELECT s.*, g.name AS salary_grade_name FROM pay_salary_notches s "
        "JOIN pay_salary_grades g ON g.id=s.salary_grade_id AND "
        "g.is_deleted=false WHERE s.tenant_id=$1 AND "
        "s.accounting_unit_id=$2 AND s.is_deleted=false ORDER BY "
        "s.created_at,s.id",
        args_1087);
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
    const std::vector<std::string> args_1119{who.tenantId, unit};
    auto calendars = co_await exec(
        db,
        "SELECT * FROM pay_calendars WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false ORDER BY year,id",
        args_1119);
    const std::vector<std::string> args_1124{who.tenantId, unit};
    auto details = co_await exec(
        db,
        "SELECT d.* FROM pay_calendar_details d JOIN pay_calendars c ON "
        "c.id=d.pay_calendar_id AND c.is_deleted=false WHERE d.tenant_id=$1 "
        "AND d.accounting_unit_id=$2 AND d.is_deleted=false ORDER BY "
        "d.month,d.id",
        args_1124);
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
                                             const utils::AuditIdentity &who,
                                             const std::string &unit) {
  dto::BaseApiResponse r;
  auto db = drogon::app().getDbClient();

  if (resource == "irs-signature") {
    auto tx = co_await db->newTransactionCoro();
    const std::vector<std::string> args_1175{who.tenantId, unit};
    auto rows = co_await exec(
        tx,
        "SELECT * FROM pay_irs_signatures WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND is_deleted=false LIMIT 1 FOR UPDATE",
        args_1175);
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
    std::string name = textField(b, "name");
    std::string title = textField(b, "title");
    if (!validUtf8(name) || !validUtf8(title))
      co_return fail("validation_error",
                     "Name and title must be valid text. Retype them and try again.");
    name = trim(name);
    title = trim(title);
    if (name.size() > 200 || title.size() > 200)
      co_return fail("validation_error", "Name and title must be 200 characters or fewer.");
    if (!rows.empty()) {
      const std::vector<std::string> args_1202{who.tenantId, rows[0]["id"].as<std::string>(),
                                   name, title, who.userId, unit};
      auto updated = co_await exec(
          tx,
          "UPDATE pay_irs_signatures SET name=$3,title=$4,last_modified_at="
          "now(),last_modified_by_user_id=$5,version=version+1 WHERE "
          "tenant_id=$1 AND id=$2 AND accounting_unit_id=$6 RETURNING *",
          args_1202);
      r.result["id"] = updated[0]["id"].as<std::string>();
      r.result["version"] = updated[0]["version"].as<int>();
      r.result["name"] = updated[0]["name"].as<std::string>();
      r.result["title"] = updated[0]["title"].as<std::string>();
    } else {
      const std::vector<std::string> args_1214{who.tenantId, unit, name, title, who.userId};
      auto inserted = co_await exec(
          tx,
          "INSERT INTO pay_irs_signatures(tenant_id,accounting_unit_id,name,"
          "title,created_by_user_id) VALUES($1,$2,$3,$4,$5) RETURNING *",
          args_1214);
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
    const std::vector<std::string> args_1232{who.tenantId, unit};
    auto rows = co_await exec(
        tx,
        "SELECT * FROM pay_months WHERE tenant_id=$1 AND accounting_unit_id=$2 "
        "AND is_deleted=false LIMIT 1 FOR UPDATE",
        args_1232);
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
    const std::vector<std::string> values{
        who.tenantId, unit, std::to_string(b["month"].asInt()),
        std::to_string(b["year"].asInt()), who.userId};
    auto inserted = co_await exec(
        tx,
        rows.empty()
            ? "INSERT INTO pay_months(tenant_id,accounting_unit_id,month,year,"
              "created_by_user_id) VALUES($1,$2,$3,$4,$5) RETURNING *"
            : "UPDATE pay_months SET month=$3,year=$4,last_modified_at=now(),"
              "last_modified_by_user_id=$5,version=version+1 WHERE "
              "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false "
              "RETURNING *",
        values);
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
      const std::vector<std::string> args_1276{who.tenantId, unit};
      auto rows = co_await exec(
          tx,
          "SELECT * FROM pay_tax_table_history WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND is_deleted=false ORDER BY created_at "
          "DESC,id",
          args_1276);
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
      const auto rawTitle = textField(b, "title");
      if (!validUtf8(rawTitle))
        co_return fail("validation_error",
                       "Title must be valid text. Retype it and try again.");
      const auto title = trim(rawTitle);
      if (title.empty())
        co_return fail("validation_error", "Title is required.");
      if (title.size() > 200)
        co_return fail("validation_error", "Title must be 200 characters or fewer.");
      const std::vector<std::string> args_1308{who.tenantId, unit};
      auto current = co_await exec(
          tx,
          "SELECT rate,upper_limit_of_amount FROM pay_tax_tables WHERE "
          "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false ORDER "
          "BY upper_limit_of_amount,id",
          args_1308);
      Json::Value snapshot = Json::arrayValue;
      for (const auto &row : current) {
        Json::Value item;
        item["rate"] = row["rate"].as<double>();
        item["upperLimitOfAmount"] = row["upper_limit_of_amount"].as<double>();
        snapshot.append(item);
      }
      const std::vector<std::string> args_1321{who.tenantId, unit, title, jsonText(snapshot), who.userId};
      auto inserted = co_await exec(
          tx,
          "INSERT INTO pay_tax_table_history(tenant_id,accounting_unit_id,"
          "title,tax_tables,created_by_user_id) VALUES($1,$2,$3,$4::jsonb,$5) "
          "RETURNING *",
          args_1321);
      r.result["id"] = inserted[0]["id"].as<std::string>();
      r.result["title"] = inserted[0]["title"].as<std::string>();
      r.result["taxTableList"] = snapshot;
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to save tax table history.");
      r.success = true;
      co_return r;
    }
    if (action == "restore") {
      const std::vector<std::string> args_1337{who.tenantId, unit, id};
      auto rows = co_await exec(
          tx,
          "SELECT * FROM pay_tax_table_history WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3 AND is_deleted=false FOR UPDATE",
          args_1337);
      if (rows.empty()) {
        tx->rollback();
        co_return fail("not_found", "Tax table history not found.");
      }
      const auto snapshot = parseJson(rows[0]["tax_tables"].as<std::string>());
      const std::vector<std::string> args_1347{who.tenantId, unit};
      co_await exec(
          tx,
          "DELETE FROM pay_tax_tables WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND is_deleted=false",
          args_1347);
      for (const auto &item : snapshot) {
        const std::vector<std::string> args_1353{
                who.tenantId, unit, decimalText(item["rate"].asDouble()),
                decimalText(item["upperLimitOfAmount"].asDouble()), who.userId};
        co_await exec(
            tx,
            "INSERT INTO pay_tax_tables(tenant_id,accounting_unit_id,rate,"
            "upper_limit_of_amount,created_by_user_id) VALUES($1,$2,$3,$4,$5)",
            args_1353);
      }
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to restore tax table history.");
      r.result["restored"] = true;
      r.success = true;
      co_return r;
    }
    if (action == "delete") {
      const std::vector<std::string> args_1368{who.tenantId, unit, id};
      auto rows = co_await exec(
          tx,
          "SELECT id FROM pay_tax_table_history WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3 AND is_deleted=false FOR UPDATE",
          args_1368);
      if (rows.empty()) {
        tx->rollback();
        co_return fail("not_found", "Tax table history not found.");
      }
      const std::vector<std::string> args_1377{who.tenantId, unit, id, who.userId};
      co_await exec(
          tx,
          "UPDATE pay_tax_table_history SET is_deleted=true,deleted_at=now(),"
          "deleted_by_user_id=$4,version=version+1 WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3",
          args_1377);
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
                        utils::AuditIdentity identity, std::string unitId) {
  if (!uuid(identity.tenantId) || !uuid(identity.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  if (!uuid(unitId))
    co_return fail("validation_error",
                   "Select a business before using payroll setups.");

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
  } else if (!special && resource != "loan-amortization-history") {
    std::string err;
    if (!validate(*res, body, action == "create", err))
      co_return fail("validation_error", err.c_str());
  } else if (resource == "loan-amortization-history" && action == "create") {
    // Amortization validates its small payload explicitly in runAmortize; the
    // history snapshot itself is server-built from the loan row.
    if (!body["amountPaid"].isNumeric())
      co_return fail("validation_error", "Amount paid must be greater than zero.");
  } else if (!special) {
    std::string err;
    if (!validate(*res, body, action == "create", err))
      co_return fail("validation_error", err.c_str());
  }

  try {
    auto db = drogon::app().getDbClient();
    // The business must belong to this tenant, be active and be open to the
    // signed-in user (Phase 4 unit permissions) before any payroll data is read.
    if (!(co_await unit_guard::activeUnitOwned(db, identity.tenantId, unitId,
                                               identity.userId)))
      co_return fail("forbidden", "This business is not available to you.");

    if (action == "list" &&
        (resource == "allowance-types" || resource == "deduction-types" ||
         resource == "overtime-types" || resource == "bik-types"))
      co_return co_await runCompoundList(resource, identity, unitId);
    if (action == "list" &&
        (resource == "salary-grades" || resource == "pay-calendars"))
      co_return co_await runNestedList(resource, identity, unitId);
    if (special)
      co_return co_await runSpecial(resource, action, id, body, identity, unitId);

    // Employee-record reads derive employee/setup names by join; a single
    // record read unwraps the one-row list.
    if (isPeopleResource(resource) && action == "list")
      co_return co_await runPeopleList(resource, body, identity, unitId, "");
    if (isPeopleResource(resource) && action == "get") {
      auto page = co_await runPeopleList(resource, body, identity, unitId, id);
      if (!page.success)
        co_return page;
      if (!page.result["data"].isArray() || page.result["data"].empty())
        co_return fail("not_found", "Payroll record not found.");
      page.result = page.result["data"][0];
      co_return page;
    }

    auto tx = co_await db->newTransactionCoro();
    const std::vector<std::string> args_1468{};
    co_await exec(tx, "SET LOCAL lock_timeout='5s'", args_1468);
    const std::vector<std::string> args_1469{};
    co_await exec(tx, "SET LOCAL statement_timeout='15s'",
                 args_1469);
    dto::BaseApiResponse r;
    if (resource == "loan-amortization-history" && action == "create")
      r = co_await runAmortize(tx, body, identity, unitId);
    else
      r = co_await run(tx, *res, action, id, body, identity, unitId);
    if (!r.success) {
      tx->rollback();
      co_return r;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit payroll setup changes.");
    co_return r;
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict", "A setup with these values already exists.");
  } catch (const std::exception &e) {
    LOG_ERROR << "PayrollService::execute failed for resource=" << resource
              << " action=" << action << " unit=" << unitId << ": " << e.what();
    co_return fail(
        "database_error",
        "Payroll setup service unavailable. Apply migrations 059, 060 and 065 and retry.");
  }
}

} // namespace business_desk::domain_services
