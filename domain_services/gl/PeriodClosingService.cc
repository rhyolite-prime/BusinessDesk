#include "PeriodClosingService.h"
#include "BatchNumberFormat.h"
#include "domain_services/shared/SystemNumberService.h"
#include "utils/TransactionUtil.h"
#include <initializer_list>
#include <limits>
#include <map>
#include <regex>
#include <set>

namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;

dto::BaseApiResponse fail(const char *code, const char *message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}
bool uuid(const std::string &s) {
  static const std::regex p(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, p) && s != "00000000-0000-0000-0000-000000000000";
}
std::string trimmed(const std::string &s) {
  const auto a = s.find_first_not_of(" \t\r\n"),
             b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string{} : s.substr(a, b - a + 1);
}
// Format a numeric amount string for display in check details: thousands
// separators and exactly two decimals, rounded half-up from any precision
// (matching the wizard's formatMoney). Unparseable input is returned as-is.
std::string formatAmount(const std::string &raw) {
  const std::string s = trimmed(raw);
  if (s.empty()) return "0.00";
  bool negative = false;
  size_t i = 0;
  if (s[0] == '-' || s[0] == '+') {
    negative = s[0] == '-';
    ++i;
  }
  std::string whole, fraction;
  bool seenDot = false, seenDigit = false;
  for (; i < s.size(); ++i) {
    const char ch = s[i];
    if (ch >= '0' && ch <= '9') {
      seenDigit = true;
      (seenDot ? fraction : whole) += ch;
    } else if (ch == '.' && !seenDot) {
      seenDot = true;
    } else {
      return raw;
    }
  }
  if (!seenDigit) return raw;
  if (whole.empty()) whole = "0";
  const size_t firstNonZero = whole.find_first_not_of('0');
  whole = firstNonZero == std::string::npos ? "0" : whole.substr(firstNonZero);
  std::string cents = (fraction + "00").substr(0, 2);
  const bool roundUp = fraction.size() > 2 && fraction[2] >= '5';
  std::string combined = whole + cents; // amount in cents, as decimal digits
  if (roundUp) {
    size_t k = combined.size();
    bool carry = true;
    while (carry && k > 0) {
      --k;
      if (combined[k] == '9') {
        combined[k] = '0';
      } else {
        ++combined[k];
        carry = false;
      }
    }
    if (carry) combined.insert(combined.begin(), '1');
  }
  const bool zero = combined.find_first_not_of('0') == std::string::npos;
  if (combined.size() <= 2) combined = std::string(2 - combined.size(), '0') + combined;
  std::string grouped;
  const std::string dollars = combined.substr(0, combined.size() - 2);
  for (size_t k = 0; k < dollars.size(); ++k) {
    if (k > 0 && (dollars.size() - k) % 3 == 0) grouped += ',';
    grouped += dollars[k];
  }
  return (negative && !zero ? "-" : "") + grouped + "." +
         combined.substr(combined.size() - 2);
}
Json::Value decode(const Row &row) {
  Json::Value v;
  Json::Reader reader;
  if (!reader.parse(row["record"].as<std::string>(), v))
    throw std::runtime_error("Invalid period-close run data");
  return v;
}
std::string runSelection() {
  return R"(SELECT jsonb_build_object('id',r.id,'accountingUnitId',r.accounting_unit_id,'periodId',r.period_id,
'period',p.period,'beginDate',p.period_start_date::text,'endDate',p.period_end_date::text,'periodStatus',p.status,'periodVersion',p.version,
'status',r.status,'policy',r.policy,'checks',r.checks,'trialBalance',r.trial_balance,'closingPreview',r.closing_preview,
'closingJournalBatchId',r.closing_journal_batch_id,'closingJournalBatchNumber',b.batch_number,
'nextPeriodId',r.next_period_id,'nextPeriod',np.period,'nextPeriodStatus',np.status,'carryForwardVerified',r.carry_forward_verified,
'cutoffConfirmed',r.cutoff_confirmed,'warningsAcknowledged',r.warnings_acknowledged,'acknowledgedWarningKeys',r.acknowledged_warning_keys,
'reason',r.reason,'startedAt',r.started_at,'startedByUserId',r.started_by_user_id,
'startedByName',NULLIF(btrim(concat_ws(' ',NULLIF(btrim(u1.first_name),''),NULLIF(btrim(u1.last_name),''))),''),
'completedAt',r.completed_at,'completedByUserId',r.completed_by_user_id,
'completedByName',NULLIF(btrim(concat_ws(' ',NULLIF(btrim(u2.first_name),''),NULLIF(btrim(u2.last_name),''))),''),
'version',r.version,'createdAt',r.created_at,'lastModifiedAt',r.last_modified_at) AS record
FROM gl_period_close_runs r
JOIN gl_accounting_periods p ON p.id=r.period_id AND p.tenant_id=r.tenant_id
LEFT JOIN gl_journal_batches b ON b.id=r.closing_journal_batch_id AND b.tenant_id=r.tenant_id
LEFT JOIN gl_accounting_periods np ON np.id=r.next_period_id AND np.tenant_id=r.tenant_id
LEFT JOIN users u1 ON u1.id=r.started_by_user_id AND u1.tenant_id=r.tenant_id AND u1.is_deleted=false
LEFT JOIN users u2 ON u2.id=r.completed_by_user_id AND u2.tenant_id=r.tenant_id AND u2.is_deleted=false
WHERE r.tenant_id=$1::uuid AND r.accounting_unit_id=$2::uuid AND r.period_id=$3::uuid AND r.is_deleted=false)";
}
std::string periodFields() {
  return R"(SELECT jsonb_build_object('id',id,'period',period,'beginDate',period_start_date::text,'endDate',period_end_date::text,'status',status,'version',version) AS record FROM gl_accounting_periods WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND is_deleted=false)";
}

struct Computed {
  Json::Value checks = Json::arrayValue;
  Json::Value trial = Json::objectValue;
  Json::Value preview = Json::arrayValue;
  Json::Value retainedAccount; // null when unresolved / not required
  std::string retainedSource;  // 'retained_earnings_account_id' | fallback
  std::string nextPeriodId;
  int blockers = 0;
  int warnings = 0;
};

void addCheck(Computed &c, const std::string &key, const std::string &label,
              const std::string &status, const std::string &detail,
              Json::Value extra = Json::nullValue) {
  Json::Value v;
  v["key"] = key;
  v["label"] = label;
  v["status"] = status;
  v["detail"] = detail;
  if (extra.isObject())
    for (const auto &k : extra.getMemberNames()) v[k] = extra[k];
  c.checks.append(v);
  if (status == "blocker") ++c.blockers;
  if (status == "warning") ++c.warnings;
}
Json::Value countExtra(int64_t count) {
  Json::Value v;
  v["count"] = Json::Int64(count);
  return v;
}

// Validation engine (PDF sections 2-7) plus the trial-balance snapshot and,
// for the 'transfer' policy, the nominal closing preview (PDF section 8).
// Everything is derived from posted ledger data; nothing is client-supplied.
drogon::Task<Computed> compute(DbClientPtr db, const utils::AuditIdentity &who,
                               const std::string &unit,
                               const Json::Value &period,
                               const std::string &policy,
                               const std::string &unitLabel) {
  Computed c;
  const std::string pid = period["id"].asString(),
                    begin = period["beginDate"].asString(),
                    end = period["endDate"].asString(),
                    pstatus = period["status"].asString();
  const int pcode = period["period"].asInt();

  addCheck(c, "scope_confirmed", "Entity, ledger and period confirmed", "pass",
           unitLabel + " · period " + std::to_string(pcode) + " (" + begin +
               " to " + end + ")");

  addCheck(c, "period_open", "Period is open for closing",
           pstatus == "open" ? "pass" : "blocker",
           pstatus == "open"
               ? "The period accepts the final postings a close requires."
               : "This period is " + pstatus +
                     "; only an open period can be closed by a closing run.");

  auto unposted = co_await db->execSqlCoro(
      "SELECT count(*)::bigint AS n,coalesce(sum(total_debit+total_credit),0)::text AS amt "
      "FROM gl_journal_batches WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND is_deleted=false "
      "AND status IN ('draft','pending_approval','approved') "
      "AND (period_id=$3::uuid OR (period_id IS NULL AND batch_date BETWEEN $4::date AND $5::date))",
      who.tenantId, unit, pid, begin, end);
  const auto unpostedCount =
      static_cast<int64_t>(unposted[0]["n"].as<uint64_t>());
  {
    Json::Value extra = countExtra(unpostedCount);
    extra["amount"] = unposted[0]["amt"].as<std::string>();
    addCheck(c, "unposted_journals",
             "Posting completion: no unposted journals",
             unpostedCount == 0 ? "pass" : "blocker",
             unpostedCount == 0
                 ? "No draft, pending-approval or approved-but-unposted "
                   "journals belong to this period."
                 : std::to_string(unpostedCount) +
                       " unposted journal(s) totalling " +
                       unposted[0]["amt"].as<std::string>() +
                       " remain. Post, void or re-date them before closing.",
             extra);
  }

  auto rejected = co_await db->execSqlCoro(
      "SELECT count(*)::bigint AS n FROM gl_journal_batches WHERE tenant_id=$1::uuid "
      "AND accounting_unit_id=$2::uuid AND is_deleted=false AND status='rejected' "
      "AND (period_id=$3::uuid OR (period_id IS NULL AND batch_date BETWEEN $4::date AND $5::date))",
      who.tenantId, unit, pid, begin, end);
  const auto rejectedCount =
      static_cast<int64_t>(rejected[0]["n"].as<uint64_t>());
  addCheck(c, "rejected_journals", "Rejected journals reviewed",
           rejectedCount == 0 ? "pass" : "warning",
           rejectedCount == 0
               ? "No rejected journals belong to this period."
               : std::to_string(rejectedCount) +
                     " rejected journal(s) belong to this period. Confirm "
                     "they were intentionally not posted.",
           countExtra(rejectedCount));

  auto imbalanced = co_await db->execSqlCoro(
      "SELECT count(*)::bigint AS n FROM gl_journal_batches WHERE tenant_id=$1::uuid "
      "AND accounting_unit_id=$2::uuid AND is_deleted=false AND status='posted' "
      "AND (period_id=$3::uuid OR batch_date BETWEEN $4::date AND $5::date) "
      "AND total_debit<>total_credit",
      who.tenantId, unit, pid, begin, end);
  const auto imbalancedCount =
      static_cast<int64_t>(imbalanced[0]["n"].as<uint64_t>());
  addCheck(c, "imbalanced_batches", "Posted journals balance",
           imbalancedCount == 0 ? "pass" : "blocker",
           imbalancedCount == 0
               ? "Every posted journal in this period balances (debits = "
                 "credits)."
               : std::to_string(imbalancedCount) +
                     " posted journal(s) in this period do not balance. "
                     "Correct them before closing.",
           countExtra(imbalancedCount));

  // Adjusted trial balance through the period end: a single
  // snapshot over posted lines, grouped by standard account type.
  auto tb = co_await db->execSqlCoro(
      "SELECT jsonb_build_object('throughDate',$3::date::text,'totalDebit',coalesce(sum(base_debit_amount),0)::text,"
      "'totalCredit',coalesce(sum(base_credit_amount),0)::text,"
      "'balanced',coalesce(sum(base_debit_amount),0)=coalesce(sum(base_credit_amount),0),"
      "'difference',(coalesce(sum(base_debit_amount),0)-coalesce(sum(base_credit_amount),0))::text) AS record "
      "FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
      "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date",
      who.tenantId, unit, end);
  c.trial = decode(tb[0]);
  {
    Json::Value extra;
    extra["amount"] = c.trial["difference"].asString();
    addCheck(c, "trial_balance", "Adjusted trial balance balances",
             c.trial["balanced"].asBool() ? "pass" : "blocker",
             c.trial["balanced"].asBool()
                 ? "Debits equal credits through " + end + "."
                 : "Trial balance through " + end +
                       " is out of balance by " +
                       c.trial["difference"].asString() +
                       ". A balanced trial balance is necessary before "
                       "approval; investigate the difference.",
             extra);
  }

  auto byType = co_await db->execSqlCoro(
      "SELECT l.standard_account_type AS t,coalesce(sum(l.base_debit_amount),0)::text AS d,"
      "coalesce(sum(l.base_credit_amount),0)::text AS cr FROM gl_journal_lines l "
      "JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
      "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date "
      "GROUP BY l.standard_account_type",
      who.tenantId, unit, end);
  static const char *labels[] = {"Asset", "Liability", "Equity", "Revenue",
                                 "Expense"};
  std::map<int, std::pair<std::string, std::string>> typeTotals;
  for (const auto &r : byType)
    typeTotals[r["t"].as<int>()] = {r["d"].as<std::string>(),
                                    r["cr"].as<std::string>()};
  c.trial["byType"] = Json::arrayValue;
  for (int t = 0; t < 5; ++t) {
    const auto d = typeTotals.count(t) ? typeTotals[t].first : "0",
               cr = typeTotals.count(t) ? typeTotals[t].second : "0";
    Json::Value v;
    v["type"] = t;
    v["label"] = labels[t];
    v["debit"] = d;
    v["credit"] = cr;
    c.trial["byType"].append(v);
  }
  auto activity = co_await db->execSqlCoro(
      "SELECT coalesce(sum(CASE WHEN l.standard_account_type=3 THEN l.base_credit_amount-l.base_debit_amount ELSE 0 END),0)::text AS rev,"
      "coalesce(sum(CASE WHEN l.standard_account_type=4 THEN l.base_debit_amount-l.base_credit_amount ELSE 0 END),0)::text AS exp,"
      "count(DISTINCT b.id)::bigint AS batches,count(*)::bigint AS lines "
      "FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
      "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date BETWEEN $3::date AND $4::date",
      who.tenantId, unit, begin, end);
  c.trial["periodActivity"] = Json::objectValue;
  c.trial["periodActivity"]["revenueNetCredit"] =
      activity[0]["rev"].as<std::string>();
  c.trial["periodActivity"]["expenseNetDebit"] =
      activity[0]["exp"].as<std::string>();
  c.trial["periodActivity"]["postedBatchCount"] =
      Json::Int64(static_cast<int64_t>(activity[0]["batches"].as<uint64_t>()));
  c.trial["periodActivity"]["postedLineCount"] =
      Json::Int64(static_cast<int64_t>(activity[0]["lines"].as<uint64_t>()));
  // Net result (revenue - expense) straight from SQL to stay exact.
  auto net = co_await db->execSqlCoro(
      "SELECT (coalesce(sum(CASE WHEN l.standard_account_type=3 THEN l.base_credit_amount-l.base_debit_amount ELSE 0 END),0)"
      "-coalesce(sum(CASE WHEN l.standard_account_type=4 THEN l.base_debit_amount-l.base_credit_amount ELSE 0 END),0))::text AS net "
      "FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
      "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date BETWEEN $3::date AND $4::date",
      who.tenantId, unit, begin, end);
  c.trial["periodActivity"]["netResult"] = net[0]["net"].as<std::string>();

  // gl_bank_reconciliations has no soft-delete columns (see 001 and its
  // generated model): rows are retired via status='voided', which the
  // status filter below already excludes, so no is_deleted predicate applies.
  auto bank = co_await db->execSqlCoro(
      "SELECT count(*)::bigint AS n FROM gl_bank_reconciliations WHERE tenant_id=$1::uuid "
      "AND accounting_unit_id=$2::uuid "
      "AND status IN ('draft','pending_approval','approved') "
      "AND statement_end_date>=$3::date AND statement_start_date<=$4::date",
      who.tenantId, unit, begin, end);
  const auto bankCount = static_cast<int64_t>(bank[0]["n"].as<uint64_t>());
  addCheck(c, "bank_reconciliations", "Bank reconciliations completed",
           bankCount == 0 ? "pass" : "warning",
           bankCount == 0
               ? "No incomplete bank reconciliations overlap this period."
               : std::to_string(bankCount) +
                     " bank reconciliation(s) overlapping this period are "
                     "not marked reconciled. Timing differences may remain "
                     "as reconciling items.",
           countExtra(bankCount));

  auto invTable = co_await db->execSqlCoro(
      "SELECT to_regclass('inv_period_closes') IS NOT NULL AS present");
  if (invTable[0]["present"].as<bool>()) {
    auto inv = co_await db->execSqlCoro(
        "SELECT status FROM inv_period_closes WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid "
        "AND period_id=$3::uuid AND is_deleted=false ORDER BY created_at DESC LIMIT 1",
        who.tenantId, unit, pid);
    if (inv.empty())
      addCheck(c, "inventory_period", "Inventory period aligned", "pass",
               "No inventory close run exists for this period.");
    else if (inv[0]["status"].as<std::string>() == "closed")
      addCheck(c, "inventory_period", "Inventory period aligned", "pass",
               "The inventory period for this GL period is closed.");
    else
      addCheck(c, "inventory_period", "Inventory period aligned", "warning",
               "An inventory close run for this period is still open. "
               "Operations and finance may close independently, but confirm "
               "stock valuation is final.");
  } else {
    addCheck(c, "inventory_period", "Inventory period aligned", "pass",
             "Inventory module is not installed in this database.");
  }

  auto suspense = co_await db->execSqlCoro(
      "SELECT count(*)::bigint AS n FROM (SELECT l.account_id FROM gl_journal_lines l "
      "JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
      "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date "
      "GROUP BY l.account_id HAVING sum(l.base_debit_amount)<>sum(l.base_credit_amount) "
      "AND bool_or(lower(coalesce(l.account_name,'')) LIKE '%suspense%' OR lower(coalesce(l.account_name,'')) LIKE '%clearing%')) s",
      who.tenantId, unit, end);
  const auto suspenseCount =
      static_cast<int64_t>(suspense[0]["n"].as<uint64_t>());
  addCheck(c, "suspense_clearing", "Suspense and clearing balances reviewed",
           suspenseCount == 0 ? "pass" : "warning",
           suspenseCount == 0
               ? "No suspense or clearing account carries a balance through "
                 "this period."
               : std::to_string(suspenseCount) +
                     " suspense/clearing account(s) carry balances. Review "
                     "them before approval.",
           countExtra(suspenseCount));

  auto next = co_await db->execSqlCoro(
      "SELECT id,period::text AS code,status FROM gl_accounting_periods WHERE tenant_id=$1::uuid "
      "AND accounting_unit_id=$2::uuid AND is_deleted=false AND period_start_date>$3::date "
      "ORDER BY period_start_date,id LIMIT 1",
      who.tenantId, unit, end);
  if (next.empty()) {
    addCheck(c, "next_period", "Next period configured", "warning",
             "No later accounting period is configured yet. Create and open "
             "it after closing so posting can continue.");
  } else {
    c.nextPeriodId = next[0]["id"].as<std::string>();
    addCheck(c, "next_period", "Next period configured", "pass",
             "Period " + next[0]["code"].as<std::string>() + " is " +
                 next[0]["status"].as<std::string>() +
                 (next[0]["status"].as<std::string>() == "open"
                      ? " and ready to accept postings."
                      : "; open it when ready to accept postings."));
  }

  if (policy == "retain") {
    addCheck(c, "nominal_policy",
             "Nominal accounts retained year-to-date", "pass",
             "Monthly/periodic policy: no closing journal will "
             "be posted and revenue/expense balances carry forward.");
  } else if (policy == "transfer") {
    auto retained = co_await db->execSqlCoro(
        "SELECT a.id,a.account_number,a.account_name,a.standard_account_type,a.status,"
        "CASE WHEN d.retained_earnings_account_id IS NOT NULL THEN 'retained_earnings_account_id' ELSE 'current_earnings_account_id' END AS source "
        "FROM gl_default_accounts d JOIN gl_accounts a ON a.id=coalesce(d.retained_earnings_account_id,d.current_earnings_account_id) "
        "AND a.tenant_id=d.tenant_id AND a.accounting_unit_id=$2::uuid AND a.is_deleted=false "
        "WHERE d.tenant_id=$1::uuid AND d.accounting_unit_id=$2::uuid AND d.is_deleted=false "
        "AND coalesce(d.retained_earnings_account_id,d.current_earnings_account_id) IS NOT NULL LIMIT 1",
        who.tenantId, unit);
    if (retained.empty()) {
      addCheck(c, "retained_earnings_account",
               "Retained earnings account configured", "blocker",
               "No retained/current earnings account is configured in "
               "Default GL numbers. Configure one before a year-end "
               "transfer.");
    } else {
      Json::Value ra;
      ra["id"] = retained[0]["id"].as<std::string>();
      ra["accountNumber"] = retained[0]["account_number"].as<std::string>();
      ra["accountName"] = retained[0]["account_name"].as<std::string>();
      ra["accountType"] = retained[0]["standard_account_type"].as<int>();
      ra["status"] = retained[0]["status"].as<std::string>();
      c.retainedAccount = ra;
      c.retainedSource = retained[0]["source"].as<std::string>();
      const bool ok = ra["accountType"].asInt() == 2 &&
                      ra["status"].asString() == "active";
      addCheck(c, "retained_earnings_account",
               "Retained earnings account configured",
               ok ? "pass" : "blocker",
               ok ? "Net profit/loss will transfer to " +
                        ra["accountNumber"].asString() + " · " +
                        ra["accountName"].asString() + "."
                   : "The configured earnings account (" +
                         ra["accountNumber"].asString() +
                         ") must be an active Equity account.",
               Json::nullValue);
    }

    auto orphans = co_await db->execSqlCoro(
        "SELECT count(*)::bigint AS n FROM (SELECT l.account_id FROM gl_journal_lines l "
        "JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id "
        "WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' "
        "AND l.transaction_date<=$3::date AND l.standard_account_type IN (3,4) "
        "GROUP BY l.account_id HAVING sum(l.base_debit_amount)<>sum(l.base_credit_amount)) nb "
        "WHERE NOT EXISTS (SELECT 1 FROM gl_accounts a WHERE a.id=nb.account_id AND a.tenant_id=$1::uuid "
        "AND a.accounting_unit_id=$2::uuid AND a.is_deleted=false)",
        who.tenantId, unit, end);
    const auto orphanCount =
        static_cast<int64_t>(orphans[0]["n"].as<uint64_t>());
    addCheck(c, "nominal_accounts_live",
             "Nominal accounts available for closing entries",
             orphanCount == 0 ? "pass" : "blocker",
             orphanCount == 0
                 ? "Every nominal account with a balance is live in this unit."
                 : std::to_string(orphanCount) +
                       " nominal account(s) with balances are no longer "
                       "live; restore them before transferring.",
             countExtra(orphanCount));

    // Closing preview (collapsed through Income Summary): each
    // revenue/expense balance per account and cost center is reversed into
    // retained earnings in base currency. Balance-sheet accounts are never
    // touched, so their balances carry forward untouched.
    // Closing lines reverse each balance: an existing credit balance
    // (normally revenue) is debited and an existing debit balance
    // (normally expense) is credited, whichever side the balance sits on,
    // so every nominal account zeroes out.
    auto preview = co_await db->execSqlCoro(
        "WITH balances AS ("
        " SELECT l.account_id,l.organization_unit_id AS center_id,max(l.organization_unit_name) AS center_name,l.standard_account_type AS type,"
        " sum(l.base_debit_amount) AS deb,sum(l.base_credit_amount) AS cred"
        " FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id"
        " WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted'"
        " AND l.transaction_date<=$3::date AND l.standard_account_type IN (3,4)"
        " GROUP BY l.account_id,l.organization_unit_id,l.standard_account_type"
        " HAVING sum(l.base_debit_amount)<>sum(l.base_credit_amount)),"
        "lines AS (SELECT account_id,center_id,center_name,type,"
        " greatest(cred-deb,0) AS debit,greatest(deb-cred,0) AS credit"
        " FROM balances),"
        "totals AS (SELECT coalesce(sum(debit),0) AS td,coalesce(sum(credit),0) AS tc FROM lines)"
        "SELECT coalesce((SELECT jsonb_agg(jsonb_build_object('accountId',l.account_id,'accountNumber',a.account_number,"
        "'accountName',a.account_name,'accountType',l.type,'costCenterId',l.center_id,'costCenterName',l.center_name,'kind','nominal',"
        "'debit',l.debit::text,'credit',l.credit::text) ORDER BY a.account_number,a.account_name,l.center_id)"
        " FROM lines l JOIN gl_accounts a ON a.id=l.account_id AND a.tenant_id=$1::uuid AND a.accounting_unit_id=$2::uuid AND a.is_deleted=false),'[]'::jsonb) AS preview,"
        "(SELECT td::text FROM totals) AS total_debit,(SELECT tc::text FROM totals) AS total_credit,"
        "(SELECT (td-tc)::text FROM totals) AS difference",
        who.tenantId, unit, end);
    {
      Json::Value parsed;
      Json::Reader reader;
      if (!reader.parse(preview[0]["preview"].as<std::string>(), parsed))
        throw std::runtime_error("Invalid closing preview");
      c.preview = parsed;
    }
    const std::string diff = preview[0]["difference"].as<std::string>();
    if (!c.retainedAccount.isNull() &&
        (diff != "0" && diff != "0.000000" &&
         trimmed(diff).find_first_not_of("-0.") != std::string::npos)) {
      Json::Value line;
      line["accountId"] = c.retainedAccount["id"].asString();
      line["accountNumber"] =
          c.retainedAccount["accountNumber"].asString();
      line["accountName"] = c.retainedAccount["accountName"].asString();
      line["accountType"] = 2;
      line["costCenterId"] = Json::nullValue;
      line["costCenterName"] = Json::nullValue;
      line["kind"] = "retained_earnings";
      const bool profit = diff[0] != '-';
      const std::string amt = profit ? diff : diff.substr(1);
      line["debit"] = profit ? "0" : amt;
      line["credit"] = profit ? amt : "0";
      c.preview.append(line);
    }
    Json::Value extra;
    extra["totalDebit"] = preview[0]["total_debit"].as<std::string>();
    extra["totalCredit"] = preview[0]["total_credit"].as<std::string>();
    addCheck(c, "closing_entries_preview", "Closing entries previewed",
             "pass",
             c.preview.empty()
                 ? "No nominal balances remain to transfer; no closing "
                   "journal will be posted."
                 : "Transfer lines balance with the retained-earnings line "
                   "(debits " +
                       formatAmount(preview[0]["total_debit"].as<std::string>()) +
                       ", credits " +
                       formatAmount(preview[0]["total_credit"].as<std::string>()) +
                       " before the earnings line).",
             extra);
  }
  co_return c;
}

drogon::Task<dto::BaseApiResponse>
run(DbClientPtr db, std::string op, std::string periodId, std::string runId,
    std::string unit, Json::Value body, utils::AuditIdentity who) {
  const bool write = op != "listRuns" && op != "get";
  auto units = co_await db->execSqlCoro(
      "SELECT id,code,name,base_currency_id::text AS base_currency_id FROM "
      "core_accounting_units WHERE tenant_id=$1::uuid AND id=$2::uuid AND is_deleted=false "
      "AND is_active=true" +
          std::string(write ? " FOR UPDATE" : ""),
      who.tenantId, unit);
  if (units.empty())
    co_return fail("not_found", "Active accounting unit not found.");
  const std::string unitLabel =
      units[0]["code"].as<std::string>() + " · " +
      units[0]["name"].as<std::string>();
  const std::string baseCurrency = units[0]["base_currency_id"].as<std::string>();

  dto::BaseApiResponse result;

  if (op == "listRuns") {
    auto rows = co_await db->execSqlCoro(
        runSelection() + " ORDER BY r.started_at DESC,r.id",
        who.tenantId, unit, periodId);
    result.result["items"] = Json::arrayValue;
    for (const auto &row : rows) result.result["items"].append(decode(row));
    result.success = true;
    co_return result;
  }

  auto periodRows = co_await db->execSqlCoro(
      periodFields() + " AND id=$3::uuid" + std::string(write ? " FOR SHARE" : ""),
      who.tenantId, unit, periodId);
  if (periodRows.empty())
    co_return fail("not_found", "Accounting period not found.");
  const Json::Value period = decode(periodRows[0]);

  if (op == "start") {
    auto live = co_await db->execSqlCoro(
        runSelection() +
            " AND r.status IN ('preparing','ready') ORDER BY r.started_at DESC LIMIT 1 FOR UPDATE OF r",
        who.tenantId, unit, periodId);
    if (!live.empty()) {
      result.success = true;
      result.result = decode(live[0]);
      co_return result;
    }
    // Re-entering the wizard for an already-closed period shows the
    // completed run's evidence instead of starting a doomed new run.
    auto closed = co_await db->execSqlCoro(
        runSelection() +
            " AND r.status='closed' ORDER BY r.completed_at DESC LIMIT 1",
        who.tenantId, unit, periodId);
    if (!closed.empty()) {
      result.success = true;
      result.result = decode(closed[0]);
      co_return result;
    }
    auto computed =
        co_await compute(db, who, unit, period, "", unitLabel);
    auto inserted = co_await db->execSqlCoro(
        "INSERT INTO gl_period_close_runs(tenant_id,accounting_unit_id,period_id,status,checks,trial_balance,created_by_user_id,started_by_user_id) "
        "VALUES($1::uuid,$2::uuid,$3::uuid,'preparing',$4::jsonb,$5::jsonb,$6::uuid,$6::uuid) RETURNING id",
        who.tenantId, unit, periodId, Json::FastWriter().write(computed.checks),
        Json::FastWriter().write(computed.trial), who.userId);
    const std::string newId = inserted[0]["id"].as<std::string>();
    auto saved = co_await db->execSqlCoro(
        runSelection() + " AND r.id=$4::uuid", who.tenantId, unit, periodId, newId);
    result.success = true;
    result.result = decode(saved[0]);
    co_return result;
  }

  auto runRows = co_await db->execSqlCoro(
      runSelection() + " AND r.id=$4::uuid" +
          std::string(write ? " FOR UPDATE OF r" : ""),
      who.tenantId, unit, periodId, runId);
  if (runRows.empty())
    co_return fail("not_found", "Period close run not found.");
  Json::Value run = decode(runRows[0]);
  const std::string runStatus = run["status"].asString();

  if (op == "get") {
    result.success = true;
    result.result = run;
    co_return result;
  }

  if (op == "cancel") {
    if (runStatus != "preparing" && runStatus != "ready")
      co_return fail("conflict",
                     "Only a preparing or ready close run can be cancelled.");
    co_await db->execSqlCoro(
        "UPDATE gl_period_close_runs SET status='cancelled',version=version+1,"
        "last_modified_at=now(),last_modified_by_user_id=$4::uuid WHERE tenant_id=$1::uuid "
        "AND accounting_unit_id=$2::uuid AND period_id=$3::uuid AND id=$5::uuid AND is_deleted=false",
        who.tenantId, unit, periodId, who.userId, runId);
    auto saved = co_await db->execSqlCoro(
        runSelection() + " AND r.id=$4::uuid", who.tenantId, unit, periodId, runId);
    result.success = true;
    result.result = decode(saved[0]);
    co_return result;
  }

  if (op == "review") {
    if (runStatus != "preparing" && runStatus != "ready")
      co_return fail("conflict",
                     "This close run is no longer active. Start a new run.");
    std::string policy = body.isMember("policy") && body["policy"].isString()
                             ? body["policy"].asString()
                             : (run["policy"].isNull()
                                    ? std::string{}
                                    : run["policy"].asString());
    auto computed = co_await compute(db, who, unit, period, policy, unitLabel);
    const std::string status =
        (!policy.empty() && computed.blockers == 0) ? "ready" : "preparing";
    co_await db->execSqlCoro(
        "UPDATE gl_period_close_runs SET status=$4,policy=NULLIF($5,''),checks=$6::jsonb,"
        "trial_balance=$7::jsonb,closing_preview=$8::jsonb,next_period_id=NULLIF($9,'')::uuid,"
        "warnings_acknowledged=false,acknowledged_warning_keys='[]'::jsonb,version=version+1,"
        "last_modified_at=now(),last_modified_by_user_id=$10::uuid WHERE tenant_id=$1::uuid "
        "AND accounting_unit_id=$2::uuid AND period_id=$3::uuid AND id=$11::uuid AND is_deleted=false",
        who.tenantId, unit, periodId, status, policy,
        Json::FastWriter().write(computed.checks),
        Json::FastWriter().write(computed.trial),
        Json::FastWriter().write(computed.preview), computed.nextPeriodId,
        who.userId, runId);
    auto saved = co_await db->execSqlCoro(
        runSelection() + " AND r.id=$4::uuid", who.tenantId, unit, periodId, runId);
    result.success = true;
    result.result = decode(saved[0]);
    co_return result;
  }

  // execute: one transaction re-validates, posts any closing journal,
  // locks the period and completes the run. Any failure rolls back all.
  if (runStatus != "ready")
    co_return fail("conflict",
                   "This close run has not completed review. Refresh the "
                   "checks and choose a closing policy first.");
  if (period["version"] != body["periodVersion"])
    co_return fail("conflict",
                   "Period changed. Refresh before closing it.");
  if (period["status"].asString() != "open")
    co_return fail("conflict", "Only an open period can be closed.");
  const std::string policy = run["policy"].asString();
  const std::string reason = body["reason"].asString();
  auto computed = co_await compute(db, who, unit, period, policy, unitLabel);
  if (computed.blockers > 0)
    co_return fail("blocked",
                   "Pre-close checks now report blockers. Re-run the checks "
                   "in the wizard before closing.");
  Json::Value warningKeys = Json::arrayValue;
  for (const auto &chk : computed.checks)
    if (chk["status"].asString() == "warning")
      warningKeys.append(chk["key"].asString());
  if (!warningKeys.empty() && !body["warningsAcknowledged"].asBool())
    co_return fail("confirmation_required",
                   "Warnings remain. Acknowledge them as documented "
                   "exceptions before closing.");

  std::string batchId, batchNumber;
  if (policy == "transfer" && !computed.preview.empty()) {
    auto settings = co_await db->execSqlCoro(
        "SELECT * FROM core_system_numbers WHERE tenant_id=$1::uuid AND module_id=1 "
        "AND lower(key)='journal-batch-id' AND is_deleted=false",
        who.tenantId);
    if (settings.empty())
      co_return fail("validation_error",
                     "Configure the General Ledger system number "
                     "journal-batch-id before a year-end transfer.");
    const auto &config = settings[0];
    const auto systemNumberId = config["id"].as<std::string>();
    int64_t counter = co_await SystemNumberService::reserveUnitNumber(
        db.get(), who.tenantId, unit, systemNumberId, who.userId);
    co_await db->execSqlCoro(
        "LOCK TABLE gl_journal_batches IN SHARE ROW EXCLUSIVE MODE");
    while (true) {
      if (counter > 2147483647)
        co_return fail("conflict", "Journal system number is exhausted.");
      batchNumber = batchFormat(config, counter);
      auto used = co_await db->execSqlCoro(
          "SELECT id FROM gl_journal_batches WHERE tenant_id=$1::uuid AND "
          "accounting_unit_id=$2::uuid AND batch_number=$3::text LIMIT 1",
          who.tenantId, unit, batchNumber);
      if (used.empty()) break;
      ++counter;
    }
    co_await db->execSqlCoro(
        "UPDATE core_unit_system_counters SET last_no=GREATEST(last_no,$4::int),"
        "updated_at=now(),updated_by=$5::uuid WHERE tenant_id=$1::uuid AND "
        "accounting_unit_id=$2::uuid AND system_number_id=$3::uuid",
        who.tenantId, unit, systemNumberId, static_cast<int>(counter),
        who.userId);
    co_await db->execSqlCoro(
        "UPDATE core_system_numbers SET last_no=GREATEST(last_no,$2::bigint)::integer,"
        "last_modified_at=now(),last_modified_by_user_id=$3::uuid WHERE id=$1::uuid",
        systemNumberId, counter, who.userId);

    std::string totalDebit = "0", totalCredit = "0";
    auto totals = co_await db->execSqlCoro(
        "SELECT coalesce(sum((x->>'debit')::numeric),0)::text AS d,"
        "coalesce(sum((x->>'credit')::numeric),0)::text AS c FROM jsonb_array_elements($1::jsonb) x",
        Json::FastWriter().write(computed.preview));
    totalDebit = totals[0]["d"].as<std::string>();
    totalCredit = totals[0]["c"].as<std::string>();

    const std::string description =
        "Period closing entries — transfer nominal accounts to retained "
        "earnings (period " +
        std::to_string(period["period"].asInt()) + ")";
    auto currencies = co_await db->execSqlCoro(
        "SELECT code,name FROM core_currencies WHERE id=$1::uuid AND is_deleted=false "
        "AND is_active=true",
        baseCurrency);
    if (currencies.empty())
      co_return fail("database_error",
                     "The unit base currency is unavailable.");
    const std::string currencyCode = currencies[0]["code"].as<std::string>(),
                      currencyName = currencies[0]["name"].as<std::string>();

    auto inserted = co_await db->execSqlCoro(
        "INSERT INTO gl_journal_batches(tenant_id,accounting_unit_id,batch_number,"
        "transaction_source,batch_date,batch_description,total_debit,total_credit,"
        "status,period_id,posted_at,posted_by_user_id,created_by_user_id) "
        "VALUES($1::uuid,$2::uuid,$3::text,'period_close',$4::date,$5,$6::numeric,$7::numeric,"
        "'posted',$8::uuid,now(),$9::uuid,$9::uuid) RETURNING id",
        who.tenantId, unit, batchNumber, period["endDate"].asString(),
        description, totalDebit, totalCredit, periodId, who.userId);
    batchId = inserted[0]["id"].as<std::string>();

    auto accounts = co_await db->execSqlCoro(
        "SELECT id,account_name,standard_account_type FROM gl_accounts "
        "WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND is_deleted=false",
        who.tenantId, unit);
    std::map<std::string, Json::Value> accountMap;
    for (const auto &r : accounts) {
      Json::Value a;
      a["name"] = r["account_name"].as<std::string>();
      a["type"] = r["standard_account_type"].as<int>();
      accountMap[r["id"].as<std::string>()] = a;
    }

    int position = 0;
    for (const auto &line : computed.preview) {
      const std::string accountId = line["accountId"].asString();
      if (!accountMap.count(accountId))
        co_return fail("database_error",
                       "A closing-entry account is no longer available.");
      const bool retained = line["kind"].asString() == "retained_earnings";
      const std::string lineDescription =
          retained
              ? (line["debit"].asString() == "0" ||
                         trimmed(line["debit"].asString()).find_first_not_of(
                             "0.") == std::string::npos
                     ? "Net profit transferred to retained earnings"
                     : "Net loss transferred to retained earnings")
              : "Closing entry — nominal account transferred to retained "
                "earnings";
      ++position;
      // ($15::int)::smallint is required: Drogon binds Json::Int as binary
      // int4, while a bare $15 would be inferred as smallint (the column
      // type) and rejected with 'incorrect binary data format, parameter 15'.
      co_await db->execSqlCoro(
          "INSERT INTO gl_journal_lines(tenant_id,accounting_unit_id,journal_batch_id,"
          "account_id,account_name,organization_unit_id,organization_unit_name,"
          "description,debit_amount,credit_amount,base_debit_amount,base_credit_amount,"
          "transaction_date,is_multi_currency,currency_id,currency_name,currency_code,"
          "buy_rate,sell_rate,batch_date,standard_account_type,batch_number,"
          "line_number,created_by_user_id) VALUES($1::uuid,$2::uuid,$3::uuid,$4::uuid,$5,"
          "NULLIF($6,'')::uuid,NULLIF($7,''),$8,$9::numeric,$10::numeric,$9::numeric,"
          "$10::numeric,$11::date,false,$12::uuid,$13,$14,1,1,$11::date,($15::int)::smallint,$16,$17,$18::uuid)",
          who.tenantId, unit, batchId, accountId,
          accountMap[accountId]["name"].asString(),
          line["costCenterId"].isNull()
              ? std::string{}
              : line["costCenterId"].asString(),
          line["costCenterName"].isNull()
              ? std::string{}
              : line["costCenterName"].asString(),
          lineDescription, line["debit"].asString(),
          line["credit"].asString(), period["endDate"].asString(),
          baseCurrency, currencyName, currencyCode,
          accountMap[accountId]["type"].asInt(), batchNumber, position,
          who.userId);
    }

    // Mirror JournalService posting: cumulative balances and history snapshot.
    co_await db->execSqlCoro(
        "INSERT INTO gl_account_balances(tenant_id,accounting_unit_id,account_id,"
        "organization_unit_id,cost_center_id,currency_id,debit_balance,credit_balance,"
        "foreign_debit_balance,foreign_credit_balance,buy_rate,sell_rate) "
        "SELECT tenant_id,accounting_unit_id,account_id,NULL::uuid,organization_unit_id,"
        "currency_id,sum(base_debit_amount),sum(base_credit_amount),sum(debit_amount),"
        "sum(credit_amount),1,1 FROM gl_journal_lines WHERE tenant_id=$1::uuid "
        "AND accounting_unit_id=$2::uuid AND journal_batch_id=$3::uuid AND is_deleted=false "
        "GROUP BY tenant_id,accounting_unit_id,account_id,organization_unit_id,currency_id "
        "ON CONFLICT ON CONSTRAINT uq_gl_account_balances_dimensions DO UPDATE SET "
        "debit_balance=gl_account_balances.debit_balance+EXCLUDED.debit_balance,"
        "credit_balance=gl_account_balances.credit_balance+EXCLUDED.credit_balance,"
        "foreign_debit_balance=gl_account_balances.foreign_debit_balance+EXCLUDED.foreign_debit_balance,"
        "foreign_credit_balance=gl_account_balances.foreign_credit_balance+EXCLUDED.foreign_credit_balance,"
        "buy_rate=EXCLUDED.buy_rate,sell_rate=EXCLUDED.sell_rate,updated_at=now()",
        who.tenantId, unit, batchId);
    co_await db->execSqlCoro(
        "INSERT INTO gl_journal_history(tenant_id,accounting_unit_id,journal_batch_id,"
        "batch_number,batch_date,total_credit,total_debit,journal_details,captured_by_user_id,created_by_user_id) "
        "SELECT tenant_id,accounting_unit_id,id,batch_number,batch_date,total_credit,"
        "total_debit,coalesce((SELECT jsonb_agg(jsonb_build_object('accountId',l.account_id,"
        "'accountName',l.account_name,'debit',l.debit_amount::text,'credit',l.credit_amount::text,"
        "'baseDebit',l.base_debit_amount::text,'baseCredit',l.base_credit_amount::text) "
        "ORDER BY l.line_number) FROM gl_journal_lines l WHERE l.tenant_id=$1::uuid "
        "AND l.accounting_unit_id=$2::uuid AND l.journal_batch_id=$3::uuid AND l.is_deleted=false),'[]'::jsonb),"
        "$4::uuid,$4::uuid FROM gl_journal_batches WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid "
        "AND id=$3::uuid AND is_deleted=false",
        who.tenantId, unit, batchId, who.userId);
  }

  // Carry-forward verification: balances are cumulative posted
  // totals, so after a transfer the nominal accounts must read zero and the
  // trial balance through the period end must still balance.
  bool carryForwardVerified = false;
  {
    auto verify = co_await db->execSqlCoro(
        "SELECT (SELECT count(*) FROM (SELECT 1 FROM gl_journal_lines l "
        "JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id "
        "AND b.accounting_unit_id=l.accounting_unit_id WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid "
        "AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date "
        "AND l.standard_account_type IN (3,4) GROUP BY l.account_id,l.organization_unit_id "
        "HAVING sum(l.base_debit_amount)<>sum(l.base_credit_amount)) residual) AS residual_rows,"
        "(coalesce((SELECT sum(l.base_debit_amount) FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id "
        "AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid "
        "AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date),0)="
        " coalesce((SELECT sum(l.base_credit_amount) FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id "
        "AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid "
        "AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date),0)) AS balanced",
        who.tenantId, unit, period["endDate"].asString());
    const bool nominalZero =
        policy != "transfer" ||
        verify[0]["residual_rows"].as<uint64_t>() == 0;
    carryForwardVerified = nominalZero && verify[0]["balanced"].as<bool>();
    if (!carryForwardVerified)
      co_return fail("database_error",
                     "Carry-forward verification failed; the close was "
                     "rolled back. Review the ledger and retry.");
  }

  if (period["version"].asInt() == std::numeric_limits<int>::max())
    co_return fail("conflict", "Period version exhausted.");
  auto closedRows = co_await db->execSqlCoro(
      "UPDATE gl_accounting_periods SET status='closed',version=version+1,"
      "last_modified_at=now(),last_modified_by_user_id=$4::uuid,last_closed_at=now(),"
      "closed_by_user_id=$5::uuid,close_reason=$6 WHERE tenant_id=$1::uuid AND "
      "accounting_unit_id=$2::uuid AND id=$3::uuid AND is_deleted=false AND status='open' "
      "AND version=$7::int RETURNING id",
      who.tenantId, unit, periodId, who.userId, who.userId, reason,
      period["version"].asInt());
  if (closedRows.empty())
    co_return fail("conflict", "Period changed. Refresh before closing it.");
  co_await db->execSqlCoro(
      "INSERT INTO gl_accounting_period_events(tenant_id,accounting_unit_id,"
      "period_id,action,previous_status,new_status,version,reason,created_by_user_id) "
      "SELECT tenant_id,accounting_unit_id,id,'closed','open',status,version,$4,$5::uuid "
      "FROM gl_accounting_periods WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid "
      "AND id=$3::uuid AND is_deleted=false",
      who.tenantId, unit, periodId, reason, who.userId);

  co_await db->execSqlCoro(
      "UPDATE gl_period_close_runs SET status='closed',checks=$4::jsonb,"
      "trial_balance=$5::jsonb,closing_preview=$6::jsonb,"
      "closing_journal_batch_id=NULLIF($7,'')::uuid,next_period_id=NULLIF($8,'')::uuid,"
      "carry_forward_verified=$9,cutoff_confirmed=true,warnings_acknowledged=$10,"
      "acknowledged_warning_keys=$11::jsonb,reason=$12,completed_at=now(),"
      "completed_by_user_id=$13::uuid,version=version+1,last_modified_at=now(),"
      "last_modified_by_user_id=$13::uuid WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid "
      "AND period_id=$3::uuid AND id=$14::uuid AND is_deleted=false",
      who.tenantId, unit, periodId, Json::FastWriter().write(computed.checks),
      Json::FastWriter().write(computed.trial),
      Json::FastWriter().write(computed.preview), batchId,
      computed.nextPeriodId, carryForwardVerified,
      warningKeys.empty() ? true : body["warningsAcknowledged"].asBool(),
      Json::FastWriter().write(warningKeys), reason, who.userId, runId);
  (void)batchNumber;

  auto saved = co_await db->execSqlCoro(
      runSelection() + " AND r.id=$4::uuid", who.tenantId, unit, periodId, runId);
  result.success = true;
  result.result = decode(saved[0]);
  co_return result;
}

bool allowedFields(const Json::Value &body, std::initializer_list<const char *> allowed) {
  if (!body.isObject()) return false;
  for (const auto &k : body.getMemberNames()) {
    bool ok = false;
    for (const char *a : allowed) ok = ok || k == a;
    if (!ok) return false;
  }
  return body["accountingUnitId"].isString();
}

} // namespace

drogon::Task<dto::BaseApiResponse> PeriodClosingService::execute(
    std::string op, std::string periodId, std::string runId, std::string unit,
    Json::Value body, utils::AuditIdentity who) {
  if (!uuid(who.tenantId) || !uuid(who.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  const bool known = op == "start" || op == "listRuns" || op == "get" ||
                     op == "review" || op == "execute" || op == "cancel";
  if (!known) co_return fail("validation_error", "Invalid operation.");
  if (!uuid(unit) || !uuid(periodId) ||
      (op != "start" && op != "listRuns" && !uuid(runId)))
    co_return fail("validation_error",
                   "Valid unit, period and close-run IDs are required.");
  if (op == "start") {
    if (!allowedFields(body, {"accountingUnitId"}) ||
        body["accountingUnitId"].asString() != unit)
      co_return fail("validation_error",
                     "Unexpected close-run property. Scope is server-owned.");
  } else if (op == "review") {
    if (!allowedFields(body, {"accountingUnitId", "policy"}) ||
        body["accountingUnitId"].asString() != unit)
      co_return fail("validation_error",
                     "Unexpected close-run property. Scope is server-owned.");
    if (body.isMember("policy") &&
        (!body["policy"].isString() ||
         (body["policy"].asString() != "retain" &&
          body["policy"].asString() != "transfer")))
      co_return fail("validation_error",
                     "Policy must be 'retain' or 'transfer'.");
  } else if (op == "cancel") {
    if (!allowedFields(body, {"accountingUnitId"}) ||
        body["accountingUnitId"].asString() != unit)
      co_return fail("validation_error",
                     "Unexpected close-run property. Scope is server-owned.");
  } else if (op == "execute") {
    if (!allowedFields(body,
                       {"accountingUnitId", "periodVersion", "reason",
                        "cutoffConfirmed", "warningsAcknowledged"}) ||
        body["accountingUnitId"].asString() != unit)
      co_return fail("validation_error",
                     "Unexpected close-run property. Scope is server-owned.");
    const std::string reason =
        body["reason"].isString() ? trimmed(body["reason"].asString()) : "";
    if (!body["periodVersion"].isInt() || body["periodVersion"].asInt() < 1 ||
        reason.empty() || reason.size() > 500 ||
        reason.find('\0') != std::string::npos)
      co_return fail("validation_error",
                     "Provide the current period version and a reason of "
                     "1–500 bytes.");
    body["reason"] = reason;
    if (!body["cutoffConfirmed"].isBool() ||
        !body["warningsAcknowledged"].isBool())
      co_return fail("validation_error",
                     "Confirm cut-off and warning acknowledgement explicitly.");
    if (!body["cutoffConfirmed"].asBool())
      co_return fail("validation_error",
                     "Confirm that transaction cut-off is complete before "
                     "closing.");
  }
  try {
    auto db = drogon::app().getDbClient();
    auto ready = co_await db->execSqlCoro(
        "SELECT EXISTS(SELECT 1 FROM pg_attribute WHERE "
        "attrelid=to_regclass('gl_accounting_periods') AND attname='version' "
        "AND NOT attisdropped) AND to_regclass('gl_accounting_period_events') "
        "IS NOT NULL AND to_regclass('gl_period_close_runs') IS NOT NULL AS ready");
    if (ready.empty() || !ready[0]["ready"].as<bool>())
      co_return fail("schema_not_ready",
                     "Apply migration 054_gl_period_closing_runs.sql before "
                     "using the guided period close.");
    if (op == "listRuns" || op == "get")
      co_return co_await run(db, op, periodId, runId, unit, body, who);
    auto tx = co_await db->newTransactionCoro();
    dto::BaseApiResponse result;
    try {
      result = co_await run(tx, op, periodId, runId, unit, body, who);
    } catch (...) {
      tx->rollback();
      throw;
    }
    if (!result.success) {
      tx->rollback();
      co_return result;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error",
                     "Period-close transaction could not be committed.");
    co_return result;
  } catch (const UniqueViolation &) {
    co_return fail("conflict",
                   "A live close run already exists for this period, or the "
                   "closing journal number is already in use. Refresh and "
                   "retry.");
  } catch (const std::invalid_argument &) {
    co_return fail("validation_error",
                   "Check journal-batch-id numbering tokens, padding and "
                   "maximum formatted length (40 bytes).");
  } catch (const std::exception &) {
    co_return fail("database_error",
                   "Period closing service unavailable.");
  }
}
} // namespace business_desk::domain_services
