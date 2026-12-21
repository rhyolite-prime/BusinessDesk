#include "ReconciliationJobService.h"
#include "XlsxReader.h"
#include "domain_services/shared/AccountingUnitGuard.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>

namespace business_desk::domain_services::reconciliation {
namespace {

using Jobs = std::unordered_map<std::string, std::shared_ptr<ReconciliationJob>>;
Jobs &jobs() {
    static Jobs value;
    return value;
}
std::mutex &jobsMutex() {
    static std::mutex value;
    return value;
}

std::string nowIso() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_r(&time, &utc);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

std::string randomId() {
    std::random_device random;
    std::mt19937_64 generator((static_cast<uint64_t>(random()) << 32) ^ random());
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (int i = 0; i < 4; ++i) out << std::setw(16) << generator();
    return out.str();
}

dto::BaseApiResponse failure(const std::string &code, const std::string &message) {
    dto::BaseApiResponse response;
    response.error["code"] = code;
    response.error["message"] = message;
    return response;
}

bool validUuid(const std::string &value) {
    if (value.size() != 36 || value == "00000000-0000-0000-0000-000000000000") return false;
    for (size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
        } else if (!std::isxdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
}

bool validDate(const std::string &value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    for (size_t i : {size_t(0), size_t(1), size_t(2), size_t(3), size_t(5), size_t(6), size_t(8), size_t(9)})
        if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
    try {
        const int year = std::stoi(value.substr(0, 4));
        const int month = std::stoi(value.substr(5, 2));
        const int day = std::stoi(value.substr(8, 2));
        if (year < 1900 || year > 2999 || month < 1 || month > 12 || day < 1) return false;
        const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        int maximumDay = daysInMonth[month - 1];
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        if (month == 2 && leap) maximumDay = 29;
        return day <= maximumDay;
    } catch (...) { return false; }
}

void sendSocket(const drogon::WebSocketConnectionPtr &socket, const Json::Value &payload) {
    const auto text = Json::FastWriter().write(payload);
    drogon::app().getLoop()->runInLoop([socket, text]() {
        if (socket->connected()) socket->send(text);
    });
}

void publish(const std::shared_ptr<ReconciliationJob> &job) {
    std::vector<drogon::WebSocketConnectionPtr> sockets;
    {
        std::lock_guard lock(job->mutex);
        sockets = job->sockets;
    }
    Json::Value payload;
    payload["type"] = "progress";
    payload["job"] = ReconciliationJobService::statusJson(job, false);
    for (const auto &socket : sockets) sendSocket(socket, payload);
}

void update(const std::shared_ptr<ReconciliationJob> &job, const std::string &status, int progress, const std::string &message) {
    {
        std::lock_guard lock(job->mutex);
        job->status = status;
        job->progress = std::clamp(progress, 0, 100);
        job->message = message;
    }
    publish(job);
}

std::string column(const drogon::orm::Row &row, const char *name) {
    try {
        const auto &value = row[name];
        return value.isNull() ? std::string{} : value.as<std::string>();
    } catch (...) { return {}; }
}

std::string journalSql() {
    return R"SQL(
SELECT l.id AS line_id,l.batch_number,l.batch_date::text,l.transaction_date::text,
COALESCE(l.reference_number,'') AS reference_number,COALESCE(l.cheque_number,'') AS cheque_number,
COALESCE(l.description,'') AS description,COALESCE(a.account_number,'') AS account_number,
COALESCE(l.account_name,a.account_name,'') AS account_name,l.debit_amount::text AS debit,
l.credit_amount::text AS credit,l.base_debit_amount::text AS base_debit,l.base_credit_amount::text AS base_credit,
COALESCE(l.currency_code,'') AS currency_code,COALESCE(cc.name,l.organization_unit_name,'') AS cost_center_name,b.status
FROM gl_journal_lines l
JOIN gl_journal_batches b ON b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id AND b.id=l.journal_batch_id
LEFT JOIN gl_accounts a ON a.tenant_id=l.tenant_id AND a.accounting_unit_id=l.accounting_unit_id AND a.id=l.account_id AND a.is_deleted=false
LEFT JOIN core_cost_centers cc ON cc.tenant_id=l.tenant_id AND cc.id=l.organization_unit_id AND cc.is_deleted=false
WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.is_deleted=false AND b.is_deleted=false
AND l.account_id=$3::uuid AND l.transaction_date>=$4::date AND l.transaction_date<=$5::date
)SQL";
}

std::vector<ReconciliationRecord> recordsFromRows(const drogon::orm::Result &rows) {
    std::vector<ReconciliationRecord> records;
    for (const auto &row : rows) {
        ReconciliationRecord record;
        record.rowNumber = static_cast<int>(records.size() + 1);
        record.values["batchNumber"] = column(row, "batch_number");
        record.values["batchDate"] = column(row, "batch_date");
        record.values["transactionDate"] = column(row, "transaction_date");
        record.values["referenceNumber"] = column(row, "reference_number");
        record.values["chequeNumber"] = column(row, "cheque_number");
        record.values["description"] = column(row, "description");
        record.values["accountNumber"] = column(row, "account_number");
        record.values["accountName"] = column(row, "account_name");
        record.values["debit"] = column(row, "debit");
        record.values["credit"] = column(row, "credit");
        record.values["baseDebit"] = column(row, "base_debit");
        record.values["baseCredit"] = column(row, "base_credit");
        record.values["currencyCode"] = column(row, "currency_code");
        record.values["costCenterName"] = column(row, "cost_center_name");
        record.values["status"] = column(row, "status");
        records.push_back(std::move(record));
    }
    return records;
}

std::vector<ReconciliationRecord> fetchJournalRecords(const std::shared_ptr<ReconciliationJob> &job) {
    const auto &metadata = job->metadata;
    const auto db = drogon::app().getDbClient();
    if (!db) throw std::runtime_error("Journal database is unavailable.");
    // process() runs on the detached reconciliation worker, never on a Drogon
    // I/O thread. The future waits there while Drogon performs the network I/O
    // asynchronously, so a slow query cannot stall HTTP or WebSocket handling.
    auto rows = db->execSqlAsyncFuture(journalSql() +
        " ORDER BY l.transaction_date DESC,b.batch_date DESC,l.created_at DESC,l.id", job->tenantId,
        metadata["accountingUnitId"].asString(), metadata["accountId"].asString(),
        metadata["dateFrom"].asString(), metadata["dateTo"].asString()).get();
    return recordsFromRows(rows);
}

std::vector<ReconciliationRecord> excelRecords(const ExcelSheet &sheet) {
    std::vector<ReconciliationRecord> records;
    for (const auto &row : sheet.records) {
        ReconciliationRecord record;
        record.rowNumber = row.rowNumber;
        for (size_t i = 0; i < sheet.headers.size(); ++i) record.values[sheet.headers[i]] = row.values[i];
        records.push_back(std::move(record));
    }
    return records;
}

std::vector<FieldRule> rulesFromMetadata(const Json::Value &metadata) {
    std::vector<FieldRule> rules;
    if (!metadata["pairs"].isArray() || metadata["pairs"].empty()) throw std::invalid_argument("At least one field comparison is required.");
    for (const auto &pair : metadata["pairs"]) {
        if (!pair.isObject() || !pair["left"].isString() || !pair["right"].isString() || !pair["algorithm"].isString())
            throw std::invalid_argument("Each comparison pair needs left, right and algorithm values.");
        FieldRule rule;
        rule.left = pair["left"].asString();
        rule.right = pair["right"].asString();
        rule.algorithm = pair["algorithm"].asString();
        if (pair.isMember("reversed") && !pair["reversed"].isBool())
            throw std::invalid_argument("The reversed flag must be a boolean.");
        rule.reversed = pair["reversed"].asBool();
        if (!knownAlgorithm(rule.algorithm)) throw std::invalid_argument("Unknown matching algorithm: " + rule.algorithm);
        rules.push_back(std::move(rule));
    }
    return rules;
}

void validateRuleFields(const std::vector<FieldRule> &rules, const ExcelSheet *left, const ExcelSheet *right, bool journal) {
    std::set<std::string> leftFields, rightFields;
    if (left) leftFields.insert(left->headers.begin(), left->headers.end());
    if (right) rightFields.insert(right->headers.begin(), right->headers.end());
    if (journal) rightFields.insert(journalFields().begin(), journalFields().end());
    for (const auto &rule : rules) {
        if (left && !leftFields.count(rule.left)) throw std::invalid_argument("Mapped column '" + rule.left + "' was not found in dataset A.");
        if (!rightFields.count(rule.right)) throw std::invalid_argument("Mapped field '" + rule.right + "' was not found in dataset B.");
    }
}

Json::Value previewRecordJson(const ReconciliationRecord &record) {
    Json::Value out;
    out["rowNumber"] = record.rowNumber;
    out["values"] = Json::objectValue;
    for (const auto &[field, value] : record.values) out["values"][field] = value;
    return out;
}

void process(const std::shared_ptr<ReconciliationJob> &job) {
    try {
        update(job, "processing", 5, "Reading the uploaded workbook…");
        const auto mode = job->metadata["mode"].asString();
        const auto leftSheet = readXlsx(job->leftFile, job->metadata["left"]["sheet"].asString());
        update(job, "processing", 20, "Workbook A parsed. Preparing the comparison…");

        ExcelSheet rightSheet;
        std::vector<ReconciliationRecord> rightRecords;
        if (mode == "excel-excel") {
            rightSheet = readXlsx(job->rightFile, job->metadata["right"]["sheet"].asString());
            rightRecords = excelRecords(rightSheet);
        } else if (mode == "excel-journal") {
            update(job, "processing", 30, "Fetching journal transactions for the selected account and dates…");
            rightRecords = fetchJournalRecords(job);
        } else throw std::invalid_argument("Unsupported reconciliation mode.");

        const auto rules = rulesFromMetadata(job->metadata);
        validateRuleFields(rules, &leftSheet, mode == "excel-excel" ? &rightSheet : nullptr, mode == "excel-journal");
        const auto leftRecords = excelRecords(leftSheet);
        update(job, "processing", 50, "Comparing " + std::to_string(leftRecords.size()) + " and " + std::to_string(rightRecords.size()) + " records…");
        auto result = reconcile(leftRecords, rightRecords, rules, job->id, mode, job->createdAt, nowIso(),
            [&job](int percentage) { update(job, "processing", percentage, "Matching records and calculating differences…"); });
        // Carry the user's preferred A/B labels with the result so they label
        // the Differences step and are saved alongside the history record.
        // (The controller already trimmed and validated them.)
        for (const char *key : {"leftDatasetName", "rightDatasetName"}) {
            if (job->metadata[key].isString() && !job->metadata[key].asString().empty())
                result[key] = job->metadata[key].asString();
        }
        {
            std::lock_guard lock(job->mutex);
            job->result = std::move(result);
            // Uploaded workbooks are no longer needed after the JSON result has
            // been built. Keep job metadata for audit/status inspection.
            job->leftFile.clear();
            job->rightFile.clear();
        }
        update(job, "completed", 100, "Reconciliation complete. Differences are ready.");
    } catch (const std::exception &exception) {
        int failedProgress = 0;
        {
            std::lock_guard lock(job->mutex);
            failedProgress = job->progress;
            job->error["code"] = "reconciliation_failed";
            job->error["message"] = exception.what();
            job->leftFile.clear();
            job->rightFile.clear();
        }
        update(job, "failed", failedProgress, std::string("Reconciliation failed: ") + exception.what());
    } catch (...) {
        {
            std::lock_guard lock(job->mutex);
            job->error["code"] = "reconciliation_failed";
            job->error["message"] = "The reconciliation job could not be completed.";
        }
        update(job, "failed", 0, "Reconciliation failed.");
    }
}

} // namespace

std::shared_ptr<ReconciliationJob> ReconciliationJobService::create(
    const utils::AuditIdentity &identity,
    std::string leftFile,
    std::string rightFile,
    std::string leftFileName,
    std::string rightFileName,
    Json::Value metadata) {
    if (!identity.hasTenant() || !identity.hasUser()) throw std::invalid_argument("Tenant authentication is required.");
    auto job = std::make_shared<ReconciliationJob>();
    job->id = randomId();
    job->tenantId = identity.tenantId;
    job->userId = identity.userId;
    job->leftFile = std::move(leftFile);
    job->rightFile = std::move(rightFile);
    job->leftFileName = std::move(leftFileName);
    job->rightFileName = std::move(rightFileName);
    job->metadata = std::move(metadata);
    job->createdAt = nowIso();
    {
        std::lock_guard lock(jobsMutex());
        jobs()[job->id] = job;
    }
    return job;
}

std::shared_ptr<ReconciliationJob> ReconciliationJobService::find(const std::string &jobId, const std::string &tenantId) {
    std::lock_guard lock(jobsMutex());
    const auto found = jobs().find(jobId);
    if (found == jobs().end() || found->second->tenantId != tenantId) return {};
    return found->second;
}

void ReconciliationJobService::start(const std::shared_ptr<ReconciliationJob> &job) {
    if (!job) return;
    update(job, "queued", 2, "Job queued. Waiting for a worker…");
    std::thread([job]() { process(job); }).detach();
}

Json::Value ReconciliationJobService::statusJson(const std::shared_ptr<ReconciliationJob> &job, bool includeResult) {
    Json::Value out;
    if (!job) return out;
    std::lock_guard lock(job->mutex);
    out["jobId"] = job->id;
    out["status"] = job->status;
    out["progress"] = job->progress;
    out["message"] = job->message;
    out["createdAt"] = job->createdAt;
    if (job->status == "completed" && includeResult) out["result"] = job->result;
    if (job->status == "failed") out["error"] = job->error;
    return out;
}

bool ReconciliationJobService::attach(const std::string &jobId, const std::string &tenantId, const drogon::WebSocketConnectionPtr &socket) {
    const auto job = find(jobId, tenantId);
    if (!job) return false;
    {
        std::lock_guard lock(job->mutex);
        job->sockets.push_back(socket);
    }
    Json::Value payload;
    payload["type"] = "progress";
    payload["job"] = statusJson(job, false);
    sendSocket(socket, payload);
    return true;
}

void ReconciliationJobService::detach(const drogon::WebSocketConnectionPtr &socket) {
    std::lock_guard jobsLock(jobsMutex());
    for (auto &[id, job] : jobs()) {
        std::lock_guard lock(job->mutex);
        job->sockets.erase(std::remove(job->sockets.begin(), job->sockets.end(), socket), job->sockets.end());
    }
}

drogon::Task<dto::BaseApiResponse> ReconciliationJobService::journalPreview(
    const utils::AuditIdentity &identity,
    const std::string &accountingUnitId,
    const std::string &accountId,
    const std::string &dateFrom,
    const std::string &dateTo) {
    if (!identity.hasTenant() || !identity.hasUser() || !validUuid(accountingUnitId) || !validUuid(accountId) ||
        !validDate(dateFrom) || !validDate(dateTo) || dateFrom > dateTo)
        co_return failure("validation_error", "Valid accounting unit, account and date range are required.");
    try {
        const auto db = drogon::app().getDbClient();
        if (!db) co_return failure("database_error", "Journal transactions are temporarily unavailable.");
        // Multi-business scope: the preview must reference this tenant's own live unit.
        if (!(co_await business_desk::domain_services::unit_guard::activeUnitOwned(
                db, identity.tenantId, accountingUnitId, identity.userId)))
            co_return failure("not_found", "Active accounting unit not found.");
        const auto countRows = co_await db->execSqlCoro(
            "SELECT count(*)::bigint AS count FROM gl_journal_lines l JOIN gl_journal_batches b ON b.tenant_id=l.tenant_id AND b.accounting_unit_id=l.accounting_unit_id AND b.id=l.journal_batch_id WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.is_deleted=false AND b.is_deleted=false AND l.account_id=$3::uuid AND l.transaction_date>=$4::date AND l.transaction_date<=$5::date",
            identity.tenantId, accountingUnitId, accountId, dateFrom, dateTo);
        const auto rows = co_await db->execSqlCoro(journalSql() + " ORDER BY l.transaction_date DESC,b.batch_date DESC,l.created_at DESC,l.id LIMIT 10",
            identity.tenantId, accountingUnitId, accountId, dateFrom, dateTo);
        const auto records = recordsFromRows(rows);
        dto::BaseApiResponse response;
        response.success = true;
        response.result["fileName"] = "Journal transactions";
        response.result["sheetName"] = "Journal lines";
        response.result["headers"] = Json::arrayValue;
        for (const auto &field : journalFields()) response.result["headers"].append(field);
        response.result["totalRows"] = countRows.empty() ? Json::UInt64(0) : countRows[0]["count"].as<Json::UInt64>();
        response.result["records"] = Json::arrayValue;
        for (const auto &record : records) response.result["records"].append(previewRecordJson(record));
        co_return response;
    } catch (...) {
        co_return failure("database_error", "Journal transactions are temporarily unavailable.");
    }
}

} // namespace business_desk::domain_services::reconciliation
