#include "ReconciliationEngine.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace business_desk::domain_services::reconciliation {
namespace {

const std::vector<std::string> journalFieldList{
    "batchNumber", "batchDate", "transactionDate", "referenceNumber", "chequeNumber",
    "description", "accountNumber", "accountName", "debit", "credit", "baseDebit",
    "baseCredit", "currencyCode", "costCenterName", "status",
};

std::string lowerAscii(std::string value) {
    for (auto &c : value) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return value;
}

void replaceAll(std::string &value, const std::string &needle, const std::string &replacement) {
    size_t position = 0;
    while ((position = value.find(needle, position)) != std::string::npos) {
        value.replace(position, needle.size(), replacement);
        position += replacement.size();
    }
}

std::string normalizeText(const std::string &input) {
    std::string value = input;
    // Common Latin accents used in references and descriptions. Other UTF-8
    // text is preserved rather than discarded.
    const std::pair<const char *, const char *> replacements[] = {
        {"\xc3\xa1", "a"}, {"\xc3\xa0", "a"}, {"\xc3\xa2", "a"}, {"\xc3\xa4", "a"}, {"\xc3\xa3", "a"}, {"\xc3\a5", "a"},
        {"\xc3\xa7", "c"}, {"\xc3\xa9", "e"}, {"\xc3\xa8", "e"}, {"\xc3\xa9", "e"}, {"\xc3\xaa", "e"}, {"\xc3\xab", "e"},
        {"\xc3\xad", "i"}, {"\xc3\xac", "i"}, {"\xc3\xae", "i"}, {"\xc3\xaf", "i"}, {"\xc3\xb1", "n"},
        {"\xc3\xb3", "o"}, {"\xc3\xb2", "o"}, {"\xc3\xb4", "o"}, {"\xc3\xb6", "o"}, {"\xc3\xb5", "o"}, {"\xc3\b8", "o"},
        {"\xc3\xba", "u"}, {"\xc3\xb9", "u"}, {"\xc3\xbb", "u"}, {"\xc3\xbc", "u"},
        {"\xc3\xbd", "y"}, {"\xc3\xbf", "y"}, {"\xc3\x9f", "ss"}, {"\xc3\xa6", "ae"},
        {"\xc3\x81", "A"}, {"\xc3\x80", "A"}, {"\xc3\x82", "A"}, {"\xc3\x84", "A"}, {"\xc3\x83", "A"}, {"\xc3\x85", "A"},
        {"\xc3\x87", "C"}, {"\xc3\x89", "E"}, {"\xc3\x88", "E"}, {"\xc3\xaa", "E"}, {"\xc3\x8a", "E"}, {"\xc3\x8b", "E"},
        {"\xc3\x8d", "I"}, {"\xc3\x8c", "I"}, {"\xc3\x8e", "I"}, {"\xc3\x8f", "I"}, {"\xc3\x91", "N"},
        {"\xc3\x93", "O"}, {"\xc3\x92", "O"}, {"\xc3\x94", "O"}, {"\xc3\x96", "O"}, {"\xc3\x95", "O"}, {"\xc3\x98", "O"},
        {"\xc3\x9a", "U"}, {"\xc3\x99", "U"}, {"\xc3\x9b", "U"}, {"\xc3\x9c", "U"},
        {"\xc3\x9d", "Y"}, {"\xc3\x9f", "SS"},
    };
    for (const auto &[from, to] : replacements) replaceAll(value, from, to);

    std::string out;
    out.reserve(value.size());
    bool pendingSpace = false;
    for (size_t i = 0; i < value.size();) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        const bool asciiAlphaNumeric = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (asciiAlphaNumeric || c >= 0x80) {
            if (pendingSpace && !out.empty()) out.push_back(' ');
            pendingSpace = false;
            if (c < 0x80) out.push_back(static_cast<char>(std::tolower(c)));
            else out.push_back(value[i]);
            ++i;
        } else {
            pendingSpace = true;
            ++i;
        }
    }
    return out;
}

std::vector<std::string> tokens(const std::string &value) {
    const auto normalized = normalizeText(value);
    std::vector<std::string> out;
    size_t start = 0;
    while (start < normalized.size()) {
        const auto end = normalized.find(' ', start);
        const auto part = normalized.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!part.empty()) out.push_back(part);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return out;
}

std::string tokenKey(const std::string &value) {
    auto parts = tokens(value);
    std::sort(parts.begin(), parts.end());
    parts.erase(std::unique(parts.begin(), parts.end()), parts.end());
    std::string out;
    for (const auto &part : parts) {
        if (!out.empty()) out.push_back('\x1f');
        out += part;
    }
    return out;
}

double similarity(const std::string &left, const std::string &right) {
    if (left == right) return 1.0;
    if (left.empty() || right.empty()) return 0.0;
    const auto a = left.substr(0, 160), b = right.substr(0, 160);
    std::vector<int> previous(b.size() + 1), current(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) previous[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        current[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j)
            current[j] = std::min({current[j - 1] + 1, previous[j] + 1, previous[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
        previous.swap(current);
    }
    return 1.0 - static_cast<double>(previous[b.size()]) / std::max(a.size(), b.size());
}

struct ValueMatch {
    bool matched = false;
    double score = 0;
};

ValueMatch matchValues(const std::string &left, const std::string &right, const std::string &algorithm) {
    if (algorithm == "doesNotContain") {
        const bool matched = !left.empty() && !right.empty() && left.find(right) == std::string::npos;
        return {matched, matched ? 100.0 : 0.0};
    }
    if (left.empty() || right.empty()) return {};
    if (algorithm == "exact") return {left == right, left == right ? 100.0 : 0.0};
    if (algorithm == "startsWith") {
        const bool matched = left.starts_with(right);
        return {matched, matched ? 100.0 : 0.0};
    }
    if (algorithm == "endsWith") {
        const bool matched = left.size() >= right.size() && left.compare(left.size() - right.size(), right.size(), right) == 0;
        return {matched, matched ? 100.0 : 0.0};
    }
    if (algorithm == "contains") {
        const bool matched = left.find(right) != std::string::npos;
        return {matched, matched ? 100.0 : 0.0};
    }
    if (algorithm == "equalsIgnoreCase") {
        const bool matched = lowerAscii(left) == lowerAscii(right);
        return {matched, matched ? 100.0 : 0.0};
    }
    if (algorithm == "normalized") {
        const bool matched = normalizeText(left) == normalizeText(right) && !normalizeText(left).empty();
        return {matched, matched ? 100.0 : 0.0};
    }
    if (algorithm == "tokenBased") {
        auto a = tokens(left), b = tokens(right);
        std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end());
        a.erase(std::unique(a.begin(), a.end()), a.end()); b.erase(std::unique(b.begin(), b.end()), b.end());
        const bool matched = !a.empty() && a == b;
        std::set<std::string> unionSet(a.begin(), a.end()); unionSet.insert(b.begin(), b.end());
        size_t intersection = 0;
        for (const auto &token : a) if (std::binary_search(b.begin(), b.end(), token)) ++intersection;
        return {matched, unionSet.empty() ? 0.0 : 100.0 * intersection / unionSet.size()};
    }
    if (algorithm == "wordSimilarity") {
        const auto a = tokens(left), b = tokens(right);
        if (a.empty() || b.empty()) return {};
        auto best = [](const std::vector<std::string> &source, const std::vector<std::string> &candidates) {
            double total = 0;
            for (const auto &token : source) {
                double bestScore = 0;
                for (const auto &candidate : candidates) bestScore = std::max(bestScore, similarity(token, candidate));
                total += bestScore;
            }
            return total / source.size();
        };
        const double score = 100.0 * (best(a, b) + best(b, a)) / 2.0;
        return {score >= 80.0, score};
    }
    return {};
}

std::string value(const ReconciliationRecord &record, const std::string &field) {
    const auto found = record.values.find(field);
    return found == record.values.end() ? std::string{} : found->second;
}

std::string indexKey(const ReconciliationRecord &record, const FieldRule &rule) {
    const auto raw = value(record, rule.left);
    if (raw.empty()) return {};
    if (rule.algorithm == "exact") return raw;
    if (rule.algorithm == "normalized") return normalizeText(raw);
    if (rule.algorithm == "equalsIgnoreCase") return lowerAscii(raw);
    if (rule.algorithm == "tokenBased") return tokenKey(raw);
    return {};
}

std::string rightIndexKey(const ReconciliationRecord &record, const FieldRule &rule) {
    const auto raw = value(record, rule.right);
    if (raw.empty()) return {};
    if (rule.algorithm == "exact") return raw;
    if (rule.algorithm == "normalized") return normalizeText(raw);
    if (rule.algorithm == "equalsIgnoreCase") return lowerAscii(raw);
    if (rule.algorithm == "tokenBased") return tokenKey(raw);
    return {};
}

Json::Value recordJson(const ReconciliationRecord &record) {
    Json::Value out;
    out["rowNumber"] = record.rowNumber;
    for (const auto &[field, fieldValue] : record.values) out[field] = fieldValue;
    return out;
}

struct Candidate {
    size_t left = 0;
    size_t right = 0;
    double score = 0;
};

} // namespace

const std::vector<std::string> &journalFields() {
    return journalFieldList;
}

bool knownAlgorithm(const std::string &algorithm) {
    static const std::set<std::string> algorithms{
        "exact", "startsWith", "endsWith", "contains", "doesNotContain", "equalsIgnoreCase",
        "normalized", "tokenBased", "wordSimilarity",
    };
    return algorithms.count(algorithm) != 0;
}

Json::Value reconcile(
    const std::vector<ReconciliationRecord> &left,
    const std::vector<ReconciliationRecord> &right,
    const std::vector<FieldRule> &rules,
    const std::string &jobId,
    const std::string &mode,
    const std::string &createdAt,
    const std::string &completedAt,
    const std::function<void(int)> &progress) {
    if (rules.empty()) throw std::invalid_argument("At least one field comparison is required.");
    for (const auto &rule : rules) {
        if (rule.left.empty() || rule.right.empty() || !knownAlgorithm(rule.algorithm))
            throw std::invalid_argument("A comparison pair has an invalid field or matching algorithm.");
    }

    // Any selective rule can generate candidates because every rule must pass.
    // This avoids an O(left × right) scan for the common exact/normalized case.
    const FieldRule *indexRule = nullptr;
    for (const auto &rule : rules) {
        if (rule.algorithm == "exact" || rule.algorithm == "normalized" ||
            rule.algorithm == "equalsIgnoreCase" || rule.algorithm == "tokenBased") {
            indexRule = &rule;
            break;
        }
    }
    std::unordered_map<std::string, std::vector<size_t>> index;
    if (indexRule) {
        for (size_t rightIndex = 0; rightIndex < right.size(); ++rightIndex) {
            const auto key = rightIndexKey(right[rightIndex], *indexRule);
            if (!key.empty()) index[key].push_back(rightIndex);
        }
    }

    std::vector<Candidate> candidates;
    std::vector<size_t> candidateCounts(left.size(), 0);
    for (size_t leftIndex = 0; leftIndex < left.size(); ++leftIndex) {
        std::vector<size_t> possible;
        if (indexRule) {
            const auto key = indexKey(left[leftIndex], *indexRule);
            if (!key.empty()) {
                const auto found = index.find(key);
                if (found != index.end()) possible = found->second;
            }
        } else {
            possible.resize(right.size());
            for (size_t i = 0; i < right.size(); ++i) possible[i] = i;
        }
        for (const auto rightIndex : possible) {
            double score = 0;
            bool valid = true;
            for (const auto &rule : rules) {
                const auto leftValue = value(left[leftIndex], rule.left);
                const auto rightValue = value(right[rightIndex], rule.right);
                const auto match = rule.reversed
                    ? matchValues(rightValue, leftValue, rule.algorithm)
                    : matchValues(leftValue, rightValue, rule.algorithm);
                if (!match.matched) { valid = false; break; }
                score += match.score;
            }
            if (valid) {
                candidates.push_back({leftIndex, rightIndex, score / rules.size()});
                ++candidateCounts[leftIndex];
            }
        }
        if (progress && (leftIndex % 250 == 0 || leftIndex + 1 == left.size())) {
            const int percentage = left.empty() ? 85 : 55 + static_cast<int>(30.0 * (leftIndex + 1) / left.size());
            progress(std::min(85, percentage));
        }
    }
    if (progress) progress(85);

    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.left != b.left) return a.left < b.left;
        return a.right < b.right;
    });
    // Maximize the number of valid one-to-one pairs. A greedy pass can miss a
    // match when an early, broader candidate consumes the only row compatible
    // with a later record. Candidates are already score-ordered, so augmenting
    // paths prefer the stronger rule match while preserving deterministic ties.
    std::vector<std::vector<size_t>> adjacency(left.size());
    for (const auto &candidate : candidates) adjacency[candidate.left].push_back(candidate.right);
    constexpr size_t noMatch = static_cast<size_t>(-1);
    std::vector<size_t> leftMatch(left.size(), noMatch), rightMatch(right.size(), noMatch);
    std::function<bool(size_t, std::vector<bool> &)> augment;
    augment = [&](size_t leftIndex, std::vector<bool> &seenRight) -> bool {
        for (const auto rightIndex : adjacency[leftIndex]) {
            if (seenRight[rightIndex]) continue;
            seenRight[rightIndex] = true;
            if (rightMatch[rightIndex] == noMatch || augment(rightMatch[rightIndex], seenRight)) {
                rightMatch[rightIndex] = leftIndex;
                leftMatch[leftIndex] = rightIndex;
                return true;
            }
        }
        return false;
    };
    for (size_t leftIndex = 0; leftIndex < left.size(); ++leftIndex) {
        std::vector<bool> seenRight(right.size(), false);
        (void)augment(leftIndex, seenRight);
    }

    std::vector<bool> matchedLeft(left.size(), false), matchedRight(right.size(), false);
    for (size_t i = 0; i < left.size(); ++i) {
        if (leftMatch[i] == noMatch) continue;
        matchedLeft[i] = true;
        matchedRight[leftMatch[i]] = true;
    }
    std::vector<Candidate> assigned;
    for (const auto &candidate : candidates) {
        if (leftMatch[candidate.left] == candidate.right) assigned.push_back(candidate);
    }
    std::sort(assigned.begin(), assigned.end(), [](const Candidate &a, const Candidate &b) { return a.left < b.left; });

    Json::Value result;
    result["jobId"] = jobId;
    result["mode"] = mode;
    result["status"] = "completed";
    result["createdAt"] = createdAt;
    result["completedAt"] = completedAt;
    result["summary"] = Json::objectValue;
    result["summary"]["leftRecords"] = Json::UInt64(left.size());
    result["summary"]["rightRecords"] = Json::UInt64(right.size());
    result["summary"]["matched"] = Json::UInt64(assigned.size());
    result["pairs"] = Json::arrayValue;
    for (const auto &rule : rules) {
        Json::Value pair;
        pair["left"] = rule.left; pair["right"] = rule.right; pair["algorithm"] = rule.algorithm;
        pair["reversed"] = rule.reversed;
        result["pairs"].append(std::move(pair));
    }
    result["matches"] = Json::arrayValue;
    result["differences"] = Json::arrayValue;

    constexpr size_t maxPayloadRows = 5000;
    size_t differenceCount = 0, matchCount = 0;
    size_t leftOnly = 0, rightOnly = 0, ambiguous = 0;
    auto addDifference = [&](const std::string &type, const ReconciliationRecord *leftRecord, const ReconciliationRecord *rightRecord, const std::string &reason) {
        ++differenceCount;
        if (type == "left_only") ++leftOnly;
        else if (type == "right_only") ++rightOnly;
        else ++ambiguous;
        if (result["differences"].size() >= maxPayloadRows) return;
        Json::Value difference;
        difference["type"] = type;
        difference["reason"] = reason;
        if (leftRecord) difference["left"] = recordJson(*leftRecord);
        if (rightRecord) difference["right"] = recordJson(*rightRecord);
        result["differences"].append(std::move(difference));
    };

    for (const auto &candidate : assigned) {
        ++matchCount;
        if (result["matches"].size() < maxPayloadRows) {
            Json::Value match;
            match["leftRow"] = left[candidate.left].rowNumber;
            match["rightRow"] = right[candidate.right].rowNumber;
            match["score"] = static_cast<int>(std::lround(candidate.score));
            match["left"] = recordJson(left[candidate.left]);
            match["right"] = recordJson(right[candidate.right]);
            result["matches"].append(std::move(match));
        }
    }
    for (size_t i = 0; i < left.size(); ++i) {
        if (matchedLeft[i]) continue;
        if (candidateCounts[i] > 1) addDifference("ambiguous", &left[i], nullptr, "More than one record in dataset B satisfies all comparison rules.");
        else addDifference("left_only", &left[i], nullptr, "No available record in dataset B satisfies all comparison rules.");
    }
    for (size_t i = 0; i < right.size(); ++i) {
        if (!matchedRight[i]) addDifference("right_only", nullptr, &right[i], "No available record in dataset A satisfies all comparison rules.");
    }

    result["summary"]["leftOnly"] = Json::UInt64(leftOnly);
    result["summary"]["rightOnly"] = Json::UInt64(rightOnly);
    result["summary"]["ambiguous"] = Json::UInt64(ambiguous);
    result["truncated"] = differenceCount > maxPayloadRows || matchCount > maxPayloadRows;
    return result;
}

} // namespace business_desk::domain_services::reconciliation
