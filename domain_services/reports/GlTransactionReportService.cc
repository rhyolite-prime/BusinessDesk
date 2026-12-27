#include "GlTransactionReportService.h"
#include <chrono>
#include <optional>
#include <regex>
#include <stdexcept>
#include <vector>

namespace business_desk::domain_services {
namespace {

using Columns = std::vector<std::string>;

dto::BaseApiResponse fail(const char* code, const char* message) {
    dto::BaseApiResponse r;
    r.error["code"] = code;
    r.error["message"] = message;
    return r;
}

bool uuid(const std::string& value) {
    return std::regex_match(value, std::regex("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$"));
}

bool date(const std::string& value) {
    if (!std::regex_match(value, std::regex("^[0-9]{4}-[0-9]{2}-[0-9]{2}$"))) return false;
    auto y = std::stoi(value.substr(0, 4));
    auto m = std::stoi(value.substr(5, 2));
    auto d = std::stoi(value.substr(8, 2));
    return y >= 1900 && y <= 2999 &&
           std::chrono::year_month_day{std::chrono::year{y}, std::chrono::month{unsigned(m)}, std::chrono::day{unsigned(d)}}.ok();
}

drogon::Task<dto::BaseApiResponse> authorize(std::string unit, utils::AuditIdentity who) {
    auto db = drogon::app().getDbClient();
    auto users = co_await db->execSqlCoro(
        "SELECT id FROM users WHERE id=$1 AND tenant_id=$2 AND is_deleted=false AND is_active=true AND is_locked_out=false",
        who.userId, who.tenantId);
    if (users.empty()) co_return fail("forbidden", "Active tenant user required.");
    auto units = co_await db->execSqlCoro(
        "SELECT id FROM core_accounting_units WHERE tenant_id=$1 AND id=$2 AND is_deleted=false AND is_active=true",
        who.tenantId, unit);
    if (units.empty()) co_return fail("not_found", "Active accounting unit not found.");
    dto::BaseApiResponse allowed;
    allowed.success = true;
    co_return allowed;
}

// ---------------------------------------------------------------------------
// Report plans: which SQL shape each option/sub-type uses, the columns the
// browser should lay out, and which filters the option offers.
// ---------------------------------------------------------------------------

enum class Kind {
    Ledger,               // per-account ledger (also the Bank Account Register)
    BatchLines,           // lines grouped by batch
    BatchTotals,          // one row per batch: totals and difference
    Daily,                // lines grouped by transaction date
    WithoutBatch,         // posted lines with a blank batch number
    UnmatchedOrgUnits,    // lines whose org unit is not an active cost center
    OrgUnitBalance,       // org units whose debits and credits differ
    UnbalancedBatches     // batches whose debits and credits differ (by batch date)
};

struct Plan {
    Kind kind = Kind::Ledger;
    std::string title;
    bool balances = false;   // opening and ending balances per account
    bool monthly = false;    // monthly summary instead of transaction rows
    bool bank = false;       // bank register layout (withdrawal / deposit)
    bool byMonth = false;    // unbalanced batches grouped by batch-date month
    bool usesAccount = false;
    bool usesBatch = false;
    bool usesCenter = false;
    bool usesCurrency = false;
    Columns columns;
};

const Columns kLedgerI{"date", "batchNumber", "source", "reference", "description", "orgUnit", "debit", "credit", "balance"};
const Columns kLedgerII{"date", "batchNumber", "orgUnit", "credit", "debit", "source", "reference", "description", "balance"};
const Columns kLedgerIII{"date", "batchNumber", "credit", "debit", "source", "reference", "description", "balance"};
const Columns kLedgerNoBalance{"date", "batchNumber", "orgUnit", "credit", "debit", "source", "reference", "description"};
const Columns kLedgerMonthly{"month", "debit", "credit", "endingBalance"};
const Columns kBankRegister{"date", "batchNumber", "cheque", "reference", "description", "withdrawal", "deposit", "balance"};
const Columns kBatchLines{"date", "accountNumber", "accountName", "credit", "debit", "source", "reference", "description", "orgUnit"};
const Columns kBatchTotals{"batchDate", "batchNumber", "journalDate", "credit", "debit", "difference"};
const Columns kDaily{"batchNumber", "accountNumber", "accountName", "debit", "credit", "source", "reference", "description", "orgUnit"};
const Columns kWithoutBatch{"date", "accountNumber", "accountName", "credit", "debit", "source", "reference", "description", "orgUnit"};
const Columns kUnmatched{"batchNumber", "batchDate", "date", "accountNumber", "orgUnit", "debit", "credit", "reference", "description"};
const Columns kOrgUnits{"orgUnit", "totalDebit", "totalCredit", "difference"};
const Columns kUnbalancedBatches{"batchNumber", "batchDate", "journalDate", "source", "debit", "credit", "difference"};

std::optional<Plan> planFor(const std::string& option, const std::string& subtype) {
    Plan p;
    const bool hasSubtype = !subtype.empty();

    if (option == "account-ledger") {
        p.kind = Kind::Ledger;
        p.balances = true;
        p.usesAccount = p.usesBatch = p.usesCenter = p.usesCurrency = true;
        if (subtype == "I") { p.title = "Period Ledger — Debit | Credit, Running Balance"; p.columns = kLedgerI; }
        else if (subtype == "II") { p.title = "Full History by Year — Credit | Debit, With Org. Unit"; p.columns = kLedgerII; }
        else if (subtype == "III") { p.title = "Full History by Year — Credit | Debit"; p.columns = kLedgerIII; }
        else if (subtype == "IV") { p.title = "Monthly Summary — Debit, Credit & Balance per Month"; p.monthly = true; p.columns = kLedgerMonthly; }
        else return std::nullopt;
        return p;
    }
    if (option == "account-ledger-prior") {
        p.kind = Kind::Ledger;
        p.balances = true;
        p.usesAccount = p.usesBatch = p.usesCenter = p.usesCurrency = true;
        if (subtype == "I") { p.title = "Prior Year Ledger — With Org. Unit"; p.columns = kLedgerI; }
        else if (subtype == "II") { p.title = "Prior Year Ledger — Credit | Debit, Ending Balance"; p.columns = kLedgerIII; }
        else return std::nullopt;
        return p;
    }
    if (option == "account-ledger-all") {
        p.kind = Kind::Ledger;
        p.balances = true;
        p.usesAccount = p.usesBatch = p.usesCenter = p.usesCurrency = true;
        if (subtype == "I") { p.title = "All Accounts — Opening & Ending Balances, With Org. Unit"; p.columns = kLedgerII; }
        else if (subtype == "II") { p.title = "All Accounts — Ending Balance Column"; p.columns = kLedgerIII; }
        else return std::nullopt;
        return p;
    }
    if (option == "account-ledger-no-balance") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::Ledger;
        p.balances = false;
        p.usesAccount = p.usesBatch = p.usesCenter = p.usesCurrency = true;
        p.columns = kLedgerNoBalance;
        return p;
    }
    if (option == "batch-transactions") {
        p.usesAccount = p.usesBatch = p.usesCenter = true;
        if (subtype == "I") { p.kind = Kind::BatchLines; p.title = "Batch Lines by G/L Account"; p.columns = kBatchLines; }
        else if (subtype == "II") { p.kind = Kind::BatchTotals; p.title = "Batch Totals & Differences"; p.columns = kBatchTotals; }
        else return std::nullopt;
        return p;
    }
    if (option == "daily-journal") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::Daily;
        p.usesCenter = true;
        p.columns = kDaily;
        return p;
    }
    if (option == "transactions-without-batch") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::WithoutBatch;
        p.columns = kWithoutBatch;
        return p;
    }
    if (option == "unmatched-org-units") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::UnmatchedOrgUnits;
        p.columns = kUnmatched;
        return p;
    }
    if (option == "unbalanced-org-units") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::OrgUnitBalance;
        p.columns = kOrgUnits;
        return p;
    }
    if (option == "unbalanced-batches") {
        p.kind = Kind::UnbalancedBatches;
        if (subtype == "I") { p.title = "Out-of-Balance Batches — Debit − Credit"; p.byMonth = false; }
        else if (subtype == "II") { p.title = "Batch Differences by Month"; p.byMonth = true; }
        else return std::nullopt;
        p.columns = kUnbalancedBatches;
        return p;
    }
    if (option == "bank-register") {
        if (hasSubtype) return std::nullopt;
        p.kind = Kind::Ledger;
        p.balances = true;
        p.bank = true;
        p.usesCenter = true;
        p.columns = kBankRegister;
        return p;
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// SQL. Only the fixed fragments below are concatenated. Every user value is a
// bound parameter, so nothing from the request is ever spliced into the text.
//
// Bound parameters for the shared prefix:
//   $1 tenant  $2 accounting unit  $3 start date  $4 end date
//   $5 account ('' = all)  $6 batch number ('' = all)
//   $7 org unit ('' = all, 'unassigned', or a cost-center UUID)
//   $8 local currency lines  $9 foreign currency lines
// ---------------------------------------------------------------------------

const char* const kUnitCte = R"SQL(unit AS (
 SELECT u.id,u.name,c.code AS base_code,COALESCE(p.company_name,'') AS company_name,COALESCE(p.display_decimals,2) AS decimals
 FROM core_accounting_units u JOIN core_currencies c ON c.id=u.base_currency_id AND c.is_deleted=false
 LEFT JOIN core_company_profiles p ON p.tenant_id=u.tenant_id AND p.is_deleted=false
 WHERE u.tenant_id=$1::uuid AND u.id=$2::uuid AND u.is_deleted=false AND u.is_active=true
))SQL";

// Posted, live lines dated up to the end date, with the filters the option offers.
// `lines` is the full history to the end date; `inscope` is the report window.
std::string prefixSql() {
    return std::string("WITH ") + kUnitCte + R"SQL(,
params AS (
 SELECT $3::text::date AS start_date,$4::text::date AS end_date,NULLIF($5::text,'')::uuid AS account_id,
  NULLIF($6::text,'') AS batch_no,NULLIF($7::text,'') AS center_filter,$8::boolean AS local_on,$9::boolean AS foreign_on
),
lines AS MATERIALIZED (
 SELECT l.id,l.line_number,l.account_id,l.account_name,a.account_number,
  l.organization_unit_id AS ou_id,l.organization_unit_name AS ou_name,l.description,l.reference_number AS reference,
  l.cheque_number AS cheque,l.transaction_date AS day,l.base_debit_amount AS debit,l.base_credit_amount AS credit,
  b.id AS batch_id,b.batch_number,b.batch_date,b.transaction_source AS source
 FROM gl_journal_lines l
 JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id
 LEFT JOIN gl_accounts a ON a.id=l.account_id AND a.tenant_id=l.tenant_id AND a.accounting_unit_id=l.accounting_unit_id
 CROSS JOIN unit CROSS JOIN params p
 WHERE l.tenant_id=$1::uuid AND l.accounting_unit_id=$2::uuid AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted'
  AND lower(btrim(b.transaction_source)) IN ('gl','general_journal','general')
  AND l.transaction_date<=p.end_date
  AND (p.account_id IS NULL OR l.account_id=p.account_id)
  AND (p.batch_no IS NULL OR b.batch_number=p.batch_no)
  AND (p.center_filter IS NULL OR (p.center_filter='unassigned' AND l.organization_unit_id IS NULL)
       OR l.organization_unit_id=NULLIF(p.center_filter,'unassigned')::uuid)
  AND ((p.local_on AND (COALESCE(l.currency_code,'')='' OR l.currency_code=unit.base_code))
       OR (p.foreign_on AND COALESCE(l.currency_code,'')<>'' AND l.currency_code<>unit.base_code))
),
inscope AS (SELECT x.* FROM lines x CROSS JOIN params p WHERE x.day>=p.start_date))SQL";
}

// Header fields shared by every report (start/end are passed in per statement).
std::string headerSql(const std::string& start, const std::string& end) {
    return "'unitName',unit.name,'currencyCode',unit.base_code,'companyName',unit.company_name,'decimals',unit.decimals,"
           "'startDate'," + start + ",'endDate'," + end + ",'generatedAt',now()";
}

std::string ledgerSql(const Plan& p) {
    const bool bal = p.balances;
    const bool mon = p.monthly;
    const bool bank = p.bank;
    std::string sql = prefixSql();

    sql += ",\nopening AS (SELECT x.account_id,sum(x.debit-x.credit) AS amount FROM lines x CROSS JOIN params p"
           " WHERE x.day<p.start_date GROUP BY x.account_id)";
    sql += ",\nacct_totals AS (SELECT x.account_id,sum(x.debit) AS debit,sum(x.credit) AS credit FROM inscope x GROUP BY x.account_id)";

    sql += ",\naccts AS (SELECT a.id,a.account_number,a.account_name FROM gl_accounts a CROSS JOIN params p"
           " WHERE a.tenant_id=$1::uuid AND a.accounting_unit_id=$2::uuid AND a.is_deleted=false AND ";
    if (bank) {
        sql += "a.id IN (SELECT ba.account_id FROM gl_bank_accounts ba WHERE ba.tenant_id=$1::uuid"
               " AND ba.accounting_unit_id=$2::uuid AND ba.is_deleted=false)";
    } else {
        sql += "(a.id=p.account_id OR a.id IN (SELECT x.account_id FROM inscope x)";
        if (bal) sql += " OR a.id IN (SELECT o.account_id FROM opening o WHERE o.amount<>0)";
        sql += ")";
    }
    sql += ")";

    if (mon) {
        sql += ",\nmonthly AS (SELECT m.account_id,m.ym,m.debit,m.credit,"
               "COALESCE(o.amount,0)+sum(m.debit-m.credit) OVER (PARTITION BY m.account_id ORDER BY m.ym) AS ending"
               " FROM (SELECT x.account_id,to_char(x.day,'YYYY-MM') AS ym,sum(x.debit) AS debit,sum(x.credit) AS credit"
               " FROM inscope x GROUP BY x.account_id,to_char(x.day,'YYYY-MM')) m"
               " LEFT JOIN opening o ON o.account_id=m.account_id)";
        sql += ",\nrows_by_account AS (SELECT m.account_id,jsonb_agg(jsonb_build_object('month',m.ym,"
               "'debit',m.debit::text,'credit',m.credit::text,'endingBalance',m.ending::text) ORDER BY m.ym) AS row_json"
               " FROM monthly m GROUP BY m.account_id)";
    } else {
        std::string fields;
        if (bank)
            fields = "'date',d.day,'batchNumber',d.batch_number,'cheque',d.cheque,'reference',d.reference,"
                     "'description',d.description,'withdrawal',d.credit::text,'deposit',d.debit::text";
        else
            fields = "'date',d.day,'batchNumber',d.batch_number,'source',d.source,'reference',d.reference,"
                     "'description',d.description,'orgUnit',d.ou_name,'debit',d.debit::text,'credit',d.credit::text";
        if (bal) fields += ",'balance',d.balance::text";
        sql += ",\ndetail AS (SELECT x.account_id,x.day,x.batch_number,x.line_number,x.id,x.source,x.reference,x.cheque,"
               "x.description,x.ou_name,x.debit,x.credit,"
               "COALESCE(o.amount,0)+sum(x.debit-x.credit) OVER (PARTITION BY x.account_id"
               " ORDER BY x.day,x.batch_number,x.line_number,x.id) AS balance"
               " FROM inscope x LEFT JOIN opening o ON o.account_id=x.account_id)";
        sql += ",\nrows_by_account AS (SELECT d.account_id,jsonb_agg(jsonb_build_object(" + fields +
               ") ORDER BY d.day,d.batch_number,d.line_number,d.id) AS row_json FROM detail d GROUP BY d.account_id)";
    }

    sql += "\nSELECT jsonb_build_object(" + headerSql("(SELECT start_date FROM params)", "(SELECT end_date FROM params)") +
           ",'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('accountId',a.id,'accountNumber',a.account_number,"
           "'accountName',a.account_name,";
    if (bank)
        sql += "'bankAccounts',(SELECT COALESCE(jsonb_agg(jsonb_build_object('bankName',ba.bank_name,"
               "'branch',ba.bank_branch_name,'accountNumber',ba.account_number) ORDER BY ba.account_number),'[]'::jsonb)"
               " FROM gl_bank_accounts ba WHERE ba.account_id=a.id AND ba.tenant_id=$1::uuid"
               " AND ba.accounting_unit_id=$2::uuid AND ba.is_deleted=false),";
    sql += "'openingBalance',";
    sql += bal ? "COALESCE(o.amount,0)::text" : "NULL::text";
    sql += ",'totalDebit',COALESCE(t.debit,0)::text,'totalCredit',COALESCE(t.credit,0)::text,'endingBalance',";
    sql += bal ? "(COALESCE(o.amount,0)+COALESCE(t.debit,0)-COALESCE(t.credit,0))::text" : "NULL::text";
    sql += ",'rows',COALESCE(r.row_json,'[]'::jsonb))"
           " ORDER BY a.account_number,a.id)"
           " FROM accts a LEFT JOIN acct_totals t ON t.account_id=a.id"
           " LEFT JOIN opening o ON o.account_id=a.id"
           " LEFT JOIN rows_by_account r ON r.account_id=a.id),'[]'::jsonb))::text AS report FROM unit";
    return sql;
}

// One group per batch in `source`; `rowsExpr` builds that batch's rows.
std::string batchGroupsSql(const std::string& source, const std::string& rowsExpr) {
    return ",\nbatches AS (SELECT x.batch_id,x.batch_number,min(x.batch_date) AS batch_date,min(x.day) AS journal_date,"
           "sum(x.debit) AS debit,sum(x.credit) AS credit," + rowsExpr + " AS row_json FROM " + source +
           " x GROUP BY x.batch_id,x.batch_number)";
}

const char* const kBatchFinal =
    "\nSELECT jsonb_build_object(%HEADER%,'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('batchId',b.batch_id,"
    "'batchNumber',b.batch_number,'batchDate',b.batch_date,'journalDate',b.journal_date,'totalDebit',b.debit::text,"
    "'totalCredit',b.credit::text,'difference',(b.debit-b.credit)::text,'rows',COALESCE(b.row_json,'[]'::jsonb))"
    " ORDER BY b.batch_date,b.batch_number,b.batch_id) FROM batches b),'[]'::jsonb))::text AS report FROM unit";

std::string withHeader(std::string finalSql) {
    const auto at = finalSql.find("%HEADER%");
    finalSql.replace(at, 8, headerSql("(SELECT start_date FROM params)", "(SELECT end_date FROM params)"));
    return finalSql;
}

std::string batchLinesSql(bool withLines) {
    const std::string rows = withLines
        ? "jsonb_agg(jsonb_build_object('date',x.day,'accountNumber',x.account_number,'accountName',x.account_name,"
          "'source',x.source,'reference',x.reference,'description',x.description,'orgUnit',x.ou_name,"
          "'debit',x.debit::text,'credit',x.credit::text) ORDER BY x.day,x.line_number,x.id)"
        : "'[]'::jsonb";
    return prefixSql() + batchGroupsSql("inscope", rows) + withHeader(kBatchFinal);
}

std::string unmatchedSql() {
    const std::string rows =
        "jsonb_agg(jsonb_build_object('date',x.day,'accountNumber',x.account_number,'orgUnitId',x.ou_id,"
        "'orgUnit',x.ou_name,'debit',x.debit::text,'credit',x.credit::text,'reference',x.reference,"
        "'description',x.description) ORDER BY x.day,x.line_number,x.id)";
    return prefixSql()
        + ",\nunmatched AS (SELECT x.* FROM inscope x WHERE x.ou_id IS NOT NULL AND NOT EXISTS"
          " (SELECT 1 FROM core_cost_centers c WHERE c.tenant_id=$1::uuid AND c.id=x.ou_id AND c.is_deleted=false))"
        + batchGroupsSql("unmatched", rows) + withHeader(kBatchFinal);
}

std::string dailySql() {
    return prefixSql()
        + ",\ndays AS (SELECT x.day,sum(x.debit) AS debit,sum(x.credit) AS credit,"
          "jsonb_agg(jsonb_build_object('batchNumber',x.batch_number,'accountNumber',x.account_number,"
          "'accountName',x.account_name,'debit',x.debit::text,'credit',x.credit::text,'source',x.source,"
          "'reference',x.reference,'description',x.description,'orgUnit',x.ou_name)"
          " ORDER BY x.batch_number,x.line_number,x.id) AS row_json FROM inscope x GROUP BY x.day)"
          "\nSELECT jsonb_build_object(" + headerSql("(SELECT start_date FROM params)", "(SELECT end_date FROM params)") +
          ",'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('date',d.day,'totalDebit',d.debit::text,"
          "'totalCredit',d.credit::text,'rows',d.row_json) ORDER BY d.day) FROM days d),'[]'::jsonb))::text AS report"
          " FROM unit";
}

std::string withoutBatchSql() {
    return prefixSql()
        + ",\nnobatch AS (SELECT x.* FROM inscope x WHERE btrim(x.batch_number)='')"
          "\nSELECT jsonb_build_object(" + headerSql("(SELECT start_date FROM params)", "(SELECT end_date FROM params)") +
          ",'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('title','Transactions without batch numbers',"
          "'totalDebit',g.debit::text,'totalCredit',g.credit::text,'rows',g.row_json)) FROM ("
          "SELECT COALESCE(sum(x.debit),0) AS debit,COALESCE(sum(x.credit),0) AS credit,"
          "COALESCE(jsonb_agg(jsonb_build_object('date',x.day,'accountNumber',x.account_number,"
          "'accountName',x.account_name,'source',x.source,'reference',x.reference,'description',x.description,"
          "'orgUnit',x.ou_name,'debit',x.debit::text,'credit',x.credit::text) ORDER BY x.day,x.line_number,x.id),"
          "'[]'::jsonb) AS row_json FROM nobatch x) g),'[]'::jsonb))::text AS report FROM unit";
}

std::string orgUnitBalanceSql() {
    return prefixSql()
        + ",\nous AS (SELECT x.ou_id,COALESCE(min(x.ou_name),CASE WHEN x.ou_id IS NULL THEN 'Unassigned'"
          " ELSE 'Unnamed org. unit' END) AS name,sum(x.debit) AS debit,sum(x.credit) AS credit"
          " FROM inscope x GROUP BY x.ou_id HAVING sum(x.debit)<>sum(x.credit))"
          "\nSELECT jsonb_build_object(" + headerSql("(SELECT start_date FROM params)", "(SELECT end_date FROM params)") +
          ",'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('orgUnitId',o.ou_id,'orgUnit',o.name,"
          "'totalDebit',o.debit::text,'totalCredit',o.credit::text,'difference',(o.debit-o.credit)::text)"
          " ORDER BY o.name,o.ou_id) FROM ous o),'[]'::jsonb))::text AS report FROM unit";
}

// Batches are judged on all of their posted lines, dated by batch date. Only
// the unit and the two dates are bound here.
std::string unbalancedBatchesSql(bool byMonth) {
    const std::string key = byMonth ? "to_char(b.batch_date,'YYYY-MM')" : "'all'";
    const std::string title = byMonth ? "'Batch differences — '||to_char(b.batch_date,'YYYY-MM')" : "'Unbalanced batches'";
    const std::string header = headerSql("$3::text", "$4::text");
    return std::string("WITH ") + kUnitCte +
        R"SQL(,
batches AS (
 SELECT b.id AS batch_id,b.batch_number,b.batch_date,b.transaction_source AS source,min(l.transaction_date) AS journal_date,
  sum(l.base_debit_amount) AS debit,sum(l.base_credit_amount) AS credit
 FROM gl_journal_batches b
 JOIN gl_journal_lines l ON l.journal_batch_id=b.id AND l.tenant_id=b.tenant_id AND l.accounting_unit_id=b.accounting_unit_id AND l.is_deleted=false
 CROSS JOIN unit
 WHERE b.tenant_id=$1::uuid AND b.accounting_unit_id=$2::uuid AND b.is_deleted=false AND b.status='posted'
  AND lower(btrim(b.transaction_source)) IN ('gl','general_journal','general')
  AND b.batch_date BETWEEN $3::text::date AND $4::text::date
 GROUP BY b.id,b.batch_number,b.batch_date,b.transaction_source
 HAVING sum(l.base_debit_amount)<>sum(l.base_credit_amount)
))SQL" +
        ",\ngroups AS (SELECT k.gkey,max(k.gtitle) AS gtitle,sum(k.debit) AS debit,sum(k.credit) AS credit,"
        "jsonb_agg(jsonb_build_object('batchNumber',k.batch_number,'batchDate',k.batch_date,'journalDate',k.journal_date,"
        "'source',k.source,'debit',k.debit::text,'credit',k.credit::text,'difference',(k.debit-k.credit)::text)"
        " ORDER BY k.batch_date,k.batch_number,k.batch_id) AS row_json"
        " FROM (SELECT b.*," + key + " AS gkey," + title + " AS gtitle FROM batches b) k GROUP BY k.gkey)"
        "\nSELECT jsonb_build_object(" + header +
        ",'groups',COALESCE((SELECT jsonb_agg(jsonb_build_object('title',g.gtitle,'totalDebit',g.debit::text,"
        "'totalCredit',g.credit::text,'difference',(g.debit-g.credit)::text,'rows',g.row_json) ORDER BY g.gkey)"
        " FROM groups g),'[]'::jsonb))::text AS report FROM unit";
}

std::string sqlFor(const Plan& p) {
    switch (p.kind) {
        case Kind::Ledger: return ledgerSql(p);
        case Kind::BatchLines: return batchLinesSql(true);
        case Kind::BatchTotals: return batchLinesSql(false);
        case Kind::Daily: return dailySql();
        case Kind::WithoutBatch: return withoutBatchSql();
        case Kind::UnmatchedOrgUnits: return unmatchedSql();
        case Kind::OrgUnitBalance: return orgUnitBalanceSql();
        case Kind::UnbalancedBatches: return unbalancedBatchesSql(p.byMonth);
    }
    return {};
}

} // namespace

drogon::Task<dto::BaseApiResponse> GlTransactionReportService::generate(Query query, utils::AuditIdentity who) {
    if (!uuid(who.tenantId) || !uuid(who.userId))
        co_return fail("unauthorized", "Tenant authentication required.");

    const auto plan = planFor(query.option, query.subtype);
    if (!plan) co_return fail("validation_error", "Unknown GL transaction report option or sub-type.");
    if (!uuid(query.unit) || !date(query.startDate) || !date(query.endDate) || query.startDate > query.endDate)
        co_return fail("validation_error", "Select an accounting unit and a valid start and end date.");
    if (!query.account.empty() && !uuid(query.account))
        co_return fail("validation_error", "Select a valid account.");
    if (!query.costCenter.empty() && query.costCenter != "unassigned" && !uuid(query.costCenter))
        co_return fail("validation_error", "Select a valid org. unit.");
    if (query.batchNo.size() > 40)
        co_return fail("validation_error", "Enter a valid batch number.");

    // Only the filters an option offers apply, so a value sent for another
    // report cannot silently narrow this one.
    if (!plan->usesAccount) query.account.clear();
    if (!plan->usesBatch) query.batchNo.clear();
    if (!plan->usesCenter) query.costCenter.clear();
    if (!plan->usesCurrency) {
        query.localTransactions = true;
        query.foreignTransactions = true;
    } else if (!query.localTransactions && !query.foreignTransactions) {
        co_return fail("validation_error", "Select local currency, foreign currency or both transactions.");
    }

    try {
        auto db = drogon::app().getDbClient();
        auto access = co_await authorize(query.unit, who);
        if (!access.success) co_return access;

        const std::string sql = sqlFor(*plan);
        // One statement per report, so every section sees the same ledger.
        auto rows = plan->kind == Kind::UnbalancedBatches
            ? co_await db->execSqlCoro(sql, who.tenantId, query.unit, query.startDate, query.endDate)
            : co_await db->execSqlCoro(sql, who.tenantId, query.unit, query.startDate, query.endDate, query.account,
                                       query.batchNo, query.costCenter, query.localTransactions, query.foreignTransactions);
        if (rows.empty()) co_return fail("not_found", "Unit or base currency unavailable.");

        Json::Value report;
        Json::Reader reader;
        if (!reader.parse(rows[0]["report"].as<std::string>(), report))
            throw std::runtime_error("Invalid GL transaction report");
        report["accountingUnitId"] = query.unit;
        report["option"] = query.option;
        report["subtype"] = query.subtype;
        report["title"] = plan->title;
        Json::Value columns(Json::arrayValue);
        for (const auto& column : plan->columns) columns.append(column);
        report["columns"] = columns;

        dto::BaseApiResponse result;
        result.success = true;
        result.result = report;
        co_return result;
    } catch (const std::exception&) {
        co_return fail("database_error", "GL transaction report service unavailable. Verify ledger prerequisites.");
    }
}

}
