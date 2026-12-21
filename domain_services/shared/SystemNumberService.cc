#include "SystemNumberService.h"
#include "utils/TransactionUtil.h"
#include <regex>
#include <cstdint>
#include <set>
#include <stdexcept>
namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;
dto::BaseApiResponse fail(const char* code,const char* message){dto::BaseApiResponse r;r.error["code"]=code;r.error["message"]=message;return r;}
bool uuid(const std::string& s){static const std::regex pattern("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");return std::regex_match(s,pattern);}
std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");return a==std::string::npos?"":s.substr(a,b-a+1);}
bool validate(Json::Value& b){
 if(!b.isObject()||b.size()!=8)return false;
 for(const auto& key:b.getMemberNames())if(key!="moduleId"&&key!="itemName"&&key!="key"&&key!="prefix"&&key!="suffix"&&key!="formatPattern"&&key!="padding"&&key!="lastNo")return false;
 for(const auto& key:{"moduleId","padding","lastNo"})if(!b[key].isInt()||b[key].asInt()<0)return false;
 if(b["padding"].asInt()>18)return false;
 for(const auto& key:{"itemName","key","prefix","suffix","formatPattern"}){
  if(!b[key].isString())return false;
  auto s=b[key].asString();if(std::string(key)!="prefix"&&std::string(key)!="suffix")s=trim(s);
  if(s.size()>(std::string(key)=="formatPattern"?50:100)||s.find('\0')!=std::string::npos)return false;
  if((std::string(key)=="itemName"||std::string(key)=="key")&&s.empty())return false;b[key]=s;
 }
 auto pattern=b["formatPattern"].asString();const auto number=pattern.find("{NO}");
 if(number==std::string::npos||pattern.find("{NO}",number+4)!=std::string::npos)return false;
 for(const auto& token:{"{NO}","{PREFIX}","{SUFFIX}"}){size_t pos;while((pos=pattern.find(token))!=std::string::npos)pattern.erase(pos,std::string(token).size());}
 return pattern.find_first_of("{}") == std::string::npos;
}
Json::Value record(const Row& row,bool effective=false){
 Json::Value r;for(const auto& k:{"id","key","prefix","suffix"})r[k]=row[k].as<std::string>();
 r["itemName"]=row["item_name"].as<std::string>();r["formatPattern"]=row["format_pattern"].as<std::string>();
 r["moduleId"]=row["module_id"].as<int>();r["padding"]=row["padding"].as<int>();
 // Tenant templates keep a high-water last_no; tenant copies show the active
 // business's counter (effective_last_no) so the screen reflects real numbering.
 r["lastNo"]=(effective?row["effective_last_no"]:row["last_no"]).as<int>();return r;
}
drogon::Task<dto::BaseApiResponse> run(DbClientPtr db,std::string op,std::string id,Json::Value body,int page,int size,std::string query,const std::string& unit,utils::AuditIdentity who,bool host){
 if(host){
  auto admins=co_await db->execSqlCoro("SELECT id FROM users WHERE id=$1 AND is_deleted=false AND is_active=true AND is_locked_out=false AND is_host_admin_user=true",who.userId);
  if(admins.empty())co_return fail("forbidden","Host administrator required.");
 }
 if(op=="sync") {
  const auto tenant=body["tenantId"].asString();
  // Serialize syncs against this tenant, including destructive replacement.
  auto target=co_await db->execSqlCoro("SELECT id FROM tenants WHERE id=$1 AND is_deleted=false FOR UPDATE",tenant);
  if(target.empty())co_return fail("not_found","Tenant not found.");
  // A table lock keeps template edits and tenant counter writes out of the snapshot.
  co_await db->execSqlCoro("LOCK TABLE core_system_numbers IN SHARE ROW EXCLUSIVE MODE");
  auto templates=co_await db->execSqlCoro("SELECT * FROM core_system_numbers WHERE tenant_id IS NULL AND is_deleted=false ORDER BY module_id,lower(key),id");
  if(templates.empty())co_return fail("conflict","No host templates are available; nothing was changed.");
  std::set<std::string> selectedIds;
  if(body.isMember("templateIds")) {
   for(const auto& value:body["templateIds"])selectedIds.insert(value.asString());
   size_t found=0;for(const auto& source:templates)if(selectedIds.count(source["id"].as<std::string>()))++found;
   if(found!=selectedIds.size())co_return fail("validation_error","Some selected templates are unavailable. Refresh and retry.");
  }
  int deleted=0,updated=0,created=0;
  if(body["mode"].asString()=="replace") {
   auto removed=co_await db->execSqlCoro("DELETE FROM core_system_numbers WHERE tenant_id=$1 RETURNING id",tenant);
   deleted=static_cast<int>(removed.size());
  }
  for(const auto& source:templates) {
   const auto sourceId=source["id"].as<std::string>();
   if(!selectedIds.empty()&&!selectedIds.count(sourceId))continue;
   auto existing=co_await db->execSqlCoro("SELECT id FROM core_system_numbers WHERE tenant_id=$1 AND module_id=$2::integer AND lower(key)=lower($3) AND is_deleted=false",tenant,source["module_id"].as<int>(),source["key"].as<std::string>());
   if(!existing.empty()) {
    co_await db->execSqlCoro("UPDATE core_system_numbers t SET item_name=s.item_name,key=s.key,prefix=s.prefix,suffix=s.suffix,format_pattern=s.format_pattern,padding=s.padding,last_no=s.last_no,last_modified_at=now(),last_modified_by_user_id=$3 FROM core_system_numbers s WHERE t.id=$1 AND s.id=$2",existing[0]["id"].as<std::string>(),sourceId,who.userId);
    ++updated;
   } else {
    // Revive an archived snapshot (or renamed source copy) rather than violate the source index.
    auto copied=co_await db->execSqlCoro("INSERT INTO core_system_numbers (tenant_id,source_template_id,module_id,item_name,key,prefix,suffix,format_pattern,padding,last_no,created_by_user_id) SELECT $1,id,module_id,item_name,key,prefix,suffix,format_pattern,padding,last_no,$3 FROM core_system_numbers WHERE id=$2 ON CONFLICT (tenant_id,source_template_id) WHERE tenant_id IS NOT NULL DO UPDATE SET module_id=EXCLUDED.module_id,item_name=EXCLUDED.item_name,key=EXCLUDED.key,prefix=EXCLUDED.prefix,suffix=EXCLUDED.suffix,format_pattern=EXCLUDED.format_pattern,padding=EXCLUDED.padding,last_no=EXCLUDED.last_no,is_deleted=false,deleted_at=NULL,deleted_by_user_id=NULL,last_modified_at=now(),last_modified_by_user_id=$3 RETURNING id",tenant,sourceId,who.userId);
    ++created;
   }
  }
  dto::BaseApiResponse result;result.success=true;
  result.result["tenantId"]=tenant;result.result["mode"]=body["mode"];
  result.result["deleted"]=deleted;result.result["updated"]=updated;result.result["copied"]=created;
  co_return result;
 }
 // A UUID bind is retained in both SQL shapes; it never comes from client JSON.
 const std::string scope=host?"tenant_id IS NULL AND $1::uuid IS NOT NULL AND is_deleted=false":"tenant_id=$1::uuid AND is_deleted=false";
 const std::string scopeId=host?who.userId:who.tenantId;
 dto::BaseApiResponse r;
 if(op=="list"){
  const std::string search=" AND (strpos(lower(s.item_name),lower($2))>0 OR strpos(lower(s.key),lower($2))>0)";
  const std::string searchPlain=" AND (strpos(lower(item_name),lower($2))>0 OR strpos(lower(key),lower($2))>0)";
  auto count=host
   ? co_await db->execSqlCoro("SELECT count(*) AS total FROM core_system_numbers WHERE "+scope+searchPlain,scopeId,query)
   : co_await db->execSqlCoro("SELECT count(*) AS total FROM core_system_numbers s WHERE s.tenant_id=$1::uuid AND s.is_deleted=false"+search,scopeId,query);
  const int64_t limit=size,offset=(static_cast<int64_t>(page)-1)*limit;
  // Tenant copies surface the active business's counter; host templates keep
  // the plain definition row.
  auto rows=host
   ? co_await db->execSqlCoro("SELECT * FROM core_system_numbers WHERE "+scope+searchPlain+" ORDER BY module_id,lower(item_name),id LIMIT $3::bigint OFFSET $4::bigint",scopeId,query,limit,offset)
   : co_await db->execSqlCoro("SELECT s.*,COALESCE(c.last_no,s.last_no) AS effective_last_no FROM core_system_numbers s LEFT JOIN core_unit_system_counters c ON c.tenant_id=s.tenant_id AND c.accounting_unit_id=$5::uuid AND c.system_number_id=s.id WHERE s.tenant_id=$1::uuid AND s.is_deleted=false"+search+" ORDER BY s.module_id,lower(s.item_name),s.id LIMIT $3::bigint OFFSET $4::bigint",scopeId,query,limit,offset,unit);
  r.result["data"]=Json::arrayValue;for(const auto& row:rows)r.result["data"].append(record(row,!host));auto total=count[0]["total"].as<int64_t>();
  r.result["totalCount"]=Json::Int64(total);r.result["totalPages"]=Json::Int64((total+size-1)/size);r.result["pageNo"]=page;r.result["pageSize"]=size;
 }else if(op=="get"){
  auto rows=host
   ? co_await db->execSqlCoro("SELECT * FROM core_system_numbers WHERE "+scope+" AND id=$2",scopeId,id)
   : co_await db->execSqlCoro("SELECT s.*,COALESCE(c.last_no,s.last_no) AS effective_last_no FROM core_system_numbers s LEFT JOIN core_unit_system_counters c ON c.tenant_id=s.tenant_id AND c.accounting_unit_id=$3::uuid AND c.system_number_id=s.id WHERE s.tenant_id=$1::uuid AND s.is_deleted=false AND s.id=$2",scopeId,id,unit);
  if(rows.empty())co_return fail("not_found","System number not found.");r.result=record(rows[0],!host);
 }else{
  if(op!="create"){
   auto rows=co_await db->execSqlCoro("SELECT id FROM core_system_numbers WHERE "+scope+" AND id=$2 FOR UPDATE",scopeId,id);
   if(rows.empty())co_return fail("not_found","System number not found.");
  }
  if(op=="delete"){
   co_await db->execSqlCoro("UPDATE core_system_numbers SET is_deleted=true,deleted_at=now(),deleted_by_user_id=$3,last_modified_at=now(),last_modified_by_user_id=$3 WHERE "+scope+" AND id=$2",scopeId,id,who.userId);
   r.result["id"]=id;r.result["isDeleted"]=true;
  }else{
   // Bind numeric form fields through JSONB casts, avoiding binary integer-width inference.
   const std::string payload=Json::FastWriter().write(body);
   const std::string formatFields="module_id=($3::jsonb->>'moduleId')::integer,item_name=$3::jsonb->>'itemName',key=$3::jsonb->>'key',prefix=$3::jsonb->>'prefix',suffix=$3::jsonb->>'suffix',format_pattern=$3::jsonb->>'formatPattern',padding=($3::jsonb->>'padding')::integer";
   const std::string fields=formatFields+",last_no=($3::jsonb->>'lastNo')::integer";
   if(op=="create"){
    auto rows=co_await db->execSqlCoro("INSERT INTO core_system_numbers (module_id,item_name,key,prefix,suffix,format_pattern,padding,last_no,created_by_user_id) SELECT ($1::jsonb->>'moduleId')::integer,$1::jsonb->>'itemName',$1::jsonb->>'key',$1::jsonb->>'prefix',$1::jsonb->>'suffix',$1::jsonb->>'formatPattern',($1::jsonb->>'padding')::integer,($1::jsonb->>'lastNo')::integer,$2::uuid RETURNING *",payload,who.userId);
    r.result=record(rows[0]);
   }else if(!host){
    // Tenant copies: the active business's counter carries the editable
    // number; the tenant definition keeps its format and high-water mark.
    co_await db->execSqlCoro(
     "INSERT INTO core_unit_system_counters (tenant_id,accounting_unit_id,system_number_id,last_no,created_by,updated_by) "
     "VALUES ($1::uuid,$5::uuid,$2::uuid,($3::jsonb->>'lastNo')::integer,$4::uuid,$4::uuid) "
     "ON CONFLICT (tenant_id,accounting_unit_id,system_number_id) DO UPDATE SET last_no=EXCLUDED.last_no,updated_at=now(),updated_by=$4::uuid",
     scopeId,id,payload,who.userId,unit);
    auto rows=co_await db->execSqlCoro("UPDATE core_system_numbers SET "+formatFields+",last_no=GREATEST(last_no,($3::jsonb->>'lastNo')::integer),last_modified_at=now(),last_modified_by_user_id=$4 WHERE "+scope+" AND id=$2 RETURNING *",scopeId,id,payload,who.userId);
    r.result=record(rows[0]);
    auto counter=co_await db->execSqlCoro("SELECT last_no FROM core_unit_system_counters WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND system_number_id=$3::uuid",scopeId,unit,id);
    if(!counter.empty())r.result["lastNo"]=counter[0]["last_no"].as<int>();
   }else{
    auto rows=co_await db->execSqlCoro("UPDATE core_system_numbers SET "+fields+",last_modified_at=now(),last_modified_by_user_id=$4 WHERE "+scope+" AND id=$2 RETURNING *",scopeId,id,payload,who.userId);
    r.result=record(rows[0]);
   }
  }
 }
 r.success=true;co_return r;
}
}
drogon::Task<dto::BaseApiResponse> SystemNumberService::execute(std::string op,std::string id,Json::Value body,int page,int size,std::string query,std::string unit,utils::AuditIdentity who,bool host){
 if(!uuid(who.userId)||(host?who.hasTenant():!uuid(who.tenantId)))co_return fail("unauthorized","Authentication with the correct scope is required.");
 if(!host&&!uuid(unit))co_return fail("validation_error","Accounting unit scope is required.");
 if(op!="list"&&op!="get"&&op!="create"&&op!="update"&&op!="delete"&&op!="sync")co_return fail("validation_error","Invalid operation.");
 if(op=="sync") {
  if(!host)co_return fail("forbidden","Host administrator required.");
  if(!body.isObject()||(body.size()!=3&&body.size()!=4)||!body["tenantId"].isString()||!uuid(body["tenantId"].asString())||!body["mode"].isString()||(body["mode"].asString()!="override"&&body["mode"].asString()!="replace")||!body["confirmation"].isString()||body["confirmation"].asString()!="SYNC")co_return fail("validation_error","Select a tenant, sync mode and type SYNC to confirm.");
  for(const auto& key:body.getMemberNames())if(key!="tenantId"&&key!="mode"&&key!="confirmation"&&key!="templateIds")co_return fail("validation_error","Unknown sync field.");
  if(body.isMember("templateIds")) {
   const auto& ids=body["templateIds"];
   if(body["mode"].asString()!="override"||!ids.isArray()||ids.empty()||ids.size()>1000)co_return fail("validation_error","Select 1–1000 templates using override mode.");
   std::set<std::string> unique;
   for(const auto& value:ids)if(!value.isString()||!uuid(value.asString())||!unique.insert(value.asString()).second)co_return fail("validation_error","Invalid or duplicate template ID.");
  }
 }
 if(!host&&(op=="create"||op=="delete"))co_return fail("forbidden","Tenant copies may only be edited.");
 if((op=="get"||op=="update"||op=="delete")&&!uuid(id))co_return fail("validation_error","Invalid ID.");
 if(page<1||page>1000000||size<1||size>200||query.size()>100)co_return fail("validation_error","Invalid list parameters.");
 if((op=="create"||op=="update")&&!validate(body))co_return fail("validation_error","Check numbering fields and format tokens.");
 try{
  auto db=drogon::app().getDbClient();
  if(op=="list"||op=="get")co_return co_await run(db,op,id,body,page,size,query,unit,who,host);
  auto tx=co_await db->newTransactionCoro();auto result=co_await run(tx,op,id,body,page,size,query,unit,who,host);
  if(!result.success){tx->rollback();co_return result;}
  if(!(co_await utils::CommitTransaction{std::move(tx)}))co_return fail("database_error","Unable to commit numbering changes.");co_return result;
 }catch(const UniqueViolation&){co_return fail("conflict","Module and key already exist in this scope.");}
 catch(const std::exception&){co_return fail("database_error","System number service unavailable.");}
}
drogon::Task<void> SystemNumberService::seedUnitCounter(drogon::orm::DbClient* db,const std::string& tenantId,const std::string& unitId,const std::string& systemNumberId,const std::string& userId){
 // Idempotent: copies the tenant definition's high-water mark the first time
 // a business touches a key, so pre-migration numbers are never reissued.
 co_await db->execSqlCoro(
  "INSERT INTO core_unit_system_counters "
  "(tenant_id,accounting_unit_id,system_number_id,last_no,created_by,updated_by) "
  "SELECT $1::uuid,$2::uuid,$3::uuid,s.last_no,$4::uuid,$4::uuid "
  "FROM core_system_numbers s WHERE s.id=$3::uuid "
  "ON CONFLICT (tenant_id,accounting_unit_id,system_number_id) DO NOTHING",
  tenantId,unitId,systemNumberId,userId);
 co_return;
}
drogon::Task<int64_t> SystemNumberService::reserveUnitNumber(drogon::orm::DbClient* db,const std::string& tenantId,const std::string& unitId,const std::string& systemNumberId,const std::string& userId){
 co_await seedUnitCounter(db,tenantId,unitId,systemNumberId,userId);
 // Atomic per-business increment; the row lock serializes concurrent writers.
 auto rows=co_await db->execSqlCoro(
  "UPDATE core_unit_system_counters SET last_no=last_no+1,updated_at=now(),updated_by=$4::uuid "
  "WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND system_number_id=$3::uuid AND last_no<2147483647 "
  "RETURNING last_no",tenantId,unitId,systemNumberId,userId);
 if(rows.empty())throw std::runtime_error("System number sequence is exhausted.");
 const int next=rows.front()["last_no"].as<int>();
 // Refresh the tenant definition's high-water mark so the administration
 // screen keeps showing how far numbering has progressed overall.
 co_await db->execSqlCoro(
  "UPDATE core_system_numbers SET last_no=GREATEST(last_no,$2::int),last_modified_at=now(),"
  "last_modified_by_user_id=$3::uuid WHERE id=$1::uuid",systemNumberId,next,userId);
 co_return static_cast<int64_t>(next);
}
drogon::Task<int64_t> SystemNumberService::peekUnitNumber(drogon::orm::DbClient* db,const std::string& tenantId,const std::string& unitId,const std::string& systemNumberId,int64_t fallback){
 auto rows=co_await db->execSqlCoro(
  "SELECT last_no FROM core_unit_system_counters WHERE tenant_id=$1::uuid AND accounting_unit_id=$2::uuid AND system_number_id=$3::uuid",
  tenantId,unitId,systemNumberId);
 if(rows.empty())co_return fallback;
 co_return static_cast<int64_t>(rows.front()["last_no"].as<int>());
}
}
