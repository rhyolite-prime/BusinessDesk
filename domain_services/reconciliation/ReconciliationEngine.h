#pragma once

#include <json/value.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace business_desk::domain_services::reconciliation {

struct ReconciliationRecord {
    int rowNumber = 0;
    std::map<std::string, std::string> values;
};

struct FieldRule {
    std::string left;
    std::string right;
    std::string algorithm = "exact";
    // Keep dataset ownership fixed while reversing directional comparisons.
    bool reversed = false;
};

const std::vector<std::string> &journalFields();
bool knownAlgorithm(const std::string &algorithm);

/** One-to-one, deterministic reconciliation with structured JSON differences. */
Json::Value reconcile(
    const std::vector<ReconciliationRecord> &left,
    const std::vector<ReconciliationRecord> &right,
    const std::vector<FieldRule> &rules,
    const std::string &jobId,
    const std::string &mode,
    const std::string &createdAt,
    const std::string &completedAt,
    const std::function<void(int)> &progress = {});

} // namespace business_desk::domain_services::reconciliation
