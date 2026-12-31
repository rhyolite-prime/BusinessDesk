#include "PettyCashRecipientService.h"

#include "utils/TransactionUtil.h"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <string>

namespace business_desk::domain_services {
namespace {

using drogon::orm::DbClientPtr;

dto::BaseApiResponse fail(const char *code, const std::string &message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}

bool isUuid(const std::string &s) {
  static const std::regex pattern(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, pattern) &&
         s != "00000000-0000-0000-0000-000000000000";
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

std::string trimmed(const std::string &s) {
  const auto a = s.find_first_not_of(" \t\r\n");
  const auto b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// Digits only: "+233 24 555 0101" and "0245550101" must not both be storable.
std::string phoneDigits(const std::string &s) {
  std::string out;
  for (const char c : s)
    if (std::isdigit(static_cast<unsigned char>(c)))
      out += c;
  return out;
}

// Drogon exposes the null predicate as isNull(). Nullable contact fields are
// COALESCEd in projections(), and this guard also handles other nullable values.
std::string column(const drogon::orm::Row &row, const std::string &name) {
  return row[name].isNull() ? std::string() : row[name].as<std::string>();
}

const char *projections() {
  return "id,accounting_unit_id,recipient,COALESCE(phone_number,'') AS phone_number,"
         "COALESCE(email,'') AS email,version,created_at::text AS created_at,"
         "COALESCE(last_modified_at::text,'') AS last_modified_at";
}

Json::Value record(const drogon::orm::Row &row) {
  Json::Value r;
  r["id"] = column(row, "id");
  r["accountingUnitId"] = column(row, "accounting_unit_id");
  r["recipient"] = column(row, "recipient");
  r["phoneNo"] = column(row, "phone_number");
  r["email"] = column(row, "email");
  r["version"] = row["version"].as<int>();
  r["createdAt"] = column(row, "created_at");
  r["lastModifiedAt"] = column(row, "last_modified_at");
  return r;
}

drogon::Task<dto::BaseApiResponse> run(DbClientPtr db, const std::string &op,
                                       const std::string &id,
                                       const Json::Value &body,
                                       const utils::AuditIdentity &who) {
  const bool write = op != "list" && op != "get";

  // The JWT filter authenticates; this authorises live tenant membership.
  // Host administrators and archived, inactive or locked users are rejected.
  const auto actor = co_await db->execSqlCoro(
      "SELECT u.id FROM users u JOIN tenants t ON t.id = u.tenant_id "
      "AND t.is_deleted = false AND t.is_active = true "
      "WHERE u.id = $1 AND u.tenant_id = $2 AND u.is_deleted = false "
      "AND u.is_active = true AND u.is_locked_out = false "
      "AND u.is_host_admin_user = false",
      who.userId, who.tenantId);
  if (actor.empty())
    co_return fail("forbidden", "A tenant user is required.");

  if (write) {
    co_await db->execSqlCoro("SET LOCAL lock_timeout='5s'");
    co_await db->execSqlCoro("SET LOCAL statement_timeout='15s'");
  }

  dto::BaseApiResponse r;

  if (op == "list" || op == "create") {
    const auto units = co_await db->execSqlCoro(
        "SELECT id FROM core_accounting_units WHERE id = $1 AND tenant_id = $2 "
        "AND is_deleted = false AND is_active = true" +
            std::string(write ? " FOR SHARE" : ""),
        body["accountingUnitId"].asString(), who.tenantId);
    if (units.empty())
      co_return fail("validation_error",
                     "Select a live business before managing petty cash recipients.");
  }

  if (op == "list") {
    const auto rows = co_await db->execSqlCoro(
        std::string("SELECT ") + projections() +
            " FROM gl_petty_cash_recipients WHERE tenant_id = $1 AND "
            "accounting_unit_id = $2 AND is_deleted = false ORDER BY "
            "lower(btrim(recipient)), id",
        who.tenantId, body["accountingUnitId"].asString());
    r.result["data"] = Json::arrayValue;
    for (const auto &row : rows)
      r.result["data"].append(record(row));
    r.result["totalCount"] = Json::UInt64(rows.size());
    r.success = true;
    co_return r;
  }

  std::string unitId;
  if (op != "create") {
    const auto rows = co_await db->execSqlCoro(
        std::string("SELECT ") + projections() +
            " FROM gl_petty_cash_recipients WHERE tenant_id = $1 AND id = $2 "
            "AND is_deleted = false" +
            std::string(write ? " FOR UPDATE" : ""),
        who.tenantId, id);
    if (rows.empty())
      co_return fail("not_found", "Petty cash recipient not found.");
    if (op == "get") {
      r.success = true;
      r.result = record(rows[0]);
      co_return r;
    }
    // Recipients never move between businesses; the stored scope wins. A
    // client-named unit that disagrees with the stored row finds nothing,
    // mirroring the batch service's delete and post scoping. The row is
    // locked here and its unit is immutable, so comparing after the fetch
    // is race-free.
    unitId = column(rows[0], "accounting_unit_id");
    if ((op == "update" || op == "delete") &&
        body.isMember("accountingUnitId") &&
        body["accountingUnitId"].asString() != unitId)
      co_return fail("not_found", "Petty cash recipient not found.");
    const int currentVersion = rows[0]["version"].as<int>();
    const int requestedVersion = body["version"].asInt();
    if (requestedVersion != currentVersion)
      co_return fail("conflict",
                     "This recipient changed. Reload the directory and try again.");
  } else {
    unitId = body["accountingUnitId"].asString();
  }

  const std::string email = lower(trimmed(body["email"].asString()));
  const std::string phone = trimmed(body["phoneNo"].asString());
  const std::string digits = phoneDigits(phone);

  // Naming the duplicated field beats surfacing a raw index violation. The
  // partial unique indexes stay as the race-proof guard.
  const std::string excludeId =
      id.empty() ? std::string("00000000-0000-0000-0000-000000000000") : id;
  const auto clash = co_await db->execSqlCoro(
      "SELECT EXISTS(SELECT 1 FROM gl_petty_cash_recipients WHERE tenant_id=$1 "
      "AND accounting_unit_id=$2 AND is_deleted=false AND id<>$3::uuid "
      "AND lower(btrim(email))=$4) AS email, EXISTS(SELECT 1 FROM "
      "gl_petty_cash_recipients WHERE tenant_id=$1 AND accounting_unit_id=$2 "
      "AND is_deleted=false AND id<>$3::uuid AND $5<>'' AND "
      "regexp_replace(COALESCE(phone_number,''),'[^0-9]','','g')=$5) AS phone",
      who.tenantId, unitId, excludeId, email, digits);
  const bool emailClash = !clash.empty() && clash[0]["email"].as<bool>();
  const bool phoneClash = !clash.empty() && clash[0]["phone"].as<bool>();
  if (emailClash || phoneClash)
    co_return fail("conflict", emailClash
                                   ? "Another recipient already uses this email address."
                                   : "Another recipient already uses this phone number.");

  if (op == "delete") {
    const auto used = co_await db->execSqlCoro(
        "SELECT count(*)::int AS drafts FROM gl_petty_cash_transaction_lines l "
        "JOIN gl_petty_cash_transactions t ON t.id = l.petty_cash_transaction_id "
        "AND t.is_deleted = false WHERE l.recipient_id = $2 AND l.tenant_id = $1 "
        "AND t.status = 'draft'",
        who.tenantId, id);
    if (!used.empty() && used[0]["drafts"].as<int>() > 0)
      co_return fail("conflict",
                     "This recipient is used by a draft petty cash batch. Edit or "
                     "post that batch first.");
    co_await db->execSqlCoro(
        "UPDATE gl_petty_cash_recipients SET is_deleted = true, deleted_at = now(), "
        "deleted_by_user_id = $3, last_modified_at = now(), "
        "last_modified_by_user_id = $3, version = version + 1 "
        "WHERE tenant_id = $1 AND id = $2 AND is_deleted = false",
        who.tenantId, id, who.userId);
    r.result["id"] = id;
    r.result["isDeleted"] = true;
    r.success = true;
    co_return r;
  }

  const std::string name = trimmed(body["recipient"].asString());
  if (op == "create") {
    const auto rows = co_await db->execSqlCoro(
        std::string("INSERT INTO gl_petty_cash_recipients(tenant_id,"
                    "accounting_unit_id,recipient,phone_number,email,"
                    "created_by_user_id) VALUES($1,$2,$3,$4,$5,$6) RETURNING ") +
            projections(),
        who.tenantId, unitId, name, phone, email, who.userId);
    r.result = record(rows[0]);
  } else {
    const auto rows = co_await db->execSqlCoro(
        std::string("UPDATE gl_petty_cash_recipients SET recipient=$3,"
                    "phone_number=$4,email=$5,last_modified_at=now(),"
                    "last_modified_by_user_id=$6,version=version+1 "
                    "WHERE tenant_id=$1 AND id=$2 AND is_deleted=false RETURNING ") +
            projections(),
        who.tenantId, id, name, phone, email, who.userId);
    r.result = record(rows[0]);
  }
  r.success = true;
  co_return r;
}

} // namespace

drogon::Task<dto::BaseApiResponse>
PettyCashRecipientService::execute(std::string op, std::string id,
                                   Json::Value body, utils::AuditIdentity who) {
  if (!isUuid(who.tenantId) || !isUuid(who.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  static const std::set<std::string> operations{"list", "get", "create", "update",
                                                "delete"};
  if (!operations.count(op))
    co_return fail("validation_error", "Invalid operation.");
  if (op != "list" && op != "create" && !isUuid(id))
    co_return fail("validation_error", "Invalid recipient ID.");
  if (!body.isObject())
    co_return fail("validation_error", "Provide recipient fields.");

  try {
    // Writes accept nothing the server owns: tenant, audit, deletion and scope
    // details cannot be supplied by the browser. The unit names the directory
    // scope on every operation; edits and deletes may carry it as context, but
    // run() enforces the stored scope, so the field is never trusted.
    for (const auto &key : body.getMemberNames()) {
      const bool allowed =
          key == "accountingUnitId" ||
          (key == "recipient" && op != "list" && op != "delete") ||
          (key == "phoneNo" && op != "list" && op != "delete") ||
          (key == "email" && op != "list" && op != "delete") ||
          (key == "version" && (op == "update" || op == "delete"));
      if (!allowed)
        co_return fail("validation_error", "Unknown or server-owned field: " + key);
    }

    // The business context is required for list and create, and optional but
    // validated for edits and deletes: run() enforces the stored scope.
    if ((op == "list" || op == "create" ||
         ((op == "update" || op == "delete") &&
          body.isMember("accountingUnitId"))) &&
        (!body["accountingUnitId"].isString() ||
         !isUuid(body["accountingUnitId"].asString())))
      co_return fail("validation_error", "Select a business before managing recipients.");
    if (body.isMember("accountingUnitId") && body["accountingUnitId"].isString())
      body["accountingUnitId"] =
          lower(trimmed(body["accountingUnitId"].asString()));

    if (op == "create" || op == "update") {
      if (!body["recipient"].isString() || !body["phoneNo"].isString() ||
          !body["email"].isString())
        co_return fail("validation_error",
                       "Recipient name, phone number and email address are required.");
      const std::string name = trimmed(body["recipient"].asString());
      if (name.empty() || name.size() > 200)
        co_return fail("validation_error",
                       "Enter a recipient name of 1–200 characters.");
      body["recipient"] = name;

      const std::string phone = trimmed(body["phoneNo"].asString());
      if (phone.empty() || phone.size() > 80 ||
          !std::regex_match(phone, std::regex("^[0-9+().\\- ]{6,80}$")) ||
          phoneDigits(phone).size() < 7)
        co_return fail("validation_error",
                       "Enter a phone number with at least 7 digits (digits and "
                       "+ ( ) - . spaces only).");
      body["phoneNo"] = phone;

      const std::string email = lower(trimmed(body["email"].asString()));
      if (email.empty() || email.size() > 254 ||
          !std::regex_match(email,
                            std::regex("^[^@\\s]{1,64}@[^@\\s.]+(\\.[^@\\s.]+)+$")))
        co_return fail("validation_error", "Enter a valid email address.");
      body["email"] = email;
    }

    if ((op == "update" || op == "delete") &&
        (!body["version"].isInt() || body["version"].asInt() < 1 ||
         body["version"].asInt() == 2147483647))
      co_return fail("validation_error", "Supply the recipient's current version.");

    auto db = drogon::app().getDbClient();
    if (op == "list" || op == "get")
      co_return co_await run(db, op, id, body, who);
    auto tx = co_await db->newTransactionCoro();
    dto::BaseApiResponse result;
    try {
      result = co_await run(tx, op, id, body, who);
    } catch (...) {
      tx->rollback();
      throw;
    }
    if (!result.success) {
      tx->rollback();
      co_return result;
    }
    if (!(co_await utils::CommitTransaction{std::move(tx)}))
      co_return fail("database_error", "Unable to commit the recipient change.");
    co_return result;
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict",
                   "Another recipient already uses this email address or phone "
                   "number.");
  } catch (const std::exception &) {
    co_return fail("database_error",
                   "Recipient service unavailable. Apply migration 056 and retry.");
  }
}

} // namespace business_desk::domain_services
