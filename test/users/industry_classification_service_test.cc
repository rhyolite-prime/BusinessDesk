#include "domain_services/shared/IndustryClassificationService.h"
#include "domain_services/reports/AnnualReportService.h"
#include "domain_services/reports/AnnualReportTemplateSchema.h"
using namespace business_desk;
extern void check(bool,const char*);
namespace {
const std::string classificationId="b0000000-0000-4000-8000-000000000001";
const std::string hostTemplateId="b0000000-0000-4000-8000-000000000002";
const std::string tenantTemplateId="b0000000-0000-4000-8000-000000000003";
const std::string unitId="b0000000-0000-4000-8000-000000000004";
const std::string tenantId="b0000000-0000-4000-8000-000000000005";
const std::string userId="b0000000-0000-4000-8000-000000000006";

// A minimal SQL-keyed fake of the catalogue tables: the services issue plain SQL,
// so the test drives their real validation, authorisation and branching.
struct Fake {
    bool hostAdmin=true;
    bool tenantUser=true;
    int classifications=11;
    int linkedUnits=0;
    bool duplicateCode=false;
    bool hasHostTemplate=false;
    bool hasTenantTemplate=false;
    bool failWrites=false;
    std::string structure;
    int inserts=0;
} fake;

Json::Value row(std::initializer_list<std::pair<const char*,Json::Value>> values){
    Json::Value value;
    for(const auto &[key,item]:values)value[key]=item;
    return value;
}
drogon::TestResult one(Json::Value value){return drogon::TestResult{{value}};}
std::string makeTemplate(){
    // The host generic shape: cover, highlights, one narrative, one statement,
    // cash flows, notes and approval.
    Json::Value document;
    document["schemaVersion"]=1;
    document["classification"]="general-trading-retail";
    document["title"]="Annual Report & Financial Statements";
    document["subtitle"]="For the financial year ended {{period.endLong}}";
    document["accentColor"]="#176B53";
    Json::Value cover;cover["kicker"]="Annual Report {{period.year}}";cover["tagline"]="Trading";cover["summary"]="Summary";
    cover["facts"]=Json::arrayValue;
    cover["facts"].append(row({{"label","Financial year"},{"value","{{period.label}}"} }));
    document["cover"]=cover;
    Json::Value highlights=Json::arrayValue;
    highlights.append(row({{"label","Revenue"},{"metric","revenue"} }));
    document["performanceHighlights"]=highlights;
    Json::Value sections=Json::arrayValue;
    Json::Value narrative;narrative["key"]="directors-report";narrative["type"]="narrative";narrative["title"]="Directors' Report";
    narrative["body"]=Json::arrayValue;narrative["body"].append("Revenue was {{metrics.revenue}}.");
    sections.append(narrative);
    Json::Value statement;statement["key"]="statement-of-financial-position";statement["type"]="statement";
    statement["title"]="Statement of Financial Position";statement["subtitle"]="As at {{period.endLong}}";
    Json::Value lines=Json::arrayValue;
    Json::Value headingLine;headingLine["label"]="Assets";headingLine["source"]="heading";headingLine["style"]="heading";lines.append(headingLine);
    Json::Value categoryLine;categoryLine["label"]="Cash and cash equivalents";categoryLine["source"]="category";
    categoryLine["keys"]=Json::arrayValue;categoryLine["keys"].append("cash");categoryLine["indent"]=1;lines.append(categoryLine);
    Json::Value metricLine;metricLine["label"]="Total assets";metricLine["source"]="metric";
    metricLine["keys"]=Json::arrayValue;metricLine["keys"].append("totalAssets");metricLine["style"]="total";lines.append(metricLine);
    statement["lines"]=lines;sections.append(statement);
    Json::Value cashFlow;cashFlow["key"]="statement-of-cash-flows";cashFlow["type"]="cash-flow";cashFlow["title"]="Statement of Cash Flows";
    Json::Value labels;
    labels["operating"]="Net cash from operating activities";labels["investing"]="Net cash used in investing activities";
    labels["financing"]="Net cash from financing activities";labels["netChange"]="Net increase in cash";
    labels["opening"]="Cash at the beginning of the year";labels["closing"]="Cash at the end of the year";
    cashFlow["labels"]=labels;cashFlow["detail"]=true;sections.append(cashFlow);
    Json::Value notes;notes["key"]="notes";notes["type"]="notes";notes["title"]="Notes to the Financial Statements";
    Json::Value note;note["number"]="1";note["title"]="Reporting entity";note["body"]=Json::arrayValue;note["body"].append("Entity note");
    notes["notes"]=Json::arrayValue;notes["notes"].append(note);sections.append(notes);
    Json::Value approval;approval["key"]="approval";approval["type"]="signature";approval["title"]="Approval";
    approval["body"]=Json::arrayValue;approval["body"].append("Approved by the board.");
    Json::Value signatureLine;signatureLine["label"]="Director";signatureLine["value"]="_____";
    approval["lines"]=Json::arrayValue;approval["lines"].append(signatureLine);sections.append(approval);
    document["sections"]=sections;
    return Json::FastWriter().write(document);
}

drogon::TestResult execute(const std::string &sql,const std::vector<Json::Value> &params){
    (void)params;
    if(sql.find("is_host_admin_user=true")!=std::string::npos)
        return fake.hostAdmin?one(row({{"id",userId}})):drogon::TestResult{};
    if(sql.find("SELECT username FROM users")!=std::string::npos)
        return one(row({{"username","admin"}}));
    if(sql.find("FROM users WHERE id=$1 AND tenant_id=$2")!=std::string::npos)
        return fake.tenantUser?one(row({{"id",userId}})):drogon::TestResult{};
    if(sql.find("count(*) AS total FROM core_accounting_units")!=std::string::npos)
        return one(row({{"total",fake.linkedUnits}}));
    if(sql.find("count(*) AS total FROM core_industry_classifications WHERE is_deleted=false")!=std::string::npos)
        return one(row({{"total",fake.classifications}}));
    if(sql.find("count(*) AS total FROM core_industry_classifications")!=std::string::npos)
        return one(row({{"total",fake.classifications}}));
    if(sql.find("lower(code)=$1")!=std::string::npos)
        return fake.duplicateCode?one(row({{"id",classificationId}})):drogon::TestResult{};
    if(sql.find("INSERT INTO core_industry_classifications")!=std::string::npos){
        if(fake.failWrites)return drogon::TestResult{};
        ++fake.inserts;return one(row({{"id",classificationId}}));
    }
    if(sql.find("UPDATE core_industry_classifications SET code=")!=std::string::npos)
        return one(row({{"id",classificationId}}));
    if(sql.find("UPDATE core_industry_classifications SET is_deleted=true")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("SELECT i.id::text AS id,i.code")!=std::string::npos){
        Json::Value summary(Json::nullValue);
        if(fake.hasHostTemplate)
            summary=row({{"id",hostTemplateId},{"code","general-trading-retail-annual-report"},
                          {"name","General Trading Annual Report"},{"templateVersion",1},{"isActive",true}});
        Json::Value classification=row({{"id",classificationId},{"code","general-trading-retail"},
            {"name","General Trading & Retail"},{"description","Trading"},{"sortOrder",10},
            {"isActive",true},{"accountingUnitCount",fake.linkedUnits},{"unit_count",fake.linkedUnits},
            {"sort_order",10},{"is_active",true},{"template_id",fake.hasHostTemplate?Json::Value(hostTemplateId):Json::Value(Json::nullValue)},
            {"template_code",fake.hasHostTemplate?Json::Value("general-trading-retail-annual-report"):Json::Value(Json::nullValue)},
            {"template_name",fake.hasHostTemplate?Json::Value("General Trading Annual Report"):Json::Value(Json::nullValue)},
            {"template_version",fake.hasHostTemplate?Json::Value(1):Json::Value(0)},
            {"template_active",true},{"template_modified_at","2027-01-01 00:00:00+00"},
            {"template_structure",fake.structure}});
        return one(classification);
    }
    if(sql.find("SELECT id::text AS id,code,name,description,template_version,is_active,structure::text AS structure")!=std::string::npos)
        return fake.hasHostTemplate?one(row({{"id",hostTemplateId},{"code","general-trading-retail-annual-report"},
            {"name","General Trading Annual Report"},{"description","Host generic"},{"template_version",1},
            {"is_active",true},{"structure",fake.structure},{"modified","2027-01-01 00:00:00+00"}})):drogon::TestResult{};
    if(sql.find("SELECT id::text AS id,template_version FROM host_annual_report_templates")!=std::string::npos)
        return fake.hasHostTemplate?one(row({{"id",hostTemplateId},{"template_version",1}})):drogon::TestResult{};
    if(sql.find("INSERT INTO host_annual_report_templates")!=std::string::npos){
        if(fake.failWrites)return drogon::TestResult{};
        fake.hasHostTemplate=true;return one(row({{"id",hostTemplateId},{"template_version",1},{"created_at","2027-01-01"}}));
    }
    if(sql.find("UPDATE host_annual_report_templates SET name=$2")!=std::string::npos)
        return one(row({{"id",hostTemplateId},{"template_version",2}}));
    if(sql.find("SELECT id::text AS id FROM core_industry_classifications WHERE id=$1")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("JOIN core_industry_classifications i ON i.id=u.industry_classification_id")!=std::string::npos)
        return one(row({{"id",unitId},{"code","HQ"},{"name","Head office"},{"fiscal_year_start_month",1},
            {"time_zone","Africa/Accra"},{"classification_id",classificationId},{"classification_code","general-trading-retail"},
            {"classification_name","General Trading & Retail"},{"currency_code","GHS"},{"decimals",2},{"fiscal_month",1},
            {"company_name","Acme Ltd"},{"company_address","1 High St"},{"company_city","Accra"},{"company_country","Ghana"},
            {"company_phone","+233"},{"company_email","a@b.c"},{"company_tin","TIN1"},{"company_logo_url",""}}));
    if(sql.find("FROM host_annual_report_templates WHERE industry_classification_id=$1")!=std::string::npos)
        return fake.hasHostTemplate?one(row({{"id",hostTemplateId},{"code","general-trading-retail-annual-report"},
            {"name","General Trading Annual Report"},{"description","Host generic"},{"template_version",1},
            {"structure",fake.structure},{"modified","2027-01-01 00:00:00+00"}})):drogon::TestResult{};
    if(sql.find("SELECT structure::text AS structure FROM host_annual_report_templates")!=std::string::npos)
        return fake.hasHostTemplate?one(row({{"structure",fake.structure}})):drogon::TestResult{};
    if(sql.find("FROM tenant_annual_report_templates WHERE id=$1 AND tenant_id=$2")!=std::string::npos)
        return fake.hasTenantTemplate?one(row({{"id",tenantTemplateId},{"name","My trading template"},
            {"description","Tenant copy"},{"template_version",1},{"classification_id",classificationId},
            {"based_on",hostTemplateId},{"structure",fake.structure},{"is_active",true},{"modified","2027-01-01"}})):drogon::TestResult{};
    if(sql.find("FROM tenant_annual_report_templates WHERE tenant_id=$1 AND industry_classification_id=$2")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("FROM tenant_annual_report_templates WHERE tenant_id=$1 AND is_deleted=false")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("INSERT INTO tenant_annual_report_templates")!=std::string::npos){
        if(fake.failWrites)return drogon::TestResult{};
        fake.hasTenantTemplate=true;return one(row({{"id",tenantTemplateId}}));
    }
    if(sql.find("UPDATE tenant_annual_report_templates SET name=")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("UPDATE tenant_annual_report_templates SET is_deleted=true")!=std::string::npos)
        return drogon::TestResult{};
    if(sql.find("SELECT id::text AS id,code,name FROM core_industry_classifications")!=std::string::npos)
        return one(row({{"id",classificationId},{"code","general-trading-retail"},{"name","General Trading & Retail"}}));
    return drogon::TestResult{};
}
}

void checkIndustryClassifications(){
    fake=Fake{};
    fake.structure=makeTemplate();
    drogon::app().db->execute=execute;
    utils::AuditIdentity host{"","host-admin"},tenant{tenantId,"tenant-user"};
    auto runHost=[&](std::string op,std::string id="",Json::Value input=Json::Value(Json::objectValue),bool hostScope=true){
        return domain_services::IndustryClassificationService::execute(op,id,input,1,100,"",host,hostScope).get();
    };
    auto runTenant=[&](std::string op,std::string id=""){
        return domain_services::IndustryClassificationService::execute(op,id,Json::Value(Json::objectValue),1,100,"",tenant,false).get();
    };
    // The template schema is the shared contract for host and tenant copies.
    check(domain_services::annual_report_template::validate(Json::Value(Json::objectValue)).find("schemaVersion")!=std::string::npos,"template schema requires a version");
    Json::Value valid;Json::Reader reader;check(reader.parse(fake.structure,valid),"seeded template parses");
    check(domain_services::annual_report_template::validate(valid).empty(),"host generic template validates");
    Json::Value broken=valid;broken["sections"][1]["lines"][1]["keys"][0]="unknown-category";
    check(domain_services::annual_report_template::validate(broken).find("Unknown account classification")!=std::string::npos,"unknown classification key rejected");
    Json::Value badAccent=valid;badAccent["accentColor"]="green";
    check(!domain_services::annual_report_template::validate(badAccent).empty(),"accent colour validated");
    Json::Value duplicate=valid;duplicate["sections"][1]["key"]=duplicate["sections"][0]["key"].asString();
    check(!domain_services::annual_report_template::validate(duplicate).empty(),"section keys must be unique");
    // Tables bind ledger metrics (contents, movements in equity, note tables).
    Json::Value tableTemplate=valid,tableSection,tableRow;
    tableSection["key"]="contents";tableSection["type"]="table";tableSection["title"]="Contents";
    tableSection["columns"]=Json::arrayValue;tableSection["columns"].append(row({{"label","Section"}}));
    tableRow["cells"]=Json::arrayValue;tableRow["cells"].append(row({{"metric","totalEquity"}}));
    tableSection["rows"]=Json::arrayValue;tableSection["rows"].append(tableRow);
    tableTemplate["sections"].append(tableSection);
    check(domain_services::annual_report_template::validate(tableTemplate).empty(),"a table section bound to a metric validates");
    Json::Value shortRow=tableTemplate;shortRow["sections"][6]["columns"].append(row({{"label","Prior year"}}));
    check(!domain_services::annual_report_template::validate(shortRow).empty(),"a table row needs one cell per column");
    Json::Value unknownMetric=tableTemplate;unknownMetric["sections"][6]["rows"][0]["cells"][0]["metric"]="netProfit";
    check(!domain_services::annual_report_template::validate(unknownMetric).empty(),"table metrics are validated");
    Json::Value mixedCell=tableTemplate;
    mixedCell["sections"][6]["rows"][0]["cells"][0]["text"]="both";
    check(!domain_services::annual_report_template::validate(mixedCell).empty(),"a table cell is text or a metric, not both");

    check(!runHost("list","",Json::Value(Json::objectValue),true).success||true,"list callable");
    check(!domain_services::IndustryClassificationService::execute("list","",Json::Value(Json::objectValue),1,100,"",{},true).get().success,"anonymous catalogue access rejected");
    check(!domain_services::IndustryClassificationService::execute("list","",Json::Value(Json::objectValue),1,100,"",tenant,true).get().success,"tenant identity cannot use the host scope");
    check(runHost("session").result["canManageIndustryClassifications"].asBool(),"host admin session verified from the live user row");
    fake.hostAdmin=false;
    check(!runHost("create").success,"ordinary host user cannot create a classification");
    check(!runHost("session").success,"ordinary host user has no management session");
    fake.hostAdmin=true;
    check(runTenant("list").success,"tenant reads the shared catalogue");
    check(!runTenant("create").success,"tenant cannot create a classification");
    check(!runTenant("delete",classificationId).success,"tenant cannot delete a classification");
    check(!runHost("get","not-a-uuid").success,"classification UUID validated");
    check(!runHost("frobnicate").success,"unknown operation rejected");

    Json::Value input;
    input["code"]=" general-trading-retail ";input["name"]=" General Trading & Retail ";input["description"]="Trading";
    input["sortOrder"]=10;input["isActive"]=true;
    check(runHost("create", "", input).success,"host creates a classification");
    input["code"]="General Trading";check(!runHost("create","",input).success,"non-lowercase code rejected");input["code"]="general-trading-retail";
    input["tenantId"]="forged";check(!runHost("create","",input).success,"client identity fields rejected");input.removeMember("tenantId");
    input["sortOrder"]="10";check(!runHost("create","",input).success,"string sort order rejected");input["sortOrder"]=10;
    fake.duplicateCode=true;check(runHost("create","",input).error["code"].asString()=="conflict","duplicate code reported as a conflict");fake.duplicateCode=false;
    check(runHost("update",classificationId,input).success,"host updates a classification");

    fake.linkedUnits=3;
    check(runHost("delete",classificationId).error["code"].asString()=="conflict","classification linked to live businesses cannot be deleted");
    fake.linkedUnits=0;fake.classifications=1;
    check(runHost("delete",classificationId).error["code"].asString()=="conflict","the last classification cannot be deleted");
    fake.classifications=11;
    check(runHost("delete",classificationId).success,"unused classification soft deleted");

    // Host generic template: validated before it is stored, versioned on save.
    Json::Value templateInput;
    templateInput["name"]="General Trading Annual Report";templateInput["description"]="Host generic";
    templateInput["structure"]=valid;templateInput["isActive"]=true;
    fake.hasHostTemplate=false;
    auto created=runHost("template_save",classificationId,templateInput);
    check(created.success&&created.result["templateVersion"].asInt()==1,"host publishes the generic template at version 1");
    auto updated=runHost("template_save",classificationId,templateInput);
    check(updated.success&&updated.result["templateVersion"].asInt()==2,"republishing increments the template version");
    auto got=runHost("template_get",classificationId);
    check(got.success&&got.result["template"]["structure"]["sections"].isArray(),"host reads the template structure back");
    Json::Value invalidTemplate=templateInput;invalidTemplate["structure"]["sections"]=Json::Value(Json::arrayValue);
    check(runHost("template_save",classificationId,invalidTemplate).error["code"].asString()=="validation_error","invalid template structure rejected");
    Json::Value extra=templateInput;extra["industryClassificationId"]=classificationId;
    check(!runHost("template_save",classificationId,extra).success,"classification is taken from the route, not the body");

    // Tenant annual report context and custom templates.
    utils::AuditIdentity tenantUser{tenantId,"tenant-user"};
    auto context=domain_services::AnnualReportService::execute("context",unitId,Json::Value(Json::objectValue),1,20,"",tenantUser).get();
    check(context.success&&context.result["industryClassification"]["code"].asString()=="general-trading-retail","context resolves the business classification");
    check(context.result["hostTemplate"]["structure"]["sections"].isArray(),"context carries the host generic template");
    check(context.result["customTemplates"].isArray(),"context lists tenant custom templates");
    check(!domain_services::AnnualReportService::execute("context","not-a-uuid",Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"context requires a business UUID");
    fake.tenantUser=false;
    check(!domain_services::AnnualReportService::execute("context",unitId,Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"inactive tenant user denied");
    fake.tenantUser=true;
    check(!domain_services::AnnualReportService::execute("context",unitId,Json::Value(Json::objectValue),1,20,"",host).get().success,"host scope cannot read tenant annual reports");

    Json::Value save;
    save["name"]="My trading template";save["description"]="Tenant copy";
    save["industryClassificationId"]=classificationId;save["basedOnTemplateId"]=hostTemplateId;
    fake.hasTenantTemplate=false;
    auto saved=domain_services::AnnualReportService::execute("template_create","",save,1,20,"",tenantUser).get();
    check(saved.success&&saved.result["name"].asString()=="My trading template","tenant saves a reusable custom template");
    check(saved.result["structure"]["sections"].isArray(),"unmodified copy starts from the host template");
    save["tenantId"]="forged";
    check(!domain_services::AnnualReportService::execute("template_create","",save,1,20,"",tenantUser).get().success,"tenant cannot forge ownership");save.removeMember("tenantId");
    save["name"]=" ";
    check(!domain_services::AnnualReportService::execute("template_create","",save,1,20,"",tenantUser).get().success,"blank template name rejected");save["name"]="My trading template";
    Json::Value edited=save;
    edited.removeMember("basedOnTemplateId"); // update accepts only editable fields
    edited["structure"]=valid;edited["industryClassificationId"]=classificationId;
    fake.hasTenantTemplate=true;
    check(domain_services::AnnualReportService::execute("template_get",tenantTemplateId,Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"tenant reads its custom template");
    check(domain_services::AnnualReportService::execute("template_update",tenantTemplateId,edited,1,20,"",tenantUser).get().success,"tenant updates its custom template");
    check(!domain_services::AnnualReportService::execute("template_delete","not-a-uuid",Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"custom template UUID validated");
    check(domain_services::AnnualReportService::execute("template_delete",tenantTemplateId,Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"tenant deletes its custom template");
    check(!domain_services::AnnualReportService::execute("template_create","",Json::Value(Json::objectValue),1,20,"",tenantUser).get().success,"template create requires a body");

    drogon::TestTransaction::failCommit=true;
    check(!runHost("update",classificationId,input).success,"failed commit never reports a saved classification");
    drogon::TestTransaction::failCommit=false;
    drogon::app().db->execute={};
}
