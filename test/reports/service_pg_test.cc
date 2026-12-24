// Real PostgreSQL SQL/transaction tests with a synchronous coroutine transport seam.
#include "domain_services/reports/FinancialReportService.h"
#include <drogon/orm/CoroMapper.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
// Stable libpq C ABI subset: avoids requiring distro libpq development headers.
extern "C" {
struct pg_conn; struct pg_result;
pg_conn* PQconnectdb(const char*); void PQfinish(pg_conn*); int PQstatus(const pg_conn*);
pg_result* PQexecParams(pg_conn*,const char*,int,const unsigned int*,const char*const*,const int*,const int*,int);
int PQresultStatus(const pg_result*); char* PQresultErrorMessage(const pg_result*); char* PQresultErrorField(const pg_result*,int);
int PQntuples(const pg_result*); int PQnfields(const pg_result*); char* PQfname(const pg_result*,int);
char* PQgetvalue(const pg_result*,int,int); int PQgetisnull(const pg_result*,int,int); unsigned int PQftype(const pg_result*,int);
void PQclear(pg_result*);
}
using business_desk::domain_services::FinancialReportService;
using business_desk::utils::AuditIdentity;
const std::string tenant="10000000-0000-4000-8000-000000000001", other="10000000-0000-4000-8000-000000000002", actor="20000000-0000-4000-8000-000000000001", actor2="20000000-0000-4000-8000-000000000002";
int checks=0;
void check(bool value,const char* label){if(!value)throw std::runtime_error(label);++checks;}
int main(){
 auto* db=PQconnectdb(std::getenv("REPORT_TEST_DATABASE_URL"));assert(PQstatus(db)==0);
 auto sql=[&](const std::string& query,const std::vector<Json::Value>& params=std::vector<Json::Value>{}) {
  std::vector<std::string> strings;for(const auto& p:params)strings.push_back(p.isString()?p.asString():p.toStyledString());
  const auto widths=std::exchange(drogon::testParameterWidths,{});
  std::vector<int> lengths(params.size(),0),formats(params.size(),0);
  for(size_t i=0;i<params.size()&&i<widths.size();++i) if(widths[i]) {
   lengths[i]=widths[i];formats[i]=1;strings[i].resize(widths[i]);
   const auto number=params[i].asInt64();
   for(int byte=0;byte<widths[i];++byte) strings[i][byte]=static_cast<char>((static_cast<uint64_t>(number)>>(8*(widths[i]-1-byte)))&255);
  }
  std::vector<const char*> values;for(const auto& s:strings)values.push_back(s.c_str());
  auto* result=PQexecParams(db,query.c_str(),values.size(),nullptr,values.data(),lengths.data(),formats.data(),0);
  auto status=PQresultStatus(result);
  if(status!=1&&status!=2){std::string error=PQresultErrorMessage(result);const char* code=PQresultErrorField(result,'C');bool unique=code&&std::string(code)=="23505";PQclear(result);if(unique)throw drogon::orm::UniqueViolation(error);throw std::runtime_error(error);}
  drogon::TestResult rows;
  for(int row=0;row<PQntuples(result);++row){Json::Value value;for(int col=0;col<PQnfields(result);++col){const char* k=PQfname(result,col);if(PQgetisnull(result,row,col))value[k]=Json::nullValue;else if((PQftype(result,col)==20||PQftype(result,col)==23||PQftype(result,col)==21))value[k]=Json::Int64(std::stoll(PQgetvalue(result,row,col)));else if(PQftype(result,col)==16)value[k]=std::string(PQgetvalue(result,row,col))=="t";else value[k]=PQgetvalue(result,row,col);}rows.push_back({value});}PQclear(result);return rows;
 };

 sql("DROP SCHEMA IF EXISTS financial_report_test CASCADE");sql("CREATE SCHEMA financial_report_test");sql("SET search_path TO financial_report_test");
 sql("CREATE TABLE tenants(id uuid PRIMARY KEY,is_deleted boolean DEFAULT false)");
 sql("CREATE TABLE users(id uuid PRIMARY KEY,tenant_id uuid,is_deleted boolean DEFAULT false,is_active boolean DEFAULT true,is_locked_out boolean DEFAULT false,is_tenant_admin_user boolean DEFAULT false)");
 auto migrate=[&](const char* path){std::ifstream file(path);std::string line,clean;while(std::getline(file,line))if(line.find_first_not_of(" \t")!=std::string::npos&&!line.substr(line.find_first_not_of(" \t")).starts_with("--"))clean+=line+"\n";std::stringstream statements(clean);std::string statement;while(std::getline(statements,statement,';'))if(statement.find_first_not_of(" \n\r\t")!=std::string::npos)sql(statement);};
 sql("CREATE TABLE core_tenant_reset_registry(table_name text PRIMARY KEY,module text,reset_group text)");
 migrate("database/migrations/001_create_ledger_schema.sql");migrate("database/migrations/007_cost_centers.sql");migrate("database/migrations/008_company_profiles.sql");migrate("database/migrations/011_budgets.sql");migrate("database/migrations/012_journals.sql");migrate("database/migrations/014_journal_organization_units.sql");migrate("database/migrations/026_company_display_decimals.sql");migrate("database/migrations/027_financial_report_mappings.sql");migrate("database/migrations/027_financial_report_mappings.down.sql");migrate("database/migrations/027_financial_report_mappings.sql");
 sql("INSERT INTO tenants(id) VALUES($1),($2)",{tenant,other});sql("INSERT INTO users(id,tenant_id,is_tenant_admin_user) VALUES($1,$3,true),($2,$3,false)",{actor,actor2,tenant});
 const std::string unit="30000000-0000-4000-8000-000000000001",unit2="30000000-0000-4000-8000-000000000002",currency="40000000-0000-4000-8000-000000000001";
 sql("INSERT INTO core_currencies(id,code,name) VALUES($1,'GHS','Cedi')",{currency});
 sql("INSERT INTO core_accounting_units(id,tenant_id,code,name,base_currency_id) VALUES($1,$3,'HQ','Head office',$5),($2,$4,'OTHER','Other unit',$5)",{unit,unit2,tenant,other,currency});
 sql("INSERT INTO core_company_profiles(tenant_id,company_name,email,default_currency_id,display_decimals,created_by_user_id) VALUES($1,'Reports tenant','tenant@example.test',$2,4,$3)",{tenant,currency,actor});
 auto group=sql("INSERT INTO gl_account_groups(tenant_id,accounting_unit_id,name,standard_account_type) VALUES($1,$2,'Cash',0) RETURNING id",{tenant,unit})[0].value["id"];
 const auto account=sql("INSERT INTO gl_accounts(tenant_id,accounting_unit_id,account_group_id,account_number,account_name,currency_id,standard_account_type) VALUES($1,$2,$3,'10001','Cash',$4,0) RETURNING id",{tenant,unit,group,currency})[0].value["id"];
 const auto sales=sql("INSERT INTO gl_accounts(tenant_id,accounting_unit_id,account_group_id,account_number,account_name,currency_id,standard_account_type) VALUES($1,$2,$3,'40001','Sales',$4,3) RETURNING id",{tenant,unit,group,currency})[0].value["id"];
 auto batch=sql("INSERT INTO gl_journal_batches(tenant_id,accounting_unit_id,batch_number,batch_date,batch_description,status,transaction_source) VALUES($1,$2,'JV-1','2026-10-01','Posted sale','posted','supplier_payment') RETURNING id",{tenant,unit})[0].value["id"];
 const std::string insertLine="INSERT INTO gl_journal_lines(tenant_id,accounting_unit_id,journal_batch_id,account_id,account_name,debit_amount,credit_amount,base_debit_amount,base_credit_amount,transaction_date,currency_id,currency_code,standard_account_type,batch_number,batch_date) VALUES($1,$2,$3,$4,'Account',($5::jsonb->>'dr')::numeric,($5::jsonb->>'cr')::numeric,($5::jsonb->>'dr')::numeric,($5::jsonb->>'cr')::numeric,($5::jsonb->>'date')::date,$6,'GHS',($5::jsonb->>'type')::smallint,'JV-1','2026-10-01') RETURNING id";
 Json::Value line;line["dr"]="25.123456";line["cr"]="0";line["type"]=0;line["date"]="2026-10-01";
 auto liveLine=sql(insertLine,{tenant,unit,batch,account,Json::FastWriter().write(line),currency})[0].value["id"];
 line["dr"]="0";line["cr"]="25.123456";line["type"]=3;sql(insertLine,{tenant,unit,batch,sales,Json::FastWriter().write(line),currency});
 drogon::app().getDbClient()->execute=sql;
 auto call=[&](AuditIdentity who=AuditIdentity{tenant,actor},std::string selectedUnit="30000000-0000-4000-8000-000000000001",std::string date="2026-10-31",bool glOnly=true){return FinancialReportService::execute(selectedUnit,date,who,glOnly).get();};
 check(!call({}).success,"anonymous denied");check(!call({"",actor}).success,"host identity denied");check(!call({other,actor}).success,"cross-tenant user denied");check(!call({tenant,actor},unit2).success,"cross-tenant unit denied");check(!call({tenant,actor},unit,"2026-02-30").success,"real date validation");
 auto allSources=call({tenant,actor},unit,"2026-10-31",false);if(!allSources.success)std::cerr<<allSources.toJson()<<std::endl;
 check(allSources.success&&allSources.result["lines"].size()==2,"gl=false includes all posted sources");check(allSources.result["decimals"]==4&&allSources.result["currencyCode"]=="GHS","profile precision and base currency returned");check(allSources.result["lines"][0]["debit"]=="25.123456"||allSources.result["lines"][1]["debit"]=="25.123456","exact decimal strings preserved");check(!allSources.result.isMember("canManageMappings"),"no mapping capability exposed");
 check(call().result["lines"].empty(),"default database G/L filter excludes supplier_payment");
 check(call({tenant,actor2},unit,"2026-10-31",false).success,"ordinary tenant may read reports");
 for(const char* source:{"general_journal","gl","general"," GL "}){sql("UPDATE gl_journal_batches SET transaction_source=$2 WHERE id=$1",{batch,Json::Value(source)});check(call().result["lines"].size()==2,"database includes accepted G/L source");}
 sql("UPDATE gl_journal_batches SET transaction_source='supplier_payment' WHERE id=$1",{batch});check(call().result["lines"].empty(),"database excludes non-G/L source by default");check(call({tenant,actor},unit,"2026-10-31",false).result["lines"].size()==2,"database includes non-G/L source when gl=false");
 sql("UPDATE gl_journal_batches SET transaction_source='general_journal' WHERE id=$1",{batch});
 sql("UPDATE gl_journal_batches SET status='draft' WHERE id=$1",{batch});check(call().result["lines"].empty(),"draft excluded");sql("UPDATE gl_journal_batches SET status='approved' WHERE id=$1",{batch});check(call().result["lines"].empty(),"unposted approval excluded");sql("UPDATE gl_journal_batches SET status='posted',is_deleted=true WHERE id=$1",{batch});check(call().result["lines"].empty(),"archived batch excluded");sql("UPDATE gl_journal_batches SET is_deleted=false WHERE id=$1",{batch});
 sql("UPDATE gl_journal_lines SET is_deleted=true WHERE id=$1",{liveLine});check(call().result["lines"].size()==1,"archived line excluded");sql("UPDATE gl_journal_lines SET is_deleted=false WHERE id=$1",{liveLine});check(call({tenant,actor},unit,"2026-09-30").result["lines"].empty(),"through-date limit applied");
 check(call().result["accounts"][0]["type"]==0&&!call().result["accounts"][0].isMember("category"),"canonical AccountType only");
 sql("INSERT INTO gl_report_account_mappings(tenant_id,accounting_unit_id,account_id,category,created_by_user_id) VALUES($1,$2,$3,'noncurrent_asset',$4)",{tenant,unit,account,actor});
 check(call().result["accounts"][0]["type"]==0&&!call().result["accounts"][0].isMember("category"),"legacy mappings ignored");
 sql("DROP TABLE gl_report_mapping_events");sql("DROP TABLE gl_report_account_mappings");
 check(call().success,"snapshot works without mapping tables");
 sql("UPDATE gl_accounts SET standard_account_type=-1 WHERE id=$1",{account});check(call().result["accounts"][0]["type"]==-1,"Unknown AccountType returned explicitly");sql("UPDATE gl_accounts SET standard_account_type=0 WHERE id=$1",{account});
 sql("UPDATE users SET is_locked_out=true WHERE id=$1",{actor});check(!call().success,"locked user denied");sql("UPDATE users SET is_locked_out=false WHERE id=$1",{actor});
 auto budget=sql("INSERT INTO gl_budgets(tenant_id,accounting_unit_id,account_id,begin_date,end_date,status) VALUES($1,$2,$3,'2026-10-01','2026-10-31','approved') RETURNING id",{tenant,unit,sales})[0].value["id"];
 sql("INSERT INTO gl_budget_details(tenant_id,accounting_unit_id,budget_id,month,year,budget_amount,revised_amount) VALUES($1,$2,$3,10,2026,100,110)",{tenant,unit,budget});check(call().result["budgets"].size()==1,"approved monthly budget included");sql("UPDATE gl_budgets SET status='draft' WHERE id=$1",{budget});check(call().result["budgets"].empty(),"draft budget excluded");

 // --- balances(): the same ledger, filtered and added up by PostgreSQL ---------
 const std::string ops="80000000-0000-4000-8000-000000000001",dollar="40000000-0000-4000-8000-000000000002";
 sql("INSERT INTO core_currencies(id,code,name) VALUES($1,'USD','Dollar')",{dollar});
 const auto usd=sql("INSERT INTO gl_accounts(tenant_id,accounting_unit_id,account_group_id,account_number,account_name,currency_id,standard_account_type) VALUES($1,$2,$3,'10002','Dollar bank',$4,0) RETURNING id",{tenant,unit,group,dollar})[0].value["id"];
 // date, account, type, debit, credit, currency code, rate, cost center
 auto post=[&](const char* day,Json::Value accountId,const char* type,const char* debit,const char* credit,const char* code="GHS",const char* rate="1",const char* center=""){
  Json::Value v;v["day"]=day;v["type"]=type;v["dr"]=debit;v["cr"]=credit;v["code"]=code;v["rate"]=rate;v["center"]=center;
  sql("INSERT INTO gl_journal_lines(tenant_id,accounting_unit_id,journal_batch_id,account_id,account_name,organization_unit_id,organization_unit_name,debit_amount,credit_amount,base_debit_amount,base_credit_amount,transaction_date,currency_id,currency_code,buy_rate,standard_account_type,batch_number,batch_date)"
   " SELECT $1,$2,$3,a.id,a.account_name,NULLIF(v->>'center','')::uuid,CASE WHEN v->>'center'<>'' THEN 'Operations' END,(v->>'dr')::numeric,(v->>'cr')::numeric,round((v->>'dr')::numeric*(v->>'rate')::numeric,6),round((v->>'cr')::numeric*(v->>'rate')::numeric,6),(v->>'day')::date,k.id,k.code,(v->>'rate')::numeric,(v->>'type')::smallint,'JV-1','2026-10-01'"
   " FROM (SELECT $5::jsonb AS v) x JOIN gl_accounts a ON a.id=$4 JOIN core_currencies k ON k.code=v->>'code'",{tenant,unit,batch,accountId,Json::FastWriter().write(v)});
 };
 post("2025-12-20",account,"0","100","0","GHS","1",ops.c_str());post("2025-12-20",sales,"3","0","100","GHS","1",ops.c_str());
 post("2026-09-10",account,"0","40","0");post("2026-09-10",sales,"3","0","40");
 post("2026-09-15",usd,"0","5","0","USD","11");       // before the period: never restated
 post("2026-10-05",usd,"0","10.000001","0","USD","11.25");post("2026-10-05",usd,"0","10.000001","0","USD","11.25");
 post("2026-10-20",usd,"0","0","3","USD","12",ops.c_str()); // the latest rate
 post("2026-10-21",usd,"0","0","0","USD","99");       // no amount: its rate is ignored
 using Query=FinancialReportService::BalanceQuery;
 auto run=[&](Query q,AuditIdentity who=AuditIdentity{tenant,actor}){return FinancialReportService::balances(std::move(q),who).get();};
 auto october=[&]{Query q;q.unit=unit;q.from="2026-10-01";q.through="2026-10-31";return q;};
 // "date debit credit" for each total of an account
 auto totals=[](const auto& response,const Json::Value& accountId){
  std::string text;
  for(const auto& row:response.result["balances"])if(row["accountId"]==accountId)text+=row["date"].asString()+" "+row["debit"].asString()+" "+row["credit"].asString()+";";
  return text;
 };
 auto refused=[&](Query q,const char* code,const char* label,AuditIdentity who=AuditIdentity{tenant,actor}){auto r=run(q,who);check(!r.success&&r.error["code"]==code,label);};

 refused(october(),"unauthorized","balances: anonymous denied",{});
 refused(october(),"forbidden","balances: cross-tenant user denied",{other,actor});
 {auto q=october();q.unit=unit2;refused(q,"not_found","balances: cross-tenant unit denied");}
 {auto q=october();q.through="2026-02-30";q.from="";refused(q,"validation_error","balances: real through date");}
 {auto q=october();q.from="2026-11-01";refused(q,"validation_error","balances: start after end");}
 {auto q=october();q.account="cash' OR 1=1";refused(q,"validation_error","balances: account must be an ID");}
 {auto q=october();q.costCenter="none";refused(q,"validation_error","balances: cost center must be an ID");}
 {auto q=october();q.revalue=true;q.from="";refused(q,"validation_error","balances: revaluation needs a start date");}
 for(const char* rate:{"0","-1","1e3","12345678901","1.00000000001","abc",""}){auto q=october();q.revalue=true;q.rates["USD"]=rate;refused(q,"validation_error","balances: invalid rate refused");}

 auto period=run(october());if(!period.success)std::cerr<<period.toJson()<<std::endl;
 check(period.success&&period.result["currencyCode"]=="GHS"&&period.result["decimals"]==4&&period.result["companyName"]=="Reports tenant","balances: report heading data");
 check(totals(period,account)=="2025-12-20 100.000000 0.000000;2026-09-10 40.000000 0.000000;2026-10-01 25.123456 0.000000;","balances: split at the fiscal year and the start date");
 check(totals(period,usd)=="2026-09-15 55.000000 0.000000;2026-10-05 225.000022 36.000000;","balances: debits and credits totalled in base currency");
 check(period.result["accounts"].size()==3&&period.result["accounts"][0]["accountGroupId"]==group&&period.result["accounts"][0]["accountHeaderId"].isNull(),"balances: chart headings returned with the accounts");
 check(period.result["postedAccounts"].empty()&&period.result["revaluation"].isNull(),"balances: nothing unusual, no revaluation");
 check(period.result["costCenters"].size()==1&&period.result["costCenters"][0]["id"]==ops&&period.result["costCenters"][0]["name"]=="Operations","balances: cost centers listed");
 {auto q=october();q.from="";check(totals(run(q),account)=="2025-12-20 100.000000 0.000000;2026-09-10 65.123456 0.000000;","balances: as-of totals split at the fiscal year only");}
 sql("UPDATE core_company_profiles SET first_month_of_fiscal_year=10 WHERE tenant_id=$1",{tenant});
 {auto q=october();q.from="";auto r=run(q);check(r.result["fiscalMonth"]==10&&totals(r,account)=="2025-12-20 140.000000 0.000000;2026-10-01 25.123456 0.000000;","balances: company fiscal year start");}
 sql("UPDATE core_company_profiles SET first_month_of_fiscal_year=1 WHERE tenant_id=$1",{tenant});
 {auto q=october();q.from="";q.through="2026-09-30";check(totals(run(q),account)=="2025-12-20 100.000000 0.000000;2026-09-10 40.000000 0.000000;","balances: later postings excluded");}

 {auto q=october();q.costCenter=ops;auto r=run(q);check(totals(r,account)=="2025-12-20 100.000000 0.000000;"&&totals(r,usd)=="2026-10-20 0.000000 36.000000;"&&r.result["costCenters"].size()==1,"balances: cost center filter");}
 {auto q=october();q.costCenter="unassigned";check(totals(run(q),account)=="2026-09-10 40.000000 0.000000;2026-10-01 25.123456 0.000000;","balances: unassigned cost center filter");}
 {auto q=october();q.account=usd.asString();auto r=run(q);check(totals(r,account).empty()&&totals(r,usd)==totals(period,usd)&&r.result["accounts"].size()==3,"balances: account filter keeps the chart");}

 sql("UPDATE gl_journal_batches SET transaction_source='supplier_payment' WHERE id=$1",{batch});
 check(run(october()).result["balances"].empty(),"balances: G/L sources only by default");
 {auto q=october();q.glOnly=false;check(totals(run(q),account)==totals(period,account),"balances: gl=false includes all posted sources");}
 sql("UPDATE gl_journal_batches SET transaction_source=' GL ' WHERE id=$1",{batch});check(totals(run(october()),account)==totals(period,account),"balances: accepted G/L source");
 for(const char* change:{"status='draft'","status='approved'","is_deleted=true"}){sql(std::string("UPDATE gl_journal_batches SET ")+change+" WHERE id=$1",{batch});check(run(october()).result["balances"].empty(),"balances: only live posted batches");sql("UPDATE gl_journal_batches SET status='posted',is_deleted=false WHERE id=$1",{batch});}
 sql("UPDATE gl_journal_lines SET is_deleted=true WHERE id=$1",{liveLine});check(totals(run(october()),account)=="2025-12-20 100.000000 0.000000;2026-09-10 40.000000 0.000000;","balances: archived line excluded");sql("UPDATE gl_journal_lines SET is_deleted=false WHERE id=$1",{liveLine});

 // Accounts closed or given another type after posting stay visible, whatever the filter.
 sql("UPDATE gl_accounts SET is_deleted=true WHERE id=$1",{sales});sql("UPDATE gl_accounts SET standard_account_type=1 WHERE id=$1",{usd});
 {auto q=october();q.account=account.asString();auto r=run(q);const auto& posted=r.result["postedAccounts"];
  check(r.result["accounts"].size()==2&&posted.size()==2&&posted[0]["id"]==sales&&posted[0]["name"]=="Sales"&&posted[0]["type"]==3,"balances: removed account keeps its posted name and type");
  check(posted[1]["id"]==usd&&posted[1]["type"]==0,"balances: posting type differs from the chart");}
 sql("UPDATE gl_journal_lines SET account_name=NULL WHERE account_id=$1 AND transaction_date='2025-12-20'",{sales});
 {auto r=run(october());check(r.result["postedAccounts"][0]["id"]==sales&&r.result["postedAccounts"][0]["name"]=="Sales","balances: removed account named from a later posting");}
 sql("UPDATE gl_accounts SET is_deleted=false WHERE id=$1",{sales});sql("UPDATE gl_accounts SET standard_account_type=0 WHERE id=$1",{usd});

 // Revaluation: each foreign line of the period is restated and rounded on its own.
 auto change=[](const auto& response){std::string text;for(const auto& row:response.result["revaluation"]["changes"])text+=row["currencyCode"].asString()+" "+row["debit"].asString()+" "+row["credit"].asString()+";";return text;};
 {auto q=october();q.revalue=true;auto r=run(q);const auto& currencies=r.result["revaluation"]["currencies"];
  check(currencies.size()==1&&currencies[0]["code"]=="USD"&&currencies[0]["currentRate"]=="12.0000000000"&&currencies[0]["newRate"]=="12.0000000000","revaluation: current rate is the latest one with an amount");
  check(change(r)=="USD 15.000002 0.000000;"&&r.result["revaluation"]["changes"][0]["accountId"]==usd,"revaluation: earlier lines restated at the current rate");
  check(totals(r,usd)==totals(period,usd),"revaluation: recorded totals returned unchanged");}
 {auto q=october();q.revalue=true;q.rates["USD"]="11.3333333333";q.rates["EUR"]="13";auto r=run(q);
  check(r.result["revaluation"]["currencies"].size()==1&&r.result["revaluation"]["currencies"][0]["currentRate"]=="12.0000000000"&&r.result["revaluation"]["currencies"][0]["newRate"]=="11.3333333333","revaluation: entered rate used, unused currency ignored");
  check(change(r)=="USD 1.666668 -2.000000;","revaluation: rounded line by line");}
 {auto q=october();q.revalue=true;q.costCenter="unassigned";q.rates["USD"]="11.25";auto r=run(q);
  check(r.result["revaluation"]["currencies"][0]["currentRate"]=="11.2500000000"&&r.result["revaluation"]["changes"].empty(),"revaluation: cost center scope, no change at the recorded rate");}
 {auto q=october();q.revalue=true;q.account=account.asString();auto r=run(q);check(r.result["revaluation"]["currencies"].empty()&&r.result["revaluation"]["changes"].empty(),"revaluation: no foreign lines in the account scope");}

 sql("INSERT INTO gl_journal_lines(tenant_id,accounting_unit_id,journal_batch_id,account_id,account_name,debit_amount,credit_amount,base_debit_amount,base_credit_amount,transaction_date,currency_id,standard_account_type,batch_number,batch_date) SELECT $1,$2,$3,$4,'Capacity test',1,0,1,0,'2026-10-01',$5,0,'JV-1','2026-10-01' FROM generate_series(1,50000)",{tenant,unit,batch,account,currency});check(call().error["code"]=="validation_error","report capacity never silently truncates");
 check(totals(run(october()),account)=="2025-12-20 100.000000 0.000000;2026-09-10 40.000000 0.000000;2026-10-01 50025.123456 0.000000;","balances: no limit on the number of lines");
 sql("DROP SCHEMA financial_report_test CASCADE");drogon::app().getDbClient()->execute={};PQfinish(db);std::cout<<checks<<" financial report PostgreSQL checks passed\n";
}
