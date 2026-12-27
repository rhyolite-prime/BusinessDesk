#include "PettyCashService.h"

#include "BatchNumberFormat.h"
#include "JournalService.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "domain_services/shared/SystemNumberService.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace business_desk::domain_services {
namespace {

using drogon::orm::DbClientPtr;

constexpr size_t maxExpenseLines = 200;

dto::BaseApiResponse fail(const std::string &code, const std::string &message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}

bool isUuid(const std::string &s) {
  static const std::regex pattern(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, pattern) &&
         s != "00000000-0000-0000-0000-000000000000";
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

std::string upper(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return s;
}

std::string trimmed(const std::string &s) {
  const auto a = s.find_first_not_of(" \t\r\n");
  const auto b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// Shorten to a byte budget without splitting a UTF-8 sequence. Journal columns
// are narrower than the petty cash columns projected into them.
std::string capBytes(const std::string &s, size_t limit) {
  if (s.size() <= limit)
    return s;
  size_t cut = limit;
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80)
    --cut;
  return s.substr(0, cut);
}

bool isDate(const std::string &s) {
  if (!std::regex_match(s, std::regex("^[0-9]{4}-[0-9]{2}-[0-9]{2}$")))
    return false;
  const int y = std::stoi(s.substr(0, 4)), m = std::stoi(s.substr(5, 2)),
            d = std::stoi(s.substr(8, 2));
  return y >= 1900 && y <= 2999 &&
         std::chrono::year_month_day{std::chrono::year{y},
                                     std::chrono::month{unsigned(m)},
                                     std::chrono::day{unsigned(d)}}
             .ok();
}

// Decimal strings only, never JSON numbers: numeric(20,6) amounts and
// numeric(20,10) rates, with no signs or exponent notation.
bool isAmount(const Json::Value &v) {
  static const std::regex money("^(0|[1-9][0-9]{0,13})(\\.[0-9]{1,6})?$");
  return v.isString() && std::regex_match(v.asString(), money);
}

bool isRate(const Json::Value &v) {
  static const std::regex fx("^(0|[1-9][0-9]{0,9})(\\.[0-9]{1,10})?$");
  return v.isString() && std::regex_match(v.asString(), fx);
}

bool isZero(const std::string &s) {
  return s.find_first_not_of("0.") == std::string::npos;
}

bool isOne(const std::string &s) {
  return s == "1" ||
         (s.rfind("1.", 0) == 0 && s.find_first_not_of('0', 2) == std::string::npos);
}

std::string dumpJson(const Json::Value &v) { return Json::FastWriter().write(v); }

Json::Value parseJson(const std::string &s) {
  Json::Value v;
  Json::Reader reader;
  if (!reader.parse(s, v))
    throw std::runtime_error("Invalid petty cash projection");
  return v;
}

// A header plus its expense rows in one round trip, with live account numbers,
// the journal link and the posting audit resolved by the database.
const char *projection() {
  return R"(jsonb_build_object(
'id',t.id,'accountingUnitId',t.accounting_unit_id,'batchNumber',t.batch_number,
'batchDate',t.batch_date::text,'sourceDocumentNumber',COALESCE(t.source_document_number,''),
'pettyCashAccountId',t.petty_cash_account_id,
'pettyCashAccountNumber',COALESCE(pca.account_number,''),
'pettyCashAccountName',COALESCE(t.petty_cash_account_name,''),
'batchOriginator',COALESCE(t.batch_originator,''),
'currencyId',t.currency_id,'currencyCode',COALESCE(t.currency_code,''),
'currencyName',COALESCE(t.currency_name,''),'exchangeRate',t.currency_rate::text,
'journalMode',t.journal_mode,'totalAmount',t.total_amount::text,'status',t.status,
'isPosted',t.is_posted,'version',t.version,'postedAt',COALESCE(t.posted_at::text,''),
'createdAt',t.created_at::text,'journalBatchId',t.journal_batch_id,
'journalBatchNumber',COALESCE(jb.batch_number,''),'journalStatus',COALESCE(jb.status,''),
'lineCount',(SELECT count(*)::int FROM gl_petty_cash_transaction_lines l
  WHERE l.petty_cash_transaction_id = t.id),
'lines',COALESCE((SELECT jsonb_agg(jsonb_build_object(
  'id',l.id,'transactionDate',l.transaction_date::text,
  'referenceNumber',COALESCE(l.reference_number,''),
  'expenseAccountId',l.expense_account_id,
  'expenseAccountNumber',COALESCE(ea.account_number,''),
  'expenseAccountName',COALESCE(l.expense_account_name,''),
  'description',COALESCE(l.description,''),'amount',l.amount::text,
  'organizationUnitId',l.organization_unit_id,
  'organizationUnitName',COALESCE(l.organization_unit_name,''),
  'recipientId',l.recipient_id,'recipientName',COALESCE(l.recipient_name,''))
  ORDER BY l.transaction_date,l.created_at,l.id)
  FROM gl_petty_cash_transaction_lines l
  LEFT JOIN gl_accounts ea ON ea.id = l.expense_account_id
    AND ea.tenant_id = l.tenant_id AND ea.accounting_unit_id = l.accounting_unit_id
  WHERE l.petty_cash_transaction_id = t.id),'[]'::jsonb)))";
}

const char *batchFrom() {
  return " FROM gl_petty_cash_transactions t "
         "LEFT JOIN gl_accounts pca ON pca.id = t.petty_cash_account_id "
         "AND pca.tenant_id = t.tenant_id "
         "AND pca.accounting_unit_id = t.accounting_unit_id "
         "LEFT JOIN gl_journal_batches jb ON jb.id = t.journal_batch_id "
         "AND jb.tenant_id = t.tenant_id "
         "AND jb.accounting_unit_id = t.accounting_unit_id";
}

Json::Value decode(const drogon::orm::Row &row) {
  return parseJson(row["record"].as<std::string>());
}

// ---------------------------------------------------------------------------
// Catalog checks, shared by drafting and posting.
//
// Accounts, cost centers and recipients are re-validated when a batch posts: a
// GL account can be archived after a draft was saved, and a journal must never
// be built on references that have since disappeared.
// ---------------------------------------------------------------------------
struct References {
  std::string error;
  std::map<std::string, std::string> accountNumbers;
  std::map<std::string, std::string> accountNames;
  std::map<std::string, std::string> centerNames;
  std::map<std::string, std::string> recipientNames;
};

drogon::Task<References>
checkReferences(DbClientPtr db, const utils::AuditIdentity &who,
                const std::string &unit, const std::string &cashAccountId,
                const std::vector<Json::Value> &lines,
                const std::string &currencyId, const std::string &baseCurrency,
                bool lock) {
  References refs;
  const std::string tail = lock ? " FOR UPDATE" : "";

  Json::Value accountIds(Json::arrayValue), centerIds(Json::arrayValue),
      recipientIds(Json::arrayValue);
  accountIds.append(cashAccountId);
  for (const auto &l : lines) {
    accountIds.append(l["expenseAccountId"]);
    if (!l["organizationUnitId"].isNull())
      centerIds.append(l["organizationUnitId"]);
    if (!l["recipientId"].isNull())
      recipientIds.append(l["recipientId"]);
  }

  const auto accounts = co_await db->execSqlCoro(
      "SELECT id,account_number,account_name,status,allow_manual_posting,"
      "is_control_account,COALESCE(currency_id,$4::uuid) AS currency_id FROM "
      "gl_accounts WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "is_deleted=false AND id IN "
      "(SELECT jsonb_array_elements_text($3::jsonb)::uuid) ORDER BY id" +
          tail,
      who.tenantId, unit, dumpJson(accountIds), baseCurrency);
  // number, name, status, manual, control, currency
  std::map<std::string, std::vector<std::string>> live;
  for (const auto &row : accounts)
    live[row["id"].as<std::string>()] = {
        row["account_number"].as<std::string>(),
        row["account_name"].as<std::string>(),
        row["status"].as<std::string>(),
        row["allow_manual_posting"].as<bool>() ? "1" : "0",
        row["is_control_account"].as<bool>() ? "1" : "0",
        row["currency_id"].as<std::string>()};

  std::string problem;
  auto usable = [&](const std::string &accountId, const std::string &label) {
    const auto found = live.find(accountId);
    if (found == live.end()) {
      problem = "Select a live " + label + " G/L account in this business.";
      return false;
    }
    const auto &a = found->second;
    if (a[2] != "active") {
      problem = "The " + label + " account " + a[0] + " is inactive.";
      return false;
    }
    if (a[3] != "1" || a[4] == "1") {
      problem =
          "The " + label + " account " + a[0] + " does not accept manual postings.";
      return false;
    }
    if (a[5] != currencyId) {
      problem = "The " + label + " account " + a[0] +
                " is not denominated in the batch currency.";
      return false;
    }
    refs.accountNumbers[accountId] = a[0];
    refs.accountNames[accountId] = a[1];
    return true;
  };

  if (!usable(cashAccountId, "petty cash"))
    co_return refs;

  const auto centers = co_await db->execSqlCoro(
      "SELECT id,name,COALESCE(allowed_user_ids,'[]'::jsonb)::text AS allowed_user_ids "
      "FROM core_cost_centers WHERE tenant_id=$1 "
      "AND is_deleted=false AND id IN "
      "(SELECT jsonb_array_elements_text($2::jsonb)::uuid) ORDER BY id" +
          tail,
      who.tenantId, dumpJson(centerIds));
  std::set<std::string> allowedCenters;
  for (const auto &row : centers) {
    const std::string centerId = row["id"].as<std::string>();
    bool permitted = true;
    const std::string raw = row["allowed_user_ids"].as<std::string>();
    if (!raw.empty()) {
      // An empty allow-list permits all tenant users; a populated allow-list
      // must name this user; malformed data denies.
      Json::Value parsed;
      Json::Reader reader;
      if (!reader.parse(raw, parsed) || !parsed.isArray()) {
        permitted = false;
      } else if (!parsed.empty()) {
        permitted = false;
        for (const auto &u : parsed)
          if (u.isString() && lower(u.asString()) == lower(who.userId))
            permitted = true;
      }
    }
    if (permitted) {
      allowedCenters.insert(centerId);
      refs.centerNames[centerId] = row["name"].as<std::string>();
    }
  }

  const auto recipients = co_await db->execSqlCoro(
      "SELECT id,recipient FROM gl_petty_cash_recipients WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND id IN "
      "(SELECT jsonb_array_elements_text($3::jsonb)::uuid) ORDER BY id" +
          tail,
      who.tenantId, unit, dumpJson(recipientIds));
  std::set<std::string> liveRecipients;
  for (const auto &row : recipients) {
    liveRecipients.insert(row["id"].as<std::string>());
    refs.recipientNames[row["id"].as<std::string>()] =
        row["recipient"].as<std::string>();
  }

  for (size_t index = 0; index < lines.size(); ++index) {
    const std::string rowLabel = "Expense " + std::to_string(index + 1) + ": ";
    const auto &line = lines[index];
    if (!usable(line["expenseAccountId"].asString(), "expense")) {
      refs.error = rowLabel + problem;
      co_return refs;
    }
    if (!line["organizationUnitId"].isNull() &&
        !allowedCenters.count(line["organizationUnitId"].asString())) {
      refs.error = rowLabel +
                   "Choose a live organizational unit you are allowed to post to.";
      co_return refs;
    }
    if (!line["recipientId"].isNull() &&
        !liveRecipients.count(line["recipientId"].asString())) {
      refs.error = rowLabel + "Select a live petty cash recipient.";
      co_return refs;
    }
  }
  co_return refs;
}

// ---------------------------------------------------------------------------
// Batch numbering.
//
// Every petty cash batch draws its number from the 'petty-cash-batch-id'
// system number definition under General Ledger (module_id = 1) using each
// business's counter in core_unit_system_counters. Issued numbers are never
// reused, including archived batches, because the uniqueness rule covers them.
// ---------------------------------------------------------------------------
int64_t previewCounter(const drogon::orm::Row &settings,
                       const std::string &preview) {
  batchFormat(settings, 0);
  const auto pattern = settings["format_pattern"].as<std::string>();
  const auto at = pattern.find("{NO}");
  auto left = pattern.substr(0, at), right = pattern.substr(at + 4);
  auto expand = [&](const std::string &part) {
    std::string out;
    for (size_t i = 0; i < part.size();) {
      if (part.compare(i, 8, "{PREFIX}") == 0) {
        out += settings["prefix"].as<std::string>();
        i += 8;
      } else if (part.compare(i, 8, "{SUFFIX}") == 0) {
        out += settings["suffix"].as<std::string>();
        i += 8;
      } else {
        out += part[i++];
      }
    }
    return out;
  };
  left = expand(left);
  right = expand(right);
  if (!preview.starts_with(left) || !preview.ends_with(right) ||
      preview.size() <= left.size() + right.size())
    return -1;
  const auto digits =
      preview.substr(left.size(), preview.size() - left.size() - right.size());
  if (digits.size() > 18 || digits.find_first_not_of("0123456789") != std::string::npos)
    return -1;
  const auto value = std::stoll(digits);
  return value > 0 && value <= 2147483647 && batchFormat(settings, value) == preview
             ? value
             : -1;
}

drogon::Task<bool> usedNumber(DbClientPtr db, const std::string &tenant,
                              const std::string &unit, const std::string &number,
                              const std::string &exceptId) {
  // Name the sentinel before the query. The inline ternary would yield a
  // const-qualified prvalue (one branch is the const lvalue exceptId), and
  // drogon's SqlBinder routes a const rvalue string into its generic
  // operator<< template, whose body only supports integral types. An lvalue
  // binds the const std::string& overload as intended.
  const std::string excludeId =
      exceptId.empty() ? std::string("00000000-0000-0000-0000-000000000000")
                       : exceptId;
  const auto rows = co_await db->execSqlCoro(
      "SELECT id FROM gl_petty_cash_transactions WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND lower(batch_number)=lower($3) AND "
      "id IS DISTINCT FROM $4::uuid LIMIT 1",
      tenant, unit, number, excludeId);
  co_return !rows.empty();
}

struct Number {
  std::string value;
  std::string code;
  std::string error;
};

drogon::Task<Number> resolveBatchNumber(DbClientPtr db,
                                        const utils::AuditIdentity &who,
                                        const std::string &unit,
                                        const std::string &requested,
                                        const std::string &exceptId) {
  Number out;
  const auto settings = co_await db->execSqlCoro(
      "SELECT * FROM core_system_numbers WHERE tenant_id=$1 AND module_id=1 AND "
      "lower(key)='petty-cash-batch-id' AND is_deleted=false",
      who.tenantId);
  if (settings.empty()) {
    out.code = "validation_error";
    out.error = "Configure the General Ledger system number petty-cash-batch-id "
                "before creating petty cash batches.";
    co_return out;
  }

  const auto &config = settings[0];
  const std::string numberId = config["id"].as<std::string>();
  // Reserve from this business's own counter row (048): seed idempotently,
  // then hold the row lock for the allocation below.
  co_await SystemNumberService::seedUnitCounter(db.get(), who.tenantId, unit,
                                                numberId, who.userId);
  const auto counters = co_await db->execSqlCoro(
      "SELECT last_no FROM core_unit_system_counters WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND system_number_id=$3 FOR UPDATE",
      who.tenantId, unit, numberId);
  if (counters.empty()) {
    out.code = "database_error";
    out.error = "Petty cash numbering is unavailable for this business.";
    co_return out;
  }

  int64_t counter = static_cast<int64_t>(counters[0]["last_no"].as<int>()) + 1;
  if (!requested.empty()) {
    counter = previewCounter(config, requested);
    if (counter < 1) {
      out.code = "validation_error";
      out.error = "Batch preview no longer matches the numbering settings. Reload "
                  "the petty cash form.";
      co_return out;
    }
  }

  // Serialize number generation against other writers without blocking readers.
  co_await db->execSqlCoro(
      "LOCK TABLE gl_petty_cash_transactions IN SHARE ROW EXCLUSIVE MODE");

  while (counter <= 2147483647) {
    const std::string candidate = batchFormat(config, counter);
    if (!co_await usedNumber(db, who.tenantId, unit, candidate, exceptId)) {
      out.value = candidate;
      break;
    }
    ++counter;
  }
  if (out.value.empty()) {
    out.code = "conflict";
    out.error = "The petty cash system number is exhausted.";
    co_return out;
  }
  co_await db->execSqlCoro(
      "UPDATE core_unit_system_counters SET last_no=GREATEST(last_no,$4::int), "
      "updated_at=now(),updated_by=$5::uuid WHERE tenant_id=$1::uuid AND "
      "accounting_unit_id=$2::uuid AND system_number_id=$3::uuid",
      who.tenantId, unit, numberId, static_cast<int>(counter), who.userId);
  co_await db->execSqlCoro(
      "UPDATE core_system_numbers SET "
      "last_no=GREATEST(last_no,$2::bigint)::integer,last_modified_at=now(),"
      "last_modified_by_user_id=$3 WHERE id=$1",
      numberId, counter, who.userId);
  co_return out;
}

// ---------------------------------------------------------------------------
// Journal construction.
//
// The journal mirrors the register's presentation choice: non-consolidated
// keeps one debit per receipt, consolidated collapses each expense account and
// organizational unit pair into one debit. The single credit always equals the
// batch total, so the batch posts as Debit expenses / Credit Petty Cash.
// ---------------------------------------------------------------------------
struct JournalPlan {
  Json::Value lines;  // JournalService payloads: debits first, credit last
  Json::Value stamps; // recipient attribution per resulting journal line
  std::string error;
};

drogon::Task<JournalPlan> buildJournal(DbClientPtr db, const Json::Value &batch,
                                       const std::string &currencyId) {
  JournalPlan plan;
  const std::string rate = batch["exchangeRate"].asString();
  const bool consolidated = batch["journalMode"].asString() == "consolidated";
  const std::string batchNumber = batch["batchNumber"].asString();

  Json::Value drafts(Json::arrayValue);
  Json::ArrayIndex position = 0;
  for (const auto &line : batch["lines"]) {
    Json::Value draft;
    draft["position"] = Json::UInt64(++position);
    draft["transactionDate"] = line["transactionDate"];
    draft["referenceNumber"] = line["referenceNumber"];
    draft["description"] = line["description"];
    draft["amount"] = line["amount"];
    draft["expenseAccountId"] = line["expenseAccountId"];
    draft["organizationUnitId"] = line["organizationUnitId"];
    draft["recipientId"] = line["recipientId"];
    draft["recipientName"] = line["recipientName"];
    drafts.append(draft);
  }
  if (drafts.empty()) {
    plan.error = "Add at least one expense transaction before posting.";
    co_return plan;
  }
  const std::string draftsJson = dumpJson(drafts);

  // Grouping happens in the database so currency amounts are summed as exact
  // numeric, never as binary floating point. `members` records which receipts
  // produced each journal line, for recipient attribution.
  const std::string grouping =
      consolidated
          ? "SELECT min((d->>'position')::int) AS position,"
            "COALESCE(d->>'expenseAccountId','') AS account,"
            "COALESCE(d->>'organizationUnitId','') AS unit,"
            "sum((d->>'amount')::numeric)::text AS amount,count(*)::int AS items,"
            "COALESCE(min(d->>'transactionDate'),'') AS transaction_date,"
            "COALESCE((array_agg(d->>'description' "
            "ORDER BY (d->>'position')::int))[1],'') AS description,"
            "'' AS reference_number,"
            "jsonb_agg((d->>'position')::int ORDER BY (d->>'position')::int)::text AS members "
            "FROM jsonb_array_elements($1::jsonb) d GROUP BY 2,3 ORDER BY 1"
          : "SELECT (d->>'position')::int AS position,"
            "COALESCE(d->>'expenseAccountId','') AS account,"
            "COALESCE(d->>'organizationUnitId','') AS unit,"
            "COALESCE((d->>'amount')::text,'0') AS amount,1 AS items,"
            "COALESCE(d->>'transactionDate','') AS transaction_date,"
            "COALESCE(d->>'description','') AS description,"
            "COALESCE(d->>'referenceNumber','') AS reference_number,"
            "jsonb_agg((d->>'position')::int)::text AS members "
            "FROM jsonb_array_elements($1::jsonb) d GROUP BY 1,2,3,4,5,6,7,8 ORDER BY 1";

  const std::string totals =
      "SELECT COALESCE(sum((d->>'amount')::numeric),0)::text AS txn_total FROM "
      "jsonb_array_elements($1::jsonb) d";

  Json::Value journalLines(Json::arrayValue), stamps(Json::arrayValue);
  const auto grouped = co_await db->execSqlCoro(grouping, draftsJson);
  for (const auto &row : grouped) {
    const std::string amount = row["amount"].as<std::string>();
    if (amount.empty() || isZero(amount)) {
      plan.error = "Every expense amount must be positive before posting.";
      co_return plan;
    }
    Json::Value debit;
    debit["accountId"] = row["account"].as<std::string>();
    debit["currencyId"] = currencyId;
    debit["exchangeRate"] = rate;
    debit["debit"] = amount;
    debit["credit"] = "0";
    debit["transactionDate"] = row["transaction_date"].as<std::string>();
    debit["referenceNumber"] = capBytes(
        consolidated || row["reference_number"].as<std::string>().empty()
            ? batchNumber
            : row["reference_number"].as<std::string>(),
        40);
    const std::string description = row["description"].as<std::string>();
    debit["description"] =
        capBytes(consolidated ? "Consolidated petty cash (" +
                                    std::to_string(row["items"].as<int>()) +
                                    " receipts): " + description
                              : (description.empty() ? "Petty cash expense"
                                                     : description),
                 300);
    const std::string costCenter = row["unit"].as<std::string>();
    if (!costCenter.empty())
      debit["costCenterId"] = costCenter;
    journalLines.append(debit);

    Json::Value members;
    Json::Reader reader;
    if (reader.parse(row["members"].as<std::string>(), members) &&
        members.isArray()) {
      for (const auto &member : members) {
        if (!member.isUInt64() || member.asUInt64() == 0 ||
            member.asUInt64() > drafts.size())
          continue;
        const auto &draft = drafts[Json::ArrayIndex(member.asUInt64() - 1)];
        if (draft["recipientId"].isNull())
          continue;
        Json::Value stamp;
        stamp["lineNumber"] = Json::UInt64(journalLines.size());
        stamp["recipientId"] = draft["recipientId"];
        stamp["recipientName"] = capBytes(draft["recipientName"].asString(), 160);
        stamps.append(stamp);
      }
    }
  }

  const auto sum = co_await db->execSqlCoro(totals, draftsJson);
  const std::string batchTotal = sum[0]["txn_total"].as<std::string>();
  if (batchTotal.empty() || isZero(batchTotal)) {
    plan.error = "A petty cash batch must have a positive total.";
    co_return plan;
  }

  Json::Value credit;
  credit["accountId"] = batch["pettyCashAccountId"].asString();
  credit["currencyId"] = currencyId;
  credit["exchangeRate"] = rate;
  credit["debit"] = "0";
  credit["credit"] = batchTotal;
  credit["transactionDate"] = batch["batchDate"];
  credit["description"] = capBytes("Petty cash batch " + batchNumber, 300);
  credit["referenceNumber"] = capBytes(batchNumber, 40);
  journalLines.append(credit);

  if (journalLines.size() < 2 || journalLines.size() > 500) {
    plan.error = "A petty cash batch journals into 2–500 General Ledger lines.";
    co_return plan;
  }

  // Convert and compare exactly as the journal service will, so a batch either
  // posts balanced or is refused with its arithmetic shown. A multi-currency
  // rounding remnant is reported for review rather than silently plugged.
  const auto math = co_await db->execSqlCoro(
      R"(WITH x AS(SELECT (e->>'debit')::numeric d,(e->>'credit')::numeric c,
      (e->>'exchangeRate')::numeric r FROM jsonb_array_elements($1::jsonb) e)
      SELECT COALESCE(sum(round(d*r,6)),0)::text AS base_debit,
      COALESCE(sum(round(c*r,6)),0)::text AS base_credit,
      coalesce(sum(round(d*r,6))=sum(round(c*r,6)),false) AS balanced,
      coalesce(sum(round(d*r,6)) BETWEEN 0 AND 99999999999999.999999,false) AS fits FROM x)",
      dumpJson(journalLines));
  if (math.empty() || !math[0]["fits"].as<bool>()) {
    plan.error =
        "Converted petty cash totals exceed the ledger precision limit. Reduce an "
        "amount or the exchange rate.";
    co_return plan;
  }
  const std::string baseDebit = math[0]["base_debit"].as<std::string>();
  const std::string baseCredit = math[0]["base_credit"].as<std::string>();
  if (!math[0]["balanced"].as<bool>() || isZero(baseDebit)) {
    plan.error = "Petty cash lines do not balance in the company currency (" +
                 baseDebit + " debit against " + baseCredit +
                 " credit). Review the exchange rate and amounts, or post in the "
                 "company currency.";
    co_return plan;
  }
  plan.lines = journalLines;
  plan.stamps = stamps;
  co_return plan;
}

// ---------------------------------------------------------------------------
// Draft assembly: request fields plus everything the server owns.
// ---------------------------------------------------------------------------
struct Draft {
  Json::Value header;
  Json::Value lines;
  std::string currencyId;
  std::string total;
  std::string error;
};

drogon::Task<Draft> assembleDraft(DbClientPtr db, const Json::Value &body,
                                  const std::string &unit,
                                  const std::string &baseCurrency,
                                  const std::string &companyCurrency,
                                  const utils::AuditIdentity &who) {
  Draft draft;
  const auto bad = [&](const std::string &message) {
    draft.error = message;
    return draft;
  };

  const std::string batchDate = trimmed(body["batchDate"].asString());
  if (!isDate(batchDate))
    co_return bad("Enter a real batch date between 1900 and 2999.");
  const std::string source = trimmed(body["sourceDocumentNumber"].asString());
  const std::string originator = trimmed(body["batchOriginator"].asString());
  if (source.size() > 80)
    co_return bad("Source document number must be 80 characters or fewer.");
  if (originator.size() > 160)
    co_return bad("Batch originator must be 160 characters or fewer.");
  const std::string journalMode =
      body["journalMode"].isString() && !trimmed(body["journalMode"].asString()).empty()
          ? lower(trimmed(body["journalMode"].asString()))
          : "non-consolidated";
  if (journalMode != "consolidated" && journalMode != "non-consolidated")
    co_return bad("Choose a journal presentation mode.");

  const std::string cashAccountId = lower(body["pettyCashAccountId"].asString());
  if (!isUuid(cashAccountId))
    co_return bad("Select a Petty Cash G/L account.");

  // Currency: resolve from the ISO code, the catalog id, or both agreeing.
  const std::string code =
      body["currencyCode"].isString() ? upper(trimmed(body["currencyCode"].asString())) : "";
  const std::string wantedId =
      body["currencyId"].isString() ? lower(trimmed(body["currencyId"].asString())) : "";
  if (code.size() > 3 || (!code.empty() && !std::regex_match(code, std::regex("^[A-Z]{3}$"))))
    co_return bad("Select a supported transaction currency.");
  if (!wantedId.empty() && !isUuid(wantedId))
    co_return bad("Select a supported transaction currency.");
  if (code.empty() && wantedId.empty())
    co_return bad("Select a transaction currency.");
  const auto currencies = co_await db->execSqlCoro(
      "SELECT id,code,name FROM core_currencies WHERE is_deleted=false AND "
      "is_active=true AND ($1='' OR upper(code)=$1) AND ($2='' OR id::text=$2)",
      code, wantedId);
  if (currencies.size() != 1)
    co_return bad("Select a supported transaction currency.");
  const std::string currencyId = currencies[0]["id"].as<std::string>();
  const std::string currencyCode = currencies[0]["code"].as<std::string>();
  const std::string currencyName = currencies[0]["name"].as<std::string>();

  std::string rate = trimmed(body["exchangeRate"].asString());
  if (rate.empty())
    rate = "1";
  if (!isRate(Json::Value(rate)) || isZero(rate))
    co_return bad("Enter a positive exchange rate with up to 10 decimal places.");
  // One unit of the transaction currency converts to `rate` units of the company
  // currency. The company currency itself is always rate 1, as journals require.
  if (currencyId == baseCurrency || currencyId == companyCurrency) {
    if (!isOne(rate))
      co_return bad("The company currency always uses exchange rate 1.");
  }

  if (!body["lines"].isArray() || body["lines"].empty() ||
      body["lines"].size() > maxExpenseLines)
    co_return bad("Add between 1 and 200 petty cash expense transactions.");

  Json::Value lines(Json::arrayValue);
  std::vector<Json::Value> checks;
  for (Json::ArrayIndex index = 0; index < body["lines"].size(); ++index) {
    const auto &input = body["lines"][index];
    const std::string rowLabel = "Expense " + std::to_string(index + 1) + ": ";
    if (!input.isObject())
      co_return bad(rowLabel + "Each expense must be an object.");
    for (const auto &key : input.getMemberNames()) {
      static const std::set<std::string> allowed{
          "position",           "transactionDate",  "referenceNumber",
          "expenseAccountId",   "description",      "amount",
          "organizationUnitId", "recipientId",      "recipientName"};
      if (!allowed.count(key))
        co_return bad(rowLabel + "Unknown or server-owned expense field: " + key);
    }
    Json::Value out;
    std::string date = input["transactionDate"].isString()
                           ? trimmed(input["transactionDate"].asString())
                           : batchDate;
    if (date.empty())
      date = batchDate;
    if (!isDate(date))
      co_return bad(rowLabel + "Enter a valid transaction date.");
    out["transactionDate"] = date;

    const std::string reference = trimmed(input["referenceNumber"].asString());
    if (reference.size() > 80)
      co_return bad(rowLabel + "Reference number must be 80 characters or fewer.");
    out["referenceNumber"] = reference;

    const std::string expenseId = lower(trimmed(input["expenseAccountId"].asString()));
    if (!isUuid(expenseId))
      co_return bad(rowLabel + "Select an expense G/L account.");
    out["expenseAccountId"] = expenseId;

    const std::string description = trimmed(input["description"].asString());
    if (description.empty() || description.size() > 300)
      co_return bad(rowLabel + "Enter a description of 1–300 characters.");
    out["description"] = description;

    if (!isAmount(input["amount"]) || isZero(input["amount"].asString()))
      co_return bad(rowLabel + "Enter a positive amount with up to 6 decimal places.");
    out["amount"] = trimmed(input["amount"].asString());

    for (const auto &key : {"organizationUnitId", "recipientId"}) {
      if (input[key].isNull() || (input[key].isString() && trimmed(input[key].asString()).empty())) {
        out[key] = Json::nullValue;
        continue;
      }
      if (!input[key].isString() || !isUuid(input[key].asString()))
        co_return bad(rowLabel + "Select a valid organizational unit and recipient.");
      out[key] = lower(trimmed(input[key].asString()));
    }

    // The entry form lets the accountant type the recipient name. A name that
    // matches a live directory entry is linked by id (so the journal line keeps
    // the party); anything else is stored as entered.
    std::string recipientName = trimmed(input["recipientName"].asString());
    if (recipientName.size() > 200)
      co_return bad(rowLabel + "Keep the recipient name under 200 characters.");
    if (input["recipientId"].isNull())
      out["recipientName"] = recipientName;
    lines.append(out);
    checks.push_back(out);
  }

  // Not const: the resolved account/center name lookups below use
  // std::map::operator[], which is non-const and so cannot be called on a
  // const map (it may insert a default value for a missing key).
  auto refs = co_await checkReferences(db, who, unit, cashAccountId, checks,
                                       currencyId, baseCurrency, true);
  if (!refs.error.empty())
    co_return bad(refs.error);

  // Exact batch total from the persisted decimal strings.
  const auto sum = co_await db->execSqlCoro(
      "SELECT COALESCE(sum((d->>'amount')::numeric),0)::text AS total,"
      "coalesce(sum((d->>'amount')::numeric) BETWEEN 0 AND "
      "99999999999999.999999,false) AS fits FROM "
      "jsonb_array_elements($1::jsonb) d",
      dumpJson(lines));
  const std::string total = sum.empty() ? "" : sum[0]["total"].as<std::string>();
  if (total.empty() || sum.empty() || !sum[0]["fits"].as<bool>())
    co_return bad("The batch total exceeds the ledger precision limit.");

  // Resolve typed recipient names against the unit's live directory.
  std::map<std::string, std::pair<std::string, std::string>> directory;
  {
    Json::Value wanted(Json::arrayValue);
    for (const auto &line : lines) {
      const std::string name = lower(trimmed(line["recipientName"].asString()));
      if (!name.empty() && line["recipientId"].isNull())
        wanted.append(name);
    }
    if (!wanted.empty()) {
      // Passed as jsonb, like every other id list in this service.
      const auto rows = co_await db->execSqlCoro(
          "SELECT lower(btrim(recipient)) AS name, id::text AS id, recipient FROM "
          "gl_petty_cash_recipients WHERE tenant_id=$1 AND accounting_unit_id=$2 "
          "AND is_deleted=false AND lower(btrim(recipient)) IN "
          "(SELECT jsonb_array_elements_text($3::jsonb))",
          who.tenantId, unit, dumpJson(wanted));
      for (const auto &row : rows)
        directory[row["name"].as<std::string>()] = {row["id"].as<std::string>(),
                                                   row["recipient"].as<std::string>()};
    }
  }

  // Names and organizational labels are always the live catalog's own values.
  for (Json::ArrayIndex index = 0; index < lines.size(); ++index) {
    const auto &expenseId = lines[index]["expenseAccountId"].asString();
    lines[index]["expenseAccountName"] = refs.accountNames[expenseId];
    const auto &unitId = lines[index]["organizationUnitId"];
    if (!unitId.isNull())
      lines[index]["organizationUnitName"] = refs.centerNames[unitId.asString()];
    auto &recipientId = lines[index]["recipientId"];
    if (recipientId.isNull()) {
      const auto match =
          directory.find(lower(trimmed(lines[index]["recipientName"].asString())));
      if (match != directory.end()) {
        recipientId = Json::Value(match->second.first);
        lines[index]["recipientName"] = match->second.second;
      }
    }
    if (!recipientId.isNull()) {
      const auto live = refs.recipientNames.find(recipientId.asString());
      if (live != refs.recipientNames.end())
        lines[index]["recipientName"] = live->second;
    }
  }

  Json::Value header;
  header["batchDate"] = batchDate;
  header["sourceDocumentNumber"] = source;
  header["pettyCashAccountId"] = cashAccountId;
  header["pettyCashAccountName"] = refs.accountNames[cashAccountId];
  header["batchOriginator"] = originator;
  header["currencyId"] = currencyId;
  header["currencyCode"] = currencyCode;
  header["currencyName"] = currencyName;
  header["exchangeRate"] = rate;
  header["journalMode"] = journalMode;
  header["totalAmount"] = total;
  draft.header = header;
  draft.lines = lines;
  draft.currencyId = currencyId;
  draft.total = total;
  co_return draft;
}

// ---------------------------------------------------------------------------
// Request handling. The caller owns commit/rollback.
// ---------------------------------------------------------------------------
drogon::Task<dto::BaseApiResponse> run(DbClientPtr db, const std::string &op,
                                       const std::string &id,
                                       const std::string &unit,
                                       const Json::Value &body,
                                       const utils::AuditIdentity &who) {
  const bool write =
      op == "create" || op == "update" || op == "delete" || op == "post";
  dto::BaseApiResponse r;

  // The JWT filter authenticates; this authorises live tenant membership and
  // rejects host administrators, who never post in tenant books.
  const auto actor = co_await db->execSqlCoro(
      "SELECT u.id FROM users u JOIN tenants t ON t.id = u.tenant_id "
      "AND t.is_deleted = false AND t.is_active = true "
      "WHERE u.id = $1 AND u.tenant_id = $2 AND u.is_deleted = false "
      "AND u.is_active = true AND u.is_locked_out = false "
      "AND u.is_host_admin_user = false",
      who.userId, who.tenantId);
  if (actor.empty())
    co_return fail("forbidden", "A live tenant user is required.");

  if (write) {
    co_await db->execSqlCoro("SET LOCAL lock_timeout='5s'");
    co_await db->execSqlCoro("SET LOCAL statement_timeout='15s'");
  }

  const auto units = co_await db->execSqlCoro(
      "SELECT base_currency_id FROM core_accounting_units WHERE id=$1 AND "
      "tenant_id=$2 AND is_deleted=false AND is_active=true",
      unit, who.tenantId);
  if (units.empty())
    co_return fail("not_found", "Active business (accounting unit) not found.");
  const std::string baseCurrency = units[0]["base_currency_id"].as<std::string>();
  if (!isUuid(baseCurrency))
    co_return fail("validation_error",
                   "Set a base currency on this business before petty cash posting.");
  if (!co_await unit_guard::unitPermittedFor(db, who.tenantId, unit, who.userId))
    co_return fail("forbidden", "You do not have permission to post to this business.");

  const auto profiles = co_await db->execSqlCoro(
      "SELECT p.default_currency_id FROM core_company_profiles p "
      "JOIN core_currencies c ON c.id = p.default_currency_id AND c.is_deleted=false "
      "AND c.is_active=true WHERE p.tenant_id=$1 AND p.is_deleted=false",
      who.tenantId);
  const std::string companyCurrency =
      profiles.empty() ? std::string()
                       : profiles[0]["default_currency_id"].as<std::string>();

  if (op == "options") {
    r.result["baseCurrencyId"] = baseCurrency;
    r.result["companyCurrencyId"] = companyCurrency.empty()
                                        ? Json::Value()
                                        : Json::Value(companyCurrency);
    r.result["pettyCashAccounts"] = Json::arrayValue;
    r.result["expenseAccounts"] = Json::arrayValue;
    const auto accounts = co_await db->execSqlCoro(
        "SELECT a.id,a.account_number,a.account_name,a.standard_account_type,"
        "COALESCE(a.currency_id,$3::uuid) AS currency_id,COALESCE(c.code,'') AS "
        "currency_code FROM gl_accounts a LEFT JOIN core_currencies c ON "
        "c.id = COALESCE(a.currency_id,$3::uuid) AND c.is_deleted=false WHERE "
        "a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.is_deleted=false AND "
        "a.status='active' AND a.allow_manual_posting=true AND "
        "a.is_control_account=false AND a.standard_account_type IN (0,4) ORDER BY "
        "a.account_number,a.id",
        who.tenantId, unit, baseCurrency);
    for (const auto &row : accounts) {
      Json::Value v;
      v["id"] = row["id"].as<std::string>();
      v["accountNumber"] = row["account_number"].as<std::string>();
      v["name"] = row["account_name"].as<std::string>();
      v["currencyId"] = row["currency_id"].as<std::string>();
      v["currencyCode"] = row["currency_code"].as<std::string>();
      (row["standard_account_type"].as<int>() == 0
           ? r.result["pettyCashAccounts"]
           : r.result["expenseAccounts"])
          .append(v);
    }
    r.result["currencies"] = Json::arrayValue;
    for (const auto &row :
         co_await db->execSqlCoro("SELECT id,code,name FROM core_currencies WHERE "
                                  "is_deleted=false AND is_active=true ORDER BY "
                                  "code,id")) {
      Json::Value v;
      v["id"] = row["id"].as<std::string>();
      v["code"] = row["code"].as<std::string>();
      v["name"] = row["name"].as<std::string>();
      r.result["currencies"].append(v);
    }
    r.result["costCenters"] = Json::arrayValue;
    for (const auto &row : co_await db->execSqlCoro(
             "SELECT id,name,COALESCE(parent_id::text,'') AS parent_id,"
             "COALESCE(allowed_user_ids,'[]'::jsonb)::text AS allowed_user_ids "
             "FROM core_cost_centers "
             "WHERE tenant_id=$1 AND is_deleted=false ORDER BY lower(name),id",
             who.tenantId)) {
      Json::Value v;
      v["id"] = row["id"].as<std::string>();
      v["name"] = row["name"].as<std::string>();
      const std::string parent = row["parent_id"].as<std::string>();
      v["parentId"] = parent.empty() ? Json::Value() : Json::Value(parent);
      v["allowedUserIds"] = Json::arrayValue;
      const std::string raw = row["allowed_user_ids"].as<std::string>();
      if (!raw.empty()) {
        Json::Value parsed;
        Json::Reader reader;
        if (reader.parse(raw, parsed) && parsed.isArray())
          v["allowedUserIds"] = parsed;
      }
      r.result["costCenters"].append(v);
    }
    r.result["recipients"] = Json::arrayValue;
    for (const auto &row : co_await db->execSqlCoro(
             "SELECT id,recipient,COALESCE(phone_number,'') AS phone_number,"
             "COALESCE(email,'') AS email FROM gl_petty_cash_recipients WHERE "
             "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false ORDER BY "
             "lower(btrim(recipient)),id",
             who.tenantId, unit)) {
      Json::Value v;
      v["id"] = row["id"].as<std::string>();
      v["recipient"] = row["recipient"].as<std::string>();
      v["phoneNo"] = row["phone_number"].as<std::string>();
      v["email"] = row["email"].as<std::string>();
      r.result["recipients"].append(v);
    }
    r.result["periods"] = Json::arrayValue;
    for (const auto &row : co_await db->execSqlCoro(
             "SELECT id,period,period_start_date::text AS begin_date,"
             "period_end_date::text AS end_date FROM gl_accounting_periods WHERE "
             "tenant_id=$1 AND accounting_unit_id=$2 AND is_deleted=false AND "
             "status='open' ORDER BY period DESC,id",
             who.tenantId, unit)) {
      Json::Value v;
      v["id"] = row["id"].as<std::string>();
      v["period"] = row["period"].as<int>();
      v["beginDate"] = row["begin_date"].as<std::string>();
      v["endDate"] = row["end_date"].as<std::string>();
      r.result["periods"].append(v);
    }
    const auto defaults = co_await db->execSqlCoro(
        "SELECT COALESCE(petty_cash_gl_account_id::text,'') AS petty_cash_gl_account_id "
        "FROM gl_default_accounts WHERE tenant_id=$1 "
        "AND accounting_unit_id=$2 AND is_deleted=false",
        who.tenantId, unit);
    r.result["defaultPettyCashAccountId"] =
        (defaults.empty() ||
         defaults[0]["petty_cash_gl_account_id"].as<std::string>().empty())
            ? Json::Value()
            : Json::Value(defaults[0]["petty_cash_gl_account_id"].as<std::string>());
    r.success = true;
    co_return r;
  }

  if (op == "next-number") {
    const auto settings = co_await db->execSqlCoro(
        "SELECT * FROM core_system_numbers WHERE tenant_id=$1 AND module_id=1 AND "
        "lower(key)='petty-cash-batch-id' AND is_deleted=false",
        who.tenantId);
    if (settings.empty())
      co_return fail("validation_error",
                     "Configure the General Ledger system number petty-cash-batch-id "
                     "before creating petty cash batches.");
    const auto &config = settings[0];
    // Preview this business's next number without consuming it (048).
    const auto base = co_await SystemNumberService::peekUnitNumber(
        db.get(), who.tenantId, unit, config["id"].as<std::string>(),
        static_cast<int64_t>(config["last_no"].as<int>()));
    int64_t counter = base + 1;
    std::string candidate;
    while (counter <= 2147483647) {
      candidate = batchFormat(config, counter);
      if (!co_await usedNumber(db, who.tenantId, unit, candidate, ""))
        break;
      ++counter;
      candidate.clear();
    }
    if (candidate.empty())
      co_return fail("conflict", "The petty cash system number is exhausted.");
    r.result["batchNumber"] = candidate;
    r.result["reserved"] = false;
    r.success = true;
    co_return r;
  }

  if (op == "list") {
    std::string status = body["status"].isString() ? body["status"].asString() : "";
    if (status != "draft" && status != "posted")
      status.clear();
    std::string search = body["search"].isString()
                             ? capBytes(trimmed(body["search"].asString()), 200)
                             : "";
    std::string from = body["dateFrom"].isString() ? body["dateFrom"].asString() : "";
    std::string to = body["dateTo"].isString() ? body["dateTo"].asString() : "";
    if (!from.empty() && !isDate(from))
      from.clear();
    if (!to.empty() && !isDate(to))
      to.clear();
    int64_t pageNo = 1, pageSize = 50;
    if (body["pageNo"].isIntegral())
      pageNo = std::max<int64_t>(1, body["pageNo"].asInt64());
    if (body["pageSize"].isIntegral())
      pageSize = std::clamp<int64_t>(body["pageSize"].asInt64(), 1, 200);

    const std::string filter =
        " WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.is_deleted=false "
        "AND ($3='' OR t.status=$3) AND ($4='' OR t.batch_date>=$4::date) AND "
        "($5='' OR t.batch_date<=$5::date) AND ($6='' OR "
        "strpos(lower(t.batch_number||' '||COALESCE(t.source_document_number,'')||' '||"
        "COALESCE(t.batch_originator,'')||' '||COALESCE(t.currency_code,'')||' '||"
        "COALESCE(t.petty_cash_account_name,'')||' '||COALESCE(pca.account_number,'')),lower($6))>0 OR "
        "EXISTS(SELECT 1 FROM gl_petty_cash_transaction_lines l LEFT JOIN gl_accounts ea "
        "ON ea.id=l.expense_account_id AND ea.tenant_id=l.tenant_id AND "
        "ea.accounting_unit_id=l.accounting_unit_id WHERE "
        "l.petty_cash_transaction_id=t.id AND strpos(lower(COALESCE(l.reference_number,'')||' '||"
        "COALESCE(l.description,'')||' '||COALESCE(l.recipient_name,'')||' '||"
        "COALESCE(l.expense_account_name,'')||' '||COALESCE(ea.account_number,'')||' '||"
        "COALESCE(l.organization_unit_name,'')),lower($6))>0))";
    const auto counted = co_await db->execSqlCoro(
        std::string("SELECT count(*)::bigint AS total") + batchFrom() + filter,
        who.tenantId, unit, status, from, to, search);
    const uint64_t total = counted.empty() ? 0 : counted[0]["total"].as<uint64_t>();
    const auto rows = co_await db->execSqlCoro(
        std::string("SELECT ") + projection() + " AS record" + batchFrom() + filter +
            " ORDER BY t.batch_date DESC,t.created_at DESC,t.id LIMIT $7::bigint OFFSET $8::bigint",
        who.tenantId, unit, status, from, to, search, pageSize,
        static_cast<int64_t>((pageNo - 1) * pageSize));
    r.result["items"] = Json::arrayValue;
    for (const auto &row : rows)
      r.result["items"].append(decode(row));
    r.result["total"] = Json::UInt64(total);
    r.result["pageNo"] = pageNo;
    r.result["pageSize"] = pageSize;
    r.result["totalPages"] =
        Json::UInt64(pageSize > 0 ? std::max<uint64_t>(1, (total + uint64_t(pageSize) - 1) /
                                                         uint64_t(pageSize))
                                  : 1);
    r.success = true;
    co_return r;
  }

  if (op == "get") {
    const auto rows = co_await db->execSqlCoro(
        std::string("SELECT ") + projection() + " AS record" + batchFrom() +
            " WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.id=$3::uuid AND "
            "t.is_deleted=false",
        who.tenantId, unit, id);
    if (rows.empty())
      co_return fail("not_found", "Petty cash batch not found.");
    r.success = true;
    r.result = decode(rows[0]);
    co_return r;
  }

  if (op == "create" || op == "update") {
    // Lock and verify the draft before touching any catalog row, so every
    // writer takes locks in the same order (batch first, then references).
    std::string currentNumber;
    if (op == "update") {
      const auto locked = co_await db->execSqlCoro(
          "SELECT status,version,batch_number FROM gl_petty_cash_transactions WHERE "
          "tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
          "is_deleted=false FOR UPDATE",
          who.tenantId, unit, id);
      if (locked.empty())
        co_return fail("not_found", "Petty cash batch not found.");
      if (locked[0]["status"].as<std::string>() != "draft")
        co_return fail("conflict",
                       "Posted petty cash batches are locked. Start a new batch.");
      if (locked[0]["version"].as<int>() != body["version"].asInt())
        co_return fail("conflict",
                       "This batch changed. Reload it before saving or posting.");
      currentNumber = locked[0]["batch_number"].as<std::string>();
    }

    auto draft =
        co_await assembleDraft(db, body, unit, baseCurrency, companyCurrency, who);
    if (!draft.error.empty())
      co_return fail("validation_error", draft.error);

    const std::string requested = trimmed(body["batchNumber"].asString());
    if (requested.size() > 40)
      co_return fail("validation_error",
                     "Batch number must be 40 characters or fewer.");

    std::string batchId = id;
    if (op == "update") {
      draft.header["batchNumber"] = currentNumber;
      co_await db->execSqlCoro(
          "DELETE FROM gl_petty_cash_transaction_lines WHERE tenant_id=$1 AND "
          "accounting_unit_id=$2 AND petty_cash_transaction_id=$3::uuid",
          who.tenantId, unit, id);
    } else {
      const auto number =
          co_await resolveBatchNumber(db, who, unit, requested, "");
      if (!number.error.empty())
        co_return fail(number.code.empty() ? "conflict" : number.code,
                       number.error);
      draft.header["batchNumber"] = number.value;
      const auto inserted = co_await db->execSqlCoro(
          "INSERT INTO gl_petty_cash_transactions(tenant_id,accounting_unit_id,"
          "batch_date,batch_number,source_document_number,petty_cash_account_id,"
          "petty_cash_account_name,batch_originator,currency_id,currency_name,"
          "currency_code,currency_rate,total_amount,journal_mode,status,is_posted,"
          "created_by_user_id) VALUES($1,$2,($3::jsonb->>'batchDate')::date,"
          "$3::jsonb->>'batchNumber',NULLIF($3::jsonb->>'sourceDocumentNumber',''),"
          "($3::jsonb->>'pettyCashAccountId')::uuid,$3::jsonb->>'pettyCashAccountName',"
          "NULLIF($3::jsonb->>'batchOriginator',''),($3::jsonb->>'currencyId')::uuid,"
          "$3::jsonb->>'currencyName',$3::jsonb->>'currencyCode',"
          "($3::jsonb->>'exchangeRate')::numeric,($3::jsonb->>'totalAmount')::numeric,"
          "$3::jsonb->>'journalMode','draft',false,$4) RETURNING id",
          who.tenantId, unit, dumpJson(draft.header), who.userId);
      batchId = inserted[0]["id"].as<std::string>();
    }

    if (op == "update")
      co_await db->execSqlCoro(
          "UPDATE gl_petty_cash_transactions SET batch_date=($3::jsonb->>'batchDate')::date,"
          "batch_number=$3::jsonb->>'batchNumber',"
          "source_document_number=NULLIF($3::jsonb->>'sourceDocumentNumber',''),"
          "petty_cash_account_id=($3::jsonb->>'pettyCashAccountId')::uuid,"
          "petty_cash_account_name=$3::jsonb->>'pettyCashAccountName',"
          "batch_originator=NULLIF($3::jsonb->>'batchOriginator',''),"
          "currency_id=($3::jsonb->>'currencyId')::uuid,"
          "currency_name=$3::jsonb->>'currencyName',currency_code=$3::jsonb->>'currencyCode',"
          "currency_rate=($3::jsonb->>'exchangeRate')::numeric,"
          "total_amount=($3::jsonb->>'totalAmount')::numeric,journal_mode=$3::jsonb->>'journalMode',"
          "last_modified_at=now(),last_modified_by_user_id=$4,version=version+1 "
          "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$5::uuid AND is_deleted=false",
          who.tenantId, unit, dumpJson(draft.header), who.userId, id);

    co_await db->execSqlCoro(
        "INSERT INTO gl_petty_cash_transaction_lines(tenant_id,accounting_unit_id,"
        "petty_cash_transaction_id,transaction_date,reference_number,"
        "expense_account_id,expense_account_name,description,amount,"
        "organization_unit_id,organization_unit_name,recipient_id,recipient_name,"
        "created_by_user_id) SELECT $1,$2,$3::uuid,"
        "(d->>'transactionDate')::date,NULLIF(d->>'referenceNumber',''),"
        "(d->>'expenseAccountId')::uuid,d->>'expenseAccountName',"
        "NULLIF(d->>'description',''),(d->>'amount')::numeric,"
        "(d->>'organizationUnitId')::uuid,NULLIF(d->>'organizationUnitName',''),"
        "(d->>'recipientId')::uuid,NULLIF(d->>'recipientName',''),$4 FROM "
        "jsonb_array_elements($5::jsonb) d",
        who.tenantId, unit, batchId, who.userId, dumpJson(draft.lines));

    const auto saved = co_await db->execSqlCoro(
        std::string("SELECT ") + projection() + " AS record" + batchFrom() +
            " WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.id=$3::uuid",
        who.tenantId, unit, batchId);
    r.success = true;
    r.result = decode(saved[0]);
    co_return r;
  }

  if (op == "delete") {
    const auto locked = co_await db->execSqlCoro(
        "SELECT status,version,batch_number FROM gl_petty_cash_transactions WHERE "
        "tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
        "is_deleted=false FOR UPDATE",
        who.tenantId, unit, id);
    if (locked.empty())
      co_return fail("not_found", "Petty cash batch not found.");
    if (locked[0]["status"].as<std::string>() != "draft")
      co_return fail("conflict",
                     "Posted petty cash batches cannot be deleted. Reverse the "
                     "linked journal instead.");
    if (locked[0]["version"].as<int>() != body["version"].asInt())
      co_return fail("conflict", "This batch changed. Reload it before deleting.");
    co_await db->execSqlCoro(
        "UPDATE gl_petty_cash_transactions SET is_deleted=true,deleted_at=now(),"
        "deleted_by_user_id=$4,last_modified_at=now(),last_modified_by_user_id=$4,"
        "version=version+1 WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid "
        "AND is_deleted=false",
        who.tenantId, unit, id, who.userId);
    r.result["id"] = id;
    r.result["batchNumber"] = locked[0]["batch_number"].as<std::string>();
    r.result["isDeleted"] = true;
    r.success = true;
    co_return r;
  }

  // post
  const auto locked = co_await db->execSqlCoro(
      "SELECT status,version FROM gl_petty_cash_transactions WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false FOR UPDATE",
      who.tenantId, unit, id);
  if (locked.empty())
    co_return fail("not_found", "Petty cash batch not found.");
  if (locked[0]["status"].as<std::string>() == "posted")
    co_return fail("conflict",
                   "This petty cash batch is already posted to the General Ledger.");
  if (locked[0]["status"].as<std::string>() != "draft")
    co_return fail("conflict", "Only draft petty cash batches can be posted.");
  if (locked[0]["version"].as<int>() != body["version"].asInt())
    co_return fail("conflict",
                   "This batch changed. Reload it before posting again.");

  const auto recordRows = co_await db->execSqlCoro(
      std::string("SELECT ") + projection() + " AS record" + batchFrom() +
          " WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.id=$3::uuid",
      who.tenantId, unit, id);
  const Json::Value batch = decode(recordRows[0]);
  const std::string currencyId = batch["currencyId"].asString();
  const std::string rate = batch["exchangeRate"].asString();
  if (currencyId != baseCurrency && currencyId != companyCurrency && isOne(rate))
    co_return fail("conflict",
                   "A foreign-currency petty cash batch needs the exchange rate to "
                   "the company currency before posting.");

  std::vector<Json::Value> stored;
  for (const auto &line : batch["lines"]) {
    Json::Value check;
    check["expenseAccountId"] = line["expenseAccountId"];
    check["organizationUnitId"] = line["organizationUnitId"];
    check["recipientId"] = line["recipientId"];
    stored.push_back(check);
  }
  const auto refs =
      co_await checkReferences(db, who, unit, batch["pettyCashAccountId"].asString(),
                               stored, currencyId, baseCurrency, true);
  if (!refs.error.empty())
    co_return fail("conflict",
                   "This batch can no longer be posted: " + refs.error);

  // Posting needs an open period covering the batch date.
  std::string periodId =
      body["periodId"].isString() ? lower(trimmed(body["periodId"].asString())) : "";
  if (!periodId.empty() && !isUuid(periodId))
    co_return fail("validation_error", "Select a valid accounting period.");
  const std::string batchDate = batch["batchDate"].asString();
  const auto periods = co_await db->execSqlCoro(
      "SELECT id,status,period_start_date::text AS begin_date,period_end_date::text "
      "AS end_date FROM gl_accounting_periods WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND ($3='' OR id::text=$3) AND "
      "$4::date BETWEEN period_start_date AND period_end_date ORDER BY period DESC,id "
      "FOR UPDATE",
      who.tenantId, unit, periodId, batchDate);
  if (periods.empty())
    co_return fail("conflict",
                   "Open an accounting period covering " + batchDate +
                       " before posting petty cash.");
  if (periods[0]["status"].as<std::string>() != "open")
    co_return fail("conflict", "The accounting period for " + batchDate +
                                   " is closed or locked.");
  periodId = periods[0]["id"].as<std::string>();
  for (const auto &line : batch["lines"]) {
    const std::string date = line["transactionDate"].asString();
    if (date < periods[0]["begin_date"].as<std::string>() ||
        date > periods[0]["end_date"].as<std::string>())
      co_return fail("conflict",
                     "Every expense date must fall inside the open posting period.");
  }

  const auto policies = co_await db->execSqlCoro(
      "SELECT id FROM gl_approval_policies WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_active=true AND transaction_type='petty_cash' "
      "AND minimum_amount<=$3::numeric ORDER BY id",
      who.tenantId, unit, batch["totalAmount"].asString());
  if (!policies.empty())
    co_return fail("conflict",
                   "An active petty cash approval policy applies to this amount. "
                   "Direct posting is not permitted.");

  const auto plan = co_await buildJournal(db, batch, currencyId);
  if (!plan.error.empty())
    co_return fail("validation_error", plan.error);

  Json::Value payload;
  payload["accountingUnitId"] = unit;
  payload["batchDate"] = batchDate;
  payload["description"] = capBytes("Petty cash " + batch["batchNumber"].asString(), 200);
  payload["periodId"] = periodId;
  payload["isMultiCurrency"] = currencyId != baseCurrency;
  payload["lines"] = plan.lines;
  const auto posted = co_await JournalService::createAndPost(db, payload, who);
  if (!posted.success) {
    if (posted.error["code"].asString() == "validation_error")
      co_return fail("validation_error", posted.error["message"].asString());
    co_return fail(posted.error["code"].asString().empty() ? "database_error"
                                                           : posted.error["code"].asString(),
                   posted.error["message"].asString());
  }

  const std::string journalBatchId = posted.result["id"].asString();
  // Match each stamp to its debit journal line using JournalService's stored
  // line_number ordinal (falling back to creation order when NULL). If the
  // journal wrote fewer debit lines than the plan expected, skip stamps rather
  // than guessing: the receipt reference and description already identify the
  // party, and the batch keeps its journal_batch_id link.
  const auto counted = co_await db->execSqlCoro(
      "SELECT count(*)::int AS debit_lines FROM gl_journal_lines WHERE tenant_id=$1 "
      "AND accounting_unit_id=$2 AND journal_batch_id=$3::uuid AND is_deleted=false "
      "AND debit_amount > 0",
      who.tenantId, unit, journalBatchId);
  const int debitLines =
      counted.empty() ? 0 : counted[0]["debit_lines"].as<int>();
  int lastStamped = 0;
  for (const auto &stamp : plan.stamps)
    lastStamped = std::max(lastStamped, stamp["lineNumber"].asInt());
  if (!plan.stamps.empty() && debitLines >= lastStamped)
    co_await db->execSqlCoro(
        "WITH ordered AS (SELECT l.id,row_number() OVER (ORDER BY "
        "l.line_number NULLS LAST,l.created_at,l.id) AS n FROM gl_journal_lines l "
        "WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.journal_batch_id="
        "$3::uuid AND l.is_deleted=false AND l.debit_amount > 0) "
        "UPDATE gl_journal_lines t SET petty_cash_recipient_id=s.recipient_id,"
        "petty_cash_recipient_name=s.recipient_name FROM (SELECT DISTINCT ON "
        "((e.value->>'lineNumber')::int) (e.value->>'lineNumber')::int AS line_number,"
        "(e.value->>'recipientId')::uuid AS recipient_id,e.value->>'recipientName' "
        "AS recipient_name FROM jsonb_array_elements($4::jsonb) "
        "WITH ORDINALITY AS e(value,n) "
        "ORDER BY (e.value->>'lineNumber')::int,e.n) s "
        "JOIN ordered o ON o.n=s.line_number WHERE t.id=o.id",
        who.tenantId, unit, journalBatchId, dumpJson(plan.stamps));

  co_await db->execSqlCoro(
      "UPDATE gl_petty_cash_transactions SET status='posted',is_posted=true,"
      "journal_batch_id=$4::uuid,posted_at=now(),posted_by_user_id=$5,"
      "last_modified_at=now(),last_modified_by_user_id=$5,version=version+1 "
      "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
      "status='draft' AND is_deleted=false",
      who.tenantId, unit, id, journalBatchId, who.userId);

  const auto updated = co_await db->execSqlCoro(
      std::string("SELECT ") + projection() + " AS record" + batchFrom() +
          " WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.id=$3::uuid",
      who.tenantId, unit, id);
  r.success = true;
  r.result = decode(updated[0]);
  // A compact journal summary: the register links straight to the GL batch
  // without shipping a second copy of every line.
  Json::Value summary;
  summary["id"] = journalBatchId;
  summary["batchNumber"] = posted.result["batchNumber"];
  summary["status"] = posted.result["status"];
  summary["totalDebit"] = posted.result["totalDebit"];
  summary["totalCredit"] = posted.result["totalCredit"];
  summary["periodId"] = periodId;
  summary["lineCount"] = Json::UInt64(plan.lines.size());
  r.result["journal"] = summary;
  co_return r;
}

} // namespace

drogon::Task<dto::BaseApiResponse>
PettyCashService::execute(std::string op, std::string id, Json::Value body,
                          utils::AuditIdentity who) {
  if (!isUuid(who.tenantId) || !isUuid(who.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  static const std::set<std::string> operations{"options", "next-number", "list",
                                                "get",      "create",   "update",
                                                "delete",   "post"};
  if (!operations.count(op))
    co_return fail("validation_error", "Invalid operation.");
  if (op != "list" && op != "create" && op != "options" && op != "next-number" &&
      !isUuid(id))
    co_return fail("validation_error", "Invalid petty cash batch ID.");
  if (!body.isObject())
    co_return fail("validation_error", "Provide petty cash fields.");
  if (!body["accountingUnitId"].isString() ||
      !isUuid(body["accountingUnitId"].asString()))
    co_return fail("validation_error", "Select a business first.");
  const std::string unit = lower(body["accountingUnitId"].asString());
  body["accountingUnitId"] = unit;

  try {
    // Reads accept their filters only. Writes accept the entered fields only:
    // status, posting audit, totals, account names and scope are server-owned.
    if (op == "list") {
      for (const auto &key : body.getMemberNames()) {
        static const std::set<std::string> filters{
            "accountingUnitId", "status", "search", "query", "dateFrom", "dateTo",
            "startDate",        "endDate", "pageNo", "pageSize"};
        if (!filters.count(key))
          co_return fail("validation_error", "Unknown filter: " + key);
      }
    } else if (op == "get" || op == "options" || op == "next-number") {
      for (const auto &key : body.getMemberNames())
        if (key != "accountingUnitId")
          co_return fail("validation_error", "Unknown or server-owned field: " + key);
    } else {
      const bool entering = op == "create" || op == "update";
      for (const auto &key : body.getMemberNames()) {
        static const std::set<std::string> header{
            "accountingUnitId", "batchDate",         "batchNumber",
            "sourceDocumentNumber", "pettyCashAccountId", "batchOriginator",
            "currencyCode",     "currencyId",        "exchangeRate",
            "journalMode",      "lines"};
        const bool allowed = (entering && header.count(key)) ||
                             (!entering && key == "accountingUnitId") ||
                             (key == "version" && op != "create") ||
                             (key == "periodId" && op == "post");
        if (!allowed)
          co_return fail("validation_error", "Unknown or server-owned field: " + key);
      }
      if (op != "create") {
        if (!body["version"].isInt() || body["version"].asInt() < 1 ||
            body["version"].asInt() == 2147483647)
          co_return fail("validation_error", "Supply the batch's current version.");
      }
      if (entering) {
        if (!body["batchDate"].isString() ||
            !body["pettyCashAccountId"].isString() || !body["lines"].isArray())
          co_return fail("validation_error",
                         "Batch date, petty cash account and expense rows are required.");
        if (body["batchNumber"].isString() &&
            trimmed(body["batchNumber"].asString()).size() > 40)
          co_return fail("validation_error",
                         "Batch number must be 40 characters or fewer.");
        for (const auto &key : {"sourceDocumentNumber", "batchOriginator",
                                "currencyCode", "currencyId", "exchangeRate",
                                "journalMode", "batchNumber"})
          if (body.isMember(key) && !body[key].isNull() && !body[key].isString())
            co_return fail("validation_error", "Text fields must be strings.");
        if (body["lines"].size() > maxExpenseLines)
          co_return fail("validation_error",
                         "A petty cash batch holds at most 200 expense rows.");
      }
    }
    if (op == "list") {
      // Tolerate the register's alternative filter spellings.
      for (const auto &pair : std::vector<std::pair<std::string, std::string>>{
               {"query", "search"}, {"startDate", "dateFrom"}, {"endDate", "dateTo"}})
        if (!body.isMember(pair.second) && body.isMember(pair.first))
          body[pair.second] = body[pair.first];
    }

    auto db = drogon::app().getDbClient();
    if (op == "options" || op == "next-number" || op == "list" || op == "get")
      co_return co_await run(db, op, id, unit, body, who);
    auto tx = co_await db->newTransactionCoro();
    dto::BaseApiResponse result;
    try {
      result = co_await run(tx, op, id, unit, body, who);
    } catch (...) {
      tx->rollback();
      throw;
    }
    if (!result.success) {
      tx->rollback();
      co_return result;
    }
    if (op == "post") {
      // A post must survive with its journal; a lost commit would leave the
      // ledger batch orphaned, so the whole unit of work is atomic.
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error",
                       "Unable to commit the petty cash posting. The journal was "
                       "not recorded.");
      co_return result;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit the petty cash change.");
    co_return result;
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict",
                   "That petty cash batch number is already in use. Reload to take "
                   "the next number.");
  } catch (const std::invalid_argument &) {
    co_return fail("validation_error",
                   "Check the petty cash numbering settings and batch details.");
  } catch (const std::exception &e) {
    LOG_ERROR << "PettyCashService::execute failed for op=" << op
              << " unit=" << unit << ": " << e.what();
    co_return fail("database_error",
                   "Petty cash service unavailable. Apply migration 056 and retry.");
  }
}

} // namespace business_desk::domain_services
