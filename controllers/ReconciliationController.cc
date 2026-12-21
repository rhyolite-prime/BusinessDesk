#include "ReconciliationController.h"

#include <drogon/MultiPart.h>
#include <cctype>
#include <set>

#include "domain_services/reconciliation/ReconciliationJobService.h"
#include "domain_services/reconciliation/ReconciliationHistoryService.h"
#include "domain_services/reconciliation/XlsxReader.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/AuditUtil.h"

namespace {

using business_desk::domain_services::reconciliation::ReconciliationJobService;
using business_desk::domain_services::reconciliation::ReconciliationHistoryService;
using business_desk::utils::AuditIdentity;

drogon::HttpResponsePtr jsonResponse(const Json::Value &body, drogon::HttpStatusCode status = drogon::k200OK) {
    auto response = drogon::HttpResponse::newHttpJsonResponse(body);
    response->setStatusCode(status);
    response->addHeader("Cache-Control", "no-store");
    return response;
}

drogon::HttpResponsePtr errorResponse(drogon::HttpStatusCode status, const std::string &code, const std::string &message) {
    Json::Value body;
    body["success"] = false;
    body["error"]["code"] = code;
    body["error"]["message"] = message;
    return jsonResponse(body, status);
}

drogon::HttpResponsePtr successResponse(const Json::Value &result, drogon::HttpStatusCode status = drogon::k200OK) {
    Json::Value body;
    body["success"] = true;
    body["result"] = result;
    return jsonResponse(body, status);
}

drogon::HttpResponsePtr historyResponse(const business_desk::dto::BaseApiResponse &result,
    drogon::HttpStatusCode successStatus = drogon::k200OK) {
    if (result.success) return successResponse(result.result, successStatus);
    const auto code = result.error["code"].asString();
    const auto status = code == "validation_error" ? drogon::k400BadRequest
        : code == "unauthorized" ? drogon::k401Unauthorized
        : code == "not_found" ? drogon::k404NotFound
        : code == "conflict" ? drogon::k409Conflict : drogon::k503ServiceUnavailable;
    return errorResponse(status, code, result.error["message"].asString());
}

bool pageParameter(const drogon::HttpRequestPtr &req, const std::string &name, int fallback, int &value) {
    const auto raw = req->getParameter(name);
    if (raw.empty()) { value = fallback; return true; }
    try {
        size_t end = 0;
        const auto parsed = std::stoi(raw, &end);
        if (end != raw.size() || parsed < 1) return false;
        value = parsed;
        return true;
    } catch (...) { return false; }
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
    const int year = std::stoi(value.substr(0, 4));
    const int month = std::stoi(value.substr(5, 2));
    const int day = std::stoi(value.substr(8, 2));
    if (year < 1900 || year > 2999 || month < 1 || month > 12 || day < 1) return false;
    const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maximumDay = daysInMonth[month - 1];
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (month == 2 && leap) maximumDay = 29;
    return day <= maximumDay;
}

std::string fileContents(const drogon::HttpFile &file) {
    return std::string(file.fileContent());
}

std::string trimmedName(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string lowerName(std::string value) {
    for (auto &character : value)
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    return value;
}

} // namespace

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::preview(drogon::HttpRequestPtr req) {
    drogon::MultiPartParser parser;
    if (parser.parse(req) != 0 || parser.getFiles().empty())
        co_return errorResponse(drogon::k400BadRequest, "validation_error", "Choose an Excel workbook to preview.");
    const auto &file = parser.getFiles().front();
    if (file.fileLength() == 0 || file.fileLength() > 20 * 1024 * 1024)
        co_return errorResponse(drogon::k400BadRequest, "validation_error", "Workbook must be non-empty and no larger than 20 MB.");
    try {
        const auto sheet = business_desk::domain_services::reconciliation::readXlsx(
            fileContents(file), parser.getParameter<std::string>("sheet"));
        co_return successResponse(business_desk::domain_services::reconciliation::excelPreviewJson(sheet, file.getFileName()));
    } catch (const std::exception &exception) {
        co_return errorResponse(drogon::k400BadRequest, "invalid_workbook", exception.what());
    }
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::createJob(drogon::HttpRequestPtr req) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    if (!identity.hasTenant() || !identity.hasUser())
        co_return errorResponse(drogon::k401Unauthorized, "unauthorized", "Tenant authentication is required.");

    try {
        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0)
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Invalid multipart reconciliation request.");
        Json::Value metadata;
        Json::Reader reader;
        if (!reader.parse(parser.getParameter<std::string>("metadata"), metadata) || !metadata.isObject())
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Valid reconciliation metadata is required.");

        if (!metadata["mode"].isString())
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "A reconciliation source mode is required.");
        const auto mode = metadata["mode"].asString();
        if (mode != "excel-excel" && mode != "excel-journal")
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Unsupported reconciliation source mode.");

        const auto validSheet = [](const Json::Value &value) {
            return value.isObject() && value["sheet"].isString() &&
                !value["sheet"].asString().empty() && value["sheet"].asString().size() <= 255;
        };
        if (!metadata.isMember("left") || !validSheet(metadata["left"]) ||
            (mode == "excel-excel" && (!metadata.isMember("right") || !validSheet(metadata["right"]))))
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Each uploaded workbook needs a valid worksheet name.");
        if (mode == "excel-journal" && metadata.isMember("right") && !validSheet(metadata["right"]))
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "The journal source does not accept a worksheet upload.");

        // Preferred Dataset A/B labels are optional, but when supplied they
        // must be usable names (1-120 chars) and must not collide.
        for (const char *key : {"leftDatasetName", "rightDatasetName"}) {
            if (!metadata.isMember(key)) continue;
            if (!metadata[key].isString())
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Dataset names must be text.");
            const auto name = trimmedName(metadata[key].asString());
            if (name.empty() || name.size() > 120 || name.find('\0') != std::string::npos)
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Dataset names must contain between 1 and 120 characters.");
            metadata[key] = name;
        }
        if (metadata.isMember("leftDatasetName") && metadata.isMember("rightDatasetName") &&
            lowerName(metadata["leftDatasetName"].asString()) == lowerName(metadata["rightDatasetName"].asString()))
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Dataset A and Dataset B names must be different.");

        if (!metadata["pairs"].isArray() || metadata["pairs"].empty() || metadata["pairs"].size() > 50)
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "Provide between 1 and 50 field comparison pairs.");
        for (const auto &pair : metadata["pairs"]) {
            if (!pair.isObject() || !pair["left"].isString() || !pair["right"].isString() ||
                pair["left"].asString().empty() || pair["right"].asString().empty() ||
                !pair["algorithm"].isString() ||
                (pair.isMember("reversed") && !pair["reversed"].isBool()) ||
                !business_desk::domain_services::reconciliation::knownAlgorithm(pair["algorithm"].asString()))
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Each comparison pair needs valid fields and a matching algorithm.");
        }
        if (mode == "excel-journal") {
            for (const char *key : {"accountingUnitId", "accountId", "dateFrom", "dateTo"}) {
                if (!metadata[key].isString())
                    co_return errorResponse(drogon::k400BadRequest, "validation_error", "Valid journal account and date filters are required.");
            }
            if (!validUuid(metadata["accountingUnitId"].asString()) || !validUuid(metadata["accountId"].asString()) ||
                !validDate(metadata["dateFrom"].asString()) || !validDate(metadata["dateTo"].asString()) ||
                metadata["dateFrom"].asString() > metadata["dateTo"].asString())
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Valid journal account and date filters are required.");
            // Multi-business scope: never start a job against another tenant's books.
            if (!(co_await business_desk::domain_services::unit_guard::activeUnitOwned(
                    drogon::app().getDbClient(), identity.tenantId,
                    metadata["accountingUnitId"].asString(),
                    identity.userId)))
                co_return errorResponse(drogon::k404NotFound, "not_found",
                    "Accounting unit not found or inactive.");
        }

        std::string leftFile, rightFile, leftName, rightName;
        bool seenLeft = false, seenRight = false;
        for (const auto &file : parser.getFiles()) {
            if (file.fileLength() == 0 || file.fileLength() > 20 * 1024 * 1024)
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Each workbook must be non-empty and no larger than 20 MB.");
            if (file.getItemName() == "leftFile" && !seenLeft) {
                seenLeft = true;
                leftFile = fileContents(file);
                leftName = file.getFileName();
            } else if (file.getItemName() == "rightFile" && !seenRight) {
                seenRight = true;
                rightFile = fileContents(file);
                rightName = file.getFileName();
            } else {
                co_return errorResponse(drogon::k400BadRequest, "validation_error", "Duplicate or unexpected workbook upload.");
            }
        }
        if (leftFile.empty() || (mode == "excel-excel" && rightFile.empty()) || (mode == "excel-journal" && seenRight))
            co_return errorResponse(drogon::k400BadRequest, "validation_error", "The required workbook uploads are missing.");

        auto job = ReconciliationJobService::create(identity, std::move(leftFile), std::move(rightFile),
            std::move(leftName), std::move(rightName), std::move(metadata));
        ReconciliationJobService::start(job);
        co_return successResponse(ReconciliationJobService::statusJson(job), drogon::k202Accepted);
    } catch (const std::exception &exception) {
        co_return errorResponse(drogon::k400BadRequest, "validation_error", exception.what());
    }
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::getJob(drogon::HttpRequestPtr req, std::string id) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    const auto job = ReconciliationJobService::find(id, identity.tenantId);
    if (!job) co_return errorResponse(drogon::k404NotFound, "not_found", "Reconciliation job not found.");
    co_return successResponse(ReconciliationJobService::statusJson(job));
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::journalPreview(drogon::HttpRequestPtr req) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    auto response = co_await ReconciliationJobService::journalPreview(identity,
        req->getParameter("accountingUnitId"), req->getParameter("accountId"),
        req->getParameter("dateFrom"), req->getParameter("dateTo"));
    if (response.success) co_return successResponse(response.result);
    const auto code = response.error["code"].asString();
    co_return errorResponse(code == "validation_error" ? drogon::k400BadRequest : drogon::k503ServiceUnavailable,
        code, response.error["message"].asString());
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::saveHistory(drogon::HttpRequestPtr req) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    const auto body = req->getJsonObject();
    if (!body || !body->isObject() || !(*body)["name"].isString())
        co_return errorResponse(drogon::k400BadRequest, "validation_error", "A reconciliation activity name and result are required.");
    const auto unitId = (*body)["accountingUnitId"].isString() ? (*body)["accountingUnitId"].asString() : "";
    auto response = co_await ReconciliationHistoryService::save(identity, (*body)["name"].asString(), (*body)["result"], unitId);
    co_return historyResponse(response, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::listHistory(drogon::HttpRequestPtr req) {
    int pageNo = 1, pageSize = 20;
    if (!pageParameter(req, "pageNo", 1, pageNo) || !pageParameter(req, "pageSize", 20, pageSize))
        co_return errorResponse(drogon::k400BadRequest, "validation_error", "pageNo and pageSize must be positive integers.");
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    auto response = co_await ReconciliationHistoryService::list(identity, pageNo, pageSize, req->getParameter("accountingUnitId"));
    co_return historyResponse(response);
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::getHistory(drogon::HttpRequestPtr req, std::string id) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    auto response = co_await ReconciliationHistoryService::get(identity, id);
    co_return historyResponse(response);
}

drogon::Task<drogon::HttpResponsePtr> ReconciliationController::deleteHistory(drogon::HttpRequestPtr req, std::string id) {
    const auto identity = business_desk::utils::extractAuditIdentity(req);
    auto response = co_await ReconciliationHistoryService::remove(identity, id);
    co_return historyResponse(response);
}
