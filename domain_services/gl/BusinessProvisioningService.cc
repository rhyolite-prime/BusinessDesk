#include "BusinessProvisioningService.h"
#include <algorithm>
#include <regex>
#include <utility>
#include <vector>

namespace business_desk::domain_services {
namespace {
using drogon::orm::DbClientPtr;

dto::BaseApiResponse fail(const char *code, const std::string &message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}
bool uuid(const std::string &s) {
  static const std::regex p(
      "^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$");
  return std::regex_match(s, p) && s != "00000000-0000-0000-0000-000000000000";
}

// ---- Clone -----------------------------------------------------------------
// A temporary old→new id map lives for the duration of the caller's
// transaction; every cloned reference is remapped through it, and references
// that no longer resolve become NULL rather than leaking across businesses.

drogon::Task<dto::BaseApiResponse> cloneChart(
    DbClientPtr db, const std::string &tenantId,
    const std::string &sourceUnitId, const std::string &newUnitId,
    const std::string &userId) {
  const auto source = co_await db->execSqlCoro(
      "SELECT id FROM core_accounting_units WHERE tenant_id=$1 AND id=$2 AND "
      "is_deleted=false",
      tenantId, sourceUnitId);
  if (source.empty())
    co_return fail("validation_error",
                   "The source business was not found in this tenant.");
  co_await db->execSqlCoro(
      "CREATE TEMP TABLE provision_clone_map (kind text, old_id uuid, "
      "new_id uuid) ON COMMIT DROP");

  struct Step {
    const char *kind;
    const char *table;
    const char *insertColumns;
    const char *selectList;
    const char *joins;
    const char *condition;
  };
  const Step steps[] = {
      {"group", "gl_account_groups",
       "id,tenant_id,accounting_unit_id,parent_group_id,name,"
       "standard_account_type,sort_order,is_active,created_by_user_id",
       "m.new_id,$1,$3,p.new_id,s.name,s.standard_account_type,s.sort_order,"
       "s.is_active,$4",
       "LEFT JOIN provision_clone_map p ON p.kind='group' AND "
       "p.old_id=s.parent_group_id",
       "s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false"},
      {"control", "gl_account_controls",
       "id,tenant_id,accounting_unit_id,account_group_id,"
       "parent_account_header_id,account_header_name,min_account,max_account,"
       "is_active,created_by_user_id",
       "m.new_id,$1,$3,g.new_id,ph.new_id,s.account_header_name,s.min_account,"
       "s.max_account,s.is_active,$4",
       "JOIN provision_clone_map g ON g.kind='group' AND "
       "g.old_id=s.account_group_id "
       "LEFT JOIN provision_clone_map ph ON ph.kind='control' AND "
       "ph.old_id=s.parent_account_header_id",
       "s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false"},
      {"account", "gl_accounts",
       "id,tenant_id,accounting_unit_id,account_header_id,account_group_id,"
       "account_number,account_name,status,currency_id,standard_account_type,"
       "allow_manual_posting,is_control_account,created_by_user_id",
       "m.new_id,$1,$3,h.new_id,g.new_id,s.account_number,s.account_name,"
       "s.status,s.currency_id,s.standard_account_type,s.allow_manual_posting,"
       "s.is_control_account,$4",
       "JOIN provision_clone_map g ON g.kind='group' AND "
       "g.old_id=s.account_group_id "
       "LEFT JOIN provision_clone_map h ON h.kind='control' AND "
       "h.old_id=s.account_header_id",
       "s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false"},
      {"bank", "gl_bank_accounts",
       "id,tenant_id,accounting_unit_id,bank_id,bank_name,bank_branch_id,"
       "bank_branch_name,account_id,account_name,address,location,"
       "account_number,account_type,currency_id,contact_person,contact_number,"
       "cheque_book_start,cheque_book_end,date_opened,is_active,"
       "created_by_user_id",
       "m.new_id,$1,$3,s.bank_id,s.bank_name,s.bank_branch_id,"
       "s.bank_branch_name,am.new_id,s.account_name,s.address,s.location,"
       "s.account_number,s.account_type,s.currency_id,s.contact_person,"
       "s.contact_number,s.cheque_book_start,s.cheque_book_end,s.date_opened,"
       "s.is_active,$4",
       "JOIN provision_clone_map am ON am.kind='account' AND "
       "am.old_id=s.account_id",
       "s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false"},
      {"imprest", "gl_imprest_categories",
       "id,tenant_id,accounting_unit_id,name,created_by_user_id",
       "m.new_id,$1,$3,s.name,$4",
       "",
       "s.tenant_id=$1 AND s.accounting_unit_id=$2 AND s.is_deleted=false"},
  };
  for (const auto &step : steps) {
    co_await db->execSqlCoro(
        std::string("INSERT INTO provision_clone_map(kind,old_id,new_id) "
                    "SELECT '") +
            step.kind + "',s.id,gen_random_uuid() FROM " + step.table +
            " s WHERE " + step.condition,
        tenantId, sourceUnitId);
    std::string from = std::string(" FROM ") + step.table + " s ";
    from += std::string("JOIN provision_clone_map m ON m.kind='") +
            step.kind + "' AND m.old_id=s.id ";
    if (*step.joins) {
      from += step.joins;
      from += " ";
    }
    co_await db->execSqlCoro(
        std::string("INSERT INTO ") + step.table + " (" + step.insertColumns +
            ") SELECT " + step.selectList + from + "WHERE " + step.condition,
        tenantId, sourceUnitId, newUnitId, userId);
  }

  // Default GL references: one row per unit; account/bank/imprest columns
  // remap through the map and unresolved references become NULL.
  const std::vector<std::pair<const char *, const char *>> defaultRefs = {
      {"accounts_payables_bank_account_id", "bank"},
      {"payroll_bank_account_id", "bank"},
      {"sales_bank_account_id", "bank"},
      {"accounts_receivable_bank_account_id", "bank"},
      {"purchases_bank_account_id", "bank"},
      {"accounts_receivable_account_id", "account"},
      {"accounts_payable_account_id", "account"},
      {"withholding_tax_account_id", "account"},
      {"credit_purchases_account_id", "account"},
      {"advance_from_customer_account_id", "account"},
      {"covid_tax_received_account_id", "account"},
      {"communications_service_tax_received_account_id", "account"},
      {"inventory_account_id", "account"},
      {"sales_revenue_account_id", "account"},
      {"stock_purchases_account_id", "account"},
      {"current_earnings_account_id", "account"},
      {"retained_earnings_account_id", "account"},
      {"vat_received_account_id", "account"},
      {"imprest_gl_account_id", "account"},
      {"petty_cash_gl_account_id", "account"},
      {"advance_to_supplier_account_id", "account"},
      {"covid_tax_paid_account_id", "account"},
      {"communications_service_tax_paid_account_id", "account"},
      {"goods_in_transit_account_id", "account"},
      {"unrealized_fx_loss_account_id", "account"},
      {"unrealized_fx_gain_account_id", "account"},
      {"realized_fx_loss_account_id", "account"},
      {"realized_fx_gain_account_id", "account"},
      {"vat_paid_account_id", "account"},
      {"getfl_received_account_id", "account"},
      {"getfl_paid_account_id", "account"},
      {"nhil_received_account_id", "account"},
      {"nhil_paid_account_id", "account"},
      {"social_security_employer_expense_account_id", "account"},
      {"social_security_employee_expense_account_id", "account"},
      {"social_security_employer_liability_account_id", "account"},
      {"social_security_employee_liability_account_id", "account"},
  };
  std::string columns = "id,tenant_id,accounting_unit_id,imprest_category_id,"
                        "vat_rate,created_by_user_id";
  std::string values = "gen_random_uuid(),$1,$3,"
                       "(SELECT new_id FROM provision_clone_map WHERE "
                       "kind='imprest' AND old_id=s.imprest_category_id),"
                       "s.vat_rate,$4";
  for (const auto &[column, kind] : defaultRefs) {
    columns += ",";
    columns += column;
    values += ",(SELECT new_id FROM provision_clone_map WHERE kind='";
    values += kind;
    values += "' AND old_id=s.";
    values += column;
    values += ")";
  }
  co_await db->execSqlCoro(
      "INSERT INTO gl_default_accounts (" + columns + ") SELECT " + values +
          " FROM gl_default_accounts s WHERE s.tenant_id=$1 AND "
          "s.accounting_unit_id=$2 AND s.is_deleted=false LIMIT 1",
      tenantId, sourceUnitId, newUnitId, userId);

  dto::BaseApiResponse r;
  r.success = true;
  const auto counts = co_await db->execSqlCoro(
      "SELECT kind,count(*)::int AS n FROM provision_clone_map GROUP BY kind");
  for (const auto &row : counts)
    r.result[row["kind"].as<std::string>()] = row["n"].as<int>();
  co_return r;
}

// ---- Starter chart ---------------------------------------------------------
// Conventional five-type chart mirroring the ledger setup reference seed
// (frontend/app/features/ledger/setup-data.ts): 8 groups, 11 controls and
// 8 posting accounts, denominated in the unit's base currency.
// Parameters: $1 tenant, $2 unit, $3 base currency, $4 actor.

drogon::Task<dto::BaseApiResponse> starterChart(
    DbClientPtr db, const std::string &tenantId, const std::string &newUnitId,
    const std::string &baseCurrencyId, const std::string &userId) {
  const auto roots = co_await db->execSqlCoro(
      "INSERT INTO gl_account_groups (tenant_id,accounting_unit_id,"
      "parent_group_id,name,standard_account_type,sort_order,is_active,"
      "created_by_user_id) VALUES "
      "($1,$2,NULL,'Assets',0,10,true,$3),"
      "($1,$2,NULL,'Liabilities',1,40,true,$3),"
      "($1,$2,NULL,'Equity',2,60,true,$3),"
      "($1,$2,NULL,'Revenue',3,70,true,$3),"
      "($1,$2,NULL,'Expenses',4,80,true,$3) "
      "RETURNING id,name",
      tenantId, newUnitId, userId);
  std::string assets, liabilities, equity, revenue, expenses;
  for (const auto &row : roots) {
    const auto name = row["name"].as<std::string>();
    if (name == "Assets") assets = row["id"].as<std::string>();
    else if (name == "Liabilities") liabilities = row["id"].as<std::string>();
    else if (name == "Equity") equity = row["id"].as<std::string>();
    else if (name == "Revenue") revenue = row["id"].as<std::string>();
    else if (name == "Expenses") expenses = row["id"].as<std::string>();
  }
  const auto branches = co_await db->execSqlCoro(
      "INSERT INTO gl_account_groups (tenant_id,accounting_unit_id,"
      "parent_group_id,name,standard_account_type,sort_order,is_active,"
      "created_by_user_id) VALUES "
      "($1,$2,$3,'Current Assets',0,20,true,$5),"
      "($1,$2,$3,'Non-current Assets',0,30,true,$5),"
      "($1,$2,$4,'Current Liabilities',1,50,true,$5) "
      "RETURNING id,name",
      tenantId, newUnitId, assets, liabilities, userId);
  std::string currentAssets, nonCurrentAssets, currentLiabilities;
  for (const auto &row : branches) {
    const auto name = row["name"].as<std::string>();
    if (name == "Current Assets") currentAssets = row["id"].as<std::string>();
    else if (name == "Non-current Assets")
      nonCurrentAssets = row["id"].as<std::string>();
    else if (name == "Current Liabilities")
      currentLiabilities = row["id"].as<std::string>();
  }
  (void)nonCurrentAssets;
  const auto controls = co_await db->execSqlCoro(
      "INSERT INTO gl_account_controls (tenant_id,accounting_unit_id,"
      "account_group_id,parent_account_header_id,account_header_name,"
      "min_account,max_account,is_active,created_by_user_id) VALUES "
      "($1,$2,$3,NULL,'Cash and cash equivalents',1000,1099,true,$9),"
      "($1,$2,$3,NULL,'Trade receivables',1100,1199,true,$9),"
      "($1,$2,$4,NULL,'Property, plant and equipment',1500,1599,true,$9),"
      "($1,$2,$5,NULL,'Trade payables',2000,2299,true,$9),"
      "($1,$2,$6,NULL,'Share capital',3000,3099,true,$9),"
      "($1,$2,$7,NULL,'Operating revenue',4000,4099,true,$9),"
      "($1,$2,$8,NULL,'Operating expenses',5000,5099,true,$9),"
      "($1,$2,$8,NULL,'Foreign exchange loss',5100,5199,true,$9) "
      "RETURNING id,account_header_name",
      tenantId, newUnitId, currentAssets, nonCurrentAssets, currentLiabilities,
      equity, revenue, expenses, userId);
  std::string cashControl, receivablesControl, payablesControl, equityControl,
      revenueControl, expensesControl, fxControl;
  for (const auto &row : controls) {
    const auto name = row["account_header_name"].as<std::string>();
    const auto id = row["id"].as<std::string>();
    if (name == "Cash and cash equivalents") cashControl = id;
    else if (name == "Trade receivables") receivablesControl = id;
    else if (name == "Trade payables") payablesControl = id;
    else if (name == "Share capital") equityControl = id;
    else if (name == "Operating revenue") revenueControl = id;
    else if (name == "Operating expenses") expensesControl = id;
    else if (name == "Foreign exchange loss") fxControl = id;
  }
  const auto nested = co_await db->execSqlCoro(
      "INSERT INTO gl_account_controls (tenant_id,accounting_unit_id,"
      "account_group_id,parent_account_header_id,account_header_name,"
      "min_account,max_account,is_active,created_by_user_id) VALUES "
      "($1,$2,$3,$4,'Cash on hand',1000,1009,true,$7),"
      "($1,$2,$3,$4,'Bank accounts',1010,1099,true,$7),"
      "($1,$2,$5,$6,'Tax payables',2200,2299,true,$7) "
      "RETURNING id,account_header_name",
      tenantId, newUnitId, currentAssets, cashControl, currentLiabilities,
      payablesControl, userId);
  std::string pettyCashControl, bankControl;
  for (const auto &row : nested) {
    const auto name = row["account_header_name"].as<std::string>();
    const auto id = row["id"].as<std::string>();
    if (name == "Cash on hand") pettyCashControl = id;
    else if (name == "Bank accounts") bankControl = id;
  }
  // Parameters: $1 tenant, $2 unit, $3 currency, $4 actor, $5 petty cash
  // control, $6 current assets, $7 bank control, $8 receivables control,
  // $9 payables control, $10 current liabilities, $11 equity group,
  // $12 equity control, $13 revenue group, $14 revenue control,
  // $15 expenses group, $16 expenses control, $17 fx control.
  const auto accounts = co_await db->execSqlCoro(
      "INSERT INTO gl_accounts (tenant_id,accounting_unit_id,account_header_id,"
      "account_group_id,account_number,account_name,status,currency_id,"
      "standard_account_type,allow_manual_posting,is_control_account,"
      "created_by_user_id) VALUES "
      "($1,$2,$5,$6,'1000','Cash on hand','active',$3,0,true,false,$4),"
      "($1,$2,$7,$6,'1010','Bank account','active',$3,0,true,false,$4),"
      "($1,$2,$8,$6,'1100','Trade receivables','active',$3,0,true,false,$4),"
      "($1,$2,$9,$10,'2000','Trade payables','active',$3,1,true,false,$4),"
      "($1,$2,$12,$11,'3000','Share capital','active',$3,2,true,false,$4),"
      "($1,$2,$14,$13,'4000','Operating revenue','active',$3,3,true,false,$4),"
      "($1,$2,$16,$15,'5000','Operating expenses','active',$3,4,true,false,"
      "$4),"
      "($1,$2,$17,$15,'5100','Foreign exchange loss','active',$3,4,true,"
      "false,$4) RETURNING id",
      tenantId, newUnitId, baseCurrencyId, userId, pettyCashControl,
      currentAssets, bankControl, receivablesControl, payablesControl,
      currentLiabilities, equity, equityControl, revenue, revenueControl,
      expenses, expensesControl, fxControl);
  dto::BaseApiResponse r;
  r.success = true;
  r.result["groups"] = static_cast<int>(roots.size() + branches.size());
  r.result["controls"] = static_cast<int>(controls.size() + nested.size());
  r.result["accounts"] = static_cast<int>(accounts.size());
  co_return r;
}

// ---- Periods ---------------------------------------------------------------
// Parameters: $1 tenant, $2 unit, $3 fiscal year, $4 start month, $5 actor.

drogon::Task<int> createPeriods(DbClientPtr db, const std::string &tenantId,
                                const std::string &newUnitId,
                                const std::vector<int> &years,
                                int fiscalStartMonth,
                                const std::string &userId) {
  int created = 0;
  for (const int year : years) {
    const auto rows = co_await db->execSqlCoro(
        "INSERT INTO gl_accounting_periods (tenant_id,accounting_unit_id,"
        "period,period_start_date,period_end_date,status,created_by_user_id) "
        "SELECT $1,$2,"
        "(( $3 + (( $4 - 1 + m ) / 12)::int ) * 100 + ( ( ( $4 - 1 + m ) % "
        "12 )::int + 1 ))::int,"
        "make_date(( $3 + (( $4 - 1 + m ) / 12)::int ), ( ( ( $4 - 1 + m ) % "
        "12 )::int + 1 ), 1)::date,"
        "(make_date(( $3 + (( $4 - 1 + m ) / 12)::int ), ( ( ( $4 - 1 + m ) "
        "% 12 )::int + 1 ), 1) + interval '1 month - 1 day')::date,"
        "'open',$5 "
        "FROM generate_series(0,11) AS m "
        "WHERE NOT EXISTS (SELECT 1 FROM gl_accounting_periods p WHERE "
        "p.tenant_id=$1 AND p.accounting_unit_id=$2 AND p.is_deleted=false AND "
        "p.period=(( $3 + (( $4 - 1 + m ) / 12)::int ) * 100 + ( ( ( $4 - 1 "
        "+ m ) % 12 )::int + 1 ))::int) "
        "RETURNING id",
        tenantId, newUnitId, year, fiscalStartMonth, userId);
    created += static_cast<int>(rows.size());
  }
  if (created > 0)
    co_await db->execSqlCoro(
        "INSERT INTO gl_accounting_period_events (tenant_id,accounting_unit_id,"
        "period_id,action,previous_status,new_status,version,reason,"
        "created_by_user_id) "
        "SELECT p.tenant_id,p.accounting_unit_id,p.id,'created',NULL,'open',"
        "p.version,'Provisioned with business setup',$3 "
        "FROM gl_accounting_periods p WHERE p.tenant_id=$1 AND "
        "p.accounting_unit_id=$2 AND p.is_deleted=false AND p.status='open' "
        "AND NOT EXISTS (SELECT 1 FROM gl_accounting_period_events e WHERE "
        "e.period_id=p.id)",
        tenantId, newUnitId, userId);
  co_return created;
}

} // namespace

drogon::Task<dto::BaseApiResponse> BusinessProvisioningService::seed(
    DbClientPtr db, const std::string &unitId, const Json::Value &seedOptions,
    const std::string &baseCurrencyId, const utils::AuditIdentity &who) {
  Json::Value options =
      seedOptions.isNull() ? Json::Value(Json::objectValue) : seedOptions;
  if (!options.isObject())
    co_return fail("validation_error", "Seed options must be an object.");
  for (const auto &key : options.getMemberNames())
    if (key != "sourceUnitId" && key != "fiscalYears" && key != "chart")
      co_return fail("validation_error", "Unknown seed option.");

  std::string sourceUnitId;
  if (options.isMember("sourceUnitId")) {
    if (!options["sourceUnitId"].isString())
      co_return fail("validation_error", "sourceUnitId must be a string.");
    sourceUnitId = options["sourceUnitId"].asString();
    if (!sourceUnitId.empty() && !uuid(sourceUnitId))
      co_return fail("validation_error",
                     "sourceUnitId must be a business UUID.");
    if (!sourceUnitId.empty() && sourceUnitId == unitId)
      co_return fail("validation_error",
                     "A business cannot clone its own chart.");
  }
  std::string chart = sourceUnitId.empty() ? "starter" : "clone";
  if (options.isMember("chart")) {
    if (!options["chart"].isString())
      co_return fail("validation_error", "chart must be a string.");
    chart = options["chart"].asString();
    if (chart != "starter" && chart != "clone" && chart != "none")
      co_return fail("validation_error",
                     "chart must be starter, clone or none.");
  }
  if (chart == "clone" && sourceUnitId.empty())
    co_return fail("validation_error",
                   "Choose the business to clone the chart from.");

  std::vector<int> years;
  if (options.isMember("fiscalYears")) {
    if (!options["fiscalYears"].isArray())
      co_return fail("validation_error", "fiscalYears must be an array.");
    for (const auto &year : options["fiscalYears"]) {
      if (!year.isInt() || year.asInt() < 2000 || year.asInt() > 2100)
        co_return fail("validation_error",
                       "Fiscal years must be integers between 2000 and 2100.");
      years.push_back(year.asInt());
    }
    if (years.size() > 5)
      co_return fail("validation_error",
                     "Seed at most five fiscal years at once.");
  } else {
    const auto now = co_await db->execSqlCoro(
        "EXTRACT(YEAR FROM now())::int AS year");
    if (!now.empty()) years.push_back(now.front()["year"].as<int>());
  }

  dto::BaseApiResponse result;
  result.success = true;
  if (chart == "clone") {
    auto cloned = co_await cloneChart(db, who.tenantId, sourceUnitId, unitId,
                                      who.userId);
    if (!cloned.success) co_return cloned;
    result.result["chart"] = "cloned";
    for (const auto &key : cloned.result.getMemberNames())
      result.result[key] = cloned.result[key];
  } else if (chart == "starter") {
    auto starter = co_await starterChart(db, who.tenantId, unitId,
                                         baseCurrencyId, who.userId);
    if (!starter.success) co_return starter;
    result.result["chart"] = "starter";
    for (const auto &key : starter.result.getMemberNames())
      result.result[key] = starter.result[key];
  } else {
    result.result["chart"] = "none";
    result.result["groups"] = 0;
    result.result["controls"] = 0;
    result.result["accounts"] = 0;
  }

  if (!years.empty()) {
    const auto fiscal = co_await db->execSqlCoro(
        "SELECT fiscal_year_start_month::int AS m FROM core_accounting_units "
        "WHERE tenant_id=$1 AND id=$2",
        who.tenantId, unitId);
    const int startMonth =
        fiscal.empty()
            ? 1
            : std::max(1, std::min(12, fiscal.front()["m"].as<int>()));
    result.result["periods"] = co_await createPeriods(
        db, who.tenantId, unitId, years, startMonth, who.userId);
  } else {
    result.result["periods"] = 0;
  }

  // Definitions are tenant-wide (host sync). Report readiness so the wizard
  // can warn instead of failing journals later with a numbering error.
  const auto numbers = co_await db->execSqlCoro(
      "SELECT count(DISTINCT lower(key))::int AS n FROM core_system_numbers "
      "WHERE tenant_id=$1 AND is_deleted=false AND lower(key) IN "
      "('journal-batch-id','gl-voucher-batch-id','gl-receipt-voucher-id',"
      "'petty-cash-batch-id')",
      who.tenantId);
  const int readyKeys = numbers.empty() ? 0 : numbers.front()["n"].as<int>();
  result.result["systemNumbers"] = readyKeys == 4 ? "ready" : "missing";
  co_return result;
}

} // namespace business_desk::domain_services
