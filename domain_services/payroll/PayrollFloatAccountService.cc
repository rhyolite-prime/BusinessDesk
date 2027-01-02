//
// Payroll float account service.
//
// Funding model (agreed with the product owner):
//   tenant pays  amount + fee          (fee = host percentage, default 3.5%)
//   float receives amount              (the fee is platform revenue)
// Payout model:
//   one payroll run's net pay leaves the float; every pay line is marked paid
//   and, when the run has already been posted and the accounts are mapped, the
//   movement posts as Dr Net pay payable / Cr Float clearing.
//

#include "PayrollFloatAccountService.h"

#include "domain_services/gl/JournalService.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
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

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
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

double round2(double value) { return std::round(value * 100.0) / 100.0; }

std::string money(double value) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(2) << value;
  return out.str();
}

Json::Value moneyValue(double value) { return Json::Value(round2(value)); }

std::string bodyText(const Json::Value &b, const char *key) {
  if (!b.isMember(key))
    return std::string();
  if (b[key].isString())
    return trim(b[key].asString());
  return std::string();
}

bool bodyNumber(const Json::Value &b, const char *key, double &out) {
  if (!b.isMember(key))
    return false;
  if (b[key].isNumeric()) {
    out = b[key].asDouble();
    return true;
  }
  if (b[key].isString()) {
    try {
      std::size_t used = 0;
      out = std::stod(trim(b[key].asString()), &used);
      return used > 0;
    } catch (...) {
      return false;
    }
  }
  return false;
}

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
  default:
    throw std::runtime_error("Too many SQL parameters in float account query.");
  }
}

// ---------------------------------------------------------------------------
// Host fee
// ---------------------------------------------------------------------------

struct FeeSettings {
  double percentage = 3.5;
  double minimumFee = 0;
  double maximumFee = 0;
  std::string notes;
  std::string updatedAt;

  [[nodiscard]] Json::Value toJson() const {
    Json::Value out;
    out["feePercentage"] = Json::Value(round2(percentage));
    out["minimumFee"] = moneyValue(minimumFee);
    out["maximumFee"] = moneyValue(maximumFee);
    out["notes"] = notes;
    out["updatedAt"] = updatedAt;
    return out;
  }

  // Fee = percentage of the amount, clamped by the host's minimum and cap.
  // `maximumFee` of 0 means "no cap".
  [[nodiscard]] double feeFor(double amount) const {
    double fee = round2(amount * percentage / 100.0);
    if (minimumFee > 0 && fee < minimumFee)
      fee = round2(minimumFee);
    if (maximumFee > 0 && fee > maximumFee)
      fee = round2(maximumFee);
    return fee;
  }
};

drogon::Task<FeeSettings> loadFeeSettings(const DbClientPtr &db) {
  FeeSettings settings;
  const auto rows = co_await db->execSqlCoro(
      "SELECT fee_percentage::text AS fee_percentage, minimum_fee::text AS "
      "minimum_fee, maximum_fee::text AS maximum_fee, notes, "
      "COALESCE(last_modified_at::text, created_at::text) AS updated_at FROM "
      "core_payroll_float_fee_settings WHERE is_deleted=false ORDER BY "
      "created_at DESC LIMIT 1");
  if (!rows.empty()) {
    settings.percentage = number(rows[0], "fee_percentage");
    settings.minimumFee = number(rows[0], "minimum_fee");
    settings.maximumFee = number(rows[0], "maximum_fee");
    settings.notes = column(rows[0], "notes");
    settings.updatedAt = column(rows[0], "updated_at");
  }
  co_return settings;
}

Json::Value accountJson(const Row &row, double feeThreshold) {
  Json::Value out;
  const double balance = number(row, "balance");
  out["id"] = column(row, "id");
  out["balance"] = moneyValue(balance);
  out["totalFunded"] = moneyValue(number(row, "total_funded"));
  out["totalFees"] = moneyValue(number(row, "total_fees"));
  out["totalPaid"] = moneyValue(number(row, "total_paid"));
  out["lowBalanceThreshold"] = moneyValue(number(row, "low_balance_threshold"));
  out["status"] = column(row, "status");
  out["currencyId"] = column(row, "currency_id");
  out["currencyCode"] = column(row, "currency_code");
  out["lastFundedAt"] = column(row, "last_funded_at");
  out["lastPayoutAt"] = column(row, "last_payout_at");
  out["lowBalance"] = feeThreshold > 0 && balance < feeThreshold;
  return out;
}

const char *accountProjection() {
  return "a.id::text AS id,a.balance::text AS balance,"
         "a.total_funded::text AS total_funded,"
         "a.total_fees::text AS total_fees,a.total_paid::text AS total_paid,"
         "a.low_balance_threshold::text AS low_balance_threshold,a.status,"
         "COALESCE(a.currency_id::text,'') AS currency_id,"
         "COALESCE(c.code,'') AS currency_code,"
         "COALESCE(a.last_funded_at::text,'') AS last_funded_at,"
         "COALESCE(a.last_payout_at::text,'') AS last_payout_at";
}

Json::Value transactionJson(const Row &row) {
  Json::Value out;
  out["id"] = column(row, "id");
  out["kind"] = column(row, "kind");
  out["status"] = column(row, "status");
  out["channel"] = column(row, "channel");
  out["amount"] = moneyValue(number(row, "amount"));
  out["feePercentage"] = Json::Value(number(row, "fee_percentage"));
  out["feeAmount"] = moneyValue(number(row, "fee_amount"));
  out["totalCharged"] = moneyValue(number(row, "total_charged"));
  out["balanceAfter"] = moneyValue(number(row, "balance_after"));
  out["reference"] = column(row, "reference");
  out["externalReference"] = column(row, "external_reference");
  out["processRunId"] = column(row, "process_run_id");
  out["payoutEmployeeCount"] = row["payout_employee_count"].as<int>();
  out["payerName"] = column(row, "payer_name");
  out["payerAccount"] = column(row, "payer_account");
  out["narration"] = column(row, "narration");
  out["createdAt"] = column(row, "created_at");
  out["completedAt"] = column(row, "completed_at");
  out["journalBatchId"] = column(row, "journal_batch_id");
  return out;
}

const char *transactionProjection() {
  return "t.id::text AS id,t.kind,t.status,t.channel,t.amount::text AS amount,"
         "t.fee_percentage::text AS fee_percentage,"
         "t.fee_amount::text AS fee_amount,"
         "t.total_charged::text AS total_charged,"
         "t.balance_after::text AS balance_after,t.reference,"
         "COALESCE(t.external_reference,'') AS external_reference,"
         "COALESCE(t.process_run_id::text,'') AS process_run_id,"
         "t.payout_employee_count,COALESCE(t.payer_name,'') AS payer_name,"
         "COALESCE(t.payer_account,'') AS payer_account,"
         "COALESCE(t.narration,'') AS narration,"
         "t.created_at::text AS created_at,"
         "COALESCE(t.completed_at::text,'') AS completed_at,"
         "COALESCE(t.journal_batch_id::text,'') AS journal_batch_id";
}

// Ensures the business has a float account, returning its id.
drogon::Task<std::string> ensureAccount(const DbClientPtr &db,
                                        const std::string &tenant,
                                        const std::string &unit,
                                        const std::string &actor) {
  const std::vector<std::string> params{tenant, unit};
  const auto rows = co_await exec(
      db,
      "SELECT id::text AS id FROM pay_float_accounts WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false LIMIT 1",
      params);
  if (!rows.empty())
    co_return column(rows[0], "id");
  const std::vector<std::string> createParams{
      tenant, unit, actor.empty() ? std::string() : actor};
  const auto created = co_await exec(
      db,
      "INSERT INTO pay_float_accounts(tenant_id,accounting_unit_id,"
      "currency_id,created_by_user_id) SELECT $1::uuid,$2::uuid,"
      "base_currency_id,NULLIF($3,'')::uuid FROM core_accounting_units WHERE "
      "tenant_id=$1::uuid AND id=$2::uuid AND is_deleted=false RETURNING "
      "id::text AS id",
      createParams);
  if (created.empty())
    co_return std::string();
  co_return column(created[0], "id");
}

// Payout journal: Dr Net pay payable / Cr Float clearing. Only attempted when
// the run is already posted and both accounts are mapped.
drogon::Task<dto::BaseApiResponse>
postPayoutJournal(const DbClientPtr &db, const std::string &tenant,
                  const std::string &unit, const std::string &runId,
                  double amount, const std::string &reference,
                  const std::string &periodLabelText,
                  const utils::AuditIdentity &who) {
  const std::vector<std::string> params{tenant, unit};
  const auto mapping = co_await exec(
      db,
      "SELECT COALESCE(net_pay_payable_account_id::text,'') AS net_pay, "
      "COALESCE(float_clearing_account_id::text,'') AS float_clearing, "
      "COALESCE((SELECT a.status FROM gl_accounts a WHERE "
      "a.id=net_pay_payable_account_id AND a.is_deleted=false),'') AS "
      "net_pay_status, "
      "COALESCE((SELECT a.status FROM gl_accounts a WHERE "
      "a.id=float_clearing_account_id AND a.is_deleted=false),'') AS "
      "float_status, "
      "COALESCE((SELECT a.currency_id::text FROM gl_accounts a WHERE "
      "a.id=net_pay_payable_account_id),'') AS net_pay_currency, "
      "COALESCE((SELECT a.currency_id::text FROM gl_accounts a WHERE "
      "a.id=float_clearing_account_id),'') AS float_currency FROM "
      "pay_posting_accounts WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "is_deleted=false LIMIT 1",
      params);
  if (mapping.empty())
    co_return fail("conflict",
                   "Map the net pay payable and float clearing accounts before "
                   "posting salary payouts.");
  const auto &row = mapping[0];
  const std::string netPay = column(row, "net_pay");
  const std::string floatClearing = column(row, "float_clearing");
  if (!uuid(netPay) || !uuid(floatClearing))
    co_return fail("conflict",
                   "Map the net pay payable and float clearing accounts before "
                   "posting salary payouts.");
  if (column(row, "net_pay_status") != "active" ||
      column(row, "float_status") != "active")
    co_return fail("conflict", "A payout posting account is not active.");
  if (column(row, "net_pay_currency") != column(row, "float_currency"))
    co_return fail("conflict",
                   "Payout accounts must share one currency.");

  const std::vector<std::string> args_341{tenant, unit, runId};
  const auto runRows = co_await exec(
      db,
      "SELECT year, month, attempt, COALESCE(posted_at::text,'') AS posted_at, "
      "COALESCE(journal_batch_id::text,'') AS journal_batch_id FROM "
      "pay_process_runs WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
      "id=$3::uuid AND is_deleted=false",
      args_341);
  if (runRows.empty() || column(runRows[0], "posted_at").empty())
    co_return fail("conflict",
                   "Post the payroll run before paying salaries from the "
                   "float.");

  const auto periodRows = co_await exec(
      db,
      "SELECT id::text AS id FROM gl_accounting_periods WHERE tenant_id=$1 AND "
      "accounting_unit_id=$2 AND is_deleted=false AND status='open' AND "
      "CURRENT_DATE BETWEEN period_start_date AND period_end_date ORDER BY "
      "period DESC LIMIT 1",
      params);
  if (periodRows.empty())
    co_return fail("conflict",
                   "No open accounting period covers today's payout date.");

  // Local journals must use the business base currency at rate 1.
  const std::vector<std::string> args_365{tenant, unit};
  const auto unitRows = co_await exec(
      db,
      "SELECT base_currency_id::text AS base_currency FROM "
      "core_accounting_units WHERE tenant_id=$1 AND id=$2::uuid AND "
      "is_deleted=false",
      args_365);
  if (unitRows.empty())
    co_return fail("not_found", "Active accounting unit not found.");
  const std::string baseCurrency = column(unitRows[0], "base_currency");
  const std::string currencyId = column(row, "net_pay_currency");
  if (currencyId != baseCurrency)
    co_return fail("conflict",
                   "The net pay payable and float clearing accounts must use "
                   "the business base currency.");

  Json::Value payload;
  payload["accountingUnitId"] = unit;
  payload["periodId"] = column(periodRows[0], "id");
  payload["isMultiCurrency"] = false;
  payload["description"] = "Payroll payout " + periodLabelText;
  Json::Value lines(Json::arrayValue);
  {
    Json::Value debit;
    debit["accountId"] = netPay;
    debit["currencyId"] = currencyId;
    debit["exchangeRate"] = "1";
    debit["debit"] = money(amount);
    debit["credit"] = "0";
    debit["description"] = "Net salaries paid " + periodLabelText;
    debit["referenceNumber"] = reference.substr(0, 40);
    lines.append(debit);
    Json::Value credit;
    credit["accountId"] = floatClearing;
    credit["currencyId"] = currencyId;
    credit["exchangeRate"] = "1";
    credit["debit"] = "0";
    credit["credit"] = money(amount);
    credit["description"] = "Payroll float settlement " + periodLabelText;
    credit["referenceNumber"] = reference.substr(0, 40);
    lines.append(credit);
  }
  payload["lines"] = lines;
  // The payout date is today; the period was chosen to contain it.
  const auto today = co_await db->execSqlCoro(
      "SELECT CURRENT_DATE::text AS today");
  if (today.empty())
    co_return fail("database_error", "Unable to resolve the payout date.");
  payload["batchDate"] = column(today[0], "today");
  co_return co_await JournalService::createAndPost(db, payload, who);
}

} // namespace

// ---------------------------------------------------------------------------
// Payout
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse>
PayrollFloatAccountService::payoutRun(const std::string &tenant,
                                      const std::string &unit,
                                      const std::string &runId,
                                      const std::string &actorUserId,
                                      bool postJournal) {
  if (!uuid(tenant) || !uuid(unit) || !uuid(runId))
    co_return fail("validation_error", "Select a payroll run to pay.");
  if (!uuid(actorUserId))
    co_return fail("unauthorized", "A signed-in user must authorise the payout.");
  auto db = drogon::app().getDbClient();
  try {
    const std::vector<std::string> args_434{tenant, unit, runId};
    const auto runRows = co_await exec(
        db,
        "SELECT id::text AS id, month, year, attempt, status, "
        "net_total::text AS net_total, COALESCE(posted_at::text,'') AS "
        "posted_at FROM pay_process_runs WHERE tenant_id=$1 AND "
        "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false",
        args_434);
    if (runRows.empty())
      co_return fail("not_found", "Payroll run not found.");
    const std::string status = column(runRows[0], "status");
    if (status == "failed")
      co_return fail("conflict", "This payroll run failed and cannot be paid.");
    // Salaries are only paid once the payroll journal created the net pay
    // liability; paying earlier would settle a liability that does not exist.
    if (column(runRows[0], "posted_at").empty())
      co_return fail("conflict",
                     "Post the payroll journal before paying salaries from the "
                     "float.");

    const std::vector<std::string> args_453{tenant, unit, runId};
    const auto summary = co_await exec(
        db,
        "SELECT count(*)::int AS payees, "
        "COALESCE(SUM(net_pay),0)::text AS net_total FROM "
        "pay_monthly_results WHERE tenant_id=$1 AND accounting_unit_id=$2 AND "
        "process_run_id=$3::uuid AND is_deleted=false AND payment_status='pending'",
        args_453);
    const int payees = summary.empty() ? 0 : summary[0]["payees"].as<int>();
    const double total = summary.empty() ? 0.0 : number(summary[0], "net_total");
    if (payees <= 0)
      co_return fail("conflict",
                     "Every pay line on this run has already been paid.");
    if (total <= 0)
      co_return fail("conflict", "This run has no net pay to disburse.");

    const std::string accountId =
        co_await ensureAccount(db, tenant, unit, actorUserId);
    if (accountId.empty())
      co_return fail("conflict",
                     "The payroll float account could not be created for this "
                     "business.");

    const std::string label =
        "Run " + std::to_string(runRows[0]["attempt"].as<int>()) + " " +
        std::to_string(runRows[0]["month"].as<int>()) + "/" +
        std::to_string(runRows[0]["year"].as<int>());

    // One transaction moves the float, records the movement, settles the pay
    // lines and posts the journal: a payout either happens completely or not
    // at all.
    auto tx = co_await db->newTransactionCoro();
    // Declared outside the scope because the commit below releases the last
    // client reference, and any live copy would keep the transaction open.
    dto::BaseApiResponse journal;
    journal.success = true;
    std::string floatTransactionId;
    std::string reference;
    double balanceAfter = 0.0;
    {
      const DbClientPtr txClient = tx;
      const std::vector<std::string> args_493{accountId, tenant, unit};
      const auto locked = co_await exec(
          tx,
          "SELECT balance::text AS balance, status FROM pay_float_accounts "
          "WHERE id=$1::uuid AND tenant_id=$2 AND accounting_unit_id=$3 AND "
          "is_deleted=false FOR UPDATE",
          args_493);
      if (locked.empty()) {
        tx->rollback();
        co_return fail("not_found", "Payroll float account not found.");
      }
      if (column(locked[0], "status") != "active") {
        tx->rollback();
        co_return fail("conflict", "The payroll float account is frozen.");
      }
      const double balance = number(locked[0], "balance");
      if (balance + 0.004 < total) {
        tx->rollback();
        co_return fail("conflict",
                       "The float balance is " + money(balance) + "; fund " +
                           money(total - balance) +
                           " more to pay this run.");
      }

      if (postJournal) {
        utils::AuditIdentity who;
        who.tenantId = tenant;
        who.userId = actorUserId;
        journal = co_await postPayoutJournal(txClient, tenant, unit, runId, total,
                                             std::string(), label, who);
        if (!journal.success) {
          tx->rollback();
          co_return fail(journal.error["code"].asString().empty()
                             ? "conflict"
                             : journal.error["code"].asString(),
                         journal.error["message"].asString());
        }
      }

      const std::vector<std::string> txParams{
          accountId,
          tenant,
          unit,
          money(total),
          std::to_string(payees),
          actorUserId,
          label,
          runId};
      const auto inserted = co_await exec(
          tx,
          "WITH movement AS (UPDATE pay_float_accounts SET "
          "balance=balance-$4::numeric, total_paid=total_paid+$4::numeric, "
          "last_payout_at=now(), last_modified_at=now(), "
          "last_modified_by_user_id=$6::uuid, version=version+1 "
          "WHERE id=$1::uuid AND tenant_id=$2 AND accounting_unit_id=$3 AND "
          "is_deleted=false RETURNING balance) INSERT INTO "
          "pay_float_transactions(tenant_id,accounting_unit_id,float_account_id,"
          "kind,status,channel,amount,fee_percentage,fee_amount,total_charged,"
          "balance_after,reference,process_run_id,payout_employee_count,"
          "narration,completed_at,created_by_user_id) SELECT "
          "$2::uuid,$3::uuid,$1::uuid,'payroll_payout','completed','internal',"
          "$4::numeric,0,0,$4::numeric,movement.balance,'PAY-' || "
          "to_char(now(),'YYYYMMDD') || '-' || "
          "upper(substr(replace(gen_random_uuid()::text,'-',''),1,8)),"
          "$8::uuid,$5::int,$7::varchar,now(),$6::uuid FROM movement "
          "RETURNING id::text AS id, reference, "
          "balance_after::text AS balance_after",
          txParams);
      if (inserted.empty()) {
        tx->rollback();
        co_return fail("database_error", "Unable to record the float payout.");
      }
      floatTransactionId = column(inserted[0], "id");
      reference = column(inserted[0], "reference");
      balanceAfter = number(inserted[0], "balance_after");
      const std::vector<std::string> args_567{tenant, unit, runId, floatTransactionId, actorUserId};
      co_await exec(
          tx,
          "UPDATE pay_monthly_results SET payment_status='paid', paid_at=now(), "
          "float_transaction_id=$4::uuid, last_modified_at=now(), "
          "last_modified_by_user_id=$5::uuid WHERE "
          "tenant_id=$1 AND accounting_unit_id=$2 AND process_run_id=$3::uuid "
          "AND is_deleted=false AND payment_status='pending'",
          args_567);
      // The posted-month archive (068 Hist) was copied at posting, before the
      // payout existed; complete its payment state so the archived month
      // reports the same payment facts as the live rows.
      const std::vector<std::string> args_578{tenant, unit, runId, floatTransactionId, actorUserId};
      co_await exec(
          tx,
          "UPDATE pay_monthly_results_hist SET payment_status='paid', "
          "paid_at=now(), float_transaction_id=$4::uuid, last_modified_at=now(), "
          "last_modified_by_user_id=$5::uuid WHERE "
          "tenant_id=$1 AND accounting_unit_id=$2 AND process_run_id=$3::uuid "
          "AND payment_status='pending'",
          args_578);
      // Every client copy must be gone before the transaction can commit.
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit the float payout.");

    dto::BaseApiResponse r;
    r.success = true;
    r.result["transactionId"] = floatTransactionId;
    r.result["reference"] = reference;
    r.result["amount"] = moneyValue(total);
    r.result["payees"] = payees;
    r.result["balanceAfter"] = moneyValue(balanceAfter);
    if (postJournal) {
      r.result["journalBatchId"] = journal.result["id"];
      r.result["journalNumber"] = journal.result["batchNumber"];
    }
    r.result["message"] = "Paid " + std::to_string(payees) +
                          " employee(s) from the payroll float.";
    co_return r;
  } catch (const std::exception &e) {
    LOG_ERROR << "Payroll float payout failed for run " << runId << ": "
              << e.what();
    co_return fail("database_error",
                   "Float payout failed. Apply migrations 067 and 068 and retry.");
  }
}

// ---------------------------------------------------------------------------
// Tenant API
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse>
PayrollFloatAccountService::execute(std::string action, Json::Value body,
                                    utils::AuditIdentity identity,
                                    std::string unitId) {
  if (!uuid(identity.tenantId) || !uuid(identity.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  if (!uuid(unitId))
    co_return fail("validation_error",
                   "Select a business before using the payroll float.");
  if (!body.isObject())
    body = Json::Value(Json::objectValue);

  try {
    auto db = drogon::app().getDbClient();
    if (!(co_await unit_guard::activeUnitOwned(db, identity.tenantId, unitId,
                                               identity.userId)))
      co_return fail("forbidden", "This business is not available to you.");

    const auto fees = co_await loadFeeSettings(db);

    if (action == "overview" || action == "get") {
      const std::vector<std::string> args_638{identity.tenantId, unitId};
      const auto accountRows = co_await exec(
          db,
          std::string("SELECT ") + accountProjection() +
              " FROM pay_float_accounts a LEFT JOIN core_currencies c ON "
              "c.id=a.currency_id WHERE a.tenant_id=$1 AND "
              "a.accounting_unit_id=$2 AND a.is_deleted=false LIMIT 1",
          args_638);

      Json::Value account(Json::objectValue);
      double unpaidTotal = 0;
      if (!accountRows.empty())
        account = accountJson(accountRows[0], number(accountRows[0],
                                                     "low_balance_threshold"));
      else {
        account = Json::Value(Json::objectValue);
        account["balance"] = Json::Value(0);
        account["totalFunded"] = Json::Value(0);
        account["totalFees"] = Json::Value(0);
        account["totalPaid"] = Json::Value(0);
        account["status"] = "active";
        account["currencyCode"] = "";
        account["exists"] = false;
      }

      // Runs with unpaid net pay: what the float should cover next.
      const std::vector<std::string> args_663{identity.tenantId, unitId};
      const auto runs = co_await exec(
          db,
          "SELECT r.id::text AS id, r.month, r.year, r.attempt, r.status, "
          "count(m.id) FILTER (WHERE m.payment_status='pending')::int AS "
          "unpaid_count, COALESCE(SUM(m.net_pay) FILTER (WHERE "
          "m.payment_status='pending'),0)::text AS unpaid_total, "
          "COALESCE(r.posted_at::text,'') AS posted_at FROM pay_process_runs r "
          "JOIN pay_monthly_results m ON m.process_run_id=r.id AND "
          "m.is_deleted=false WHERE r.tenant_id=$1 AND "
          "r.accounting_unit_id=$2 AND r.is_deleted=false GROUP BY r.id "
          "HAVING count(m.id) FILTER (WHERE m.payment_status='pending') > 0 "
          "ORDER BY r.year DESC, r.month DESC LIMIT 12",
          args_663);
      Json::Value payableRuns(Json::arrayValue);
      for (const auto &row : runs) {
        Json::Value item;
        item["id"] = column(row, "id");
        item["month"] = row["month"].as<int>();
        item["year"] = row["year"].as<int>();
        item["attempt"] = row["attempt"].as<int>();
        item["status"] = column(row, "status");
        item["postedAt"] = column(row, "posted_at");
        item["unpaidCount"] = row["unpaid_count"].as<int>();
        item["unpaidTotal"] = moneyValue(number(row, "unpaid_total"));
        payableRuns.append(item);
        unpaidTotal += number(row, "unpaid_total");
      }

      const std::vector<std::string> args_691{identity.tenantId, unitId};
      const auto recent = co_await exec(
          db,
          std::string("SELECT ") + transactionProjection() +
              " FROM pay_float_transactions t WHERE t.tenant_id=$1 AND "
              "t.accounting_unit_id=$2 AND t.is_deleted=false ORDER BY "
              "t.created_at DESC LIMIT 12",
          args_691);
      Json::Value transactions(Json::arrayValue);
      for (const auto &row : recent)
        transactions.append(transactionJson(row));

      dto::BaseApiResponse r;
      r.success = true;
      r.result["account"] = account;
      r.result["fee"] = fees.toJson();
      r.result["runs"] = payableRuns;
      r.result["transactions"] = transactions;
      r.result["suggestedFunding"] = moneyValue(unpaidTotal);
      co_return r;
    }

    if (action == "transactions") {
      const std::vector<std::string> args_713{identity.tenantId, unitId};
      const auto rows = co_await exec(
          db,
          std::string("SELECT ") + transactionProjection() +
              " FROM pay_float_transactions t WHERE t.tenant_id=$1 AND "
              "t.accounting_unit_id=$2 AND t.is_deleted=false ORDER BY "
              "t.created_at DESC LIMIT 200",
          args_713);
      dto::BaseApiResponse r;
      r.success = true;
      r.result["data"] = Json::arrayValue;
      for (const auto &row : rows)
        r.result["data"].append(transactionJson(row));
      r.result["totalCount"] = Json::UInt64(rows.size());
      co_return r;
    }

    if (action == "fund") {
      double amount = 0;
      if (!bodyNumber(body, "amount", amount))
        co_return fail("validation_error", "Enter the amount to fund.");
      amount = round2(amount);
      if (amount < 1)
        co_return fail("validation_error",
                       "Fund at least 1.00 into the float account.");
      if (amount > 1000000000.0)
        co_return fail("validation_error", "The funding amount is too large.");

      const std::string channel =
          lower(bodyText(body, "channel").empty() ? "bank_transfer"
                                                  : bodyText(body, "channel"));
      if (channel != "bank_transfer" && channel != "mobile_money" &&
          channel != "card" && channel != "cheque")
        co_return fail("validation_error", "Choose a valid funding channel.");
      const std::string payerName = bodyText(body, "payerName");
      const std::string payerAccount = bodyText(body, "payerAccount");
      const std::string externalReference = bodyText(body, "externalReference");
      const std::string narration =
          bodyText(body, "narration").empty()
              ? "Payroll float funding"
              : bodyText(body, "narration");
      if (payerName.size() > 160 || payerAccount.size() > 150 ||
          externalReference.size() > 200 || narration.size() > 500)
        co_return fail("validation_error", "One funding field is too long.");

      const double fee = fees.feeFor(amount);
      const double totalCharged = round2(amount + fee);

      const std::string accountId =
          co_await ensureAccount(db, identity.tenantId, unitId, identity.userId);
      if (accountId.empty())
        co_return fail("conflict",
                       "The payroll float account could not be created for this "
                       "business.");

      auto tx = co_await db->newTransactionCoro();
      const std::vector<std::string> args_768{accountId, identity.tenantId, unitId};
      const auto locked = co_await exec(
          tx,
          "SELECT balance::text AS balance, status FROM pay_float_accounts "
          "WHERE id=$1::uuid AND tenant_id=$2 AND accounting_unit_id=$3 AND "
          "is_deleted=false FOR UPDATE",
          args_768);
      if (locked.empty()) {
        tx->rollback();
        co_return fail("not_found", "Payroll float account not found.");
      }
      if (column(locked[0], "status") != "active") {
        tx->rollback();
        co_return fail("conflict", "The payroll float account is frozen.");
      }
      const std::vector<std::string> params{
          accountId,
          identity.tenantId,
          unitId,
          money(amount),
          money(fee),
          money(totalCharged),
          channel,
          payerName,
          payerAccount,
          externalReference,
          narration,
          identity.userId,
          std::to_string(fees.percentage)};
      const auto inserted = co_await exec(
          tx,
          "WITH movement AS (UPDATE pay_float_accounts SET "
          "balance=balance+$4::numeric, total_funded=total_funded+$4::numeric, "
          "total_fees=total_fees+$5::numeric, last_funded_at=now(), "
          "last_modified_at=now(), last_modified_by_user_id=$12::uuid, "
          "version=version+1 WHERE id=$1::uuid AND tenant_id=$2 AND "
          "accounting_unit_id=$3 AND is_deleted=false RETURNING balance) "
          "INSERT INTO pay_float_transactions(tenant_id,accounting_unit_id,"
          "float_account_id,kind,status,channel,amount,fee_percentage,"
          "fee_amount,total_charged,balance_after,reference,payer_name,"
          "payer_account,external_reference,narration,completed_at,"
          "created_by_user_id) SELECT $2::uuid,$3::uuid,$1::uuid,'funding',"
          "'completed',$7::varchar,$4::numeric,$13::numeric,$5::numeric,"
          "$6::numeric,movement.balance,'FLT-' || to_char(now(),'YYYYMMDD') || "
          "'-' || upper(substr(replace(gen_random_uuid()::text,'-',''),1,8)),"
          "$8::varchar,$9::varchar,$10::varchar,$11::varchar,now(),"
          "$12::uuid FROM movement RETURNING id::text AS id,reference,"
          "created_at::text AS created_at,balance_after::text AS balance_after",
          params);
      if (inserted.empty()) {
        tx->rollback();
        co_return fail("database_error", "Unable to record the float funding.");
      }
      if (!(co_await utils::CommitTransaction{std::move(tx)}))
        co_return fail("database_error", "Unable to commit the float funding.");

      dto::BaseApiResponse r;
      r.success = true;
      r.result["transactionId"] = column(inserted[0], "id");
      r.result["reference"] = column(inserted[0], "reference");
      r.result["amount"] = moneyValue(amount);
      r.result["feePercentage"] = Json::Value(round2(fees.percentage));
      r.result["feeAmount"] = moneyValue(fee);
      r.result["totalCharged"] = moneyValue(totalCharged);
      r.result["balanceAfter"] =
          moneyValue(number(inserted[0], "balance_after"));
      r.result["completedAt"] = column(inserted[0], "created_at");
      r.result["message"] = "Float funded: " + money(totalCharged) +
                            " charged (" + money(amount) + " + " + money(fee) +
                            " fee).";
      co_return r;
    }

    if (action == "payout") {
      const std::string runId = bodyText(body, "processRunId");
      if (!uuid(runId))
        co_return fail("validation_error", "Select a payroll run to pay.");
      co_return co_await payoutRun(identity.tenantId, unitId, runId,
                                   identity.userId, true);
    }

    co_return fail("validation_error", "Unknown float account operation.");
  } catch (const std::exception &e) {
    LOG_ERROR << "Payroll float request failed for unit=" << unitId << ": "
              << e.what();
    co_return fail("database_error",
                   "Payroll float service unavailable. Apply migration 067 and "
                   "retry.");
  }
}

// ---------------------------------------------------------------------------
// Host platform fee
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse>
PayrollFloatAccountService::hostFee(std::string action, Json::Value body,
                                    utils::AuditIdentity hostIdentity) {
  if (!uuid(hostIdentity.userId))
    co_return fail("unauthorized", "Host authentication required.");
  if (!body.isObject())
    body = Json::Value(Json::objectValue);
  try {
    auto db = drogon::app().getDbClient();
    const auto check = co_await db->execSqlCoro(
        "SELECT is_host_admin_user FROM users WHERE id=$1::uuid AND "
        "is_deleted=false",
        hostIdentity.userId);
    if (check.empty() || !check[0]["is_host_admin_user"].as<bool>())
      co_return fail("forbidden", "Host administrator access required.");

    if (action == "get") {
      const auto fees = co_await loadFeeSettings(db);
      dto::BaseApiResponse r;
      r.success = true;
      r.result = fees.toJson();
      co_return r;
    }
    if (action != "update" && action != "save")
      co_return fail("validation_error", "Unknown fee operation.");

    double percentage = 3.5;
    if (body.isMember("feePercentage") && !bodyNumber(body, "feePercentage", percentage))
      co_return fail("validation_error", "Enter a valid fee percentage.");
    else if (!body.isMember("feePercentage"))
      co_return fail("validation_error", "Enter the fee percentage.");
    if (percentage < 0 || percentage > 100)
      co_return fail("validation_error",
                     "The fee percentage must be between 0 and 100.");
    double minimumFee = 0;
    if (body.isMember("minimumFee") && !bodyNumber(body, "minimumFee", minimumFee))
      co_return fail("validation_error", "Enter a valid minimum fee.");
    double maximumFee = 0;
    if (body.isMember("maximumFee") && !bodyNumber(body, "maximumFee", maximumFee))
      co_return fail("validation_error", "Enter a valid maximum fee.");
    if (minimumFee < 0 || maximumFee < 0)
      co_return fail("validation_error", "Fees cannot be negative.");
    if (maximumFee > 0 && maximumFee < minimumFee)
      co_return fail("validation_error",
                     "The maximum fee must be at least the minimum fee.");
    const std::string notes = bodyText(body, "notes");
    if (notes.size() > 500)
      co_return fail("validation_error", "Notes are limited to 500 characters.");

    const std::vector<std::string> params{
        std::to_string(percentage), money(minimumFee), money(maximumFee), notes,
        hostIdentity.userId};
    const auto updated = co_await exec(
        db,
        "WITH target AS (SELECT id FROM core_payroll_float_fee_settings WHERE "
        "is_deleted=false ORDER BY created_at DESC LIMIT 1) UPDATE "
        "core_payroll_float_fee_settings s SET fee_percentage=$1::numeric, "
        "minimum_fee=$2::numeric, maximum_fee=$3::numeric, notes=$4, "
        "last_modified_at=now(), last_modified_by_user_id=$5::uuid, "
        "version=version+1 FROM target WHERE s.id=target.id RETURNING "
        "s.fee_percentage::text AS fee_percentage, s.minimum_fee::text AS "
        "minimum_fee, s.maximum_fee::text AS maximum_fee, s.notes, "
        "s.last_modified_at::text AS updated_at",
        params);
    if (updated.empty())
      co_return fail("database_error",
                     "The platform fee row is missing. Apply migration 067.");
    dto::BaseApiResponse r;
    r.success = true;
    r.result["feePercentage"] = moneyValue(number(updated[0], "fee_percentage"));
    r.result["minimumFee"] = moneyValue(number(updated[0], "minimum_fee"));
    r.result["maximumFee"] = moneyValue(number(updated[0], "maximum_fee"));
    r.result["notes"] = column(updated[0], "notes");
    r.result["updatedAt"] = column(updated[0], "updated_at");
    r.result["message"] = "Float funding fee updated to " +
                          money(number(updated[0], "fee_percentage")) + "%.";
    co_return r;
  } catch (const std::exception &e) {
    LOG_ERROR << "Host float fee update failed: " << e.what();
    co_return fail("database_error",
                   "Platform fee service unavailable. Apply migration 067.");
  }
}

} // namespace business_desk::domain_services
