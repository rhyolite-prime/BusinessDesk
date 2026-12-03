// Real PostgreSQL SQL/transaction tests with a synchronous coroutine transport seam.
#include "domain_services/gl/JournalService.h"
#include "domain_services/gl/AccountingPeriodService.h"
#include "controllers/AccountingPeriodController.h"
#include <drogon/orm/CoroMapper.h>
#include <cassert>



#include <algorithm>
#include <cctype>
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
using business_desk::domain_services::JournalService;
using business_desk::utils::AuditIdentity;
const std::string tenant="10000000-0000-4000-8000-000000000001", other="10000000-0000-4000-8000-000000000002", actor="20000000-0000-4000-8000-000000000001", actor2="20000000-0000-4000-8000-000000000002";
int checks=0;
void check(bool value,const char* label){if(!value)throw std::runtime_error(label);++checks;}
int main(){
 auto* db=PQconnectdb(std::getenv("JOURNAL_TEST_DATABASE_URL"));assert(PQstatus(db)==0);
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
 sql("DROP SCHEMA IF EXISTS journal_test CASCADE");sql("CREATE SCHEMA journal_test");sql("SET search_path TO journal_test");
 sql("CREATE TABLE tenants(id uuid PRIMARY KEY,is_deleted boolean NOT NULL DEFAULT false)");sql("CREATE TABLE users(id uuid PRIMARY KEY,tenant_id uuid,first_name text,last_name text,email text,is_deleted boolean NOT NULL DEFAULT false)");
 auto migrate=[&](const char* path){std::ifstream file(path);std::string line,clean;while(std::getline(file,line))if(line.find_first_not_of(" \t")!=std::string::npos&&!line.substr(line.find_first_not_of(" \t")).starts_with("--"))clean+=line+"\n";std::stringstream statements(clean);std::string statement;while(std::getline(statements,statement,';'))if(statement.find_first_not_of(" \n\r\t")!=std::string::npos)sql(statement);};
 migrate("database/migrations/006_system_numbers.sql");migrate("database/migrations/001_create_ledger_schema.sql");migrate("database/migrations/007_cost_centers.sql");migrate("database/migrations/008_company_profiles.sql");
 drogon::app().getDbClient()->execute=sql;
 const std::string unit="30000000-0000-4000-8000-000000000001",unit2="30000000-0000-4000-8000-000000000002",currency="40000000-0000-4000-8000-000000000001",usd="40000000-0000-4000-8000-000000000002",account="50000000-0000-4000-8000-000000000001",account2="50000000-0000-4000-8000-000000000002",foreign="50000000-0000-4000-8000-000000000003",period="60000000-0000-4000-8000-000000000001";
 auto call=[&](std::string op,std::string id="",Json::Value body=Json::Value{},std::string u="30000000-0000-4000-8000-000000000001",AuditIdentity who={tenant,actor}){return JournalService::execute(op,id,u,body,who).get();};
 check(call("list").error["code"]=="schema_not_ready","pending migration diagnosed");migrate("database/migrations/012_journals.sql");migrate("database/migrations/012_journals.down.sql");migrate("database/migrations/012_journals.sql");
 check(call("list").error["code"]=="schema_not_ready","organization migration required");migrate("database/migrations/014_journal_organization_units.sql");migrate("database/migrations/014_journal_organization_units.down.sql");migrate("database/migrations/014_journal_organization_units.sql");
 sql("INSERT INTO tenants(id) VALUES($1),($2)",{tenant,other});sql("INSERT INTO users(id,tenant_id,first_name,last_name,email) VALUES($1,$3,'Ada','Mensah','ada@example.test'),($2,$3,'Kwame','Owusu','kwame@example.test')",{actor,actor2,tenant});
 sql("INSERT INTO core_currencies(id,code,name) VALUES($1,'GHS','Cedi'),($2,'USD','US dollar')",{currency,usd});
 sql("INSERT INTO core_company_profiles(tenant_id,company_name,email,default_currency_id,created_by_user_id) VALUES($1,'Test tenant','test@example.test',$2,$3)",{tenant,currency,actor});
 for(const auto& u:{unit,unit2})sql("INSERT INTO core_accounting_units(id,tenant_id,code,name,base_currency_id) VALUES($1,$2,$4,'Unit',$3)",{u,tenant,currency,u});
 for(auto [u,a,c]:std::vector<std::tuple<std::string,std::string,std::string>>{{unit,account,currency},{unit,account2,currency},{unit,foreign,usd}}){auto group=sql("INSERT INTO gl_account_groups(tenant_id,accounting_unit_id,name,standard_account_type) VALUES($1,$2,$3,0) RETURNING id",{tenant,u,a})[0].value["id"];sql("INSERT INTO gl_accounts(id,tenant_id,accounting_unit_id,account_group_id,account_number,account_name,currency_id,standard_account_type) VALUES($1,$2,$3,$4,$6,'Cash',$5,0)",{a,tenant,u,group,c,a});}
 sql("INSERT INTO gl_accounting_periods(id,tenant_id,accounting_unit_id,period,period_start_date,period_end_date) VALUES($1,$2,$3,202610,'2026-10-01','2026-10-31')",{period,tenant,unit});
 Json::Value input;input["accountingUnitId"]=unit;input["batchDate"]="2026-10-20";input["description"]="Test journal";input["isMultiCurrency"]=false;input["lines"]=Json::arrayValue;
 for(int i=0;i<2;i++){Json::Value l;l["accountId"]=i?account2:account;l["currencyId"]=currency;l["exchangeRate"]="1";l["debit"]=i?"0":"1.123456";l["credit"]=i?"1.123456":"0";input["lines"].append(l);}
 auto create=[&](Json::Value b){auto r=call("create","",b);if(!r.success)std::cerr<<r.toJson()<<std::endl;return r;};
 check(!call("list","",{},unit,{}).success,"anonymous denied");check(!call("list","",{},unit,{other,actor}).success,"foreign tenant denied");check(call("options").result["accounts"].size()==3,"real accounts");check(call("options").result["periods"].size()==1,"real periods");
 check(call("next-number").error["code"]=="validation_error","missing journal system number diagnosed");
 const auto templateId=sql("INSERT INTO core_system_numbers(module_id,item_name,key,prefix,suffix,padding,last_no,created_by_user_id) VALUES(1,'Journal','journal-batch-id','JV-','/26',5,10,$1) RETURNING id",{actor})[0].value["id"];
 const auto numberId=sql("INSERT INTO core_system_numbers(tenant_id,source_template_id,module_id,item_name,key,prefix,suffix,padding,last_no,created_by_user_id) SELECT $1,id,module_id,item_name,key,prefix,suffix,padding,last_no,$2 FROM core_system_numbers WHERE id=$3 RETURNING id",{tenant,actor,templateId})[0].value["id"];
 check(call("next-number").result["batchNumber"]=="JV-00011/26","system number preview uses prefix suffix and padding");
 check(sql("SELECT last_no FROM core_system_numbers WHERE id=$1",{numberId})[0].value["last_no"]==10,"preview leaves counter unchanged");
 auto r=create(input);check(r.success,"create local draft");auto row=r.result;const auto id=row["id"].asString();check(row["status"]=="draft"&&row["totalDebit"]=="1.123456"&&row["lines"].size()==2,"exact local draft");check(sql("SELECT count(*)::int AS n FROM gl_account_balances")[0].value["n"]==0,"draft does not post");check(call("get",id).success&&call("list").result["total"].asInt()==1,"get/list persisted");check(!call("get",id,{},unit2).success,"unit isolation");
 const std::string legacyCenter="70000000-0000-4000-8000-000000000099";
 sql("INSERT INTO core_cost_centers(id,tenant_id,name,created_by_user_id) VALUES($1,$2,'Legacy unit',$3)",{legacyCenter,tenant,actor});
 migrate("database/migrations/014_journal_organization_units.down.sql");sql("UPDATE gl_journal_lines SET cost_center_id=$2 WHERE journal_batch_id=$1 AND is_deleted=false",{id,legacyCenter});
 sql("UPDATE gl_journal_lines SET organization_unit_id=$2 WHERE journal_batch_id=$1 AND is_deleted=false",{id,unit});bool migrationConflict=false;try{migrate("database/migrations/014_journal_organization_units.sql");}catch(const std::exception&){migrationConflict=true;sql("ROLLBACK");}check(migrationConflict,"migration refuses conflicting legacy IDs atomically");sql("UPDATE gl_journal_lines SET organization_unit_id=NULL WHERE journal_batch_id=$1 AND is_deleted=false",{id});
 sql("UPDATE gl_journal_lines SET is_deleted=true WHERE journal_batch_id=$1",{id});bool archivedConflict=false;try{migrate("database/migrations/014_journal_organization_units.sql");}catch(const std::exception&){archivedConflict=true;sql("ROLLBACK");}check(archivedConflict,"migration does not silently discard archived cost-center IDs");sql("UPDATE gl_journal_lines SET is_deleted=false WHERE journal_batch_id=$1",{id});
 migrate("database/migrations/014_journal_organization_units.sql");auto migrated=call("get",id);check(migrated.success&&migrated.result["lines"][0]["organizationUnitId"]==legacyCenter&&migrated.result["lines"][0]["organizationUnitName"]=="Legacy unit","migration preserves existing live selection and resolves its name");
 auto second=create(input);check(second.success&&second.result["batchNumber"]!=row["batchNumber"],"multiple null-key drafts and unique sequences");check(call("next-number").result["reserved"]==false,"preview does not reserve");
 auto update=input;update["version"]=row["version"];update["description"]="Edited";for(int i=0;i<2;i++)update["lines"][i]["id"]=row["lines"][i]["id"];
 r=call("update",id,update,unit,{tenant,actor2});check(r.success&&r.result["version"]==2&&r.result["lines"][0]["id"]==row["lines"][0]["id"],"update stable IDs and version");check(!call("update",id,update).success,"stale update rejected");row=r.result;
 check(sql("SELECT last_modified_by_user_id FROM gl_journal_batches WHERE id=$1",{id})[0].value["last_modified_by_user_id"]==actor2,"modify audit");
 for(auto field:{"tenantId","status","batchNumber","createdByUserId","totalDebit"}){auto bad=input;bad[field]="spoof";check(!call("create","",bad).success,"server-owned fields rejected");}
 for(auto invalid:{"-1","0.1234567","100000000000000","1e3"}){auto bad=input;bad["lines"][0]["debit"]=invalid;check(!call("create","",bad).success,"invalid money rejected");}
 auto bad=input;bad["lines"][0]["accountId"]=foreign;check(!call("create","",bad).success,"GL/currency mismatch denied");bad=input;bad["lines"][0]["credit"]="1";check(!call("create","",bad).success,"both sides rejected");bad=input;bad["lines"][0]["exchangeRate"]="2";check(!call("create","",bad).success,"base rate must be one");bad=input;bad["lines"][0]["organizationUnitId"]=unit;check(!call("create","",bad).success,"fake organizations rejected");bad=input;bad["lines"][0]["debit"]=1;check(!call("create","",bad).success,"JSON numeric money rejected");
 Json::Value post;post["accountingUnitId"]=unit;post["version"]=row["version"];check(!call("post",id,post).success,"period required for posting");post["periodId"]=period;
 sql("UPDATE gl_accounting_periods SET status='closed' WHERE id=$1 AND is_deleted=false",{period});check(!call("post",id,post).success,"closed period prevents posting");sql("UPDATE gl_accounting_periods SET status='open' WHERE id=$1 AND is_deleted=false",{period});
 // Inject an actual SQL error after the balance update: whole posting must roll back.
 bool lockVerified=false;bool breakHistory=true;drogon::app().getDbClient()->execute=[&](const std::string& q,const std::vector<Json::Value>& p){if(!lockVerified&&q.find("core_accounting_units")!=std::string::npos&&q.find("FOR UPDATE")!=std::string::npos){
 auto result=sql(q,p);auto* c=PQconnectdb(std::getenv("JOURNAL_TEST_DATABASE_URL"));const char* value=unit.c_str();auto* locked=PQexecParams(c,"SELECT id FROM journal_test.core_accounting_units WHERE id=$1 FOR UPDATE NOWAIT",1,nullptr,&value,nullptr,nullptr,0);const char* code=PQresultErrorField(locked,'C');check(code&&std::string(code)=="55P03","competing connection cannot acquire posting unit lock");PQclear(locked);PQfinish(c);lockVerified=true;return result;}
 if(breakHistory&&q.find("INSERT INTO gl_journal_history")!=std::string::npos)sql("SELECT 1/0");return sql(q,p);};check(!call("post",id,post).success,"posting failure surfaced");breakHistory=false;check(call("get",id).result["status"]=="draft"&&sql("SELECT count(*)::int AS n FROM gl_account_balances")[0].value["n"]==0,"posting rollback includes status/balances");
 r=call("post",id,post);if(!r.success)std::cerr<<r.toJson()<<std::endl;check(r.success&&r.result["status"]=="posted","final posting");check(sql("SELECT debit_balance::text AS d FROM gl_account_balances WHERE account_id=$1",{account})[0].value["d"]=="1.123456","local balance exact");check(call("post",id,post).success&&sql("SELECT debit_balance::text AS d FROM gl_account_balances WHERE account_id=$1",{account})[0].value["d"]=="1.123456","repeat post cannot double balances");check(sql("SELECT count(*)::int AS n FROM gl_journal_history WHERE journal_batch_id=$1 AND is_deleted=false",{id})[0].value["n"]==1,"one posting snapshot");
 update["version"]=r.result["version"];check(!call("update",id,update).success,"posted immutable");Json::Value del;del["accountingUnitId"]=unit;del["version"]=r.result["version"];check(!call("delete",id,del).success,"posted delete denied");
 auto fx=input;fx["isMultiCurrency"]=true;fx["lines"][0]["accountId"]=foreign;fx["lines"][0]["currencyId"]=usd;fx["lines"][0]["exchangeRate"]="12.5";fx["lines"][0]["debit"]="2.000001";fx["lines"][1]["credit"]="25.000013";
 r=create(fx);check(r.success&&r.result["totalDebit"]=="25.000013","FX half-up conversion exact");auto fxId=r.result["id"].asString();
 auto fxEdit=fx;fxEdit["version"]=r.result["version"];for(int i=0;i<2;i++)fxEdit["lines"][i]["id"]=r.result["lines"][i]["id"];fxEdit["lines"][0]["exchangeRate"]="13.5";fxEdit["lines"][1]["credit"]="27.000014";
 r=call("update",fxId,fxEdit);check(r.success&&r.result["totalDebit"]=="27.000014","FX draft rate/amount update");post["version"]=r.result["version"];check(call("post",fxId,post).success,"mixed-currency posting");auto bal=sql("SELECT debit_balance::text AS d,foreign_debit_balance::text AS f FROM gl_account_balances WHERE account_id=$1",{foreign})[0].value;check(bal["d"]=="27.000014"&&bal["f"]=="2.000001","base and transaction balances distinct");
 auto unbalanced=input;unbalanced["lines"][1]["credit"]="2";r=create(unbalanced);check(r.success,"unbalanced drafts allowed");post["version"]=r.result["version"];check(!call("post",r.result["id"].asString(),post).success,"unbalanced posting denied");
 del["version"]=second.result["version"];check(call("delete",second.result["id"].asString(),del).success,"draft delete");check(!call("get",second.result["id"].asString()).success,"deleted draft hidden");check(sql("SELECT count(*)::int AS n FROM gl_journal_lines WHERE journal_batch_id=$1 AND is_deleted=false",{second.result["id"]})[0].value["n"]==0,"live lines soft deleted");
 // Reorder retained lines and archive removed ones without restoring IDs.
 auto reorder=create(input);const std::string reorderId=reorder.result["id"].asString();auto reordered=input;reordered["version"]=reorder.result["version"];reordered["lines"][0]["id"]=reorder.result["lines"][1]["id"];reordered["lines"][0]["accountId"]=account2;reordered["lines"][1]["id"]=reorder.result["lines"][0]["id"];reordered["lines"][1]["accountId"]=account;
 auto shuffled=call("update",reorderId,reordered);check(shuffled.success&&shuffled.result["lines"][0]["id"]==reorder.result["lines"][1]["id"],"stable line IDs can be reordered");
 reordered["version"]=shuffled.result["version"];reordered["lines"][0]["id"]=row["lines"][0]["id"];check(!call("update",reorderId,reordered).success,"other batch line IDs rejected");
 auto replace=input;replace["version"]=shuffled.result["version"];auto replaced=call("update",reorderId,replace);check(replaced.success&&replaced.result["lines"][0]["id"]!=shuffled.result["lines"][0]["id"],"omitted IDs create new live lines");
 auto archived=sql("SELECT is_deleted,line_number FROM gl_journal_lines WHERE id=$1",{shuffled.result["lines"][0]["id"]})[0].value;check(archived["is_deleted"].asBool()&&archived["line_number"].asInt()==1,"removed line retains audited history/position");
 shuffled=replaced;
 for(auto col:{"allow_manual_posting","is_control_account"}){const std::string value=std::string(col)=="allow_manual_posting"?"false":"true";sql(std::string("UPDATE gl_accounts SET ")+col+"="+value+" WHERE id=$1 AND is_deleted=false",{account});check(!call("create","",input).success,"manual/control restrictions enforced");sql(std::string("UPDATE gl_accounts SET ")+col+"="+(value=="true"?"false":"true")+" WHERE id=$1 AND is_deleted=false",{account});}
 sql("UPDATE core_currencies SET is_active=false WHERE id=$1 AND is_deleted=false",{usd});check(!call("create","",fx).success,"inactive currency denied");sql("UPDATE core_currencies SET is_active=true WHERE id=$1 AND is_deleted=false",{usd});
 auto dateMismatch=input;dateMismatch["lines"][0]["transactionDate"]="2026-11-01";auto mismatched=create(dateMismatch);post["version"]=mismatched.result["version"];check(!call("post",mismatched.result["id"].asString(),post).success,"out-of-period line cannot post");
 sql("UPDATE gl_journal_lines SET is_reconciled=true WHERE journal_batch_id=$1 AND is_deleted=false",{reorderId});auto processedBody=input;processedBody["version"]=shuffled.result["version"];check(!call("update",reorderId,processedBody).success,"processed draft lines protected");
 auto policy=sql("INSERT INTO gl_approval_policies(tenant_id,accounting_unit_id,transaction_type) VALUES($1,$2,'general_journal') RETURNING id",{tenant,unit})[0].value["id"];
 auto blocked=create(input);post["version"]=blocked.result["version"];check(call("post",blocked.result["id"].asString(),post).error["code"]=="approval_required","configured approval policy cannot be bypassed");sql("UPDATE gl_approval_policies SET is_active=false WHERE id=$1",{policy});
 drogon::TestTransaction::failCommit=true;check(!call("create","",input).success,"commit failure surfaced");drogon::TestTransaction::failCommit=false;
 check(lockVerified,"real connection locking exercised");
 auto extreme=fx;extreme["lines"][0]["debit"]="0.000001";extreme["lines"][0]["exchangeRate"]="9999999999.9999999999";extreme["lines"][1]["credit"]="10000";auto maxRate=create(extreme);check(maxRate.success,"maximum numeric(20,10) rate allowed");post["version"]=maxRate.result["version"];check(call("post",maxRate.result["id"].asString(),post).success,"rate weighting does not overflow at rounding boundary");
 auto mixedLocal=fx;mixedLocal["isMultiCurrency"]=false;check(!create(mixedLocal).success,"mixed currencies require multi-currency mode");
 auto singleForeign=input;singleForeign["isMultiCurrency"]=false;for(auto& line:singleForeign["lines"]){line["accountId"]=foreign;line["currencyId"]=usd;line["exchangeRate"]="12.5";}
 check(!call("create","",singleForeign).success,"foreign single-currency journal rejected in local mode");
 sql("UPDATE core_company_profiles SET default_currency_id=NULL WHERE tenant_id=$1",{tenant});check(!call("options").success,"missing company default blocks journal entry");
 sql("UPDATE core_company_profiles SET default_currency_id=$2 WHERE tenant_id=$1",{tenant,usd});check(!call("options").success,"unit/company currency mismatch cannot mix ledger base balances");
 sql("UPDATE core_company_profiles SET default_currency_id=$2 WHERE tenant_id=$1",{tenant,currency});check(call("options").result["baseCurrencyId"]==currency,"company profile is local currency reference");
 sql("UPDATE core_company_profiles SET is_deleted=true WHERE tenant_id=$1",{tenant});check(!call("options").success,"deleted company profile never supplies journal currency");sql("UPDATE core_company_profiles SET is_deleted=false WHERE tenant_id=$1",{tenant});

 const std::string center="70000000-0000-4000-8000-000000000001",center2="70000000-0000-4000-8000-000000000002";
 sql("INSERT INTO core_cost_centers(id,tenant_id,name,created_by_user_id) VALUES($1,$3,'Head office',$4),($2,$3,'Branch',$4)",{center,center2,tenant,actor});
 sql("UPDATE core_cost_centers SET parent_id=$2 WHERE id=$1",{center2,center});
 auto centerOptions=call("options");bool rootFound=false,childFound=false;
 for(const auto& c:centerOptions.result["costCenters"]){if(c["id"]==center)rootFound=c["parentId"].isNull();if(c["id"]==center2)childFound=c["parentId"]==center;}
 check(rootFound&&childFound,"journal cost center options include null roots and parent IDs for hierarchy");
 sql("UPDATE core_cost_centers SET parent_id=NULL WHERE id=$1",{center2});
 auto orgBody=input;for(auto& l:orgBody["lines"])l["organizationUnitId"]=center;
 auto orgSaved=create(orgBody);check(orgSaved.success&&orgSaved.result["lines"][0]["organizationUnitId"]==center&&orgSaved.result["lines"][0]["organizationUnitName"]=="Head office","organization id and server-derived name saved on create");
 auto orgId=orgSaved.result["id"].asString();orgBody["version"]=orgSaved.result["version"];for(int i=0;i<2;i++){orgBody["lines"][i]["id"]=orgSaved.result["lines"][i]["id"];orgBody["lines"][i]["organizationUnitId"]=center2;}
 auto orgEdited=call("update",orgId,orgBody);check(orgEdited.success&&orgEdited.result["lines"][0]["organizationUnitId"]==center2&&orgEdited.result["lines"][0]["organizationUnitName"]=="Branch","editing organization replaces both persisted fields");
 auto forged=orgBody;forged["lines"][0]["organizationUnitName"]="Forged name";check(!call("create","",forged).success,"organization name cannot be forged");forged=input;forged["lines"][0]["organizationUnitId"]=center;forged["lines"][0]["costCenterId"]=center2;check(!call("create","",forged).success,"conflicting organization and compatibility alias rejected");
 sql("UPDATE core_cost_centers SET allowed_user_ids=$2::jsonb WHERE id=$1",{center,"[\"10000000-0000-4000-8000-000000000099\"]"});
 check(!call("create","",orgSaved).success&&call("create","",orgSaved).error["message"]=="You do not have permission to post to this cost center.","disallowed cost center rejected on journal create");
 sql("UPDATE core_cost_centers SET allowed_user_ids=$2::jsonb WHERE id=$1",{center,Json::FastWriter().write([&](){Json::Value a=Json::arrayValue;a.append(actor);return a;}())});
 check(call("create","",orgSaved).success,"allowed cost center permitted on journal create");
 sql("UPDATE core_cost_centers SET allowed_user_ids='[]'::jsonb WHERE id=$1",{center});
 auto clearedOrg=orgBody;clearedOrg["version"]=orgEdited.result["version"];for(auto& l:clearedOrg["lines"])l["organizationUnitId"]=Json::nullValue;auto clearedResult=call("update",orgId,clearedOrg);check(clearedResult.success&&clearedResult.result["lines"][0]["organizationUnitId"].isNull()&&clearedResult.result["lines"][0]["organizationUnitName"]=="","clearing selection clears both stored organization fields");orgBody["version"]=clearedResult.result["version"];orgEdited=call("update",orgId,orgBody);check(orgEdited.success,"organization may be selected again after clearing");
 Json::Value orgPost;orgPost["accountingUnitId"]=unit;orgPost["periodId"]=period;orgPost["version"]=orgEdited.result["version"];check(call("post",orgId,orgPost).success,"organization-tagged journal posts after column removal");check(sql("SELECT cost_center_id FROM gl_account_balances WHERE account_id=$1 AND cost_center_id=$2",{account,center2}).size()==1,"manual-journal balance dimension remains compatible with historical postings");
 check(sql("SELECT organization_unit_id FROM gl_journal_lines WHERE journal_batch_id=$1 AND is_deleted=false",{orgId})[0].value["organization_unit_id"]==center2,"organization survives posting");check(sql("SELECT count(*)::int AS n FROM information_schema.columns WHERE table_schema='journal_test' AND table_name='gl_journal_lines' AND column_name='cost_center_id'")[0].value["n"]==0,"redundant journal cost-center column dropped");
 auto periodCall=[&](std::string op,std::string pid="",Json::Value payload=Json::Value{},std::string u="30000000-0000-4000-8000-000000000001",AuditIdentity who=AuditIdentity{tenant,actor}){return business_desk::domain_services::AccountingPeriodService::execute(op,pid,u,payload,who).get();};
 check(periodCall("list").error["code"]=="schema_not_ready","period management requires explicit migration");
 migrate("database/migrations/013_accounting_period_management.sql");migrate("database/migrations/013_accounting_period_management.down.sql");migrate("database/migrations/013_accounting_period_management.sql");
 check(!periodCall("list","",{},unit,{}).success,"anonymous period access denied");check(!periodCall("list","",{},unit,{other,actor}).success,"other tenant cannot access unit periods");
 Json::Value year;year["year"]=2026;check(periodCall("list","",year).result["items"].size()==1,"period year listing is live and unit scoped");year["year"]=2027;check(periodCall("list","",year).result["items"].empty(),"year filter excludes other periods");year["year"]="bad";check(!periodCall("list","",year).success,"invalid period year rejected");
 Json::Value pc;pc["accountingUnitId"]=unit;pc["period"]=202611;pc["beginDate"]="2026-11-01";pc["endDate"]="2026-11-30";
 auto malformed=pc;malformed["period"]=202613;check(!periodCall("create","",malformed).success,"invalid YYYYMM month rejected");malformed=pc;malformed["beginDate"]="2026-02-30";check(!periodCall("create","",malformed).success,"impossible period date rejected");malformed=pc;malformed["beginDate"]="2026-12-01";check(!periodCall("create","",malformed).success,"reverse dates rejected");malformed=pc;malformed["createdByUserId"]=actor2;check(!periodCall("create","",malformed).success,"client period audit rejected");malformed=pc;malformed["status"]="open";check(!periodCall("create","",malformed).success,"client cannot create open period bypassing workflow");
 lockVerified=false;auto managed=periodCall("create","",pc);check(lockVerified,"period mutation holds the same real posting unit lock");check(managed.success&&managed.result["status"]=="closed"&&managed.result["version"]==1,"new period starts closed with version one");auto pid=managed.result["id"].asString();check(managed.result["createdByUserId"]==actor,"period creation stamped from authenticated actor");
 malformed=pc;malformed["period"]=202612;malformed["beginDate"]="2026-11-30";malformed["endDate"]="2026-12-31";check(!periodCall("create","",malformed).success,"inclusive date overlap rejected even for closed periods");malformed=pc;malformed["beginDate"]="2026-12-01";malformed["endDate"]="2026-12-31";check(periodCall("create","",malformed).error["code"]=="conflict","duplicate period code rejected atomically");
 Json::Value change;change["accountingUnitId"]=unit;change["version"]=1;change["reason"]="Open for November processing";
 check(!periodCall("open",pid,change,unit2).success,"period operation scope mismatch rejected");
 auto opened=periodCall("open",pid,change);check(opened.success&&opened.result["status"]=="open"&&opened.result["version"]==2,"period opening persisted");check(periodCall("close",pid,change).error["code"]=="conflict","stale status transition rejected");change["version"]=2;change["reason"]=" ";check(!periodCall("close",pid,change).success,"transition reason mandatory");change["reason"]="Month end controls";
 auto closed=periodCall("close",pid,change);check(closed.success&&closed.result["status"]=="closed"&&!closed.result["lastClosedAt"].isNull()&&closed.result["closedByUserId"]==actor,"closing records timestamp actor and reason");
 sql("UPDATE users SET tenant_id=$2 WHERE id=$1 AND is_deleted=false",{actor,other});check(periodCall("history",pid).result["items"][0]["actorFullName"].isNull(),"period history never joins actor identity across tenant scope");sql("UPDATE users SET tenant_id=$2 WHERE id=$1 AND is_deleted=false",{actor,tenant});auto events=periodCall("history",pid);check(events.result["items"][0]["actorFullName"]=="Ada Mensah"&&events.result["items"][0]["actorEmail"]=="ada@example.test","period actors resolved to scoped full name and email");sql("UPDATE users SET is_deleted=true WHERE id=$1",{actor});check(periodCall("history",pid).result["items"][0]["actorEmail"].isNull(),"deleted actor identity not exposed");sql("UPDATE users SET is_deleted=false WHERE id=$1",{actor});check(events.success&&events.result["items"].size()==3&&events.result["items"][0]["reason"]=="Month end controls","append-only transition history returned");check(!periodCall("history",pid,{},unit2).success,"history cannot cross unit scope");
 auto november=input;november["batchDate"]="2026-11-15";november["periodId"]=pid;for(auto& l:november["lines"])l["transactionDate"]="2026-11-15";
 auto pending=create(november);check(pending.success,"closed period may retain an unposted draft");Json::Value postNovember;postNovember["accountingUnitId"]=unit;postNovember["periodId"]=pid;postNovember["version"]=pending.result["version"];auto pendingId=pending.result["id"].asString();
 check(call("post",pendingId,postNovember).error["code"]=="conflict","managed closed period blocks real journal posting");change["version"]=3;change["reason"]="Reopen after review";auto reopened=periodCall("open",pid,change);check(reopened.success&&reopened.result["version"]==4,"closed period can be reopened with audit reason");
 check(call("options").result["periods"].size()==2,"newly open period appears in journal posting options");auto postedNovember=call("post",pendingId,postNovember);check(postedNovember.success&&postedNovember.result["status"]=="posted"&&postedNovember.result["periodId"]==pid,"real journal posts into newly managed open period");
 change["version"]=4;change["reason"]="Close after postings";check(periodCall("close",pid,change).success,"period with existing postings closes without reversing journals");check(call("options").result["periods"].size()==1,"closed period removed from posting choices");auto beforeBalance=sql("SELECT sum(debit_balance)::text AS n FROM gl_account_balances")[0].value["n"];check(call("post",pendingId,postNovember).success,"repeat post remains idempotent even after period closed");check(sql("SELECT sum(debit_balance)::text AS n FROM gl_account_balances")[0].value["n"]==beforeBalance,"repeat post after close does not duplicate balances");
 sql("UPDATE gl_accounting_periods SET status='locked' WHERE id=$1 AND is_deleted=false",{pid});change["version"]=5;check(periodCall("open",pid,change).error["code"]=="conflict","locked period cannot be reopened through normal workflow");
 malformed=pc;malformed["period"]=202612;malformed["beginDate"]="2026-12-01";malformed["endDate"]="2026-12-31";drogon::TestTransaction::failCommit=true;check(!periodCall("create","",malformed).success,"period commit failure reported");drogon::TestTransaction::failCommit=false;check(sql("SELECT count(*)::int AS n FROM gl_accounting_periods WHERE period=202612")[0].value["n"]==0,"period and creation event roll back on commit failure");
 sql("UPDATE gl_accounting_periods SET is_deleted=true WHERE id=$1",{pid});check(!periodCall("history",pid).success&&!periodCall("open",pid,change).success,"deleted period cannot be read or manipulated");
 AccountingPeriodController periodController;auto periodRequest=std::make_shared<drogon::HttpRequest>();periodRequest->attributes()->insert("tenantId",tenant);periodRequest->attributes()->insert("tenantUserId",actor);periodRequest->parameters["accountingUnitId"]=unit;periodRequest->parameters["year"]="2026";
 auto periodHttp=periodController.list(periodRequest).get();check(periodHttp->status==200&&periodHttp->headers["Cache-Control"]=="no-store","real period controller listing and cache headers");periodRequest->parameters["year"]="oops";check(periodController.list(periodRequest).get()->status==400,"controller validates year without coercion");periodRequest->parameters.erase("year");periodRequest->json=std::make_shared<Json::Value>(pc);(*periodRequest->json)["accountingUnitId"]=unit2;check(periodController.create(periodRequest).get()->status==400,"controller rejects query/body unit mismatch");periodRequest->json.reset();check(periodController.create(periodRequest).get()->status==400,"controller rejects missing create body");
 // New previews use formatted tenant system numbers; stale previews skip every used value.
 auto numbered=input;numbered["periodId"]=Json::nullValue;
 sql("UPDATE core_system_numbers SET prefix='N-',suffix='/X',format_pattern='{SUFFIX}/{NO}-{PREFIX}',padding=3,last_no=40 WHERE id=$1",{numberId});
 auto preview=call("next-number");check(preview.success&&preview.result["batchNumber"]=="/X/041-N-","custom token order and literal separators");
 numbered["batchNumber"]=preview.result["batchNumber"];
 auto firstNumber=create(numbered);check(firstNumber.success&&firstNumber.result["batchNumber"]==numbered["batchNumber"],"unused form preview saved unchanged");
 auto duplicateNumber=create(numbered);check(duplicateNumber.success&&duplicateNumber.result["batchNumber"]=="/X/042-N-","stale preview collision increments before insert");
 check(duplicateNumber.result["lines"][0].isObject()&&sql("SELECT batch_number FROM gl_journal_lines WHERE journal_batch_id=$1 AND is_deleted=false",{duplicateNumber.result["id"]})[0].value["batch_number"]=="/X/042-N-","line batch number matches saved header");
 sql("UPDATE gl_journal_batches SET is_deleted=true WHERE id=$1",{firstNumber.result["id"]});
 auto archivedNumber=create(numbered);check(archivedNumber.success&&archivedNumber.result["batchNumber"]=="/X/043-N-","archived and multiple used numbers skipped");
 auto unusedOlder=numbered;unusedOlder["batchNumber"]="/X/039-N-";
 auto savedOlder=create(unusedOlder);check(savedOlder.success&&savedOlder.result["batchNumber"]=="/X/039-N-","unused earlier preview kept unchanged");
 check(sql("SELECT last_no FROM core_system_numbers WHERE id=$1",{numberId})[0].value["last_no"]==43,"older unused preview does not rewind counter");
 sql("INSERT INTO gl_journal_batches(tenant_id,accounting_unit_id,batch_number,batch_date,batch_description,created_by_user_id) VALUES($1,$2,'/X/050-N-','2026-10-20','Other unit',$3)",{tenant,unit2,actor});
 auto crossUnitNumber=numbered;crossUnitNumber["batchNumber"]="/X/050-N-";
 auto crossUnitSaved=create(crossUnitNumber);check(crossUnitSaved.success&&crossUnitSaved.result["batchNumber"]=="/X/051-N-","number used in another tenant unit is skipped");
 bool numberLockVerified=false;
 drogon::app().getDbClient()->execute=[&](const std::string& q,const std::vector<Json::Value>& p){
  auto result=sql(q,p);
  if(!numberLockVerified&&q.find("FROM core_system_numbers")!=std::string::npos&&q.find("FOR UPDATE")!=std::string::npos) {
   auto* c=PQconnectdb(std::getenv("JOURNAL_TEST_DATABASE_URL"));auto numberUuid=numberId.asString();const char* value=numberUuid.c_str();
   auto* locked=PQexecParams(c,"SELECT id FROM journal_test.core_system_numbers WHERE id=$1 FOR UPDATE NOWAIT",1,nullptr,&value,nullptr,nullptr,0);
   const char* code=PQresultErrorField(locked,'C');check(code&&std::string(code)=="55P03","concurrent allocator cannot acquire system number lock");PQclear(locked);PQfinish(c);numberLockVerified=true;
  }
  return result;
 };
 check(create(numbered).success&&numberLockVerified,"journal allocation holds number row lock through creation");
 drogon::app().getDbClient()->execute=sql;
 auto malformedNumber=numbered;malformedNumber["batchNumber"]="arbitrary";check(!call("create","",malformedNumber).success,"arbitrary client number rejected");
 sql("UPDATE core_system_numbers SET prefix='CHANGED-' WHERE id=$1",{numberId});check(!call("create","",numbered).success,"settings changed since preview requires reload");
 sql("UPDATE core_system_numbers SET prefix='N-' WHERE id=$1",{numberId});
 const auto beforeNumber=sql("SELECT last_no FROM core_system_numbers WHERE id=$1",{numberId})[0].value["last_no"];
 drogon::TestTransaction::failCommit=true;check(!call("create","",numbered).success,"numbered commit failure surfaced");drogon::TestTransaction::failCommit=false;
 check(sql("SELECT last_no FROM core_system_numbers WHERE id=$1",{numberId})[0].value["last_no"]==beforeNumber,"counter rollback with journal");
 sql("UPDATE core_system_numbers SET last_no=2147483647 WHERE id=$1",{numberId});check(call("next-number").error["code"]=="conflict","exhausted number fails cleanly");
 sql("UPDATE core_system_numbers SET last_no=43,is_deleted=true WHERE id=$1",{numberId});check(!call("next-number").success&&!call("create","",numbered).success,"archived system number unavailable");
 sql("UPDATE core_system_numbers SET is_deleted=false WHERE id=$1",{numberId});
 sql("UPDATE gl_accounts SET is_deleted=true WHERE id=$1 AND is_deleted=false",{account});check(!call("create","",input).success,"deleted account rejected");check(call("options").result["accounts"].size()==2,"deleted account omitted");
 sql("DROP SCHEMA journal_test CASCADE");PQfinish(db);std::cout<<checks<<" journal PostgreSQL checks passed\n";
}
