#include "ApiKeyController.h"
#include "domain_services/permissions/PermissionService.h"
#include "utils/AuditUtil.h"
#include <bcrypt.h>
#include <openssl/rand.h>
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

namespace {
using business_desk::domain_services::PermissionService;
using business_desk::utils::extractAuditIdentity;

Json::Value fail(const std::string &code, const std::string &message) {
  Json::Value v(Json::objectValue); v["success"] = false;
  v["error"]["code"] = code; v["error"]["message"] = message; return v;
}
Json::Value ok(Json::Value result) {
  Json::Value v(Json::objectValue); v["success"] = true; v["result"] = std::move(result); return v;
}
drogon::HttpResponsePtr respond(const Json::Value &body, drogon::HttpStatusCode status) {
  auto res = drogon::HttpResponse::newHttpJsonResponse(body);
  res->setStatusCode(status); res->addHeader("Cache-Control", "no-store"); return res;
}
bool uuid(const std::string &s) {
  if (s.size() != 36) return false;
  for (size_t i = 0; i < s.size(); ++i)
    if (i == 8 || i == 13 || i == 18 || i == 23) { if (s[i] != '-') return false; }
    else if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
  return true;
}
// These endpoints are account administration, not a new delegable scope.
// Recheck live administrator status rather than relying on a wildcard role.
drogon::Task<bool> isAdmin(const drogon::HttpRequestPtr &req) {
  const auto who = extractAuditIdentity(req);
  if (!uuid(who.userId) || !uuid(who.tenantId)) co_return false;
  auto rows = co_await drogon::app().getDbClient()->execSqlCoro(
      "SELECT id FROM users WHERE id=$1::uuid AND tenant_id=$2::uuid "
      "AND is_tenant_admin_user=true AND is_host_admin_user=false "
      "AND is_active=true AND is_deleted=false AND is_locked_out=false", who.userId, who.tenantId);
  co_return !rows.empty();
}
std::string randomHex(size_t n) {
  std::string bytes(n, '\0');
  if (RAND_bytes(reinterpret_cast<unsigned char *>(bytes.data()), static_cast<int>(n)) != 1)
    throw std::runtime_error("random generator unavailable");
  static constexpr char hex[] = "0123456789abcdef";
  std::string result; result.reserve(n * 2);
  for (unsigned char c : bytes) { result += hex[c >> 4]; result += hex[c & 15]; }
  return result;
}
// Explicitly project only public fields; never serialize the hash.
const char *projection = "json_build_object('id',id,'clientId',client_id,'label',label,"
  "'scopes',coalesce(scopes,'[]'::jsonb),'isActive',is_active,"
  "'lastUsedAt',last_used_at,'createdAt',created_at)::text AS record";
Json::Value parse(const std::string &text) {
  Json::Value v; Json::Reader r;
  if (!r.parse(text, v)) throw std::runtime_error("invalid database record");
  return v;
}
std::set<std::string> catalogNames(const Json::Value &groups) {
  std::set<std::string> names;
  for (const auto &group : groups) {
    if (group["systemName"].isString()) names.insert(group["systemName"].asString());
    if (group["subPermissions"].isArray())
      for (const auto &p : group["subPermissions"])
        if (p["systemName"].isString()) names.insert(p["systemName"].asString());
  }
  return names;
}

drogon::Task<drogon::HttpResponsePtr> run(drogon::HttpRequestPtr req, std::string op, std::string id = {}) {
  try {
    if (!(co_await isAdmin(req)))
      co_return respond(fail("forbidden", "Tenant administrator required."), drogon::k403Forbidden);
    auto db = drogon::app().getDbClient();
    const auto who = extractAuditIdentity(req);
    if (op == "list") {
      auto rows = co_await db->execSqlCoro(std::string("SELECT ") + projection +
          " FROM api_keys WHERE business_id=$1::uuid ORDER BY created_at DESC NULLS LAST, id", who.tenantId);
      Json::Value out(Json::objectValue); out["keys"] = Json::arrayValue;
      for (const auto &row : rows) out["keys"].append(parse(row["record"].as<std::string>()));
      out["permissionGroups"] = PermissionService::getAllPermissionGroups();
      co_return respond(ok(out), drogon::k200OK);
    }
    if (op == "revoke") {
      if (!uuid(id)) co_return respond(fail("validation_error", "Invalid key ID."), drogon::k400BadRequest);
      auto rows = co_await db->execSqlCoro("UPDATE api_keys SET is_active=false WHERE id=$1::uuid AND business_id=$2::uuid RETURNING id", id, who.tenantId);
      if (rows.empty()) co_return respond(fail("not_found", "API key not found."), drogon::k404NotFound);
      Json::Value out(Json::objectValue); out["id"] = id; out["revoked"] = true;
      co_return respond(ok(out), drogon::k200OK);
    }
    auto body = req->getJsonObject();
    if (!body || !body->isObject() || !(*body)["label"].isString() || !(*body)["scopes"].isArray() ||
        body->size() != 2 || !body->isMember("label") || !body->isMember("scopes"))
      co_return respond(fail("validation_error", "Provide a label and a list of scopes."), drogon::k400BadRequest);
    auto label = (*body)["label"].asString();
    const auto first = label.find_first_not_of(" \t\r\n"), last = label.find_last_not_of(" \t\r\n");
    if (first == std::string::npos || last - first + 1 > 100)
      co_return respond(fail("validation_error", "Label must contain 1 to 100 characters."), drogon::k400BadRequest);
    label = label.substr(first, last - first + 1);
    const auto catalog = catalogNames(PermissionService::getAllPermissionGroups());
    std::set<std::string> unique;
    for (const auto &scope : (*body)["scopes"]) {
      if (!scope.isString() || !catalog.count(scope.asString()) ||
          !PermissionService::hasPermission(req, scope.asString()) || !unique.insert(scope.asString()).second)
        co_return respond(fail("validation_error", "Scopes must be unique permissions available to your user."), drogon::k400BadRequest);
    }
    if (unique.empty()) co_return respond(fail("validation_error", "Select at least one scope."), drogon::k400BadRequest);
    Json::Value scopes(Json::arrayValue); for (const auto &s : unique) scopes.append(s);
    const std::string clientId = "bd_" + randomHex(16);
    const std::string secret = randomHex(32);
    const std::string hash = bcrypt::generateHash(secret, 12);
    // Populate all required columns explicitly; do not depend on table defaults.
    auto rows = co_await db->execSqlCoro(std::string("INSERT INTO api_keys (id,business_id,business_name,client_id,client_secret_hash,label,scopes,is_active,created_at) ") +
        "SELECT gen_random_uuid(),t.id,t.name,$2,$3,$4,$5::jsonb,true,now() FROM tenants t WHERE t.id=$1::uuid AND t.is_active=true AND t.is_deleted=false RETURNING " + projection,
        who.tenantId, clientId, hash, label, Json::FastWriter().write(scopes));
    if (rows.empty()) co_return respond(fail("forbidden", "Tenant unavailable."), drogon::k403Forbidden);
    Json::Value out = parse(rows[0]["record"].as<std::string>()); out["clientSecret"] = secret;
    co_return respond(ok(out), drogon::k201Created);
  } catch (const std::exception &) {
    // Avoid leaking SQL, hashes, or secrets through logs and error responses.
    co_return respond(fail("database_error", "API key service unavailable."), drogon::k503ServiceUnavailable);
  }
}
}
drogon::Task<drogon::HttpResponsePtr> ApiKeyController::list(drogon::HttpRequestPtr req) { co_return co_await run(req, "list"); }
drogon::Task<drogon::HttpResponsePtr> ApiKeyController::create(drogon::HttpRequestPtr req) { co_return co_await run(req, "create"); }
drogon::Task<drogon::HttpResponsePtr> ApiKeyController::revoke(drogon::HttpRequestPtr req, std::string id) { co_return co_await run(req, "revoke", id); }
