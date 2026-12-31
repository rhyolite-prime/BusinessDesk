#include "FinancialReportService.h"
#include <regex>
#include <chrono>
namespace business_desk::domain_services {
namespace {
dto::BaseApiResponse fail(const char* code,const char* message){dto::BaseApiResponse r;r.error["code"]=code;r.error["message"]=message;return r;}
bool uuid(const std::string& value){return std::regex_match(value,std::regex("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$"));}
bool date(const std::string& value){if(!std::regex_match(value,std::regex("^[0-9]{4}-[0-9]{2}-[0-9]{2}$")))return false;auto y=std::stoi(value.substr(0,4)),m=std::stoi(value.substr(5,2)),d=std::stoi(value.substr(8,2));return y>=1900&&y<=2999&&std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{unsigned(m)},std::chrono::day{unsigned(d)}}.ok();}
drogon::Task<dto::BaseApiResponse> authorize(std::string unit,utils::AuditIdentity who){
 auto db=drogon::app().getDbClient();
 auto users=co_await db->execSqlCoro("SELECT id FROM users WHERE id=$1 AND tenant_id=$2 AND is_deleted=false AND is_active=true AND is_locked_out=false",who.userId,who.tenantId);
 if(users.empty())co_return fail("forbidden","Active tenant user required.");
 auto units=co_await db->execSqlCoro("SELECT id FROM core_accounting_units WHERE tenant_id=$1 AND id=$2 AND is_deleted=false AND is_active=true",who.tenantId,unit);
 if(units.empty())co_return fail("not_found","Active accounting unit not found.");
 dto::BaseApiResponse allowed;allowed.success=true;co_return allowed;
}
// {"USD":"11.25"}: positive rates within the journal limits (10 whole and 10 decimal digits).
bool validRates(const Json::Value& rates){
 if(rates.isNull())return true;
 if(!rates.isObject()||rates.size()>200)return false;
 for(const auto& code:rates.getMemberNames()){
  const auto& rate=rates[code];
  if(code.empty()||code.size()>3||!rate.isString()||!std::regex_match(rate.asString(),std::regex("^[0-9]{1,10}(\\.[0-9]{1,10})?$"))||rate.asString().find_first_of("123456789")==std::string::npos)return false;
 }
 return true;
}

}
drogon::Task<dto::BaseApiResponse> FinancialReportService::execute(std::string unit,std::string through,utils::AuditIdentity who,bool glOnly){
 if(!uuid(who.tenantId)||!uuid(who.userId))co_return fail("unauthorized","Tenant authentication required.");
 if(!uuid(unit)||!date(through))co_return fail("validation_error","Select an accounting unit and valid through date.");
 try {
 auto db=drogon::app().getDbClient();
 auto access=co_await authorize(unit,who);if(!access.success)co_return access;
 // One PostgreSQL statement provides a single MVCC snapshot for all report inputs.
 auto rows=co_await db->execSqlCoro(R"SQL(SELECT jsonb_build_object(
 'unitName',u.name,'currencyCode',c.code,'through',$3::text,'generatedAt',now(),
 'companyName',COALESCE(p.company_name,''),'decimals',COALESCE(p.display_decimals,2),'fiscalMonth',COALESCE(p.first_month_of_fiscal_year,1),
 'accounts',COALESCE((SELECT jsonb_agg(jsonb_build_object('id',a.id,'number',a.account_number,'name',a.account_name,'type',a.standard_account_type) ORDER BY a.account_number,a.id)
 FROM gl_accounts a
 WHERE a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.is_deleted=false),'[]'::jsonb),
 'lines',COALESCE((SELECT jsonb_agg(x.record ORDER BY x.day,x.batch,x.position,x.id) FROM (
 SELECT l.id,l.transaction_date AS day,b.batch_number AS batch,l.line_number AS position,jsonb_build_object(
 'id',l.id,'accountId',l.account_id,'accountName',l.account_name,'type',l.standard_account_type,'batchId',b.id,'batchNumber',b.batch_number,'date',l.transaction_date,'batchDate',b.batch_date,'description',l.description,'reference',l.reference_number,'source',b.transaction_source,
 'costCenterId',l.organization_unit_id,'costCenter',l.organization_unit_name,'currency',l.currency_code,'rate',l.buy_rate::text,
 'debit',round(l.base_debit_amount,6)::text,'credit',round(l.base_credit_amount,6)::text,'transactionDebit',round(l.debit_amount,6)::text,'transactionCredit',round(l.credit_amount,6)::text,'opening',b.is_opening_balance OR l.is_opening_balance) AS record
 FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id
 WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::date
 AND (NOT $4::boolean OR lower(btrim(b.transaction_source)) IN ('gl','general_journal','general'))
 ORDER BY l.transaction_date,b.batch_number,l.line_number,l.id LIMIT 50001) x),'[]'::jsonb),
 'budgets',COALESCE((SELECT jsonb_agg(jsonb_build_object('accountId',b.account_id,'costCenterId',b.cost_center_id,'month',d.month,'year',d.year,'original',round(d.budget_amount,6)::text,'revised',round(d.revised_amount,6)::text))
 FROM gl_budgets b JOIN gl_budget_details d ON d.budget_id=b.id AND d.tenant_id=b.tenant_id AND d.accounting_unit_id=b.accounting_unit_id
 WHERE b.tenant_id=$1 AND b.accounting_unit_id=$2 AND b.is_deleted=false AND d.is_deleted=false AND b.status IN ('approved','closed') AND make_date(d.year,d.month,1)<=$3::date),'[]'::jsonb))::text AS snapshot
 FROM core_accounting_units u JOIN core_currencies c ON c.id=u.base_currency_id AND c.is_deleted=false
 LEFT JOIN core_company_profiles p ON p.tenant_id=u.tenant_id AND p.is_deleted=false
 WHERE u.tenant_id=$1 AND u.id=$2 AND u.is_deleted=false AND u.is_active=true)SQL",who.tenantId,unit,through,glOnly);
 if(rows.empty())co_return fail("not_found","Unit or base currency unavailable.");
 Json::Value snapshot;Json::Reader reader;if(!reader.parse(rows[0]["snapshot"].as<std::string>(),snapshot))throw std::runtime_error("Invalid snapshot");
 if(snapshot["lines"].size()>50000)co_return fail("validation_error","Report exceeds 50,000 posted lines through this date. Use an earlier through date or contact an administrator for a server-aggregated extract.");
 dto::BaseApiResponse result;result.success=true;result.result=snapshot;co_return result;
 }catch(const std::exception&){co_return fail("database_error","Financial report service unavailable. Verify ledger prerequisites.");}
}
drogon::Task<dto::BaseApiResponse> FinancialReportService::balances(BalanceQuery query,utils::AuditIdentity who){
 if(!uuid(who.tenantId)||!uuid(who.userId))co_return fail("unauthorized","Tenant authentication required.");
 if(!uuid(query.unit)||!date(query.through)||(!query.from.empty()&&(!date(query.from)||query.from>query.through)))co_return fail("validation_error","Select an accounting unit and valid report dates.");
 if((!query.account.empty()&&!uuid(query.account))||(!query.costCenter.empty()&&query.costCenter!="unassigned"&&!uuid(query.costCenter)))co_return fail("validation_error","Select a valid account and cost center.");
 if(query.revalue&&(query.from.empty()||!validRates(query.rates)))co_return fail("validation_error","Enter a valid exchange rate for each currency.");
 try {
 auto db=drogon::app().getDbClient();
 auto access=co_await authorize(query.unit,who);if(!access.success)co_return access;
 const std::string rates=!query.revalue?"":query.rates.isNull()?"{}":Json::FastWriter().write(query.rates);
 // One PostgreSQL statement, so every part of the report sees the same ledger.
 auto rows=co_await db->execSqlCoro(R"SQL(
WITH unit AS (
 SELECT u.name,c.code,COALESCE(p.company_name,'') AS company_name,COALESCE(p.display_decimals,2) AS decimals,COALESCE(p.first_month_of_fiscal_year,1) AS fiscal_month
 FROM core_accounting_units u JOIN core_currencies c ON c.id=u.base_currency_id AND c.is_deleted=false
 LEFT JOIN core_company_profiles p ON p.tenant_id=u.tenant_id AND p.is_deleted=false
 WHERE u.tenant_id=$1 AND u.id=$2 AND u.is_deleted=false AND u.is_active=true
),
-- Dates that split an account's total: the start of the period, and the start
-- of the fiscal years that contain the last day and the day before the period.
bounds AS (
 SELECT d.period_start,
  (date_trunc('month',d.last_day)-make_interval(months=>(extract(month FROM d.last_day)::int-unit.fiscal_month+12)%12))::date AS fiscal_year,
  (date_trunc('month',d.period_start-1)-make_interval(months=>(extract(month FROM d.period_start-1)::int-unit.fiscal_month+12)%12))::date AS earlier_fiscal_year
 FROM unit CROSS JOIN (SELECT $3::text::date AS last_day,NULLIF($5::text,'')::date AS period_start) d
),
posted AS NOT MATERIALIZED (
 SELECT l.*,b.batch_number AS posted_batch,b.batch_date AS posted_batch_date
 FROM gl_journal_lines l JOIN gl_journal_batches b ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id
 WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.is_deleted=false AND b.is_deleted=false AND b.status='posted' AND l.transaction_date<=$3::text::date
 AND (NOT $4::boolean OR lower(btrim(b.transaction_source)) IN ('gl','general_journal','general'))
),
-- The only full read of the ledger; everything but the revaluation uses these totals.
totals AS MATERIALIZED (
 SELECT l.account_id,l.standard_account_type AS type,l.organization_unit_id AS center_id,
  COALESCE((l.transaction_date>=(SELECT period_start FROM bounds))::int,0)+COALESCE((l.transaction_date>=(SELECT earlier_fiscal_year FROM bounds))::int,0)+(l.transaction_date>=(SELECT fiscal_year FROM bounds))::int AS segment,
  min(l.transaction_date) AS first_date,min(l.account_name) AS account_name,min(l.organization_unit_name) AS center_name,sum(l.base_debit_amount) AS debit,sum(l.base_credit_amount) AS credit
 FROM posted l GROUP BY 1,2,3,4
),
accounts AS (
 SELECT a.id,a.account_number,a.account_name,a.standard_account_type AS type,a.account_header_id,a.account_group_id
 FROM gl_accounts a WHERE a.tenant_id=$1 AND a.accounting_unit_id=$2 AND a.is_deleted=false
),
foreign_lines AS MATERIALIZED (
 SELECT l.id,l.account_id,l.currency_code,l.buy_rate,l.debit_amount,l.credit_amount,l.base_debit_amount,l.base_credit_amount,l.transaction_date,l.posted_batch_date,l.posted_batch,l.line_number
 FROM posted l
 WHERE $8::text<>'' AND l.transaction_date>=NULLIF($5::text,'')::date AND l.currency_code<>'' AND l.currency_code<>(SELECT code FROM unit) AND (l.debit_amount>0 OR l.credit_amount>0)
 AND ($6::text='' OR l.account_id=NULLIF($6::text,'')::uuid)
 AND ($7::text='' OR l.organization_unit_id IS NOT DISTINCT FROM NULLIF(NULLIF($7::text,''),'unassigned')::uuid)
),
-- The current rate is the one on the currency's latest line.
rates AS (
 SELECT DISTINCT ON (l.currency_code) l.currency_code,l.buy_rate AS current_rate,COALESCE(entered.value::numeric,l.buy_rate) AS new_rate
 FROM foreign_lines l LEFT JOIN jsonb_each_text(NULLIF($8::text,'')::jsonb) entered ON entered.key=l.currency_code
 ORDER BY l.currency_code,l.transaction_date DESC,l.posted_batch_date DESC,l.posted_batch DESC,l.line_number DESC,l.id DESC
),
-- Rounded line by line, as posting does; rounding the totals would differ.
restated AS (
 SELECT l.*,round(l.debit_amount*r.new_rate,6)-l.base_debit_amount AS debit_change,round(l.credit_amount*r.new_rate,6)-l.base_credit_amount AS credit_change
 FROM foreign_lines l JOIN rates r USING (currency_code)
)
SELECT jsonb_build_object(
 'unitName',unit.name,'currencyCode',unit.code,'companyName',unit.company_name,'decimals',unit.decimals,'fiscalMonth',unit.fiscal_month,'through',$3::text,'generatedAt',now(),
 'accounts',COALESCE((SELECT jsonb_agg(jsonb_build_object('id',a.id,'number',a.account_number,'name',a.account_name,'type',a.type,'accountHeaderId',a.account_header_id,'accountGroupId',a.account_group_id) ORDER BY a.account_number,a.id) FROM accounts a),'[]'::jsonb),
 'balances',COALESCE((SELECT jsonb_agg(jsonb_build_object('accountId',t.account_id,'type',t.type,'date',t.first_date,'debit',t.debit::text,'credit',t.credit::text) ORDER BY t.first_date,t.account_id,t.type) FROM (
  SELECT account_id,type,min(first_date) AS first_date,sum(debit) AS debit,sum(credit) AS credit FROM totals
  WHERE ($6::text='' OR account_id=NULLIF($6::text,'')::uuid)
  AND ($7::text='' OR center_id IS NOT DISTINCT FROM NULLIF(NULLIF($7::text,''),'unassigned')::uuid)
  GROUP BY account_id,type,segment) t),'[]'::jsonb),
 'postedAccounts',COALESCE((SELECT jsonb_agg(jsonb_build_object('id',t.account_id,'name',t.account_name,'type',t.type) ORDER BY t.first_date,t.account_id,t.type) FROM (
  SELECT DISTINCT ON (totals.account_id,totals.type) totals.account_id,totals.type,first_date,
   first_value(totals.account_name) OVER (PARTITION BY totals.account_id ORDER BY totals.account_name IS NULL,first_date,totals.account_name) AS account_name
  FROM totals LEFT JOIN accounts a ON a.id=totals.account_id
  WHERE a.type IS DISTINCT FROM totals.type ORDER BY totals.account_id,totals.type,first_date) t),'[]'::jsonb),
 'costCenters',COALESCE((SELECT jsonb_agg(jsonb_build_object('id',t.center_id,'name',t.center_name) ORDER BY t.center_name,t.center_id) FROM (
  SELECT DISTINCT ON (center_id) center_id,center_name FROM totals WHERE center_id IS NOT NULL ORDER BY center_id,center_name IS NULL,first_date,center_name) t),'[]'::jsonb),
 'revaluation',CASE WHEN $8::text<>'' THEN jsonb_build_object(
  'currencies',COALESCE((SELECT jsonb_agg(jsonb_build_object('code',currency_code,'currentRate',current_rate::text,'newRate',new_rate::text) ORDER BY currency_code) FROM rates),'[]'::jsonb),
  'changes',COALESCE((SELECT jsonb_agg(jsonb_build_object('accountId',t.account_id,'currencyCode',t.currency_code,'debit',t.debit::text,'credit',t.credit::text) ORDER BY t.account_id) FROM (
   SELECT account_id,(array_agg(currency_code ORDER BY transaction_date DESC,posted_batch DESC,line_number DESC,id DESC) FILTER (WHERE debit_change<>credit_change))[1] AS currency_code,sum(debit_change) AS debit,sum(credit_change) AS credit
   FROM restated GROUP BY account_id HAVING bool_or(debit_change<>credit_change)) t),'[]'::jsonb)) END)::text AS report
FROM unit)SQL",who.tenantId,query.unit,query.through,query.glOnly,query.from,query.account,query.costCenter,rates);
 if(rows.empty())co_return fail("not_found","Unit or base currency unavailable.");
 dto::BaseApiResponse result;Json::Reader reader;if(!reader.parse(rows[0]["report"].as<std::string>(),result.result))throw std::runtime_error("Invalid report balances");
 result.success=true;co_return result;
 }catch(const std::exception&){co_return fail("database_error","Financial report service unavailable. Verify ledger prerequisites.");}
}
}
