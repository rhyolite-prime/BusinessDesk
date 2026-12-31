#include "AccountingUnitService.h"
#include "BusinessProvisioningService.h"
#include "CoreAccountingUnits.h"
#include "CoreCurrencies.h"
#include "GlAccountGroups.h"
#include "GlAccountControls.h"
#include "GlAccounts.h"
#include "GlAccountBalances.h"
#include "GlAccountingPeriods.h"
#include "GlBankAccounts.h"
#include "utils/TransactionUtil.h"
#include <regex>
#include <set>
namespace business_desk::domain_services {
namespace {
using namespace drogon::orm;
using namespace drogon_model::BusinessDesk;
dto::BaseApiResponse fail(const char *code,const char *message) {dto::BaseApiResponse r;r.error["code"]=code;r.error["message"]=message;return r;}
bool uuid(const std::string &id) {static const std::regex pattern("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");return std::regex_match(id,pattern);}
std::string trim(std::string text) {auto first=text.find_first_not_of(" \r\n\t"),last=text.find_last_not_of(" \r\n\t");return first==std::string::npos?std::string{}:text.substr(first,last-first+1);}
Json::Value publicUnit(Json::Value row) {
    Json::Value result;
    for(const auto &[client,db]:std::vector<std::pair<std::string,std::string>>{{"id","id"},{"code","code"},{"name","name"},{"baseCurrencyId","base_currency_id"},{"timeZone","time_zone"},{"fiscalYearStartMonth","fiscal_year_start_month"},{"isActive","is_active"},{"createdAt","created_at"},{"lastModifiedAt","last_modified_at"}})result[client]=row[db];
    return result;
}
template<class Model> drogon::Task<bool> hasLiveRows(DbClientPtr db,const std::string &id) {
    CoroMapper<Model> mapper(db);
    auto criteria=Criteria(Model::Cols::_accounting_unit_id,CompareOperator::EQ,id);
    if constexpr(requires{Model::Cols::_is_deleted;})criteria=criteria && Criteria(Model::Cols::_is_deleted,CompareOperator::EQ,false);
    co_return (co_await mapper.count(criteria))>0;
}
drogon::Task<dto::BaseApiResponse> run(DbClientPtr db,std::string operation,std::string id,Json::Value input,
    int page,int size,std::string query,utils::AuditIdentity identity) {
    GlService service;
    dto::BaseApiResponse result;result.success=true;
    if(operation=="currencies") {
        CoroMapper<CoreCurrencies> currencies(db);
        auto rows=co_await currencies.orderBy(CoreCurrencies::Cols::_code).findBy(Criteria(CoreCurrencies::Cols::_is_deleted,CompareOperator::EQ,false) && Criteria(CoreCurrencies::Cols::_is_active,CompareOperator::EQ,true));
        result.result=Json::arrayValue;
        for(const auto &currency:rows){Json::Value row;row["id"]=currency.getValueOfId();row["code"]=currency.getValueOfCode();row["name"]=currency.getValueOfName();result.result.append(row);}
        co_return result;
    }
    if(operation=="users") {
        // Tenant user catalogue for the business-permissions picker, shaped
        // exactly like the cost-center users endpoint.
        auto rows=co_await db->execSqlCoro(
            "SELECT id,username,first_name,last_name,email,is_active FROM users "
            "WHERE tenant_id=$1 AND is_deleted=false "
            "ORDER BY lower(COALESCE(first_name,'')),lower(COALESCE(last_name,'')),lower(username),id",
            identity.tenantId);
        result.result["data"]=Json::arrayValue;
        for(const auto &row:rows) {
            Json::Value u;
            u["id"]=row["id"].as<std::string>();
            u["username"]=row["username"].as<std::string>();
            const auto fn=row["first_name"].as<std::string>(),ln=row["last_name"].as<std::string>();
            u["firstName"]=fn;u["lastName"]=ln;
            std::string full=fn;
            if(!full.empty()&&!ln.empty())full+=" ";
            full+=ln;
            if(full.empty())full=u["username"].asString();
            u["name"]=full;
            u["email"]=row["email"].as<std::string>();
            u["isActive"]=row["is_active"].as<bool>();
            result.result["data"].append(u);
        }
        result.result["totalCount"]=Json::UInt64(rows.size());
        co_return result;
    }
    if(operation=="list")co_return co_await service.getAllAccountingUnits(page,size,query,identity,db);
    CoreAccountingUnits unit;
    if(operation!="create"&&operation!="provision") {
        if(!uuid(id))co_return fail("validation_error","Invalid accounting unit UUID.");
        CoroMapper<CoreAccountingUnits> units(db);
        if(operation!="get"&&operation!="get_permissions")units.forUpdate();
        auto rows=co_await units.findBy(Criteria(CoreAccountingUnits::Cols::_id,CompareOperator::EQ,id) &&
            Criteria(CoreAccountingUnits::Cols::_tenant_id,CompareOperator::EQ,identity.tenantId) &&
            Criteria(CoreAccountingUnits::Cols::_is_deleted,CompareOperator::EQ,false));
        if(rows.empty())co_return fail("not_found","Accounting unit not found.");
        unit=rows.front();
        if(operation=="get_permissions") {
            // A business with no rows is unrestricted; rows form the allow-list.
            auto grants=co_await db->execSqlCoro(
                "SELECT user_id::text AS user_id FROM user_accounting_units "
                "WHERE tenant_id=$1 AND accounting_unit_id=$2 ORDER BY user_id",
                identity.tenantId,id);
            result.result["unitId"]=id;
            result.result["unitCode"]=unit.getValueOfCode();
            result.result["unitName"]=unit.getValueOfName();
            result.result["allowedUserIds"]=Json::arrayValue;
            for(const auto &row:grants)result.result["allowedUserIds"].append(row["user_id"].as<std::string>());
            auto users=co_await db->execSqlCoro(
                "SELECT id,username,first_name,last_name,email,is_active FROM users "
                "WHERE tenant_id=$1 AND is_deleted=false "
                "ORDER BY lower(COALESCE(first_name,'')),lower(COALESCE(last_name,'')),lower(username),id",
                identity.tenantId);
            result.result["users"]=Json::arrayValue;
            for(const auto &row:users) {
                Json::Value u;
                u["id"]=row["id"].as<std::string>();
                u["username"]=row["username"].as<std::string>();
                const auto fn=row["first_name"].as<std::string>(),ln=row["last_name"].as<std::string>();
                u["firstName"]=fn;u["lastName"]=ln;
                std::string full=fn;
                if(!full.empty()&&!ln.empty())full+=" ";
                full+=ln;
                if(full.empty())full=u["username"].asString();
                u["name"]=full;
                u["email"]=row["email"].as<std::string>();
                u["isActive"]=row["is_active"].as<bool>();
                result.result["users"].append(u);
            }
            co_return result;
        }
        if(operation=="set_permissions") {
            // Replace the business' allow-list in one statement pair: delete
            // every current grant, then insert the validated tenant users.
            if(!input.isObject()||!input.isMember("allowedUserIds")||!input["allowedUserIds"].isArray())
                co_return fail("validation_error","allowedUserIds must be a JSON array.");
            Json::Value ids=Json::arrayValue;
            std::set<std::string> seen;
            for(const auto &entry:input["allowedUserIds"]) {
                if(!entry.isString()||!uuid(entry.asString()))
                    co_return fail("validation_error","Each allowed user ID must be a valid UUID.");
                if(seen.insert(entry.asString()).second)ids.append(entry.asString());
            }
            const std::string payload=Json::FastWriter().write(ids);
            auto valid=co_await db->execSqlCoro(
                "SELECT id FROM users WHERE tenant_id=$1 AND is_deleted=false AND "
                "id::text IN (SELECT jsonb_array_elements_text($2::jsonb))",
                identity.tenantId,payload);
            if(valid.size()!=ids.size())
                co_return fail("validation_error","Each allowed user must belong to this tenant.");
            co_await db->execSqlCoro(
                "DELETE FROM user_accounting_units WHERE tenant_id=$1 AND accounting_unit_id=$2",
                identity.tenantId,id);
            if(!ids.empty())
                co_await db->execSqlCoro(
                    "INSERT INTO user_accounting_units (tenant_id,accounting_unit_id,user_id,created_by_user_id) "
                    "SELECT $1,$2,u::uuid,$3 FROM jsonb_array_elements_text($4::jsonb) AS u",
                    identity.tenantId,id,identity.userId,payload);
            result.result["unitId"]=id;
            result.result["unitCode"]=unit.getValueOfCode();
            result.result["unitName"]=unit.getValueOfName();
            result.result["allowedUserIds"]=ids;
            co_return result;
        }
        if(operation=="get"){result.result=publicUnit(unit.toJson());co_return result;}
        if(operation=="delete")co_return co_await service.deleteAccountingUnit(id,identity,db);
        if(operation=="archive") {
            // Freeze a business for audit: deactivate it and close every open
            // period. The period-close lock blocks new postings while the
            // unit's history stays readable; reopening is a deliberate act.
            auto closed=co_await db->execSqlCoro(
                "UPDATE gl_accounting_periods SET status='closed',version=version+1,"
                "last_modified_at=now(),last_modified_by_user_id=$3,last_closed_at=now(),"
                "closed_by_user_id=$3,close_reason='Business archived' "
                "WHERE tenant_id=$1 AND accounting_unit_id=$2 AND status='open' AND is_deleted=false "
                "RETURNING id,version",
                identity.tenantId,unit.getValueOfId(),identity.userId);
            for(const auto &row:closed)
                co_await db->execSqlCoro(
                    "INSERT INTO gl_accounting_period_events (tenant_id,accounting_unit_id,period_id,"
                    "action,previous_status,new_status,version,reason,created_by_user_id) "
                    "VALUES($1,$2,$3,'closed','open','closed',$4,'Business archived',$5)",
                    identity.tenantId,unit.getValueOfId(),row["id"].as<std::string>(),row["version"].as<int>(),identity.userId);
            co_await db->execSqlCoro(
                "UPDATE core_accounting_units SET is_active=false,last_modified_at=now(),"
                "last_modified_by_user_id=$3 WHERE id=$1 AND tenant_id=$2 AND is_deleted=false",
                unit.getValueOfId(),identity.tenantId,identity.userId);
            unit.setIsActive(false);
            result.success=true;result.result=publicUnit(unit.toJson());
            co_return result;
        }
    }
    if(!input.isObject())co_return fail("validation_error","Expected an accounting unit object.");
    for(const auto &key:input.getMemberNames())if(key!="code"&&key!="name"&&key!="baseCurrencyId"&&key!="timeZone"&&key!="fiscalYearStartMonth"&&key!="isActive"&&!(operation=="provision"&&key=="seed"))co_return fail("validation_error","Unexpected accounting unit field.");
    for(const auto *key:{"code","name","baseCurrencyId","timeZone"})if(!input[key].isString())co_return fail("validation_error","Accounting unit text fields must be strings.");
    const auto code=trim(input["code"].asString()),name=trim(input["name"].asString()),zone=trim(input["timeZone"].asString());
    if(code.empty()||code.size()>40||name.empty()||name.size()>160||zone.empty()||zone.size()>80||!uuid(input["baseCurrencyId"].asString()) ||
       !input["fiscalYearStartMonth"].isInt()||input["fiscalYearStartMonth"].asInt()<1||input["fiscalYearStartMonth"].asInt()>12||!input["isActive"].isBool())
        co_return fail("validation_error","Provide valid code, name, currency, time zone, fiscal month and active status.");
    // PostgreSQL's zone catalogue is authoritative on the backend, including raw API calls.
    const auto zones=co_await db->execSqlCoro("SELECT EXISTS (SELECT 1 FROM pg_timezone_names WHERE name=$1) AS valid",zone);
    if(zones.empty()||!zones[0]["valid"].as<bool>())co_return fail("validation_error","Unknown IANA time zone.");
    if(operation=="update" && unit.getValueOfBaseCurrencyId()!=input["baseCurrencyId"].asString()) {
        bool dependencies=co_await hasLiveRows<GlAccountGroups>(db,id);
        if(!dependencies) dependencies=co_await hasLiveRows<GlAccountControls>(db,id);
        if(!dependencies) dependencies=co_await hasLiveRows<GlAccounts>(db,id);
        if(!dependencies) dependencies=co_await hasLiveRows<GlAccountingPeriods>(db,id);
        if(!dependencies) dependencies=co_await hasLiveRows<GlBankAccounts>(db,id);
        if(!dependencies) dependencies=co_await hasLiveRows<GlAccountBalances>(db,id);
        if(dependencies) co_return fail("conflict","Cannot change base currency after this unit has ledger dependencies.");
    }
    dto::AccountingUnitDto dto;dto.setCode(code);dto.setName(name);dto.setBaseCurrencyId(input["baseCurrencyId"].asString());
    dto.setTimeZone(zone);dto.setFiscalYearStartMonth(input["fiscalYearStartMonth"].asInt());dto.setIsActive(input["isActive"].asBool());
    dto::BaseApiResponse seedInfo;
    if(operation=="create"||operation=="provision") result=co_await service.createAccountingUnit(dto,identity,db);
    else result=co_await service.updateAccountingUnit(dto,id,identity,db);
    // Provisioning runs in the same transaction: either the business and all
    // of its seed data exist, or nothing does (company profile excluded).
    if(result.success&&operation=="provision"){
        seedInfo=co_await BusinessProvisioningService::seed(db,result.result["id"].as<std::string>(),
            input.get("seed",Json::Value(Json::objectValue)),input["baseCurrencyId"].asString(),identity);
        if(!seedInfo.success)co_return seedInfo;
    }
    if(result.success){result.result=publicUnit(result.result);if(operation=="provision")result.result["seed"]=seedInfo.result;}
    co_return result;
}
}
drogon::Task<dto::BaseApiResponse> AccountingUnitService::execute(std::string operation,std::string id,Json::Value input,
    int pageNo,int pageSize,std::string query,utils::AuditIdentity identity) {
    if(!identity.hasTenant()||!identity.hasUser())co_return fail("unauthorized","Tenant authentication required.");
    try {
        if(operation=="list"||operation=="get"||operation=="currencies"||operation=="users"||operation=="get_permissions")co_return co_await run(drogon::app().getDbClient(),operation,id,input,pageNo,pageSize,query,identity);
        auto tx=co_await drogon::app().getDbClient()->newTransactionCoro();
        auto result=co_await run(tx,operation,id,input,pageNo,pageSize,query,identity);
        if(!result.success){tx->rollback();co_return result;}
        if(!(co_await utils::CommitTransaction{std::move(tx)}))co_return fail("database_error","Unable to commit accounting unit changes.");
        co_return result;
    }catch(const UniqueViolation &){co_return fail("conflict","Accounting unit code already exists.");}
    catch(const std::exception &){co_return fail("database_error","Accounting units service unavailable.");}
}
}
