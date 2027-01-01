#include "IndustryClassificationService.h"
#include "domain_services/reports/AnnualReportTemplateSchema.h"
#include "utils/TransactionUtil.h"
#include <algorithm>
#include <cctype>
#include <regex>
#include <vector>
namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;
dto::BaseApiResponse fail(const char *code,const char *message){dto::BaseApiResponse r;r.error["code"]=code;r.error["message"]=message;return r;}
bool uuid(const std::string &id){static const std::regex p("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");return std::regex_match(id,p);}
std::string trim(std::string text){auto first=text.find_first_not_of(" \t\r\n"),last=text.find_last_not_of(" \t\r\n");return first==std::string::npos?std::string{}:text.substr(first,last-first+1);}
bool slug(const std::string &value){static const std::regex p("^[a-z][a-z0-9-]{1,39}$");return std::regex_match(value,p);}
// Row-agnostic field access: the production ORM row and the test seam both
// expose as<T>(), and both can report a null column.
template<class RowLike> std::string text(const RowLike &row,const std::string &column){
    const auto &field=row[column];
    if constexpr(requires{field.isNull();}){if(field.isNull())return std::string{};}
    return field.template as<std::string>();
}
template<class RowLike> int number(const RowLike &row,const std::string &column){
    const auto &field=row[column];
    if constexpr(requires{field.isNull();}){if(field.isNull())return 0;}
    return static_cast<int>(field.template as<int>());
}
Json::Value parsedJson(const std::string &payload){
    Json::Value value(Json::nullValue);
    if(payload.empty())return value;
    Json::Reader reader;
    if(!reader.parse(payload,value))return Json::Value(Json::nullValue);
    return value;
}
template<class RowLike> bool flag(const RowLike &row,const std::string &column,bool fallback){
    const auto &field=row[column];
    if constexpr(requires{field.isNull();}){if(field.isNull())return fallback;}
    return field.template as<bool>();
}
template<class RowLike> Json::Value classificationRow(const RowLike &row,bool withTemplate){
    Json::Value item;
    item["id"]=text(row,"id");
    item["code"]=text(row,"code");
    item["name"]=text(row,"name");
    item["description"]=text(row,"description");
    item["sortOrder"]=number(row,"sort_order");
    item["isActive"]=flag(row,"is_active",true);
    item["accountingUnitCount"]=static_cast<Json::UInt64>(number(row,"unit_count"));
    const auto templateId=text(row,"template_id");
    if(templateId.empty())item["template"]=Json::Value(Json::nullValue);
    else{
        Json::Value summary;
        summary["id"]=templateId;
        summary["code"]=text(row,"template_code");
        summary["name"]=text(row,"template_name");
        summary["templateVersion"]=number(row,"template_version");
        summary["isActive"]=flag(row,"template_active",true);
        const auto modified=text(row,"template_modified_at");
        if(!modified.empty())summary["lastModifiedAt"]=modified;
        item["template"]=summary;
    }
    if(withTemplate){
        const auto structure=text(row,"template_structure");
        Json::Value parsed(Json::nullValue);
        if(!structure.empty()){
            Json::Reader reader;
            if(!reader.parse(structure,parsed))parsed=Json::Value(Json::nullValue);
        }
        item["templateStructure"]=parsed;
    }
    return item;
}
// A valid host token alone does not grant catalogue administration.
drogon::Task<bool> hostAdmin(DbClientPtr db,const std::string &userId){
    const auto rows=co_await db->execSqlCoro(
        "SELECT id::text AS id FROM users WHERE id=$1 AND is_deleted=false AND is_active=true AND is_host_admin_user=true",
        userId);
    co_return !rows.empty();
}
const char *listColumns =
    "i.id::text AS id,i.code,i.name,i.description,i.sort_order,i.is_active,"
    "COALESCE(u.total,0) AS unit_count,"
    "t.id::text AS template_id,t.code AS template_code,t.name AS template_name,"
    "COALESCE(t.template_version,0) AS template_version,t.is_active AS template_active,"
    "COALESCE(t.last_modified_at,t.created_at)::text AS template_modified_at,t.structure::text AS template_structure";
const char *listFrom =
    " FROM core_industry_classifications i"
    " LEFT JOIN host_annual_report_templates t ON t.industry_classification_id=i.id AND t.is_deleted=false"
    " LEFT JOIN LATERAL (SELECT count(*) AS total FROM core_accounting_units u"
    "   WHERE u.industry_classification_id=i.id AND u.is_deleted=false) u ON true";
drogon::Task<dto::BaseApiResponse> saveClassification(DbClientPtr db,const std::string &operation,
    const std::string &id,Json::Value input,const utils::AuditIdentity &identity,bool host){
    dto::BaseApiResponse result;result.success=true;
    // create / update share the classification fields; `id` is empty when creating.
    if(!input.isObject())co_return fail("validation_error","Expected an industry classification object.");
    for(const auto &key:input.getMemberNames())
        if(key!="code"&&key!="name"&&key!="description"&&key!="sortOrder"&&key!="isActive")
            co_return fail("validation_error","Unexpected industry classification field.");
    if(!input["code"].isString()||!input["name"].isString()||!input["sortOrder"].isInt()||!input["isActive"].isBool())
        co_return fail("validation_error","Provide code, name, sort order and boolean status.");
    auto code=input["code"].asString();
    std::transform(code.begin(),code.end(),code.begin(),[](unsigned char character){return static_cast<char>(std::tolower(character));});
    code=trim(code);
    const auto name=trim(input["name"].asString());
    std::string description;
    if(input.isMember("description")){
        if(!input["description"].isString()||input["description"].asString().size()>600)
            co_return fail("validation_error","Description must be at most 600 characters.");
        description=trim(input["description"].asString());
    }
    const auto order=input["sortOrder"].asInt();
    if(!slug(code))co_return fail("validation_error","Code must be lowercase letters, digits and hyphens, starting with a letter.");
    if(name.empty()||name.size()>120)co_return fail("validation_error","Name must be 1–120 characters.");
    if(order<-10000||order>10000)co_return fail("validation_error","Sort order must be between -10000 and 10000.");
    const auto duplicates=co_await db->execSqlCoro(
        "SELECT id::text AS id FROM core_industry_classifications WHERE lower(code)=$1 AND is_deleted=false",code);
    for(const auto &other:duplicates)
        if(operation=="create"||text(other,"id")!=id)
            co_return fail("conflict","Industry classification code is already in use.");
    Json::Value saved;
    if(operation=="create"){
        const auto created=co_await db->execSqlCoro(
            "INSERT INTO core_industry_classifications (code,name,description,sort_order,is_active,"
            "created_by_user_id,last_modified_by_user_id) VALUES($1,$2,$3,$4,$5,$6,$6) RETURNING id::text AS id",
            code,name,description,order,input["isActive"].asBool(),identity.userId);
        if(created.empty())co_return fail("database_error","Unable to create the industry classification.");
        result.result["id"]=text(created.front(),"id");
    }else{
        const auto updated=co_await db->execSqlCoro(
            "UPDATE core_industry_classifications SET code=$2,name=$3,description=$4,sort_order=$5,is_active=$6,"
            "last_modified_at=now(),last_modified_by_user_id=$7 WHERE id=$1 AND is_deleted=false RETURNING id::text AS id",
            id,code,name,description,order,input["isActive"].asBool(),identity.userId);
        if(updated.empty())co_return fail("not_found","Industry classification not found.");
        result.result["id"]=id;
    }
    const auto refreshed=co_await db->execSqlCoro(
        std::string("SELECT ")+listColumns+listFrom+" WHERE i.id=$1 AND i.is_deleted=false",
        result.result["id"].asString());
    result.result=refreshed.empty()?saved:classificationRow(refreshed.front(),host);
    co_return result;
}
drogon::Task<dto::BaseApiResponse> run(DbClientPtr db,const std::string &operation,std::string id,Json::Value input,
    int page,int size,std::string query,utils::AuditIdentity identity,bool host){
    dto::BaseApiResponse result;result.success=true;
    if(host&&operation=="session"){
        if(!(co_await hostAdmin(db,identity.userId)))co_return fail("forbidden","Host administrator access required.");
        const auto rows=co_await db->execSqlCoro("SELECT username FROM users WHERE id=$1",identity.userId);
        result.result["userId"]=identity.userId;
        result.result["username"]=rows.empty()?std::string{}:text(rows.front(),"username");
        result.result["canManageIndustryClassifications"]=true;
        co_return result;
    }
    if(!host&&operation!="list"&&operation!="get"&&operation!="template_get")
        co_return fail("forbidden","The industry classification catalogue is host-managed.");
    if(operation=="list"){
        page=std::clamp(page,1,1000000);size=std::clamp(size,1,200);
        const std::string filter=host?"":" AND i.is_active=true";
        const auto counted=co_await db->execSqlCoro(
            std::string("SELECT count(*) AS total FROM core_industry_classifications i WHERE i.is_deleted=false")+
                filter+" AND ($1::text='' OR i.code ILIKE '%'||$1||'%' OR i.name ILIKE '%'||$1||'%')",
            query);
        const auto total=counted.empty()?0ll:static_cast<long long>(number(counted.front(),"total"));
        const std::string sql=std::string("SELECT ")+listColumns+listFrom+
            " WHERE i.is_deleted=false"+filter+
            " AND ($1::text='' OR i.code ILIKE '%'||$1||'%' OR i.name ILIKE '%'||$1||'%')"
            " ORDER BY i.sort_order,i.code LIMIT $2::bigint OFFSET $3::bigint";
        // LIMIT and OFFSET are bigint on the server, so bind 64-bit values to match the wire format.
        const int64_t limit=size;
        const int64_t offset=(static_cast<int64_t>(page)-1)*limit;
        const auto rows=co_await db->execSqlCoro(sql,query,limit,offset);
        result.result["data"]=Json::arrayValue;
        for(const auto &row:rows)result.result["data"].append(classificationRow(row,host));
        result.result["totalCount"]=Json::UInt64(total);
        result.result["pageNo"]=page;
        result.result["pageSize"]=size;
        result.result["totalPages"]=Json::UInt64((static_cast<long long>(total)+size-1)/size);
        co_return result;
    }
    if(!host)co_return fail("forbidden","Only host administrators can manage industry classifications.");
    if(operation=="create"||operation=="update")
        co_return co_await saveClassification(db,operation,id,input,identity,host);
    if(!uuid(id))co_return fail("validation_error","Invalid industry classification UUID.");
    const auto rows=co_await db->execSqlCoro(
        std::string("SELECT ")+listColumns+listFrom+" WHERE i.id=$1 AND i.is_deleted=false",id);
    if(rows.empty())co_return fail("not_found","Industry classification not found.");
    const auto &row=rows.front();
    if(operation=="get"){result.result=classificationRow(row,host);co_return result;}
    if(operation=="template_get"){
        result.result["industryClassificationId"]=id;
        result.result["industryClassificationCode"]=text(row,"code");
        result.result["industryClassificationName"]=text(row,"name");
        const auto templates=co_await db->execSqlCoro(
            "SELECT id::text AS id,code,name,description,template_version,is_active,structure::text AS structure,"
            "COALESCE(last_modified_at,created_at)::text AS modified "
            "FROM host_annual_report_templates WHERE industry_classification_id=$1 AND is_deleted=false",id);
        if(templates.empty()){result.result["template"]=Json::Value(Json::nullValue);co_return result;}
        const auto &entry=templates.front();
        Json::Value item;
        item["id"]=text(entry,"id");
        item["code"]=text(entry,"code");
        item["name"]=text(entry,"name");
        item["description"]=text(entry,"description");
        item["templateVersion"]=number(entry,"template_version");
        item["isActive"]=flag(entry,"is_active",true);
        item["lastModifiedAt"]=text(entry,"modified");
        item["industryClassificationId"]=id;
        item["structure"]=parsedJson(text(entry,"structure"));
        result.result["template"]=item;
        co_return result;
    }
    if(operation=="delete"){
        const auto usage=co_await db->execSqlCoro(
            "SELECT count(*) AS total FROM core_accounting_units WHERE industry_classification_id=$1 AND is_deleted=false",
            id);
        const auto used=usage.empty()?0ll:static_cast<long long>(number(usage.front(),"total"));
        if(used>0)
            co_return fail("conflict","Industry classification is linked to live businesses. Reclassify them first.");
        const auto live=co_await db->execSqlCoro(
            "SELECT count(*) AS total FROM core_industry_classifications WHERE is_deleted=false");
        if(!live.empty()&&number(live.front(),"total")<=1)
            co_return fail("conflict","At least one industry classification must remain.");
        co_await db->execSqlCoro(
            "UPDATE host_annual_report_templates SET is_deleted=true,is_active=false,deleted_at=now(),"
            "deleted_by_user_id=$2,last_modified_at=now(),last_modified_by_user_id=$2 "
            "WHERE industry_classification_id=$1 AND is_deleted=false",id,identity.userId);
        co_await db->execSqlCoro(
            "UPDATE core_industry_classifications SET is_deleted=true,is_active=false,deleted_at=now(),"
            "deleted_by_user_id=$2,last_modified_at=now(),last_modified_by_user_id=$2 "
            "WHERE id=$1 AND is_deleted=false",id,identity.userId);
        result.result["id"]=id;
        result.result["deleted"]=true;
        co_return result;
    }
    if(operation=="template_save"){
        if(!input.isObject())co_return fail("validation_error","Expected a template object.");
        for(const auto &key:input.getMemberNames())
            if(key!="name"&&key!="description"&&key!="structure"&&key!="isActive")
                co_return fail("validation_error","Unexpected template field.");
        if(!input["name"].isString()||trim(input["name"].asString()).empty()||trim(input["name"].asString()).size()>160)
            co_return fail("validation_error","Template name must be 1–160 characters.");
        const auto templateName=trim(input["name"].asString());
        std::string description;
        if(input.isMember("description")){
            if(!input["description"].isString()||input["description"].asString().size()>600)
                co_return fail("validation_error","Template description must be at most 600 characters.");
            description=trim(input["description"].asString());
        }
        if(!input["structure"].isObject())co_return fail("validation_error","Template structure must be a JSON object.");
        auto structure=annual_report_template::normalize(input["structure"]);
        structure["classification"]=text(row,"code");
        const auto problem=annual_report_template::validate(structure);
        if(!problem.empty())co_return fail("validation_error",problem.c_str());
        const auto payload=Json::FastWriter().write(structure);
        const auto existing=co_await db->execSqlCoro(
            "SELECT id::text AS id,template_version FROM host_annual_report_templates "
            "WHERE industry_classification_id=$1 AND is_deleted=false",id);
        if(existing.empty()){
            const auto created=co_await db->execSqlCoro(
                "INSERT INTO host_annual_report_templates (industry_classification_id,code,name,description,"
                "structure,is_active,created_by_user_id,last_modified_by_user_id) "
                "VALUES($1,$2,$3,$4,$5::jsonb,$6,$7,$7) RETURNING id::text AS id,template_version,created_at::text AS created_at",
                id,text(row,"code")+"-annual-report",templateName,description,payload,
                input.isMember("isActive")?input["isActive"].asBool():true,identity.userId);
            result.result["id"]=created.empty()?std::string{}:text(created.front(),"id");
            result.result["templateVersion"]=created.empty()?1:number(created.front(),"template_version");
            result.result["industryClassificationId"]=id;
            result.result["name"]=templateName;
        }else{
            const auto updated=co_await db->execSqlCoro(
                "UPDATE host_annual_report_templates SET name=$2,description=$3,structure=$4::jsonb,"
                "is_active=$5,template_version=template_version+1,last_modified_at=now(),"
                "last_modified_by_user_id=$6 WHERE id=$1 RETURNING id::text AS id,template_version",
                text(existing.front(),"id"),templateName,description,payload,
                input.isMember("isActive")?input["isActive"].asBool():true,identity.userId);
            result.result["id"]=updated.empty()?text(existing.front(),"id"):text(updated.front(),"id");
            result.result["templateVersion"]=updated.empty()?1:number(updated.front(),"template_version");
            result.result["industryClassificationId"]=id;
            result.result["name"]=templateName;
        }
        co_return result;
    }
    co_return fail("validation_error","Unknown industry classification operation.");
}
} // namespace
drogon::Task<dto::BaseApiResponse> IndustryClassificationService::execute(std::string operation,std::string id,
    Json::Value input,int page,int size,std::string query,utils::AuditIdentity identity,bool hostScope){
    if(!identity.hasUser()||(hostScope?identity.hasTenant():!identity.hasTenant()))
        co_return fail("unauthorized","Authentication with the correct scope is required.");
    if(operation!="session"&&operation!="list"&&operation!="get"&&operation!="create"&&operation!="update"&&
       operation!="delete"&&operation!="template_get"&&operation!="template_save")
        co_return fail("validation_error","Unknown industry classification operation.");
    try{
        // A valid host token alone never grants catalogue administration: every
        // host-scope request is verified against a live host admin row.
        if(hostScope&&!(co_await hostAdmin(drogon::app().getDbClient(),identity.userId)))
            co_return fail("forbidden","Host administrator access required.");
        const bool readOnly=operation=="list"||operation=="get"||operation=="template_get"||operation=="session";
        if(readOnly)
            co_return co_await run(drogon::app().getDbClient(),operation,id,input,page,size,query,identity,hostScope);
        if(!hostScope)co_return fail("forbidden","Only host administrators can manage industry classifications.");
        auto tx=co_await drogon::app().getDbClient()->newTransactionCoro();
        auto result=co_await run(tx,operation,id,input,page,size,query,identity,hostScope);
        if(!result.success){tx->rollback();co_return result;}
        if(!(co_await utils::CommitTransaction{std::move(tx)}))
            co_return fail("database_error","Unable to commit industry classification changes.");
        co_return result;
    }catch(const UniqueViolation &){
        co_return fail("conflict","Industry classification code is reserved, including deleted classifications.");
    }catch(const std::exception &){
        co_return fail("database_error","Industry classification service unavailable.");
    }
}
}
