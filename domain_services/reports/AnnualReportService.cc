#include "AnnualReportService.h"
#include "AnnualReportTemplateSchema.h"
#include "utils/TransactionUtil.h"
#include <algorithm>
#include <cctype>
#include <regex>
namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;
dto::BaseApiResponse fail(const char *code,const char *message){dto::BaseApiResponse r;r.error["code"]=code;r.error["message"]=message;return r;}
bool uuid(const std::string &id){static const std::regex p("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");return std::regex_match(id,p);}
std::string trim(std::string text){auto first=text.find_first_not_of(" \t\r\n"),last=text.find_last_not_of(" \t\r\n");return first==std::string::npos?std::string{}:text.substr(first,last-first+1);}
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
template<class RowLike> bool flag(const RowLike &row,const std::string &column,bool fallback){
    const auto &field=row[column];
    if constexpr(requires{field.isNull();}){if(field.isNull())return fallback;}
    return field.template as<bool>();
}
Json::Value parsed(const std::string &payload){
    Json::Value value(Json::nullValue);
    if(payload.empty())return value;
    Json::Reader reader;
    if(!reader.parse(payload,value))return Json::Value(Json::nullValue);
    return value;
}
// A live, active tenant user of the calling tenant, exactly like the financial
// report service: a stale token must not reach ledger data.
drogon::Task<bool> activeUser(DbClientPtr db,const utils::AuditIdentity &identity){
    const auto rows=co_await db->execSqlCoro(
        "SELECT id::text AS id FROM users WHERE id=$1 AND tenant_id=$2 AND is_deleted=false "
        "AND is_active=true AND is_locked_out=false",identity.userId,identity.tenantId);
    co_return !rows.empty();
}
Json::Value templateSummary(const Json::Value &row,bool withStructure){
    Json::Value item;
    item["id"]=row["id"];
    item["name"]=row["name"];
    item["description"]=row["description"];
    item["templateVersion"]=row["templateVersion"];
    item["industryClassificationId"]=row["industryClassificationId"];
    if(row.isMember("basedOnTemplateId"))item["basedOnTemplateId"]=row["basedOnTemplateId"];
    item["isActive"]=row["isActive"];
    if(row.isMember("lastModifiedAt"))item["lastModifiedAt"]=row["lastModifiedAt"];
    if(withStructure)item["structure"]=row["structure"];
    return item;
}
// Reads one tenant template, enforcing tenant ownership and liveness.
drogon::Task<Json::Value> loadTemplate(DbClientPtr db,const std::string &tenantId,const std::string &id){
    const auto rows=co_await db->execSqlCoro(
        "SELECT id::text AS id,name,description,template_version,industry_classification_id::text AS classification_id,"
        "COALESCE(based_on_template_id::text,'') AS based_on,structure::text AS structure,is_active,"
        "COALESCE(last_modified_at,created_at)::text AS modified "
        "FROM tenant_annual_report_templates WHERE id=$1 AND tenant_id=$2 AND is_deleted=false",id,tenantId);
    if(rows.empty())co_return Json::Value(Json::nullValue);
    const auto &row=rows.front();
    Json::Value item;
    item["id"]=text(row,"id");
    item["name"]=text(row,"name");
    item["description"]=text(row,"description");
    item["templateVersion"]=number(row,"template_version");
    item["industryClassificationId"]=text(row,"classification_id");
    item["basedOnTemplateId"]=text(row,"based_on");
    item["isActive"]=flag(row,"is_active",true);
    item["lastModifiedAt"]=text(row,"modified");
    item["structure"]=parsed(text(row,"structure"));
    co_return item;
}
drogon::Task<dto::BaseApiResponse> context(DbClientPtr db,const std::string &unitId,const utils::AuditIdentity &identity){
    dto::BaseApiResponse result;result.success=true;
    const auto units=co_await db->execSqlCoro(
        "SELECT u.id::text AS id,u.code,u.name,u.fiscal_year_start_month,u.time_zone,"
        "i.id::text AS classification_id,i.code AS classification_code,i.name AS classification_name,"
        "c.code AS currency_code,COALESCE(p.display_decimals,2) AS decimals,"
        "COALESCE(p.first_month_of_fiscal_year,u.fiscal_year_start_month) AS fiscal_month,"
        "COALESCE(p.company_name,'') AS company_name,COALESCE(p.address,'') AS company_address,"
        "COALESCE(p.city_name,'') AS company_city,COALESCE(p.country_name,'') AS company_country,"
        "COALESCE(p.phone_no,'') AS company_phone,COALESCE(p.email,'') AS company_email,"
        "COALESCE(p.company_tin,'') AS company_tin,COALESCE(p.company_logo_url,'') AS company_logo_url "
        "FROM core_accounting_units u "
        "JOIN core_currencies c ON c.id=u.base_currency_id AND c.is_deleted=false "
        "JOIN core_industry_classifications i ON i.id=u.industry_classification_id AND i.is_deleted=false "
        "LEFT JOIN core_company_profiles p ON p.tenant_id=u.tenant_id AND p.is_deleted=false "
        "WHERE u.tenant_id=$1 AND u.id=$2 AND u.is_deleted=false AND u.is_active=true",
        identity.tenantId,unitId);
    if(units.empty())co_return fail("not_found","Active business not found, or it has no industry classification.");
    const auto &unit=units.front();
    result.result["unit"]["id"]=text(unit,"id");
    result.result["unit"]["code"]=text(unit,"code");
    result.result["unit"]["name"]=text(unit,"name");
    result.result["unit"]["fiscalYearStartMonth"]=number(unit,"fiscal_year_start_month");
    result.result["unit"]["timeZone"]=text(unit,"time_zone");
    result.result["unit"]["currencyCode"]=text(unit,"currency_code");
    result.result["unit"]["industryClassificationId"]=text(unit,"classification_id");
    result.result["company"]["name"]=text(unit,"company_name");
    result.result["company"]["address"]=text(unit,"company_address");
    result.result["company"]["city"]=text(unit,"company_city");
    result.result["company"]["country"]=text(unit,"company_country");
    result.result["company"]["phone"]=text(unit,"company_phone");
    result.result["company"]["email"]=text(unit,"company_email");
    result.result["company"]["tin"]=text(unit,"company_tin");
    result.result["company"]["logoUrl"]=text(unit,"company_logo_url");
    result.result["company"]["decimals"]=number(unit,"decimals");
    result.result["company"]["fiscalMonth"]=number(unit,"fiscal_month");
    result.result["industryClassification"]["id"]=text(unit,"classification_id");
    result.result["industryClassification"]["code"]=text(unit,"classification_code");
    result.result["industryClassification"]["name"]=text(unit,"classification_name");
    const auto hosts=co_await db->execSqlCoro(
        "SELECT id::text AS id,code,name,description,template_version,structure::text AS structure,"
        "COALESCE(last_modified_at,created_at)::text AS modified "
        "FROM host_annual_report_templates WHERE industry_classification_id=$1 AND is_deleted=false",
        text(unit,"classification_id"));
    if(hosts.empty())result.result["hostTemplate"]=Json::Value(Json::nullValue);
    else{
        const auto &host=hosts.front();
        Json::Value item;
        item["id"]=text(host,"id");
        item["code"]=text(host,"code");
        item["name"]=text(host,"name");
        item["description"]=text(host,"description");
        item["templateVersion"]=number(host,"template_version");
        item["industryClassificationId"]=text(unit,"classification_id");
        item["lastModifiedAt"]=text(host,"modified");
        item["structure"]=parsed(text(host,"structure"));
        result.result["hostTemplate"]=item;
    }
    const auto customs=co_await db->execSqlCoro(
        "SELECT id::text AS id,name,description,template_version,industry_classification_id::text AS classification_id,"
        "COALESCE(based_on_template_id::text,'') AS based_on,is_active,"
        "COALESCE(last_modified_at,created_at)::text AS modified "
        "FROM tenant_annual_report_templates WHERE tenant_id=$1 AND industry_classification_id=$2 AND is_deleted=false "
        "ORDER BY lower(name) LIMIT 100",
        identity.tenantId,text(unit,"classification_id"));
    result.result["customTemplates"]=Json::arrayValue;
    for(const auto &row:customs){
        Json::Value item;
        item["id"]=text(row,"id");
        item["name"]=text(row,"name");
        item["description"]=text(row,"description");
        item["templateVersion"]=number(row,"template_version");
        item["industryClassificationId"]=text(row,"classification_id");
        item["basedOnTemplateId"]=text(row,"based_on");
        item["isActive"]=flag(row,"is_active",true);
        item["lastModifiedAt"]=text(row,"modified");
        result.result["customTemplates"].append(item);
    }
    co_return result;
}
drogon::Task<dto::BaseApiResponse> run(DbClientPtr db,const std::string &operation,std::string id,Json::Value input,
    utils::AuditIdentity identity){
    dto::BaseApiResponse result;result.success=true;
    if(operation=="context")co_return co_await context(db,id,identity);
    if(operation=="templates"){
        const auto rows=co_await db->execSqlCoro(
            "SELECT id::text AS id,name,description,template_version,industry_classification_id::text AS classification_id,"
            "COALESCE(based_on_template_id::text,'') AS based_on,is_active,"
            "COALESCE(last_modified_at,created_at)::text AS modified "
            "FROM tenant_annual_report_templates WHERE tenant_id=$1 AND is_deleted=false "
            "ORDER BY lower(name) LIMIT 200",identity.tenantId);
        result.result=Json::arrayValue;
        for(const auto &row:rows){
            Json::Value item;
            item["id"]=text(row,"id");
            item["name"]=text(row,"name");
            item["description"]=text(row,"description");
            item["templateVersion"]=number(row,"template_version");
            item["industryClassificationId"]=text(row,"classification_id");
            item["basedOnTemplateId"]=text(row,"based_on");
            item["isActive"]=flag(row,"is_active",true);
            item["lastModifiedAt"]=text(row,"modified");
            result.result.append(item);
        }
        co_return result;
    }
    // Creating a template carries no route id: only read/update/delete address one.
    if(operation!="template_create"&&!uuid(id))
        co_return fail("validation_error","Invalid annual report template UUID.");
    if(operation=="template_get"){
        auto item=co_await loadTemplate(db,identity.tenantId,id);
        if(item.isNull())co_return fail("not_found","Annual report template not found.");
        result.result=item;
        co_return result;
    }
    if(operation=="template_delete"){
        auto item=co_await loadTemplate(db,identity.tenantId,id);
        if(item.isNull())co_return fail("not_found","Annual report template not found.");
        co_await db->execSqlCoro(
            "UPDATE tenant_annual_report_templates SET is_deleted=true,is_active=false,deleted_at=now(),"
            "deleted_by_user_id=$3,last_modified_at=now(),last_modified_by_user_id=$3 "
            "WHERE id=$1 AND tenant_id=$2",id,identity.tenantId,identity.userId);
        result.result["id"]=id;
        result.result["deleted"]=true;
        co_return result;
    }
    if(!input.isObject())co_return fail("validation_error","Expected an annual report template object.");
    const bool creating=operation=="template_create";
    for(const auto &key:input.getMemberNames())
        if(key!="name"&&key!="description"&&key!="structure"&&key!="industryClassificationId"&&key!="isActive"&&
           !(creating&&key=="basedOnTemplateId"))
            co_return fail("validation_error","Unexpected annual report template field.");
    std::string name,description;
    if(creating||input.isMember("name")){
        if(!input["name"].isString()||trim(input["name"].asString()).empty()||trim(input["name"].asString()).size()>160)
            co_return fail("validation_error","Template name must be 1–160 characters.");
        name=trim(input["name"].asString());
    }
    if(input.isMember("description")){
        if(!input["description"].isString()||input["description"].asString().size()>600)
            co_return fail("validation_error","Description must be at most 600 characters.");
        description=trim(input["description"].asString());
    }
    Json::Value structure;
    bool hasStructure=false;
    std::string classificationId;
    std::string basedOn;
    Json::Value existing(Json::nullValue);
    if(!creating){
        existing=co_await loadTemplate(db,identity.tenantId,id);
        if(existing.isNull())co_return fail("not_found","Annual report template not found.");
        classificationId=existing["industryClassificationId"].asString();
        basedOn=existing["basedOnTemplateId"].asString();
    }
    if(input.isMember("industryClassificationId")){
        if(!input["industryClassificationId"].isString()||!uuid(input["industryClassificationId"].asString()))
            co_return fail("validation_error","industryClassificationId must be a classification UUID.");
        classificationId=input["industryClassificationId"].asString();
    }
    if(creating&&classificationId.empty())
        co_return fail("validation_error","Select the industry classification this template belongs to.");
    if(input.isMember("basedOnTemplateId")&&creating){
        if(!input["basedOnTemplateId"].isString()||
           (!input["basedOnTemplateId"].asString().empty()&&!uuid(input["basedOnTemplateId"].asString())))
            co_return fail("validation_error","basedOnTemplateId must be a host template UUID.");
        basedOn=input["basedOnTemplateId"].asString();
    }
    const auto classification=co_await db->execSqlCoro(
        "SELECT id::text AS id,code,name FROM core_industry_classifications "
        "WHERE id=$1 AND is_deleted=false AND is_active=true",classificationId);
    if(classification.empty())co_return fail("validation_error","Unknown or inactive industry classification.");
    if(input.isMember("structure")){
        if(!input["structure"].isObject())co_return fail("validation_error","Template structure must be a JSON object.");
        structure=annual_report_template::normalize(input["structure"]);
        hasStructure=true;
    }else if(creating){
        // Saving an unedited copy: start from the host generic template of the
        // selected classification so the tenant copy is always renderable.
        const auto hosts=co_await db->execSqlCoro(
            "SELECT structure::text AS structure FROM host_annual_report_templates "
            "WHERE industry_classification_id=$1 AND is_deleted=false",classificationId);
        if(hosts.empty())co_return fail("validation_error","The host has not published a template for this classification yet.");
        structure=parsed(text(hosts.front(),"structure"));
        hasStructure=true;
    }else{
        // A metadata-only rename keeps whatever the tenant already edited.
        structure=existing["structure"];
        hasStructure=structure.isObject();
    }
    if(hasStructure){
        structure["classification"]=text(classification.front(),"code");
        const auto problem=annual_report_template::validate(structure);
        if(!problem.empty())co_return fail("validation_error",problem.c_str());
    }
    const auto payload=Json::FastWriter().write(structure);
    if(creating){
        const auto created=co_await db->execSqlCoro(
            "INSERT INTO tenant_annual_report_templates (tenant_id,industry_classification_id,based_on_template_id,"
            "name,description,structure,is_active,created_by_user_id,last_modified_by_user_id) "
            "VALUES($1,$2,NULLIF($3,'')::uuid,$4,$5,$6::jsonb,$7,$8,$8) RETURNING id::text AS id",
            identity.tenantId,classificationId,basedOn,name,description,payload,
            input.isMember("isActive")?input["isActive"].asBool():true,identity.userId);
        if(created.empty())co_return fail("database_error","Unable to save the annual report template.");
        auto item=co_await loadTemplate(db,identity.tenantId,text(created.front(),"id"));
        result.result=item;
        co_return result;
    }
    if(name.empty())name=existing["name"].asString();
    if(!input.isMember("description"))description=existing["description"].asString();
    co_await db->execSqlCoro(
        "UPDATE tenant_annual_report_templates SET name=$3,description=$4,structure=$5::jsonb,is_active=$6,"
        "template_version=template_version+1,last_modified_at=now(),last_modified_by_user_id=$7 "
        "WHERE id=$1 AND tenant_id=$2 AND is_deleted=false",
        id,identity.tenantId,name,description,payload,
        input.isMember("isActive")?input["isActive"].asBool():existing["isActive"].asBool(),identity.userId);
    result.result=co_await loadTemplate(db,identity.tenantId,id);
    co_return result;
}
} // namespace
drogon::Task<dto::BaseApiResponse> AnnualReportService::execute(std::string operation,std::string id,
    Json::Value input,int page,int size,std::string query,utils::AuditIdentity identity){
    (void)page;(void)size;(void)query;
    if(!identity.hasTenant()||!identity.hasUser())co_return fail("unauthorized","Tenant authentication required.");
    if(operation!="context"&&operation!="templates"&&operation!="template_get"&&operation!="template_create"&&
       operation!="template_update"&&operation!="template_delete")
        co_return fail("validation_error","Unknown annual report operation.");
    if(operation=="context"&&!uuid(id))co_return fail("validation_error","Select a business first.");
    try{
        auto client=drogon::app().getDbClient();
        if(!(co_await activeUser(client,identity)))co_return fail("forbidden","Active tenant user required.");
        const bool readOnly=operation=="context"||operation=="templates"||operation=="template_get";
        if(readOnly)co_return co_await run(client,operation,id,input,identity);
        auto tx=co_await client->newTransactionCoro();
        auto result=co_await run(tx,operation,id,input,identity);
        if(!result.success){tx->rollback();co_return result;}
        if(!(co_await utils::CommitTransaction{std::move(tx)}))
            co_return fail("database_error","Unable to commit annual report template changes.");
        co_return result;
    }catch(const UniqueViolation &){
        co_return fail("conflict","A custom annual report template with this name already exists.");
    }catch(const std::exception &){
        co_return fail("database_error","Annual report service unavailable.");
    }
}
}
