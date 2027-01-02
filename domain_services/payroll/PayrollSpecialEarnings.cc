// Special earnings feature (migration 069), modelled on the legacy
// ProcessPayManager.cs Process13thMonth: a named earning with an Excel-like
// formula is evaluated per employee for a pay period and the resulting values
// are written into pay_bonus_onetime_allowances (the legacy MonthlyBonus rows
// flagged IsSpecialEarning), so the monthly Process Pay run calculates, taxes
// and posts them with the rest of payroll.
//
// Exemptions exclude employees by category, salary grade/notch or manual
// selection; with no exemption rows every eligible employee is included.

#include "PayrollSpecialEarningsInternal.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <iomanip>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace business_desk::domain_services::payroll_special {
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

std::string trim(const std::string &text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  const auto last = text.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? std::string{}
                                    : text.substr(first, last - first + 1);
}

std::string lowerCopy(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text)
    out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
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

std::string textField(const Json::Value &b, const char *key) {
  return b.isMember(key) && b[key].isString() ? trim(b[key].asString())
                                              : std::string();
}

bool bodyFlag(const Json::Value &b, const char *key, bool fallback) {
  return b.isMember(key) && b[key].isBool() ? b[key].asBool() : fallback;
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

std::string money(double value) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(2) << value;
  return out.str();
}

std::string jsonText(const Json::Value &value) {
  Json::StreamWriterBuilder builder;
  builder["indentation"] = "";
  return Json::writeString(builder, value);
}

std::string periodLabel(int month, int year) {
  static const char *names[] = {"January", "February", "March", "April",
                                "May", "June", "July", "August", "September",
                                "October", "November", "December"};
  if (month < 1 || month > 12)
    return std::to_string(month) + "/" + std::to_string(year);
  return std::string(names[month - 1]) + " " + std::to_string(year);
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

// Parameter-pack expansion: drogon's execSqlCoro takes the bind parameters as
// a variadic list, so the vector entries are unpacked by index (same pattern
// as PayrollSalaryIncrements.cc).
template <typename Db, std::size_t... I>
drogon::Task<Result> execPack(Db db, const std::string &sql,
                              const std::vector<std::string> &p,
                              std::index_sequence<I...>) {
  co_return co_await db->execSqlCoro(sql, p[I]...);
}

template <typename Db>
drogon::Task<Result> exec(Db db, const std::string &sql,
                          const std::vector<std::string> &p) {
  switch (p.size()) {
    case 0:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<0>{});
    case 1:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<1>{});
    case 2:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<2>{});
    case 3:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<3>{});
    case 4:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<4>{});
    case 5:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<5>{});
    case 6:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<6>{});
    case 7:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<7>{});
    case 8:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<8>{});
    case 9:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<9>{});
    case 10:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<10>{});
    case 11:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<11>{});
    case 12:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<12>{});
    case 13:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<13>{});
    case 14:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<14>{});
    case 15:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<15>{});
    case 16:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<16>{});
    case 17:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<17>{});
    case 18:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<18>{});
    case 19:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<19>{});
    case 20:
      co_return co_await execPack(db, sql, p, std::make_index_sequence<20>{});
    default:
      throw std::runtime_error("Too many SQL parameters in special earnings query (" +
                               std::to_string(p.size()) + ", supported max 20).");
  }
}

// ---------------------------------------------------------------------------
// Formula language: Excel-like expressions over the searchable token registry.
// ---------------------------------------------------------------------------

struct TokenSpec {
  const char *key;
  const char *label;
  const char *group;
  const char *description;
};

// The single source of truth for the formula variables. The frontend's
// suggestive search renders exactly this registry (served by the list/get
// actions), so the UI can never offer a token the engine would reject.
const TokenSpec kFormulaTokens[] = {
    {"basic salary", "Basic salary", "Salary",
     "The employee's current monthly basic salary."},
    {"previous salary", "Previous salary", "Salary",
     "The basic salary before the last increment."},
    {"basic salary earned", "Basic salary earned", "Salary",
     "Basic salary prorated by the days worked in the period, exactly like a pay run."},
    {"daily rate", "Daily rate", "Salary",
     "Basic salary divided by the days in the month."},
    {"hourly rate", "Hourly rate", "Salary",
     "The employee's current hourly rate."},
    {"days worked", "Days worked", "Time",
     "Effective days worked in the period (days plus converted hours; the full month when no record exists)."},
    {"days in month", "Days in month", "Time",
     "The pay calendar days for the period."},
    {"hours worked", "Hours worked", "Time",
     "Recorded hours for the period (minutes converted to fractions)."},
    {"taxable allowances", "Taxable allowances", "Allowances",
     "Monthly taxable allowances, resolved with the same rate logic as a pay run."},
    {"non taxable allowances", "Non-taxable allowances", "Allowances",
     "Monthly non-taxable allowances."},
    {"total allowances", "Total allowances", "Allowances",
     "Taxable plus non-taxable monthly allowances."},
    {"overtime amount", "Overtime amount", "Allowances",
     "Approved overtime value for the period at the employee's rate factor."},
    {"benefits in kind", "Benefits in kind", "Other",
     "Monthly taxable benefits in kind."},
    {"tax reliefs", "Tax reliefs", "Other",
     "Monthly tax reliefs applied for the employee."},
};

struct FunctionSpec {
  const char *name;
  const char *signature;
  const char *description;
};

const FunctionSpec kFormulaFunctions[] = {
    {"MIN", "MIN(a, b, …)", "Smallest of the arguments."},
    {"MAX", "MAX(a, b, …)", "Largest of the arguments."},
    {"ROUND", "ROUND(x, digits?)", "Round to the given number of digits (default 2)."},
    {"ABS", "ABS(x)", "Absolute value."},
    {"IF", "IF(condition, a, b)", "Returns a when the condition holds, otherwise b."},
};

std::string normalizeKey(const std::string &text) {
  std::string out;
  bool pendingSpace = false;
  for (char c : text) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      pendingSpace = !out.empty();
      continue;
    }
    if (pendingSpace) {
      out += ' ';
      pendingSpace = false;
    }
    out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

const TokenSpec *findTokenSpec(const std::string &key) {
  const auto normalized = normalizeKey(key);
  for (const auto &spec : kFormulaTokens)
    if (normalizeKey(spec.key) == normalized)
      return &spec;
  return nullptr;
}

std::string registryKeyList() {
  std::string out;
  for (const auto &spec : kFormulaTokens) {
    if (!out.empty())
      out += ", ";
    out += spec.key;
  }
  return out;
}

// Parses numbers, identifiers (words that may contain single spaces between
// letters), operators and punctuation. Anything else is a syntax error
// carrying the character position for the UI.
struct FormulaToken {
  enum class Kind { Number, Identifier, Operator, LParen, RParen, Comma };
  Kind kind;
  std::string text;
  double number = 0;
  std::size_t pos = 0;
};

class FormulaSyntaxError : public std::runtime_error {
public:
  FormulaSyntaxError(const std::string &message, std::size_t position)
      : std::runtime_error(message), position(position) {}
  std::size_t position;
};

std::vector<FormulaToken> tokenizeFormula(const std::string &src) {
  std::vector<FormulaToken> tokens;
  std::size_t i = 0;
  auto isIdentChar = [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
  };
  while (i < src.size()) {
    const char c = src[i];
    if (std::isspace(static_cast<unsigned char>(c))) {
      i += 1;
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(c)) ||
        (c == '.' && i + 1 < src.size() &&
         std::isdigit(static_cast<unsigned char>(src[i + 1])))) {
      const std::size_t start = i;
      while (i < src.size() &&
             (std::isdigit(static_cast<unsigned char>(src[i])) || src[i] == '.'))
        i += 1;
      FormulaToken t;
      t.kind = FormulaToken::Kind::Number;
      t.pos = start;
      t.text = src.substr(start, i - start);
      try {
        t.number = std::stod(t.text);
      } catch (...) {
        throw FormulaSyntaxError("Malformed number '" + t.text + "'.", start);
      }
      tokens.push_back(std::move(t));
      continue;
    }
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
      const std::size_t start = i;
      std::string text;
      while (i < src.size()) {
        const char ch = src[i];
        if (isIdentChar(ch)) {
          text += ch;
          i += 1;
          continue;
        }
        if (ch == ' ') {
          // A space belongs to the identifier only when a further identifier
          // character follows ("basic salary*2" vs "basic salary * 2").
          std::size_t peek = i + 1;
          while (peek < src.size() && src[peek] == ' ')
            peek += 1;
          if (peek < src.size() && isIdentChar(src[peek])) {
            text += ' ';
            i += 1;
            continue;
          }
        }
        break;
      }
      FormulaToken t;
      t.kind = FormulaToken::Kind::Identifier;
      t.pos = start;
      t.text = text;
      tokens.push_back(std::move(t));
      continue;
    }
    if (c == '(' || c == ')' || c == ',') {
      FormulaToken t;
      t.kind = c == '('   ? FormulaToken::Kind::LParen
               : c == ')' ? FormulaToken::Kind::RParen
                          : FormulaToken::Kind::Comma;
      t.pos = i;
      t.text = std::string(1, c);
      tokens.push_back(std::move(t));
      i += 1;
      continue;
    }
    static const char *twoCharOps[] = {"<=", ">=", "<>"};
    bool matchedTwo = false;
    for (const char *op : twoCharOps) {
      if (src.compare(i, 2, op) == 0) {
        FormulaToken t;
        t.kind = FormulaToken::Kind::Operator;
        t.pos = i;
        t.text = op;
        tokens.push_back(std::move(t));
        i += 2;
        matchedTwo = true;
        break;
      }
    }
    if (matchedTwo)
      continue;
    if (c == '+' || c == '-' || c == '*' || c == '/' || c == '^' || c == '%' ||
        c == '>' || c == '<' || c == '=') {
      FormulaToken t;
      t.kind = FormulaToken::Kind::Operator;
      t.pos = i;
      t.text = std::string(1, c);
      tokens.push_back(std::move(t));
      i += 1;
      continue;
    }
    throw FormulaSyntaxError(std::string("Unexpected character '") + c +
                                 "' in the formula.",
                             i);
  }
  return tokens;
}

// Recursive-descent parser/evaluator. With `lookup == nullptr` the parse
// validates the expression against the token registry without evaluating; with
// a lookup it evaluates, and IF evaluates only the branch it returns (the
// other branch is still parsed, without value lookups or arithmetic checks).
class FormulaParser {
public:
  FormulaParser(std::vector<FormulaToken> tokens,
                const std::function<double(const std::string &)> *lookup)
      : tokens_(std::move(tokens)), lookup_(lookup) {}

  double parse() {
    if (tokens_.empty())
      throw FormulaSyntaxError("The formula is empty.", 0);
    const double value = parseComparison();
    if (position_ < tokens_.size()) {
      const auto &t = tokens_[position_];
      throw FormulaSyntaxError("Unexpected '" + t.text + "' in the formula.",
                               t.pos);
    }
    return value;
  }

private:
  bool evaluating() const { return lookup_ != nullptr && evaluating_; }

  const FormulaToken &peek() const { return tokens_[position_]; }

  bool acceptOperator(const std::vector<std::string> &ops) {
    if (position_ >= tokens_.size())
      return false;
    const auto &t = peek();
    if (t.kind != FormulaToken::Kind::Operator)
      return false;
    for (const auto &op : ops) {
      if (t.text == op) {
        position_ += 1;
        return true;
      }
    }
    return false;
  }

  double parseComparison() {
    double left = parseAdditive();
    if (acceptOperator({">", "<", ">=", "<=", "=", "<>"})) {
      const auto op = tokens_[position_ - 1].text;
      const double right = parseAdditive();
      const bool result = op == ">"    ? left > right
                          : op == "<"  ? left < right
                          : op == ">=" ? left >= right
                          : op == "<=" ? left <= right
                          : op == "="  ? left == right
                                       : left != right;
      return result ? 1.0 : 0.0;
    }
    return left;
  }

  double parseAdditive() {
    double value = parseTerm();
    for (;;) {
      if (acceptOperator({"+", "-"})) {
        const auto op = tokens_[position_ - 1].text;
        const double rhs = parseTerm();
        value = evaluating() ? (op == "+" ? value + rhs : value - rhs) : 0;
        continue;
      }
      return value;
    }
  }

  double parseTerm() {
    double value = parsePower();
    for (;;) {
      if (acceptOperator({"*", "/"})) {
        const auto op = tokens_[position_ - 1].text;
        const double rhs = parsePower();
        if (evaluating() && op == "/" && rhs == 0)
          throw FormulaSyntaxError("Division by zero in the formula.", 0);
        value = evaluating() ? (op == "*" ? value * rhs : value / rhs) : 0;
        continue;
      }
      return value;
    }
  }

  double parsePower() {
    const double base = parseUnary();
    if (acceptOperator({"^"})) {
      const double exponent = parsePower();
      return evaluating() ? std::pow(base, exponent) : 0;
    }
    return base;
  }

  double parseUnary() {
    if (acceptOperator({"-"}))
      return evaluating() ? -parseUnary() : 0;
    if (acceptOperator({"+"}))
      return parseUnary();
    return parsePostfix();
  }

  double parsePostfix() {
    double value = parsePrimary();
    while (acceptOperator({"%"}))
      value = evaluating() ? value / 100.0 : 0;
    return value;
  }

  double parsePrimary() {
    if (position_ >= tokens_.size())
      throw FormulaSyntaxError("The formula ends unexpectedly.", srcLength());
    const auto &t = peek();
    if (t.kind == FormulaToken::Kind::Number) {
      position_ += 1;
      return t.number;
    }
    if (t.kind == FormulaToken::Kind::LParen) {
      position_ += 1;
      const double value = parseComparison();
      expectRParen();
      return value;
    }
    if (t.kind == FormulaToken::Kind::Identifier) {
      position_ += 1;
      return identifierValue(t);
    }
    throw FormulaSyntaxError("Unexpected '" + t.text + "' in the formula.",
                             t.pos);
  }

  void expectRParen() {
    if (position_ >= tokens_.size() ||
        peek().kind != FormulaToken::Kind::RParen) {
      const std::size_t pos =
          position_ < tokens_.size() ? peek().pos : srcLength();
      throw FormulaSyntaxError("Missing a closing parenthesis.", pos);
    }
    position_ += 1;
  }

  double identifierValue(const FormulaToken &t) {
    // Function call: the identifier is directly followed by '('.
    if (position_ < tokens_.size() &&
        peek().kind == FormulaToken::Kind::LParen)
      return callFunction(t);
    const auto *spec = findTokenSpec(t.text);
    if (spec == nullptr)
      throw FormulaSyntaxError(
          "Unknown variable '" + t.text + "'. Available variables: " +
              registryKeyList() + ".",
          t.pos);
    if (!evaluating())
      return 0;
    const double value = (*lookup_)(normalizeKey(spec->key));
    if (!std::isfinite(value))
      throw FormulaSyntaxError("Variable '" + t.text + "' has no usable value.",
                               t.pos);
    return value;
  }

  double argument() { return parseComparison(); }

  double callFunction(const FormulaToken &nameToken) {
    const std::string name = normalizeKey(nameToken.text);
    const bool isMin = name == "min";
    const bool isMax = name == "max";
    const bool isRound = name == "round";
    const bool isAbs = name == "abs";
    const bool isIf = name == "if";
    if (!isMin && !isMax && !isRound && !isAbs && !isIf)
      throw FormulaSyntaxError(
          "Unknown function '" + nameToken.text +
              "'. Available functions: MIN, MAX, ROUND, ABS, IF.",
          nameToken.pos);
    position_ += 1; // consume '('
    if (isIf) {
      // IF(condition, a, b): evaluate the condition, then only the chosen
      // branch. The rejected branch is still parsed with evaluation off so
      // its syntax and variables are validated too.
      const double condition = argument();
      if (position_ >= tokens_.size() ||
          peek().kind != FormulaToken::Kind::Comma)
        throw FormulaSyntaxError(
            "IF needs a condition and two values: IF(condition, a, b).",
            nameToken.pos);
      position_ += 1;
      const bool wasEvaluating = evaluating_;
      const bool takeFirst = !evaluating_ || condition != 0;
      if (wasEvaluating && !takeFirst)
        evaluating_ = false;
      const double first = argument();
      evaluating_ = wasEvaluating;
      if (position_ >= tokens_.size() ||
          peek().kind != FormulaToken::Kind::Comma)
        throw FormulaSyntaxError(
            "IF needs a condition and two values: IF(condition, a, b).",
            nameToken.pos);
      position_ += 1;
      if (wasEvaluating && takeFirst)
        evaluating_ = false;
      const double second = argument();
      evaluating_ = wasEvaluating;
      expectRParen();
      if (!evaluating())
        return 0;
      return takeFirst ? first : second;
    }
    std::vector<double> args;
    if (position_ < tokens_.size() &&
        peek().kind != FormulaToken::Kind::RParen) {
      args.push_back(argument());
      while (position_ < tokens_.size() &&
             peek().kind == FormulaToken::Kind::Comma) {
        position_ += 1;
        args.push_back(argument());
      }
    }
    expectRParen();
    if (isMin || isMax) {
      if (args.size() < 2)
        throw FormulaSyntaxError(nameToken.text + " needs at least two values.",
                                 nameToken.pos);
      if (!evaluating())
        return 0;
      double best = args[0];
      for (std::size_t i = 1; i < args.size(); ++i)
        best = isMin ? std::min(best, args[i]) : std::max(best, args[i]);
      return best;
    }
    if (isRound) {
      if (args.empty() || args.size() > 2)
        throw FormulaSyntaxError(
            "ROUND needs one value and an optional digit count.",
            nameToken.pos);
      if (!evaluating())
        return 0;
      const int digits =
          args.size() == 2 ? std::max(0, std::min(6, (int)args[1])) : 2;
      const double scale = std::pow(10.0, digits);
      return std::round(args[0] * scale) / scale;
    }
    if (args.size() != 1)
      throw FormulaSyntaxError("ABS needs exactly one value.", nameToken.pos);
    return evaluating() ? std::fabs(args[0]) : 0;
  }

  std::size_t srcLength() const {
    return tokens_.empty() ? 0
                           : tokens_.back().pos + tokens_.back().text.size();
  }

  std::vector<FormulaToken> tokens_;
  const std::function<double(const std::string &)> *lookup_;
  std::size_t position_ = 0;
  bool evaluating_ = true;
};

// Validation-only parse: catches syntax errors and unknown tokens/functions.
void validateFormula(const std::string &formula) {
  auto tokens = tokenizeFormula(formula);
  FormulaParser parser(std::move(tokens), nullptr);
  parser.parse();
}

// Evaluates a saved formula for one employee. The lookup returns the token
// value; division by zero and unknown variables raise for the caller to
// report per employee.
double evaluateFormula(const std::string &formula,
                       const std::map<std::string, double> &values) {
  auto tokens = tokenizeFormula(formula);
  std::function<double(const std::string &)> lookup =
      [&values](const std::string &key) -> double {
    const auto it = values.find(normalizeKey(key));
    if (it == values.end())
      throw FormulaSyntaxError("Unknown variable '" + key + "'.", 0);
    return it->second;
  };
  FormulaParser parser(std::move(tokens), &lookup);
  return parser.parse();
}

Json::Value tokenRecords() {
  Json::Value tokens(Json::arrayValue);
  for (const auto &spec : kFormulaTokens) {
    Json::Value token;
    token["key"] = spec.key;
    token["label"] = spec.label;
    token["group"] = spec.group;
    token["description"] = spec.description;
    token["example"] = std::string(spec.key) + "*2";
    tokens.append(token);
  }
  return tokens;
}

Json::Value functionRecords() {
  Json::Value functions(Json::arrayValue);
  for (const auto &spec : kFormulaFunctions) {
    Json::Value function;
    function["name"] = spec.name;
    function["signature"] = spec.signature;
    function["description"] = spec.description;
    functions.append(function);
  }
  return functions;
}

// ---------------------------------------------------------------------------
// Scenario: employees and the token values for one period.
// ---------------------------------------------------------------------------

struct ScenarioEmployee {
  std::string employeeId;
  std::string identifier;
  std::string name;
  std::string departmentName;
  std::string categoryId;
  std::string categoryName;
  std::string gradeId;
  std::string gradeName;
  std::string notchId;
  std::string notchName;
  double monthlySalary = 0;
  double previousSalary = 0;
  double hourlyRate = 0;
  double dailyHours = 0;
  double workedDays = -1; // -1 when no days-worked row exists
  double workedHours = 0;
  double workedMinutes = 0;
  double taxableAllowances = 0;
  double nonTaxableAllowances = 0;
  double overtime = 0;
  double benefitsInKind = 0;
  double taxReliefs = 0;
};

struct Scenario {
  int daysInPeriod = 0;
  std::vector<ScenarioEmployee> employees;
};

struct AllowanceRate {
  bool fixedAmount = false;
  double amount = 0;
  double percentageBasic = 0;
  double maximumAmount = 0;
  bool prorate = false;
};

// Effective days worked: days plus converted hours when the daily hours are
// known, the calendar days when no record exists (same as the pay run).
double effectiveDays(const ScenarioEmployee &employee, int daysInPeriod) {
  return employee.workedDays >= 0
             ? (employee.dailyHours > 0
                    ? employee.workedDays +
                          employee.workedHours / employee.dailyHours +
                          employee.workedMinutes / (employee.dailyHours * 60.0)
                    : employee.workedDays)
             : static_cast<double>(daysInPeriod);
}

double prorate(double monthlySalary, double daysWorked, int daysInPeriod) {
  if (daysInPeriod <= 0 || daysWorked <= 0)
    return 0;
  if (daysWorked / daysInPeriod > 1)
    return monthlySalary;
  return monthlySalary * daysWorked / daysInPeriod;
}

// Same rate resolution as the pay run (PayrollProcessingService.cc
// allowanceAmount): the type rate overrides the stored amount, percentage
// rates apply to basic, prorate scales by allowance days, maximum caps.
double allowanceValue(double storedAmount, const AllowanceRate &rate,
                      double basic, int daysInPeriod, int allowanceDays) {
  double amount = storedAmount;
  if (rate.fixedAmount && rate.amount > 0)
    amount = rate.amount;
  if (!rate.fixedAmount && rate.percentageBasic > 0)
    amount = basic * rate.percentageBasic / 100.0;
  if (rate.prorate && daysInPeriod > 0)
    amount = amount *
             std::min(1.0, static_cast<double>(allowanceDays) / daysInPeriod);
  if (rate.maximumAmount > 0 && amount > rate.maximumAmount)
    amount = rate.maximumAmount;
  return round2(std::max(0.0, amount));
}

// Same overtime resolution as the pay run (overtimeAmount): hourly rate from
// basic over the period hours, times the rate factor, capped by the maximum.
double overtimeValue(double hours, double minutes, double factor,
                     double maximumAmount, double basic, double dailyHours,
                     int daysInPeriod) {
  const double totalHours = hours + minutes / 60.0;
  if (totalHours <= 0)
    return 0;
  double hourly = 0;
  if (daysInPeriod > 0 && dailyHours > 0)
    hourly = basic / (daysInPeriod * dailyHours);
  else if (daysInPeriod > 0)
    hourly = basic / daysInPeriod / 8.0;
  double amount = hourly * totalHours * (factor > 0 ? factor : 1.0);
  if (maximumAmount > 0 && amount > maximumAmount)
    amount = maximumAmount;
  return round2(std::max(0.0, amount));
}

drogon::Task<Scenario> loadScenario(const DbClientPtr &db,
                                    const std::string &tenant,
                                    const std::string &unit, int month,
                                    int year) {
  Scenario scenario;
  const std::vector<std::string> args_833{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto calendarRows = co_await exec(
      db,
      "SELECT d.days::text AS days FROM pay_calendars p JOIN "
      "pay_calendar_details d ON d.tenant_id=p.tenant_id AND "
      "d.accounting_unit_id=p.accounting_unit_id AND "
      "d.pay_calendar_id=p.id AND d.is_deleted=false AND d.month=$3 "
      "WHERE p.tenant_id=$1 AND p.accounting_unit_id=$2 AND p.year=$4 "
      "AND p.is_deleted=false",
      args_833);
  if (!calendarRows.empty())
    scenario.daysInPeriod = std::stoi(column(calendarRows[0], "days"));

  const std::vector<std::string> args_846{tenant, unit};
  const auto statusRows =
      co_await exec(db,
                    "SELECT id FROM pay_employee_statuses WHERE tenant_id=$1 "
                    "AND accounting_unit_id=$2 AND is_deleted=false AND "
                    "is_default=true LIMIT 1",
                    args_846);
  if (statusRows.empty())
    throw std::runtime_error("Set a default employee status first.");
  const std::string statusId = column(statusRows[0], "id");

  // Eligibility mirrors Process Pay: the business's default status plus a
  // salary record with a positive monthly salary. Category/grade/notch come
  // from the salary info with the biodata name columns as the pre-063
  // fallback (matching the salary increments scope handling).
  const std::vector<std::string> args_859{tenant, unit, std::to_string(month), std::to_string(year), statusId};
  const auto baseRows = co_await exec(
      db,
      "SELECT e.id::text AS employee_id, e.employee_identifier, "
      "e.last_name, e.first_name, COALESCE(e.other_name,'') AS other_name, "
      "COALESCE(e.department_name,'') AS department_name, "
      "COALESCE(e.category_id::text,'') AS biodata_category_id, "
      "COALESCE(e.category_name,'') AS biodata_category_name, "
      "COALESCE(e.salary_grade_id::text,'') AS biodata_grade_id, "
      "COALESCE(e.salary_grade_name,'') AS biodata_grade_name, "
      "COALESCE(e.salary_notch_id::text,'') AS biodata_notch_id, "
      "COALESCE(e.salary_notch_name,'') AS biodata_notch_name, "
      "COALESCE(si.employee_category_id::text,'') AS category_id, "
      "COALESCE(c.name,'') AS category_name, "
      "COALESCE(si.employee_salary_grade_id::text,'') AS grade_id, "
      "COALESCE(g.name,'') AS grade_name, "
      "COALESCE(si.employee_salary_notch_id::text,'') AS notch_id, "
      "COALESCE(n.notch,'') AS notch_name, "
      "si.monthly_salary::text AS monthly_salary, "
      "si.previous_salary::text AS previous_salary, "
      "si.current_hourly_rate::text AS hourly_rate, "
      "si.daily_hours::text AS daily_hours, "
      "COALESCE(dw.days,-1)::text AS worked_days, "
      "COALESCE(dw.hours,0)::text AS worked_hours, "
      "COALESCE(dw.minutes,0)::text AS worked_minutes "
      "FROM hr_employee_biodata e JOIN pay_employee_salary_info si ON "
      "si.tenant_id=e.tenant_id AND "
      "si.accounting_unit_id=e.accounting_unit_id AND si.employee_id=e.id AND "
      "si.is_deleted=false "
      "LEFT JOIN pay_employee_categories c ON c.id=si.employee_category_id "
      "AND c.is_deleted=false "
      "LEFT JOIN pay_salary_grades g ON g.id=si.employee_salary_grade_id AND "
      "g.is_deleted=false "
      "LEFT JOIN pay_salary_notches n ON n.id=si.employee_salary_notch_id AND "
      "n.is_deleted=false "
      "LEFT JOIN pay_employee_days_worked dw ON dw.tenant_id=e.tenant_id AND "
      "dw.accounting_unit_id=e.accounting_unit_id AND dw.employee_id=e.id AND "
      "dw.is_deleted=false AND dw.month=$3 AND dw.year=$4 "
      "WHERE e.tenant_id=$1 AND e.accounting_unit_id=$2 AND e.is_deleted=false "
      "AND e.status=$5::uuid AND si.monthly_salary > 0 "
      "ORDER BY e.last_name, e.first_name, e.id",
      args_859);
  std::map<std::string, std::size_t> index;
  for (const auto &row : baseRows) {
    ScenarioEmployee e;
    e.employeeId = column(row, "employee_id");
    e.identifier = column(row, "employee_identifier");
    e.name = employeeName(row);
    e.departmentName = column(row, "department_name");
    e.categoryId = !column(row, "category_id").empty()
                       ? column(row, "category_id")
                       : column(row, "biodata_category_id");
    e.categoryName = !column(row, "category_name").empty()
                         ? column(row, "category_name")
                         : column(row, "biodata_category_name");
    e.gradeId = !column(row, "grade_id").empty() ? column(row, "grade_id")
                                                : column(row, "biodata_grade_id");
    e.gradeName = !column(row, "grade_name").empty()
                      ? column(row, "grade_name")
                      : column(row, "biodata_grade_name");
    e.notchId = !column(row, "notch_id").empty() ? column(row, "notch_id")
                                                : column(row, "biodata_notch_id");
    e.notchName = !column(row, "notch_name").empty()
                      ? column(row, "notch_name")
                      : column(row, "biodata_notch_name");
    e.monthlySalary = number(row, "monthly_salary");
    e.previousSalary = number(row, "previous_salary");
    e.hourlyRate = number(row, "hourly_rate");
    e.dailyHours = number(row, "daily_hours");
    e.workedDays = number(row, "worked_days");
    e.workedHours = number(row, "worked_hours");
    e.workedMinutes = number(row, "worked_minutes");
    index[e.employeeId] = scenario.employees.size();
    scenario.employees.push_back(std::move(e));
  }

  // Monthly allowances with the category rate row (same lateral join as the
  // pay run).
  const std::vector<std::string> args_936{tenant, unit};
  const auto allowanceRows = co_await exec(
      db,
      "SELECT a.employee_id::text AS employee_id, a.amount::text AS amount, "
      "a.taxable, a.allowance_days, COALESCE(r.fixed_amount,false) AS "
      "fixed_amount, COALESCE(r.amount,0)::text AS rate_amount, "
      "COALESCE(r.percentage_basic,0)::text AS percentage_basic, "
      "COALESCE(r.maximum_amount,0)::text AS maximum_amount, "
      "COALESCE(r.prorate,false) AS prorate "
      "FROM pay_employee_allowances a JOIN hr_employee_biodata e ON "
      "e.id=a.employee_id AND e.tenant_id=a.tenant_id "
      "LEFT JOIN LATERAL (SELECT r.* FROM pay_allowance_rates r WHERE "
      "r.tenant_id=a.tenant_id AND r.accounting_unit_id=a.accounting_unit_id "
      "AND r.allowance_type_id=a.allowance_type_id AND r.is_deleted=false AND "
      "(r.employee_category_id IS NULL OR "
      "r.employee_category_id=e.category_id) "
      "ORDER BY r.employee_category_id NULLS LAST LIMIT 1) r ON true "
      "WHERE a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.is_deleted=false "
      "AND a.is_monthly=true",
      args_936);
  for (const auto &row : allowanceRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &employee = scenario.employees[it->second];
    AllowanceRate rate;
    rate.fixedAmount = row["fixed_amount"].as<bool>();
    rate.amount = number(row, "rate_amount");
    rate.percentageBasic = number(row, "percentage_basic");
    rate.maximumAmount = number(row, "maximum_amount");
    rate.prorate = row["prorate"].as<bool>();
    const double basic =
        prorate(employee.monthlySalary,
                effectiveDays(employee, scenario.daysInPeriod),
                scenario.daysInPeriod);
    const double amount = allowanceValue(
        number(row, "amount"), rate, basic, scenario.daysInPeriod,
        row["allowance_days"].as<int>());
    if (row["taxable"].as<bool>())
      employee.taxableAllowances += amount;
    else
      employee.nonTaxableAllowances += amount;
  }

  // Approved overtime for the period with the category rate factor.
  const std::vector<std::string> args_980{tenant, unit, std::to_string(month), std::to_string(year)};
  const auto overtimeRows = co_await exec(
      db,
      "SELECT t.employee_id::text AS employee_id, "
      "t.overtime_hours::text AS hours, t.overtime_minutes::text AS minutes, "
      "COALESCE(r.is_factor,false) AS is_factor, "
      "COALESCE(r.factor,0)::text AS factor, "
      "COALESCE(r.maximum_amount,0)::text AS maximum_amount, "
      "(r.id IS NOT NULL) AS has_rate "
      "FROM pay_overtime_timesheets t JOIN hr_employee_biodata e ON "
      "e.id=t.employee_id AND e.tenant_id=t.tenant_id "
      "LEFT JOIN LATERAL (SELECT rr.* FROM pay_overtime_rates rr WHERE "
      "rr.tenant_id=t.tenant_id AND "
      "rr.accounting_unit_id=t.accounting_unit_id AND "
      "rr.overtime_type_id=t.overtime_type_id AND rr.is_deleted=false AND "
      "(rr.employee_category_id IS NULL OR "
      "rr.employee_category_id=e.category_id) "
      "ORDER BY rr.employee_category_id NULLS LAST LIMIT 1) r ON true "
      "WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.is_deleted=false "
      "AND t.month=$3 AND t.year=$4",
      args_980);
  for (const auto &row : overtimeRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    auto &employee = scenario.employees[it->second];
    const double basic =
        prorate(employee.monthlySalary,
                effectiveDays(employee, scenario.daysInPeriod),
                scenario.daysInPeriod);
    const double factor = row["is_factor"].as<bool>() &&
                                  number(row, "factor") > 0
                              ? number(row, "factor")
                              : 1.0;
    employee.overtime +=
        overtimeValue(number(row, "hours"), number(row, "minutes"), factor,
                      number(row, "maximum_amount"), basic,
                      employee.dailyHours, scenario.daysInPeriod);
  }

  // Taxable benefits in kind (they enter the tax base only, like the run).
  const std::vector<std::string> args_1020{tenant, unit};
  const auto bikRows = co_await exec(
      db,
      "SELECT k.employee_id::text AS employee_id, k.amount::text AS "
      "amount, t.taxable FROM pay_employee_benefits_in_kind k JOIN "
      "pay_bik_types t ON t.id=k.benefit_in_kind_type_id AND "
      "t.is_deleted=false WHERE k.tenant_id=$1 AND "
      "k.accounting_unit_id=$2 AND k.is_deleted=false",
      args_1020);
  for (const auto &row : bikRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end() || !row["taxable"].as<bool>())
      continue;
    scenario.employees[it->second].benefitsInKind += number(row, "amount");
  }

  // Monthly tax reliefs.
  const std::vector<std::string> args_1036{tenant, unit};
  const auto reliefRows = co_await exec(
      db,
      "SELECT r.employee_id::text AS employee_id, r.amount::text AS "
      "amount FROM pay_employee_reliefs r WHERE r.tenant_id=$1 AND "
      "r.accounting_unit_id=$2 AND r.is_deleted=false",
      args_1036);
  for (const auto &row : reliefRows) {
    const auto it = index.find(column(row, "employee_id"));
    if (it == index.end())
      continue;
    scenario.employees[it->second].taxReliefs += number(row, "amount");
  }

  co_return scenario;
}

std::map<std::string, double> tokenValues(const ScenarioEmployee &employee,
                                          const Scenario &scenario) {
  const double days = effectiveDays(employee, scenario.daysInPeriod);
  const double earned =
      prorate(employee.monthlySalary, days, scenario.daysInPeriod);
  const double taxable = round2(employee.taxableAllowances);
  const double nonTaxable = round2(employee.nonTaxableAllowances);
  return {
      {"basic salary", round2(employee.monthlySalary)},
      {"previous salary", round2(employee.previousSalary)},
      {"basic salary earned", round2(earned)},
      {"daily rate", scenario.daysInPeriod > 0
                         ? round2(employee.monthlySalary / scenario.daysInPeriod)
                         : 0.0},
      {"hourly rate", round2(employee.hourlyRate)},
      {"days worked", round2(days)},
      {"days in month", static_cast<double>(scenario.daysInPeriod)},
      {"hours worked",
       round2(employee.workedHours + employee.workedMinutes / 60.0)},
      {"taxable allowances", taxable},
      {"non taxable allowances", nonTaxable},
      {"total allowances", round2(taxable + nonTaxable)},
      {"overtime amount", round2(employee.overtime)},
      {"benefits in kind", round2(employee.benefitsInKind)},
      {"tax reliefs", round2(employee.taxReliefs)},
  };
}

// ---------------------------------------------------------------------------
// Exemptions: by default every eligible employee is included.
// ---------------------------------------------------------------------------

struct ExemptionRule {
  std::string scope;
  std::string referenceId;
  std::string referenceName;
};

struct ExemptionCheck {
  bool exempted = false;
  std::string reason;
};

ExemptionCheck evaluateExemptions(const ScenarioEmployee &employee,
                                  const std::vector<ExemptionRule> &rules) {
  ExemptionCheck check;
  for (const auto &rule : rules) {
    bool hit = false;
    if (rule.scope == "employee") {
      hit = employee.employeeId == rule.referenceId;
    } else if (rule.scope == "category") {
      hit = (!rule.referenceId.empty() &&
             employee.categoryId == rule.referenceId) ||
            (!rule.referenceName.empty() && !employee.categoryName.empty() &&
             lowerCopy(employee.categoryName) == lowerCopy(rule.referenceName));
    } else if (rule.scope == "grade") {
      hit = (!rule.referenceId.empty() &&
             employee.gradeId == rule.referenceId) ||
            (!rule.referenceName.empty() && !employee.gradeName.empty() &&
             lowerCopy(employee.gradeName) == lowerCopy(rule.referenceName));
    } else if (rule.scope == "notch") {
      hit = (!rule.referenceId.empty() &&
             employee.notchId == rule.referenceId) ||
            (!rule.referenceName.empty() && !employee.notchName.empty() &&
             lowerCopy(employee.notchName) == lowerCopy(rule.referenceName));
    }
    if (hit) {
      check.exempted = true;
      const std::string label =
          rule.referenceName.empty() ? rule.scope : rule.referenceName;
      check.reason = rule.scope == "employee"
                         ? "Manually exempted"
                         : rule.scope == "category"
                               ? "Category '" + label + "' is exempted"
                               : rule.scope == "grade"
                                     ? "Grade '" + label + "' is exempted"
                                     : "Notch '" + label + "' is exempted";
      return check;
    }
  }
  return check;
}

drogon::Task<std::vector<ExemptionRule>> loadExemptions(
    const DbClientPtr &db, const std::string &tenant, const std::string &unit,
    const std::string &earningId) {
  const std::vector<std::string> args_1138{tenant, unit, earningId};
  const auto rows = co_await exec(
      db,
      "SELECT scope, reference_id::text AS reference_id, reference_name "
      "FROM pay_special_earning_exemptions WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND special_earning_id=$3::uuid AND "
      "is_deleted=false ORDER BY created_at",
      args_1138);
  std::vector<ExemptionRule> rules;
  for (const auto &row : rows)
    rules.push_back({column(row, "scope"), column(row, "reference_id"),
                     column(row, "reference_name")});
  co_return rules;
}

struct ExemptionParse {
  std::vector<ExemptionRule> rules;
  std::string error;
};

// Parses the request's exemption array and verifies every reference exists in
// this business, returning rules enriched with the reference display name.
drogon::Task<ExemptionParse> parseExemptions(const DbClientPtr &db,
                                             const std::string &tenant,
                                             const std::string &unit,
                                             const Json::Value &list) {
  ExemptionParse out;
  if (!list.isArray())
    co_return out;
  std::set<std::pair<std::string, std::string>> seen;
  for (const auto &entry : list) {
    if (!entry.isObject()) {
      out.error = "Invalid exemption entry.";
      co_return out;
    }
    const auto scope = textField(entry, "scope");
    const auto referenceId = textField(entry, "referenceId");
    if (scope != "category" && scope != "grade" && scope != "notch" &&
        scope != "employee") {
      out.error =
          "Exemption scope must be category, grade, notch or employee.";
      co_return out;
    }
    if (!uuid(referenceId)) {
      out.error = "Every exemption needs a valid reference.";
      co_return out;
    }
    if (!seen.emplace(scope, referenceId).second)
      continue;
    std::string name;
    if (scope == "category") {
      const std::vector<std::string> args_1188{tenant, unit, referenceId};
      const auto rows = co_await exec(
          db,
          "SELECT name FROM pay_employee_categories WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
          args_1188);
      if (rows.empty()) {
        out.error = "An exemption category is not in this business.";
        co_return out;
      }
      name = column(rows[0], "name");
    } else if (scope == "grade") {
      const std::vector<std::string> args_1199{tenant, unit, referenceId};
      const auto rows = co_await exec(
          db,
          "SELECT name FROM pay_salary_grades WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
          args_1199);
      if (rows.empty()) {
        out.error = "An exemption salary grade is not in this business.";
        co_return out;
      }
      name = column(rows[0], "name");
    } else if (scope == "notch") {
      const std::vector<std::string> args_1210{tenant, unit, referenceId};
      const auto rows = co_await exec(
          db,
          "SELECT notch FROM pay_salary_notches WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
          args_1210);
      if (rows.empty()) {
        out.error = "An exemption salary notch is not in this business.";
        co_return out;
      }
      name = column(rows[0], "notch");
    } else {
      const std::vector<std::string> args_1221{tenant, unit, referenceId};
      const auto rows = co_await exec(
          db,
          "SELECT last_name, first_name, COALESCE(other_name,'') AS "
          "other_name FROM hr_employee_biodata WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
          args_1221);
      if (rows.empty()) {
        out.error = "An exempted employee is not in this business.";
        co_return out;
      }
      name = employeeName(rows[0]);
    }
    out.rules.push_back({scope, referenceId, name});
  }
  co_return out;
}

Json::Value exemptionsJson(const std::vector<ExemptionRule> &rules) {
  Json::Value array(Json::arrayValue);
  for (const auto &rule : rules) {
    Json::Value item;
    item["scope"] = rule.scope;
    item["referenceId"] = rule.referenceId;
    item["referenceName"] = rule.referenceName;
    array.append(item);
  }
  return array;
}

// Replaces the stored exemption rows (soft-delete + re-insert) inside the
// caller's transaction.
drogon::Task<void> storeExemptions(std::shared_ptr<drogon::orm::Transaction> tx,
                               const std::string &tenant,
                               const std::string &unit,
                               const std::string &earningId,
                               const std::vector<ExemptionRule> &rules,
                               const std::string &actorUserId) {
  const std::vector<std::string> args_1258{tenant, unit, earningId, actorUserId};
  co_await exec(
      tx,
      "UPDATE pay_special_earning_exemptions SET is_deleted=true, "
      "deleted_at=now(), deleted_by_user_id=NULLIF($4,'')::uuid, "
      "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "special_earning_id=$3::uuid AND is_deleted=false",
      args_1258);
  for (const auto &rule : rules) {
    const std::vector<std::string> args_1266{tenant, unit, earningId, rule.scope, rule.referenceId,
         rule.referenceName, actorUserId};
    co_await exec(
        tx,
        "INSERT INTO pay_special_earning_exemptions(tenant_id, "
        "accounting_unit_id, special_earning_id, scope, reference_id, "
        "reference_name, created_by_user_id) VALUES($1,$2,$3::uuid,$4,"
        "$5::uuid,$6,NULLIF($7,'')::uuid)",
        args_1266);
  }
  co_return;
}

// ---------------------------------------------------------------------------
// Definition records and CRUD
// ---------------------------------------------------------------------------

struct Definition {
  std::string id;
  std::string name;
  std::string description;
  std::string formula;
  std::string earningTypeId;
  std::string earningTypeName;
  bool taxable = true;
  bool ssf = false;
  bool pf = false;
  bool isActive = true;
  int lastProcessedMonth = 0;
  int lastProcessedYear = 0;
  std::string lastProcessedAt;
  int version = 1;
};

drogon::Task<Definition> loadDefinition(const DbClientPtr &db,
                                        const std::string &tenant,
                                        const std::string &unit,
                                        const std::string &id) {
  const std::vector<std::string> args_1303{tenant, unit, id};
  const auto rows = co_await exec(
      db,
      "SELECT e.id::text AS id, e.name, COALESCE(e.description,'') AS "
      "description, e.formula, e.earning_type_id::text AS earning_type_id, "
      "COALESCE(t.name,'') AS earning_type_name, e.is_taxable, e.is_ssf, "
      "e.is_pf, e.is_active, COALESCE(e.last_processed_month,0) AS "
      "last_processed_month, COALESCE(e.last_processed_year,0) AS "
      "last_processed_year, COALESCE(e.last_processed_at::text,'') AS "
      "last_processed_at, e.version FROM pay_special_earnings e "
      "LEFT JOIN pay_allowance_types t ON t.id=e.earning_type_id AND "
      "t.tenant_id=e.tenant_id AND t.accounting_unit_id=e.accounting_unit_id "
      "AND t.is_deleted=false WHERE e.tenant_id=$1 AND "
      "e.accounting_unit_id=$2 AND e.id=$3::uuid AND e.is_deleted=false",
      args_1303);
  if (rows.empty())
    throw std::runtime_error("Special earning not found.");
  const auto &row = rows[0];
  Definition d;
  d.id = column(row, "id");
  d.name = column(row, "name");
  d.description = column(row, "description");
  d.formula = column(row, "formula");
  d.earningTypeId = column(row, "earning_type_id");
  d.earningTypeName = column(row, "earning_type_name");
  d.taxable = row["is_taxable"].as<bool>();
  d.ssf = row["is_ssf"].as<bool>();
  d.pf = row["is_pf"].as<bool>();
  d.isActive = row["is_active"].as<bool>();
  d.lastProcessedMonth = row["last_processed_month"].as<int>();
  d.lastProcessedYear = row["last_processed_year"].as<int>();
  d.lastProcessedAt = column(row, "last_processed_at");
  d.version = row["version"].as<int>();
  co_return d;
}

Json::Value definitionJson(const Definition &d,
                           const std::vector<ExemptionRule> &exemptions) {
  Json::Value item;
  item["id"] = d.id;
  item["name"] = d.name;
  item["description"] = d.description;
  item["formula"] = d.formula;
  item["earningTypeId"] = d.earningTypeId;
  item["earningTypeName"] = d.earningTypeName;
  item["taxable"] = d.taxable;
  item["ssf"] = d.ssf;
  item["pf"] = d.pf;
  item["isActive"] = d.isActive;
  item["lastProcessed"]["month"] = d.lastProcessedMonth;
  item["lastProcessed"]["year"] = d.lastProcessedYear;
  item["lastProcessed"]["at"] = d.lastProcessedAt;
  item["exemptions"] = exemptionsJson(exemptions);
  item["version"] = d.version;
  return item;
}

drogon::Task<std::string> validEarningType(const DbClientPtr &db,
                                           const std::string &tenant,
                                           const std::string &unit,
                                           const std::string &earningTypeId) {
  const std::vector<std::string> args_1363{tenant, unit, earningTypeId};
  const auto rows = co_await exec(
      db,
      "SELECT name FROM pay_allowance_types WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
      args_1363);
  if (rows.empty())
    co_return std::string();
  co_return column(rows[0], "name");
}

drogon::Task<bool> nameTaken(const DbClientPtr &db, const std::string &tenant,
                             const std::string &unit, const std::string &name,
                             const std::string &excludeId) {
  const std::vector<std::string> args_1376{tenant, unit, name, excludeId.empty() ? "00000000-0000-0000-0000-000000000000"
                                             : excludeId};
  const auto rows = co_await exec(
      db,
      "SELECT 1 FROM pay_special_earnings WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND "
      "lower(btrim(name))=lower($3) AND id<>$4::uuid LIMIT 1",
      args_1376);
  co_return !rows.empty();
}

drogon::Task<dto::BaseApiResponse> createDefinition(const Json::Value &body,
                                                    const utils::AuditIdentity &who,
                                                    const std::string &unit) {
  const auto name = textField(body, "name");
  const auto description = textField(body, "description");
  const auto formula = textField(body, "formula");
  const auto earningTypeId = textField(body, "earningTypeId");
  if (name.empty())
    co_return fail("validation_error", "Give the special earning a name.");
  if (name.size() > 160)
    co_return fail("validation_error", "The name is too long (max 160).");
  if (formula.empty())
    co_return fail("validation_error",
                   "Write the formula for arriving at the final value.");
  if (formula.size() > 2000)
    co_return fail("validation_error",
                   "The formula is too long (max 2000 characters).");
  if (!uuid(earningTypeId))
    co_return fail("validation_error", "Select the earning type for this earning.");
  try {
    validateFormula(formula);
  } catch (const FormulaSyntaxError &e) {
    co_return fail("validation_error", e.what());
  } catch (const std::exception &e) {
    co_return fail("validation_error", e.what());
  }
  auto db = drogon::app().getDbClient();
  const auto earningTypeName = co_await validEarningType(db, who.tenantId, unit, earningTypeId);
  if (earningTypeName.empty())
    co_return fail("validation_error",
                   "The earning type must be a live allowance type in this business.");
  if (co_await nameTaken(db, who.tenantId, unit, name, ""))
    co_return fail("conflict", "A special earning with this name already exists.");
  std::vector<ExemptionRule> exemptions;
  const auto parsed = co_await parseExemptions(db, who.tenantId, unit, body["exemptions"]);
  if (!parsed.error.empty())
    co_return fail("validation_error", parsed.error);
  exemptions = parsed.rules;

  auto tx = co_await db->newTransactionCoro();
  const std::vector<std::string> noParams{};
  co_await exec(tx, "SET LOCAL lock_timeout='5s'", noParams);
  co_await exec(tx, "SET LOCAL statement_timeout='15s'", noParams);
  const std::vector<std::string> args_1429{who.tenantId, unit, name, description, formula, earningTypeId,
       bodyFlag(body, "taxable", true) ? "true" : "false",
       bodyFlag(body, "ssf", false) ? "true" : "false",
       bodyFlag(body, "pf", false) ? "true" : "false",
       bodyFlag(body, "isActive", true) ? "true" : "false", who.userId};
  const auto insert = co_await exec(
      tx,
      "INSERT INTO pay_special_earnings(tenant_id, accounting_unit_id, name, "
      "description, formula, earning_type_id, is_taxable, is_ssf, is_pf, "
      "is_active, created_by_user_id) VALUES($1,$2,$3,$4,$5,$6::uuid,$7::boolean,$8::boolean,"
      "$9::boolean,$10::boolean,NULLIF($11,'')::uuid) RETURNING id::text AS id, version",
      args_1429);
  const std::string id = column(insert[0], "id");
  co_await storeExemptions(tx, who.tenantId, unit, id, exemptions, who.userId);
  if (!(co_await utils::CommitTransaction{std::move(tx)}))
    co_return fail("conflict", "Saving the special earning failed. Retry.");

  dto::BaseApiResponse r;
  r.success = true;
  Definition d;
  d.id = id;
  d.name = name;
  d.description = description;
  d.formula = formula;
  d.earningTypeId = earningTypeId;
  d.earningTypeName = earningTypeName;
  d.taxable = bodyFlag(body, "taxable", true);
  d.ssf = bodyFlag(body, "ssf", false);
  d.pf = bodyFlag(body, "pf", false);
  d.isActive = bodyFlag(body, "isActive", true);
  d.version = insert[0]["version"].as<int>();
  r.result["earning"] = definitionJson(d, exemptions);
  r.result["tokens"] = tokenRecords();
  r.result["functions"] = functionRecords();
  co_return r;
}

drogon::Task<dto::BaseApiResponse> updateDefinition(const std::string &id,
                                                    const Json::Value &body,
                                                    const utils::AuditIdentity &who,
                                                    const std::string &unit) {
  if (!uuid(id))
    co_return fail("validation_error", "Invalid special earning ID.");
  const auto name = textField(body, "name");
  const auto formula = textField(body, "formula");
  const auto earningTypeId = textField(body, "earningTypeId");
  if (name.empty())
    co_return fail("validation_error", "Give the special earning a name.");
  if (name.size() > 160)
    co_return fail("validation_error", "The name is too long (max 160).");
  if (formula.empty())
    co_return fail("validation_error",
                   "Write the formula for arriving at the final value.");
  if (formula.size() > 2000)
    co_return fail("validation_error",
                   "The formula is too long (max 2000 characters).");
  if (!uuid(earningTypeId))
    co_return fail("validation_error", "Select the earning type for this earning.");
  try {
    validateFormula(formula);
  } catch (const FormulaSyntaxError &e) {
    co_return fail("validation_error", e.what());
  } catch (const std::exception &e) {
    co_return fail("validation_error", e.what());
  }
  auto db = drogon::app().getDbClient();
  const auto earningTypeName = co_await validEarningType(db, who.tenantId, unit, earningTypeId);
  if (earningTypeName.empty())
    co_return fail("validation_error",
                   "The earning type must be a live allowance type in this business.");
  if (co_await nameTaken(db, who.tenantId, unit, name, id))
    co_return fail("conflict", "A special earning with this name already exists.");
  std::vector<ExemptionRule> exemptions;
  const auto parsed = co_await parseExemptions(db, who.tenantId, unit, body["exemptions"]);
  if (!parsed.error.empty())
    co_return fail("validation_error", parsed.error);
  exemptions = parsed.rules;

  auto tx = co_await db->newTransactionCoro();
  const std::vector<std::string> noParams{};
  co_await exec(tx, "SET LOCAL lock_timeout='5s'", noParams);
  co_await exec(tx, "SET LOCAL statement_timeout='15s'", noParams);
  const std::vector<std::string> args_1510{who.tenantId, unit, name, textField(body, "description"), formula,
       earningTypeId,
       bodyFlag(body, "taxable", true) ? "true" : "false",
       bodyFlag(body, "ssf", false) ? "true" : "false",
       bodyFlag(body, "pf", false) ? "true" : "false",
       bodyFlag(body, "isActive", true) ? "true" : "false", who.userId, id};
  const auto update = co_await exec(
      tx,
      "UPDATE pay_special_earnings SET name=$3, description=$4, formula=$5, "
      "earning_type_id=$6::uuid, is_taxable=$7::boolean, is_ssf=$8::boolean, "
      "is_pf=$9::boolean, is_active=$10::boolean, last_modified_at=now(), "
      "last_modified_by_user_id=NULLIF($11,'')::uuid, version=version+1 "
      "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$12::uuid AND "
      "is_deleted=false RETURNING version",
      args_1510);
  if (update.empty()) {
    tx->rollback();
    co_return fail("not_found", "Special earning not found.");
  }
  co_await storeExemptions(tx, who.tenantId, unit, id, exemptions, who.userId);
  if (!(co_await utils::CommitTransaction{std::move(tx)}))
    co_return fail("conflict", "Saving the special earning failed. Retry.");

  dto::BaseApiResponse r;
  r.success = true;
  Definition d;
  d.id = id;
  d.name = name;
  d.description = textField(body, "description");
  d.formula = formula;
  d.earningTypeId = earningTypeId;
  d.earningTypeName = earningTypeName;
  d.taxable = bodyFlag(body, "taxable", true);
  d.ssf = bodyFlag(body, "ssf", false);
  d.pf = bodyFlag(body, "pf", false);
  d.isActive = bodyFlag(body, "isActive", true);
  d.version = update[0]["version"].as<int>();
  r.result["earning"] = definitionJson(d, exemptions);
  r.result["tokens"] = tokenRecords();
  r.result["functions"] = functionRecords();
  co_return r;
}

drogon::Task<dto::BaseApiResponse> deleteDefinition(const std::string &id,
                                                    const utils::AuditIdentity &who,
                                                    const std::string &unit) {
  if (!uuid(id))
    co_return fail("validation_error", "Invalid special earning ID.");
  auto db = drogon::app().getDbClient();
  auto tx = co_await db->newTransactionCoro();
  const std::vector<std::string> noParams{};
  co_await exec(tx, "SET LOCAL lock_timeout='5s'", noParams);
  co_await exec(tx, "SET LOCAL statement_timeout='15s'", noParams);
  const std::vector<std::string> args_1562{who.tenantId, unit, id, who.userId};
  const auto update = co_await exec(
      tx,
      "UPDATE pay_special_earnings SET is_deleted=true, deleted_at=now(), "
      "deleted_by_user_id=NULLIF($4,'')::uuid, last_modified_at=now(), "
      "last_modified_by_user_id=NULLIF($4,'')::uuid, version=version+1 "
      "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
      "is_deleted=false",
      args_1562);
  if (update.empty()) {
    tx->rollback();
    co_return fail("not_found", "Special earning not found.");
  }
  const std::vector<std::string> args_1574{who.tenantId, unit, id, who.userId};
  co_await exec(
      tx,
      "UPDATE pay_special_earning_exemptions SET is_deleted=true, "
      "deleted_at=now(), deleted_by_user_id=NULLIF($4,'')::uuid, "
      "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "special_earning_id=$3::uuid AND is_deleted=false",
      args_1574);
  if (!(co_await utils::CommitTransaction{std::move(tx)}))
    co_return fail("conflict", "Deleting the special earning failed. Retry.");
  dto::BaseApiResponse r;
  r.success = true;
  r.result["deleted"] = true;
  co_return r;
}

drogon::Task<dto::BaseApiResponse> listDefinitions(const utils::AuditIdentity &who,
                                                   const std::string &unit,
                                                   const std::string &id) {
  auto db = drogon::app().getDbClient();
  dto::BaseApiResponse r;
  if (!id.empty()) {
    if (!uuid(id))
      co_return fail("validation_error", "Invalid special earning ID.");
    Definition d;
    try {
      d = co_await loadDefinition(db, who.tenantId, unit, id);
    } catch (const std::runtime_error &e) {
      co_return fail("not_found", e.what());
    }
    const auto exemptions = co_await loadExemptions(db, who.tenantId, unit, d.id);
    r.success = true;
    r.result["earning"] = definitionJson(d, exemptions);
    r.result["tokens"] = tokenRecords();
    r.result["functions"] = functionRecords();
    co_return r;
  }
  const std::vector<std::string> args_1610{who.tenantId, unit};
  const auto rows = co_await exec(
      db,
      "SELECT e.id::text AS id, e.name, COALESCE(e.description,'') AS "
      "description, e.formula, e.earning_type_id::text AS earning_type_id, "
      "COALESCE(t.name,'') AS earning_type_name, e.is_taxable, e.is_ssf, "
      "e.is_pf, e.is_active, COALESCE(e.last_processed_month,0) AS "
      "last_processed_month, COALESCE(e.last_processed_year,0) AS "
      "last_processed_year, COALESCE(e.last_processed_at::text,'') AS "
      "last_processed_at, e.version, "
      "(SELECT count(*)::int FROM pay_special_earning_exemptions x WHERE "
      "x.tenant_id=e.tenant_id AND x.accounting_unit_id=e.accounting_unit_id "
      "AND x.special_earning_id=e.id AND x.is_deleted=false) AS exemption_count "
      "FROM pay_special_earnings e LEFT JOIN pay_allowance_types t ON "
      "t.id=e.earning_type_id AND t.tenant_id=e.tenant_id AND "
      "t.accounting_unit_id=e.accounting_unit_id AND t.is_deleted=false "
      "WHERE e.tenant_id=$1 AND e.accounting_unit_id=$2 AND e.is_deleted=false "
      "ORDER BY lower(e.name)",
      args_1610);
  r.success = true;
  r.result["data"] = Json::arrayValue;
  for (const auto &row : rows) {
    Json::Value item;
    item["id"] = column(row, "id");
    item["name"] = column(row, "name");
    item["description"] = column(row, "description");
    item["formula"] = column(row, "formula");
    item["earningTypeId"] = column(row, "earning_type_id");
    item["earningTypeName"] = column(row, "earning_type_name");
    item["taxable"] = row["is_taxable"].as<bool>();
    item["ssf"] = row["is_ssf"].as<bool>();
    item["pf"] = row["is_pf"].as<bool>();
    item["isActive"] = row["is_active"].as<bool>();
    item["lastProcessed"]["month"] = row["last_processed_month"].as<int>();
    item["lastProcessed"]["year"] = row["last_processed_year"].as<int>();
    item["lastProcessed"]["at"] = column(row, "last_processed_at");
    item["exemptionCount"] = row["exemption_count"].as<int>();
    item["version"] = row["version"].as<int>();
    r.result["data"].append(item);
  }
  r.result["totalCount"] = Json::UInt64(rows.size());
  r.result["tokens"] = tokenRecords();
  r.result["functions"] = functionRecords();
  co_return r;
}

// ---------------------------------------------------------------------------
// Preview and process: evaluate the formula per employee for a period.
// ---------------------------------------------------------------------------

struct PeriodOutcome {
  Json::Value employees = Json::arrayValue;
  std::vector<std::pair<std::string, double>> payable; // employeeId + amount
  int included = 0;
  int exempted = 0;
  double total = 0;
  double taxableTotal = 0;
  double nonTaxableTotal = 0;
};

Json::Value employeeOutcomeJson(const ScenarioEmployee &employee,
                                bool included, const std::string &reason,
                                double value, const std::string &error) {
  Json::Value item;
  item["employeeId"] = employee.employeeId;
  item["identifier"] = employee.identifier;
  item["name"] = employee.name;
  item["department"] = employee.departmentName;
  item["category"] = employee.categoryName;
  item["grade"] = employee.gradeName;
  item["notch"] = employee.notchName;
  item["included"] = included;
  item["reason"] = reason;
  item["amount"] = money(value);
  item["error"] = error;
  return item;
}

// Evaluates the formula for every eligible employee and applies the
// exemption rules. Throws std::runtime_error with a user-facing message when
// the period or the formula cannot be evaluated at all.
drogon::Task<PeriodOutcome> computePeriod(const DbClientPtr &db,
                                          const std::string &tenant,
                                          const std::string &unit, int month,
                                          int year, const Definition &d,
                                          const std::vector<ExemptionRule> &rules) {
  try {
    validateFormula(d.formula);
  } catch (const FormulaSyntaxError &e) {
    throw std::runtime_error(e.what());
  }
  PeriodOutcome outcome;
  const Scenario scenario = co_await loadScenario(db, tenant, unit, month, year);
  if (scenario.daysInPeriod <= 0)
    throw std::runtime_error("No pay calendar defines the days in " +
                             periodLabel(month, year) +
                             ". Set the pay calendar before processing.");
  if (scenario.employees.empty())
    throw std::runtime_error("No employees are eligible for payroll in " +
                             periodLabel(month, year) + ".");
  for (const auto &employee : scenario.employees) {
    const auto check = evaluateExemptions(employee, rules);
    if (check.exempted) {
      outcome.exempted += 1;
      outcome.employees.append(
          employeeOutcomeJson(employee, false, check.reason, 0, ""));
      continue;
    }
    double value = 0;
    std::string error;
    try {
      value = round2(evaluateFormula(d.formula, tokenValues(employee, scenario)));
    } catch (const FormulaSyntaxError &e) {
      error = e.what();
    } catch (const std::exception &e) {
      error = e.what();
    }
    if (error.empty()) {
      outcome.included += 1;
      outcome.total += value;
      if (d.taxable)
        outcome.taxableTotal += value;
      else
        outcome.nonTaxableTotal += value;
      if (value > 0)
        outcome.payable.push_back({employee.employeeId, value});
      outcome.employees.append(employeeOutcomeJson(employee, true, "", value, ""));
    } else {
      outcome.employees.append(
          employeeOutcomeJson(employee, true, "", 0, error));
    }
  }
  outcome.total = round2(outcome.total);
  outcome.taxableTotal = round2(outcome.taxableTotal);
  outcome.nonTaxableTotal = round2(outcome.nonTaxableTotal);
  co_return outcome;
}

drogon::Task<dto::BaseApiResponse> runPeriod(const std::string &id,
                                             const Json::Value &body,
                                             const utils::AuditIdentity &who,
                                             const std::string &unit,
                                             bool persist) {
  if (!uuid(id))
    co_return fail("validation_error", "Invalid special earning ID.");
  const int month = bodyInt(body, "month", 0);
  const int year = bodyInt(body, "year", 0);
  if (month < 1 || month > 12 || year < 1900 || year > 2999)
    co_return fail("validation_error", "Select a valid payroll period.");
  auto db = drogon::app().getDbClient();
  Definition d;
  try {
    d = co_await loadDefinition(db, who.tenantId, unit, id);
  } catch (const std::runtime_error &) {
    co_return fail("not_found", "Special earning not found.");
  }
  if (persist && !d.isActive)
    co_return fail("validation_error",
                   "Enable " + d.name + " before processing it.");
  // The wizard edits a draft exemption set; absent body exemptions mean the
  // stored ones apply.
  std::vector<ExemptionRule> rules;
  if (body.isMember("exemptions")) {
    const auto parsed = co_await parseExemptions(db, who.tenantId, unit, body["exemptions"]);
    if (!parsed.error.empty())
      co_return fail("validation_error", parsed.error);
    rules = parsed.rules;
  } else {
    rules = co_await loadExemptions(db, who.tenantId, unit, d.id);
  }

  PeriodOutcome outcome;
  try {
    outcome = co_await computePeriod(db, who.tenantId, unit, month, year, d, rules);
  } catch (const std::runtime_error &e) {
    co_return fail("validation_error", e.what());
  }
  if (persist) {
    if (outcome.included <= 0)
      co_return fail("validation_error",
                     "Every employee is exempted from " + d.name + " in " +
                         periodLabel(month, year) + ". Nothing to apply.");
    bool hasErrors = false;
    for (const auto &row : outcome.employees)
      if (row.isMember("error") && row["error"].isString() &&
          !row["error"].asString().empty())
        hasErrors = true;
    if (hasErrors)
      co_return fail(
          "validation_error",
          "The formula could not be evaluated for some employees. Review the "
          "preview before applying.");

    auto tx = co_await db->newTransactionCoro();
    const std::vector<std::string> noParams{};
    co_await exec(tx, "SET LOCAL lock_timeout='5s'", noParams);
    co_await exec(tx, "SET LOCAL statement_timeout='15s'", noParams);

    // Re-processing a period replaces the previously generated rows for this
    // earning (the legacy flow had no idempotency and duplicated bonuses).
    const std::vector<std::string> args_1809{who.tenantId, unit, d.id, who.userId, std::to_string(month),
         std::to_string(year)};
    const auto replaced = co_await exec(
        tx,
        "UPDATE pay_bonus_onetime_allowances SET is_deleted=true, "
        "deleted_at=now(), deleted_by_user_id=NULLIF($4,'')::uuid, "
        "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
        "special_earning_id=$3::uuid AND month=$5 AND year=$6 AND "
        "is_deleted=false",
        args_1809);

    if (!outcome.payable.empty()) {
      Json::Value rows(Json::arrayValue);
      for (const auto &[employeeId, amount] : outcome.payable) {
        Json::Value entry;
        entry["employeeId"] = employeeId;
        entry["amount"] = money(amount);
        rows.append(entry);
      }
      const std::vector<std::string> rowsArgs{
          jsonText(rows),       who.tenantId, unit, d.id,
          d.taxable ? "true" : "false", d.ssf ? "true" : "false",
          d.pf ? "true" : "false",      std::to_string(month),
          std::to_string(year), who.userId};
      co_await exec(
          tx,
          "INSERT INTO pay_bonus_onetime_allowances(tenant_id, "
          "accounting_unit_id, employee_id, allowance_type_id, "
          "is_fixed_amount, amount, is_taxable, is_ssf, is_pf, "
          "allowance_days, month, year, is_special_earning, "
          "special_earning_id, created_by_user_id) SELECT $2::uuid,$3::uuid,"
          "(v.\"employeeId\")::uuid,$4::uuid,true,v.\"amount\",$5::boolean,"
          "$6::boolean,$7::boolean,0,$8::int,$9::int,true,$4::uuid,"
          "NULLIF($10,'')::uuid FROM jsonb_to_recordset($1::jsonb) AS "
          "v(\"employeeId\" text,\"amount\" numeric)",
          rowsArgs);
    }

    // Persist the wizard's exemption draft so the choices survive to the
    // next run, and stamp the period on the definition.
    co_await storeExemptions(tx, who.tenantId, unit, d.id, rules, who.userId);
    const std::vector<std::string> args_1849{who.tenantId, unit, std::to_string(month), std::to_string(year),
         who.userId, d.id};
    co_await exec(
        tx,
        "UPDATE pay_special_earnings SET last_processed_month=$3, "
        "last_processed_year=$4, last_processed_at=now(), "
        "last_modified_at=now(), last_modified_by_user_id=NULLIF($5,'')::uuid, "
        "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
        "id=$6::uuid AND is_deleted=false",
        args_1849);
    utils::CommitTransaction commit{std::move(tx)};
    co_await commit;
    if (!commit.committed)
      co_return fail("conflict", "Processing the special earning failed. Retry.");

    dto::BaseApiResponse r;
    r.success = true;
    r.result["earningId"] = d.id;
    r.result["earningName"] = d.name;
    r.result["period"] = periodLabel(month, year);
    r.result["month"] = month;
    r.result["year"] = year;
    r.result["applied"] = outcome.included;
    r.result["replaced"] = Json::UInt64(replaced.size());
    r.result["exempted"] = outcome.exempted;
    r.result["totals"]["amount"] = money(outcome.total);
    r.result["totals"]["taxable"] = money(outcome.taxableTotal);
    r.result["totals"]["nonTaxable"] = money(outcome.nonTaxableTotal);
    r.result["employees"] = outcome.employees;
    r.result["nextStep"] =
        "Run Process Pay for " + periodLabel(month, year) +
        " to calculate and post these earnings with the monthly payroll.";
    co_return r;
  }

  dto::BaseApiResponse r;
  r.success = true;
  r.result["earningId"] = d.id;
  r.result["earningName"] = d.name;
  r.result["formula"] = d.formula;
  r.result["period"] = periodLabel(month, year);
  r.result["month"] = month;
  r.result["year"] = year;
  r.result["included"] = outcome.included;
  r.result["exempted"] = outcome.exempted;
  r.result["totals"]["amount"] = money(outcome.total);
  r.result["totals"]["taxable"] = money(outcome.taxableTotal);
  r.result["totals"]["nonTaxable"] = money(outcome.nonTaxableTotal);
  r.result["employees"] = outcome.employees;
  co_return r;
}

} // namespace

bool isSpecialEarningsResource(const std::string &resource) {
  return resource == "special-earnings";
}

drogon::Task<dto::BaseApiResponse> execute(const std::string &resource,
                                           const std::string &action,
                                           const std::string &id,
                                           const Json::Value &body,
                                           const utils::AuditIdentity &who,
                                           const std::string &unit) {
  if (resource != "special-earnings")
    co_return fail("validation_error", "Unknown payroll processing resource.");
  if (action == "list")
    co_return co_await listDefinitions(who, unit, "");
  if (action == "get")
    co_return co_await listDefinitions(who, unit, id);
  if (action == "create")
    co_return co_await createDefinition(body, who, unit);
  if (action == "update")
    co_return co_await updateDefinition(id, body, who, unit);
  if (action == "delete")
    co_return co_await deleteDefinition(id, who, unit);
  if (action == "preview")
    co_return co_await runPeriod(id, body, who, unit, false);
  if (action == "process")
    co_return co_await runPeriod(id, body, who, unit, true);
  co_return fail("validation_error", "Invalid special earnings operation.");
}

} // namespace business_desk::domain_services::payroll_special
