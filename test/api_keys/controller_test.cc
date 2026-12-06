#include "controllers/ApiKeyController.h"
#include "domain_services/permissions/PermissionService.h"
#include <bcrypt.h>
#include <cassert>
#include <iostream>
#include <unordered_set>

using business_desk::domain_services::PermissionService;
Json::Value PermissionService::getAllPermissionGroups() {
  Json::Value groups(Json::arrayValue), group(Json::objectValue), sub(Json::objectValue);
  group["systemName"] = "journals.manage";
  sub["systemName"] = "journals.view"; group["subPermissions"].append(sub); groups.append(group); return groups;
}
bool PermissionService::hasPermission(const drogon::HttpRequestPtr &r, const std::string &p) {
  const auto &v = r->attributes()->get<std::unordered_set<std::string>>("permissions");
  return v.count("*") || v.count(p);
}
const std::string tenant = "11111111-1111-4111-8111-111111111111", other = "22222222-2222-4222-8222-222222222222", user = "33333333-3333-4333-8333-333333333333", id = "44444444-4444-4444-8444-444444444444";
int main() {
  auto req = std::make_shared<drogon::HttpRequest>();
  req->attributes()->insert("tenantId", tenant); req->attributes()->insert("tenantUserId", user);
  req->attributes()->insert("permissions", std::unordered_set<std::string>{"*"});
  bool admin = true, active = true; std::string savedHash, savedTenant, savedClient, savedLabel; Json::Value savedScopes;
  drogon::app().db->execute = [&](const std::string &sql, const std::vector<Json::Value> &p) -> drogon::TestResult {
    if (sql.find("SELECT id FROM users") != std::string::npos) return admin ? drogon::TestResult{{Json::Value(Json::objectValue)}} : drogon::TestResult{};
    if (sql.find("INSERT INTO api_keys") != std::string::npos) {
      savedTenant=p[0].asString(); savedClient=p[1].asString(); savedHash=p[2].asString(); savedLabel=p[3].asString();
      Json::Reader reader; assert(reader.parse(p[4].asString(), savedScopes));
    } else if (sql.find("UPDATE api_keys") != std::string::npos) {
      if (p[0].asString()!=id || p[1].asString()!=savedTenant) return {};
      active=false; return {{Json::Value(Json::objectValue)}};
    } else if (sql.find("FROM api_keys") != std::string::npos && p[0].asString()!=savedTenant) return {};
    if (savedHash.empty()) return {};
    Json::Value record; record["id"]=id; record["clientId"]=savedClient; record["label"]=savedLabel; record["scopes"]=savedScopes; record["isActive"]=active;
    Json::Value row; row["record"]=Json::FastWriter().write(record); return {{row}};
  };
  ApiKeyController controller;
  req->json = std::make_shared<Json::Value>(Json::objectValue);
  (*req->json)["label"] = " test key "; (*req->json)["scopes"].append("journals.view");
  admin=false; assert(controller.create(req).get()->status==403); admin=true;
  auto created=controller.create(req).get(); assert(created->status==201);
  const auto &key=created->body["result"]; auto secret=key["clientSecret"].asString();
  assert(key["label"].asString()=="test key" && secret.size()==64 && savedHash!=secret && bcrypt::validatePassword(secret,savedHash));
  assert(!key.isMember("client_secret_hash") && savedTenant==tenant && savedScopes[0].asString()=="journals.view");
  assert(created->headers["Cache-Control"]=="no-store");
  auto list=controller.list(req).get(); assert(list->status==200 && list->body["result"]["keys"].size()==1);
  assert(!list->body["result"]["keys"][0].isMember("clientSecret") && !list->body["result"]["keys"][0].isMember("client_secret_hash"));
  (*req->json)["isActive"]=true; assert(controller.create(req).get()->status==400); req->json->removeMember("isActive");
  (*req->json)["label"]="  "; assert(controller.create(req).get()->status==400); (*req->json)["label"]="test key";
  (*req->json)["scopes"]=Json::arrayValue; assert(controller.create(req).get()->status==400);
  (*req->json)["scopes"].append("unknown"); assert(controller.create(req).get()->status==400);
  (*req->json)["scopes"]=Json::arrayValue; (*req->json)["scopes"].append("*"); assert(controller.create(req).get()->status==400);
  (*req->json)["scopes"]=Json::arrayValue; (*req->json)["scopes"].append("journals.view"); (*req->json)["scopes"].append("journals.view"); assert(controller.create(req).get()->status==400);
  (*req->json)["scopes"]=Json::arrayValue; (*req->json)["scopes"].append("journals.view");
  req->attributes()->insert("permissions", std::unordered_set<std::string>{}); assert(controller.create(req).get()->status==400);
  req->attributes()->insert("permissions", std::unordered_set<std::string>{"*"});
  auto second = controller.create(req).get(); assert(second->status==201);
  assert(second->body["result"]["clientSecret"].asString()!=secret && second->body["result"]["clientId"].asString()!=key["clientId"].asString());
  req->attributes()->insert("tenantId", other); assert(controller.list(req).get()->body["result"]["keys"].empty()); assert(controller.revoke(req,id).get()->status==404);
  req->attributes()->insert("tenantId", tenant); assert(controller.revoke(req,"bad").get()->status==400); assert(controller.revoke(req,id).get()->status==200 && !active);
  std::cout << "API key controller tests passed\n";
}
