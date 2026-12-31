#include "ReconciliationHistoryService.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <regex>
#include <stdexcept>
#include <utility>

#include "ReconciliationEngine.h"
#include "domain_services/shared/AccountingUnitGuard.h"

namespace business_desk::domain_services::reconciliation {
namespace {

using drogon::orm::DbClientPtr;
using drogon::orm::Row;

constexpr size_t maxResultBytes = 50 * 1024 * 1024;
constexpr size_t maxPayloadRows = 5000;

dto::BaseApiResponse failure(const std::string &code, const std::string &message) {
    dto::BaseApiResponse response;
    response.error["code"] = code;
    response.error["message"] = message;
    return response;
}

dto::BaseApiResponse success(Json::Value result) {
    dto::BaseApiResponse response;
    response.success = true;
    response.result = std::move(result);
    return response;
}

bool validUuid(const std::string &value) {
    static const std::regex pattern("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
    return std::regex_match(value, pattern) && value != "00000000-0000-0000-0000-000000000000";
}

std::string trim(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

Json::Value parseJson(const std::string &text) {
    Json::Value value;
    Json::Reader reader;
    if (!reader.parse(text, value)) throw std::runtime_error("Invalid saved reconciliation JSON.");
    return value;
}

bool nonNegativeInteger(const Json::Value &value) {
    // JsonCpp's isDouble() is true for intValue, uintValue and realValue.
    // Check the actual type so integer counts are not rejected as doubles.
    if (value.type() != Json::intValue && value.type() != Json::uintValue) return false;
    if (value.isInt64() && value.asInt64() < 0) return false;
    return true;
}

bool validRecord(const Json::Value &record) {
    if (!record.isObject() || !nonNegativeInteger(record["rowNumber"])) return false;
    for (const auto &key : record.getMemberNames()) {
        if (key == "rowNumber") continue;
        const auto &value = record[key];
        if (!value.isString() && !value.isNumeric()) return false;
    }
    return true;
}

bool validMatch(const Json::Value &match) {
    if (!match.isObject() || !nonNegativeInteger(match["leftRow"]) ||
        !nonNegativeInteger(match["rightRow"]) || !match["score"].isNumeric())
        return false;
    const auto score = match["score"].asDouble();
    return score >= 0 && score <= 100 && validRecord(match["left"]) && validRecord(match["right"]);
}

bool validDifference(const Json::Value &difference) {
    if (!difference.isObject() || !difference["type"].isString() || !difference["reason"].isString())
        return false;
    const auto type = difference["type"].asString();
    if (type != "left_only" && type != "right_only" && type != "ambiguous") return false;
    if (difference.isMember("left") && !difference["left"].isNull() && !validRecord(difference["left"])) return false;
    if (difference.isMember("right") && !difference["right"].isNull() && !validRecord(difference["right"])) return false;
    if (type == "left_only") return validRecord(difference["left"]);
    if (type == "right_only") return validRecord(difference["right"]);
    return validRecord(difference["left"]) || validRecord(difference["right"]);
}

std::string validateResult(const Json::Value &result) {
    if (!result.isObject()) return "A completed reconciliation result is required.";
    if (!result["jobId"].isString() || result["jobId"].asString().empty() ||
        result["jobId"].asString().size() > 128 ||
        !result["createdAt"].isString() || result["createdAt"].asString().empty() ||
        !result["completedAt"].isString() || result["completedAt"].asString().empty() ||
        !result["status"].isString() || result["status"].asString() != "completed")
        return "The reconciliation result has invalid job metadata.";
    if (!result["mode"].isString())
        return "The reconciliation result has an unsupported source mode.";
    const auto mode = result["mode"].asString();
    if (mode != "excel-excel" && mode != "excel-journal")
        return "The reconciliation result has an unsupported source mode.";
    if (!result["truncated"].isBool()) return "The reconciliation result has an invalid truncation flag.";

    // Preferred A/B labels are optional (older results have none), but a
    // supplied label must be a usable name and the two must not collide.
    std::string datasetNames[2];
    for (size_t i = 0; i < 2; ++i) {
        const char *key = i == 0 ? "leftDatasetName" : "rightDatasetName";
        if (!result.isMember(key)) continue;
        if (!result[key].isString())
            return "The reconciliation result has an invalid dataset name.";
        datasetNames[i] = trim(result[key].asString());
        if (datasetNames[i].empty() || datasetNames[i].size() > 120 ||
            datasetNames[i].find('\0') != std::string::npos)
            return "Dataset names must contain between 1 and 120 characters.";
    }
    if (!datasetNames[0].empty() && !datasetNames[1].empty()) {
        const auto lowerAscii = [](std::string value) {
            for (auto &character : value)
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            return value;
        };
        if (lowerAscii(datasetNames[0]) == lowerAscii(datasetNames[1]))
            return "Dataset A and Dataset B names must be different.";
    }

    const auto &summary = result["summary"];
    if (!summary.isObject()) return "The reconciliation result summary is required.";
    for (const char *key : {"leftRecords", "rightRecords", "matched", "leftOnly", "rightOnly", "ambiguous"})
        if (!summary.isMember(key) || !nonNegativeInteger(summary[key]))
            return "The reconciliation result summary contains invalid counts.";

    if (!result["pairs"].isArray() || result["pairs"].empty() || result["pairs"].size() > 50)
        return "The reconciliation result must contain between 1 and 50 comparison pairs.";
    for (const auto &pair : result["pairs"]) {
        if (!pair.isObject() || !pair["left"].isString() || pair["left"].asString().empty() ||
            !pair["right"].isString() || pair["right"].asString().empty() ||
            !pair["algorithm"].isString() || !knownAlgorithm(pair["algorithm"].asString()) ||
            (pair.isMember("reversed") && !pair["reversed"].isBool()))
            return "The reconciliation result contains an invalid comparison pair.";
    }
    if (!result["matches"].isArray() || result["matches"].size() > maxPayloadRows ||
        !result["differences"].isArray() || result["differences"].size() > maxPayloadRows)
        return "The reconciliation result contains an invalid record collection.";
    for (const auto &match : result["matches"])
        if (!validMatch(match)) return "The reconciliation result contains an invalid match.";
    for (const auto &difference : result["differences"])
        if (!validDifference(difference)) return "The reconciliation result contains an invalid difference.";
    if (Json::FastWriter().write(result).size() > maxResultBytes)
        return "The reconciliation result is too large to save.";
    return {};
}

Json::Value historyJson(const Row &row, bool includeResult = false) {
    Json::Value item;
    item["id"] = row["id"].as<std::string>();
    item["name"] = row["activity_name"].as<std::string>();
    item["mode"] = row["mode"].as<std::string>();
    item["createdAt"] = row["created_at"].as<std::string>();
    item["summary"] = parseJson(row["summary"].as<std::string>());
    // Every projection below COALESCEs the stamp to '', so it is always present.
    item["accountingUnitId"] = row["accounting_unit_id"].as<std::string>();
    item["leftDatasetName"] = row["left_dataset_name"].as<std::string>();
    item["rightDatasetName"] = row["right_dataset_name"].as<std::string>();
    if (includeResult) item["result"] = parseJson(row["result"].as<std::string>());
    return item;
}

const char *timestampProjection() {
    return "to_char(created_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS.MS\"Z\"') AS created_at";
}

} // namespace

drogon::Task<dto::BaseApiResponse> ReconciliationHistoryService::save(
    const utils::AuditIdentity &identity,
    const std::string &activityName,
    const Json::Value &result,
    const std::string &unitId) {
    if (!identity.hasTenant() || !identity.hasUser())
        co_return failure("unauthorized", "Tenant authentication is required.");
    const auto name = trim(activityName);
    if (name.size() < 3 || name.size() > 120 || name.find('\0') != std::string::npos)
        co_return failure("validation_error", "Activity name must contain between 3 and 120 characters.");
    std::string validationError;
    try {
        validationError = validateResult(result);
    } catch (const std::exception &) {
        co_return failure("validation_error", "The reconciliation result is invalid.");
    }
    if (!validationError.empty())
        co_return failure("validation_error", validationError);

    try {
        const auto db = drogon::app().getDbClient();
        if (!db) co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
        std::string stampedUnit;
        if (!unitId.empty()) {
            if (!validUuid(unitId))
                co_return failure("validation_error", "Invalid accounting-unit scope.");
            if (!(co_await unit_guard::activeUnitOwned(db, identity.tenantId,
                                                        unitId, identity.userId)))
                co_return failure("validation_error",
                                  "Select an active business of this tenant before saving the activity.");
            stampedUnit = unitId;
        }
        // Normalize the preferred A/B labels once so the stored snapshot and
        // the projected columns agree; blank labels are dropped entirely.
        Json::Value storedResult = result;
        std::string leftDatasetName, rightDatasetName;
        for (auto [key, target] : {std::pair<const char *, std::string *>{"leftDatasetName", &leftDatasetName},
                                   std::pair<const char *, std::string *>{"rightDatasetName", &rightDatasetName}}) {
            if (!storedResult.isMember(key)) continue;
            *target = trim(storedResult[key].asString());
            if (target->empty()) storedResult.removeMember(key);
            else storedResult[key] = *target;
        }
        const auto payload = Json::FastWriter().write(storedResult);
        const auto summary = Json::FastWriter().write(storedResult["summary"]);
        const auto rows = co_await db->execSqlCoro(
            "INSERT INTO gl_reconciliation_history "
            "(tenant_id,created_by_user_id,activity_name,mode,summary,result,accounting_unit_id,"
            "left_dataset_name,right_dataset_name) "
            "VALUES ($1::uuid,$2::uuid,$3,$4,$5::jsonb,$6::jsonb,NULLIF($7::text,'')::uuid,"
            "NULLIF($8::text,''),NULLIF($9::text,'')) "
            "RETURNING id,activity_name,mode,summary::text AS summary,"
            "COALESCE(accounting_unit_id::text,'') AS accounting_unit_id,"
            "COALESCE(left_dataset_name,'') AS left_dataset_name,"
            "COALESCE(right_dataset_name,'') AS right_dataset_name,"
            "to_char(created_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS.MS\"Z\"') AS created_at",
            identity.tenantId, identity.userId, name, storedResult["mode"].asString(), summary, payload,
            stampedUnit, leftDatasetName, rightDatasetName);
        if (rows.empty()) co_return failure("database_error", "The reconciliation activity could not be saved.");
        co_return success(historyJson(rows.front()));
    } catch (const std::exception &) {
        co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
    }
}

drogon::Task<dto::BaseApiResponse> ReconciliationHistoryService::list(
    const utils::AuditIdentity &identity,
    int pageNo,
    int pageSize,
    const std::string &unitId) {
    if (!identity.hasTenant() || !identity.hasUser())
        co_return failure("unauthorized", "Tenant authentication is required.");
    if (pageNo < 1 || pageNo > 100000 || pageSize < 1 || pageSize > 100)
        co_return failure("validation_error", "Page number must be positive and page size must be between 1 and 100.");
    if (!unitId.empty() && !validUuid(unitId))
        co_return failure("validation_error", "Invalid accounting-unit scope.");

    try {
        const auto db = drogon::app().getDbClient();
        if (!db) co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
        // One business's view keeps its own activities plus legacy rows that
        // were saved without a business stamp (never hide earlier history).
        static const char *businessFilter =
            " AND (NULLIF($3::text,'')::uuid IS NULL "
            "      OR accounting_unit_id = NULLIF($3::text,'')::uuid "
            "      OR accounting_unit_id IS NULL)";
        const auto countRows = co_await db->execSqlCoro(
            std::string("SELECT count(*)::bigint AS count FROM gl_reconciliation_history "
                        "WHERE tenant_id=$1::uuid AND created_by_user_id=$2::uuid") +
                businessFilter,
            identity.tenantId, identity.userId, unitId);
        const auto total = countRows.empty() ? Json::UInt64(0) : countRows.front()["count"].as<Json::UInt64>();
        // PostgreSQL infers LIMIT/OFFSET parameters as int8. Drogon binds
        // integers at their C++ width, so both values must be int64_t here.
        const int64_t limit = pageSize;
        const int64_t offset = static_cast<int64_t>(pageNo - 1) * limit;
        const auto rows = co_await db->execSqlCoro(
            std::string("SELECT id,activity_name,mode,summary::text AS summary,"
                        "COALESCE(accounting_unit_id::text,'') AS accounting_unit_id,"
                        "COALESCE(left_dataset_name,'') AS left_dataset_name,"
                        "COALESCE(right_dataset_name,'') AS right_dataset_name,") +
                timestampProjection() +
                " FROM gl_reconciliation_history WHERE tenant_id=$1::uuid AND created_by_user_id=$2::uuid" +
                businessFilter +
                " ORDER BY created_at DESC,id DESC LIMIT $4::bigint OFFSET $5::bigint",
            identity.tenantId, identity.userId, unitId, limit, offset);

        Json::Value items = Json::arrayValue;
        for (const auto &row : rows) items.append(historyJson(row));
        Json::Value result;
        result["items"] = std::move(items);
        result["total"] = total;
        result["pageNo"] = pageNo;
        result["pageSize"] = pageSize;
        result["totalPages"] = total == 0 ? 0 : static_cast<Json::UInt64>((total + pageSize - 1) / pageSize);
        co_return success(std::move(result));
    } catch (const std::exception &) {
        co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
    }
}

drogon::Task<dto::BaseApiResponse> ReconciliationHistoryService::get(
    const utils::AuditIdentity &identity,
    const std::string &historyId) {
    if (!identity.hasTenant() || !identity.hasUser())
        co_return failure("unauthorized", "Tenant authentication is required.");
    if (!validUuid(historyId))
        co_return failure("validation_error", "Invalid reconciliation history ID.");

    try {
        const auto db = drogon::app().getDbClient();
        if (!db) co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
        const auto rows = co_await db->execSqlCoro(
            std::string("SELECT id,activity_name,mode,summary::text AS summary,result::text AS result,"
                        "COALESCE(accounting_unit_id::text,'') AS accounting_unit_id,"
                        "COALESCE(left_dataset_name,'') AS left_dataset_name,"
                        "COALESCE(right_dataset_name,'') AS right_dataset_name,") +
            timestampProjection() +
            " FROM gl_reconciliation_history "
            "WHERE id=$1::uuid AND tenant_id=$2::uuid AND created_by_user_id=$3::uuid",
            historyId, identity.tenantId, identity.userId);
        if (rows.empty()) co_return failure("not_found", "Reconciliation history not found.");
        Json::Value result = historyJson(rows.front(), true);
        co_return success(std::move(result));
    } catch (const std::exception &) {
        co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
    }
}

drogon::Task<dto::BaseApiResponse> ReconciliationHistoryService::remove(
    const utils::AuditIdentity &identity,
    const std::string &historyId) {
    if (!identity.hasTenant() || !identity.hasUser())
        co_return failure("unauthorized", "Tenant authentication is required.");
    if (!validUuid(historyId))
        co_return failure("validation_error", "Invalid reconciliation history ID.");

    try {
        const auto db = drogon::app().getDbClient();
        if (!db) co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
        // Hard delete: nothing references a saved snapshot, so the row (and its
        // result payload) can simply go. The tenant + owner scope mirrors get(),
        // so deleting someone else's activity is indistinguishable from a
        // missing one.
        const auto rows = co_await db->execSqlCoro(
            "DELETE FROM gl_reconciliation_history "
            "WHERE id=$1::uuid AND tenant_id=$2::uuid AND created_by_user_id=$3::uuid "
            "RETURNING id",
            historyId, identity.tenantId, identity.userId);
        if (rows.empty()) co_return failure("not_found", "Reconciliation history not found.");
        Json::Value result;
        result["id"] = historyId;
        result["deleted"] = true;
        co_return success(std::move(result));
    } catch (const std::exception &) {
        co_return failure("database_error", "Reconciliation history is temporarily unavailable.");
    }
}

} // namespace business_desk::domain_services::reconciliation
