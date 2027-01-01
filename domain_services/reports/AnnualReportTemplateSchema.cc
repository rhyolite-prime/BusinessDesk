#include "AnnualReportTemplateSchema.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace business_desk::domain_services::annual_report_template {
namespace {
const std::vector<std::string> categoryNames{"cash",
                                             "current_asset",
                                             "noncurrent_asset",
                                             "current_liability",
                                             "noncurrent_liability",
                                             "equity",
                                             "revenue",
                                             "other_income",
                                             "cost_of_sales",
                                             "operating_expense",
                                             "depreciation",
                                             "finance_cost",
                                             "income_tax"};
const std::vector<std::string> metricNames{"revenue",
                                           "otherIncome",
                                           "costOfSales",
                                           "grossProfit",
                                           "operatingExpenses",
                                           "depreciation",
                                           "operatingProfit",
                                           "financeCosts",
                                           "profitBeforeTax",
                                           "incomeTax",
                                           "profitForYear",
                                           "otherComprehensiveIncome",
                                           "totalComprehensiveIncome",
                                           "totalAssets",
                                           "currentAssets",
                                           "noncurrentAssets",
                                           "cash",
                                           "currentLiabilities",
                                           "noncurrentLiabilities",
                                           "totalLiabilities",
                                           "equity",
                                           "retainedEarnings",
                                           "totalEquity",
                                           "totalEquityAndLiabilities",
                                           "netCurrentAssets",
                                           "currentRatio",
                                           "grossMargin",
                                           "netMargin",
                                           "cashFlowOperating",
                                           "cashFlowInvesting",
                                           "cashFlowFinancing",
                                           "netCashChange",
                                           "openingCash",
                                           "closingCash"};
const std::vector<std::string> types{"narrative", "statement", "cash-flow", "notes", "signature", "table"};

bool known(const std::vector<std::string> &allowed, const std::string &value) {
    return std::find(allowed.begin(), allowed.end(), value) != allowed.end();
}
std::string trim(const std::string &text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string{};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}
// A string member within [minimum, maximum] bytes after trimming.
bool text(const Json::Value &value, const char *label, std::size_t minimum, std::size_t maximum, std::string &error) {
    if (!value.isString()) {
        error = std::string(label) + " must be text.";
        return false;
    }
    const auto trimmed = trim(value.asString());
    if (trimmed.size() < minimum || trimmed.size() > maximum) {
        error = std::string(label) + " must be between " + std::to_string(minimum) + " and " +
                std::to_string(maximum) + " characters.";
        return false;
    }
    return true;
}
bool optionalText(const Json::Value &parent, const char *key, const char *label, std::size_t maximum,
                  std::string &error) {
    if (!parent.isMember(key) || parent[key].isNull()) return true;
    if (!parent[key].isString()) {
        error = std::string(label) + " must be text.";
        return false;
    }
    if (trim(parent[key].asString()).size() > maximum) {
        error = std::string(label) + " must be at most " + std::to_string(maximum) + " characters.";
        return false;
    }
    return true;
}
bool optionalIndex(const Json::Value &parent, const char *key, int minimum, int maximum, std::string &error) {
    if (!parent.isMember(key) || parent[key].isNull()) return true;
    if (!parent[key].isInt() || parent[key].asInt() < minimum || parent[key].asInt() > maximum) {
        error = std::string("Each line ") + key + " must be a whole number between " + std::to_string(minimum) +
                " and " + std::to_string(maximum) + ".";
        return false;
    }
    return true;
}
bool paragraphs(const Json::Value &value, const char *label, std::size_t maximumItems, std::size_t maximumLength,
                std::string &error) {
    if (!value.isArray() || value.empty() || value.size() > maximumItems) {
        error = std::string(label) + " must list between 1 and " + std::to_string(maximumItems) + " paragraphs.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < value.size(); ++index) {
        if (!text(value[index], label, 0, maximumLength, error)) return false;
    }
    return true;
}
bool lines(const Json::Value &value, std::string &error) {
    if (!value.isArray() || value.empty() || value.size() > 80) {
        error = "A statement must declare between 1 and 80 lines.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < value.size(); ++index) {
        const auto &line = value[index];
        if (!line.isObject()) {
            error = "Each statement line must be an object.";
            return false;
        }
        for (const auto &key : line.getMemberNames()) {
            if (key != "label" && key != "source" && key != "keys" && key != "indent" && key != "style" &&
                key != "noteRef") {
                error = "Unknown statement line field: " + key + ".";
                return false;
            }
        }
        if (!line.isMember("label") || !text(line["label"], "Statement line label", 0, 160, error)) return false;
        if (!line.isMember("source") || !line["source"].isString()) {
            error = "Each statement line needs a source (heading, category, account, metric or blank).";
            return false;
        }
        const auto source = line["source"].asString();
        if (source != "heading" && source != "category" && source != "account" && source != "metric" &&
            source != "blank") {
            error = "Statement line source must be heading, category, account, metric or blank.";
            return false;
        }
        if (source != "heading" && source != "blank") {
            if (!line.isMember("keys") || !line["keys"].isArray() || line["keys"].empty() || line["keys"].size() > 16) {
                error = "Each " + source + " statement line must name between 1 and 16 " +
                        (source == "account" ? "GL account numbers." : source == "metric" ? "metrics." : "classifications.");
                return false;
            }
            for (Json::ArrayIndex keyIndex = 0; keyIndex < line["keys"].size(); ++keyIndex) {
                const auto &key = line["keys"][keyIndex];
                if (!key.isString() || key.asString().empty() || key.asString().size() > 40) {
                    error = "Statement line keys must be short text values.";
                    return false;
                }
                if (source == "category" && !known(categoryNames, key.asString())) {
                    error = "Unknown account classification in a statement line: " + key.asString() + ".";
                    return false;
                }
                if (source == "metric" && !known(metricNames, key.asString())) {
                    error = "Unknown metric in a statement line: " + key.asString() + ".";
                    return false;
                }
            }
        }
        if (line.isMember("style") &&
            (!line["style"].isString() ||
             (line["style"].asString() != "normal" && line["style"].asString() != "subtotal" &&
              line["style"].asString() != "total" && line["style"].asString() != "heading"))) {
            error = "Statement line style must be normal, subtotal, total or heading.";
            return false;
        }
        if (!optionalIndex(line, "indent", 0, 4, error)) return false;
        if (!optionalText(line, "noteRef", "Statement line note reference", 40, error)) return false;
    }
    return true;
}
bool notes(const Json::Value &value, std::string &error) {
    if (!value.isArray() || value.empty() || value.size() > 40) {
        error = "The notes section must list between 1 and 40 notes.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < value.size(); ++index) {
        const auto &note = value[index];
        if (!note.isObject()) {
            error = "Each note must be an object.";
            return false;
        }
        for (const auto &key : note.getMemberNames())
            if (key != "number" && key != "title" && key != "body") {
                error = "Unknown note field: " + key + ".";
                return false;
            }
        if (!note.isMember("number") || !text(note["number"], "Note number", 1, 8, error)) return false;
        if (!note.isMember("title") || !text(note["title"], "Note title", 1, 200, error)) return false;
        if (!note.isMember("body") || !paragraphs(note["body"], "Note", 40, 4000, error)) return false;
    }
    return true;
}
bool facts(const Json::Value &value, std::string &error) {
    if (!value.isArray() || value.size() > 8) {
        error = "The cover may list at most 8 facts.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < value.size(); ++index) {
        const auto &fact = value[index];
        if (!fact.isObject()) {
            error = "Each cover fact must be an object.";
            return false;
        }
        for (const auto &key : fact.getMemberNames())
            if (key != "label" && key != "value") {
                error = "Unknown cover fact field: " + key + ".";
                return false;
            }
        if (!fact.isMember("label") || !text(fact["label"], "Cover fact label", 1, 80, error)) return false;
        if (!fact.isMember("value") || !text(fact["value"], "Cover fact value", 0, 300, error)) return false;
    }
    return true;
}
bool highlights(const Json::Value &value, std::string &error) {
    if (!value.isArray() || value.size() > 12) {
        error = "Performance highlights must be a list of at most 12 metrics.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < value.size(); ++index) {
        const auto &highlight = value[index];
        if (!highlight.isObject()) {
            error = "Each performance highlight must be an object.";
            return false;
        }
        for (const auto &key : highlight.getMemberNames())
            if (key != "label" && key != "metric" && key != "format") {
                error = "Unknown performance highlight field: " + key + ".";
                return false;
            }
        if (!highlight.isMember("label") || !text(highlight["label"], "Highlight label", 1, 80, error)) return false;
        if (!highlight.isMember("metric") || !highlight["metric"].isString() ||
            !known(metricNames, highlight["metric"].asString())) {
            error = "Each performance highlight must use a known metric.";
            return false;
        }
        if (highlight.isMember("format") &&
            (!highlight["format"].isString() ||
             (highlight["format"].asString() != "currency" && highlight["format"].asString() != "ratio"))) {
            error = "Highlight format must be currency or ratio.";
            return false;
        }
    }
    return true;
}
bool cover(const Json::Value &value, std::string &error) {
    if (!value.isObject()) {
        error = "The cover must be an object.";
        return false;
    }
    for (const auto &key : value.getMemberNames())
        if (key != "kicker" && key != "tagline" && key != "summary" && key != "facts") {
            error = "Unknown cover field: " + key + ".";
            return false;
        }
    if (!optionalText(value, "kicker", "Cover kicker", 120, error)) return false;
    if (!optionalText(value, "tagline", "Cover tagline", 160, error)) return false;
    if (!optionalText(value, "summary", "Cover summary", 1200, error)) return false;
    if (value.isMember("facts") && !facts(value["facts"], error)) return false;
    return true;
}
bool tableBlock(const Json::Value &columns, const Json::Value &rows, const Json::Value &footer,
           std::string &error) {
    if (!columns.isArray() || columns.empty() || columns.size() > 8) {
        error = "A table must declare between 1 and 8 columns.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < columns.size(); ++index) {
        const auto &column = columns[index];
        if (!column.isObject()) {
            error = "Each table column must be an object.";
            return false;
        }
        for (const auto &key : column.getMemberNames())
            if (key != "label" && key != "align" && key != "bold") {
                error = "Unknown table column field: " + key + ".";
                return false;
            }
        if (!column.isMember("label") || !text(column["label"], "Table column label", 0, 80, error)) return false;
        if (column.isMember("align") && (!column["align"].isString() || (column["align"].asString() != "left" &&
                                                                        column["align"].asString() != "right"))) {
            error = "Table column align must be left or right.";
            return false;
        }
        if (column.isMember("bold") && !column["bold"].isBool()) {
            error = "Table column bold must be true or false.";
            return false;
        }
    }
    if (!rows.isArray() || rows.empty() || rows.size() > 60) {
        error = "A table must declare between 1 and 60 rows.";
        return false;
    }
    for (Json::ArrayIndex index = 0; index < rows.size(); ++index) {
        const auto &row = rows[index];
        if (!row.isObject() || row.getMemberNames().size() != 1 || !row.isMember("cells")) {
            error = "Each table row must be an object with only a cells list.";
            return false;
        }
        const auto &cells = row["cells"];
        if (!cells.isArray() || cells.size() != columns.size()) {
            error = "Each table row must carry one cell per column.";
            return false;
        }
        for (Json::ArrayIndex cellIndex = 0; cellIndex < cells.size(); ++cellIndex) {
            const auto &cell = cells[cellIndex];
            if (!cell.isObject()) {
                error = "Each table cell must be an object.";
                return false;
            }
            for (const auto &key : cell.getMemberNames())
                if (key != "text" && key != "metric" && key != "prior" && key != "bold") {
                    error = "Unknown table cell field: " + key + ".";
                    return false;
                }
            const bool hasText = cell.isMember("text");
            const bool hasMetric = cell.isMember("metric");
            if (hasText == hasMetric) {
                error = "Each table cell must carry either text or a metric.";
                return false;
            }
            if (hasText && !text(cell["text"], "Table cell text", 0, 300, error)) return false;
            if (hasMetric) {
                if (!cell["metric"].isString()) {
                    error = "Table cell metric must be text.";
                    return false;
                }
                if (!known(metricNames, cell["metric"].asString())) {
                    error = "Unknown metric in a table cell: " + cell["metric"].asString() + ".";
                    return false;
                }
            }
            for (const auto *flagName : {"prior", "bold"})
                if (cell.isMember(flagName) && !cell[flagName].isBool()) {
                    error = "Table cell flags must be true or false.";
                    return false;
                }
        }
    }
    if (footer.isNull()) return true;
    if (!footer.isString() || trim(footer.asString()).size() > 600) {
        error = "Table footer must be at most 600 characters of text.";
        return false;
    }
    return true;
}
bool tables_footer(const Json::Value &footer, std::string &error) {
    return footer.isString() && trim(footer.asString()).size() <= 600
               ? true
               : (error = "Table footer must be at most 600 characters of text.", false);
}
bool section(const Json::Value &value, std::size_t index, std::string &error) {
    const auto label = "Section " + std::to_string(index + 1);
    if (!value.isObject()) {
        error = label + " must be an object.";
        return false;
    }
    for (const auto &key : value.getMemberNames())
        if (key != "key" && key != "type" && key != "title" && key != "subtitle" && key != "body" &&
            key != "lines" && key != "labels" && key != "detail" && key != "notes" && key != "columns" &&
            key != "rows" && key != "footer") {
            error = label + " has an unknown field: " + key + ".";
            return false;
        }
    if (!value.isMember("key") || !value["key"].isString()) {
        error = label + " needs a key.";
        return false;
    }
    const auto key = value["key"].asString();
    if (key.empty() || key.size() > 40 ||
        !std::all_of(key.begin(), key.end(), [](unsigned char character) {
            return (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                   character == '-';
        }) ||
        !(key.front() >= 'a' && key.front() <= 'z')) {
        error = label + " key must be lowercase letters, digits and hyphens, starting with a letter.";
        return false;
    }
    if (!value.isMember("type") || !value["type"].isString() ||
        !known(types, value["type"].asString())) {
        error = label + " type must be narrative, statement, cash-flow, notes or signature.";
        return false;
    }
    if (!value.isMember("title") || !text(value["title"], (label + " title").c_str(), 1, 200, error)) return false;
    if (!optionalText(value, "subtitle", (label + " subtitle").c_str(), 200, error)) return false;
    const auto type = value["type"].asString();
    if (type == "narrative") {
        if (!value.isMember("body") || !paragraphs(value["body"], label.c_str(), 40, 4000, error)) return false;
    } else if (type == "statement") {
        if (!value.isMember("lines") || !lines(value["lines"], error)) return false;
    } else if (type == "cash-flow") {
        if (!value.isMember("labels") || !value["labels"].isObject()) {
            error = label + " needs cash-flow labels.";
            return false;
        }
        for (const auto *name : {"operating", "investing", "financing", "netChange", "opening", "closing"}) {
            if (!value["labels"].isMember(name) ||
                !text(value["labels"][name], (label + " cash-flow label").c_str(), 1, 160, error))
                return false;
        }
        for (const auto &name : value["labels"].getMemberNames())
            if (name != "operating" && name != "investing" && name != "financing" && name != "netChange" &&
                name != "opening" && name != "closing") {
                error = label + " has an unknown cash-flow label: " + name + ".";
                return false;
            }
        if (value.isMember("detail") && !value["detail"].isBool()) {
            error = label + " detail must be true or false.";
            return false;
        }
    } else if (type == "notes") {
        if (!value.isMember("notes") || !notes(value["notes"], error)) return false;
    } else if (type == "table") {
        if (!value.isMember("columns") || !value.isMember("rows")) {
            error = label + " needs table columns and rows.";
            return false;
        }
        if (!tableBlock(value["columns"], value["rows"], value.isMember("footer") ? value["footer"] : Json::Value(),
                        error))
            return false;
    } else if (type == "signature") {
        if (!value.isMember("body") || !paragraphs(value["body"], label.c_str(), 10, 2000, error)) return false;
        if (value.isMember("lines")) {
            if (!value["lines"].isArray() || value["lines"].size() > 8) {
                error = label + " signature lines must be a list of at most 8 rows.";
                return false;
            }
            for (Json::ArrayIndex row = 0; row < value["lines"].size(); ++row) {
                const auto &entry = value["lines"][row];
                if (!entry.isObject() || !entry.isMember("label") ||
                    !text(entry["label"], "Signature line label", 1, 80, error))
                    return false;
                if (entry.isMember("value") && !text(entry["value"], "Signature line value", 0, 200, error))
                    return false;
            }
        }
    }
    return true;
}
} // namespace

const std::vector<std::string> &categories() { return categoryNames; }
const std::vector<std::string> &metrics() { return metricNames; }
const std::vector<std::string> &sectionTypes() { return types; }

std::string validate(const Json::Value &structure) {
    std::string error;
    if (!structure.isObject()) return "The template must be a JSON object.";
    for (const auto &key : structure.getMemberNames())
        if (key != "schemaVersion" && key != "classification" && key != "title" && key != "subtitle" &&
            key != "accentColor" && key != "cover" && key != "performanceHighlights" && key != "sections") {
            return "Unknown template field: " + key + ".";
        }
    if (!structure.isMember("schemaVersion") || !structure["schemaVersion"].isInt() ||
        structure["schemaVersion"].asInt() != 1)
        return "schemaVersion must be 1.";
    if (!structure.isMember("title") || !text(structure["title"], "Template title", 1, 160, error)) return error;
    if (!structure.isMember("subtitle") || !text(structure["subtitle"], "Template subtitle", 0, 200, error))
        return error;
    if (!structure.isMember("accentColor") || !structure["accentColor"].isString()) return "accentColor is required.";
    const auto accent = structure["accentColor"].asString();
    if (accent.size() != 7 || accent.front() != '#' ||
        !std::all_of(accent.begin() + 1, accent.end(), [](unsigned char character) {
            return std::isxdigit(character) != 0;
        }))
        return "accentColor must be a hex colour such as #176B53.";
    if (structure.isMember("classification") && !structure["classification"].isString())
        return "classification must be text.";
    if (structure.isMember("cover") && !cover(structure["cover"], error)) return error;
    if (structure.isMember("performanceHighlights") && !highlights(structure["performanceHighlights"], error))
        return error;
    if (!structure.isMember("sections") || !structure["sections"].isArray()) return "sections must be a list.";
    if (structure["sections"].empty() || structure["sections"].size() > 40)
        return "A template must declare between 1 and 40 sections.";
    std::set<std::string> keys;
    bool hasCover = false;
    for (Json::ArrayIndex index = 0; index < structure["sections"].size(); ++index) {
        if (!section(structure["sections"][index], index, error)) return error;
        const auto key = structure["sections"][index]["key"].asString();
        if (!keys.insert(key).second) return "Section keys must be unique: " + key + " is repeated.";
        if (key == "cover") hasCover = true;
    }
    (void)hasCover;
    std::size_t bytes = 0;
    try {
        bytes = Json::FastWriter().write(structure).size();
    } catch (const std::exception &) {
        return "The template could not be serialised.";
    }
    if (bytes > maxDocumentBytes)
        return "The template is larger than " + std::to_string(maxDocumentBytes / 1024) + " KB. Shorten the text.";
    return {};
}

Json::Value normalize(Json::Value structure) {
    if (!structure.isObject()) return structure;
    if (structure.isMember("title") && structure["title"].isString())
        structure["title"] = trim(structure["title"].asString());
    if (structure.isMember("subtitle") && structure["subtitle"].isString())
        structure["subtitle"] = trim(structure["subtitle"].asString());
    if (structure.isMember("accentColor") && structure["accentColor"].isString())
        structure["accentColor"] = trim(structure["accentColor"].asString());
    if (structure.isMember("classification") && structure["classification"].isString())
        structure["classification"] = trim(structure["classification"].asString());
    if (structure.isMember("cover") && structure["cover"].isObject()) {
        auto &cover = structure["cover"];
        for (const auto *key : {"kicker", "tagline", "summary"})
            if (cover.isMember(key) && cover[key].isString()) cover[key] = trim(cover[key].asString());
    }
    if (structure.isMember("sections") && structure["sections"].isArray()) {
        for (Json::ArrayIndex index = 0; index < structure["sections"].size(); ++index) {
            auto &item = structure["sections"][index];
            if (!item.isObject()) continue;
            for (const auto *key : {"key", "type", "title", "subtitle"})
                if (item.isMember(key) && item[key].isString()) item[key] = trim(item[key].asString());
            if (item.isMember("body") && item["body"].isArray()) {
                for (Json::ArrayIndex paragraph = 0; paragraph < item["body"].size(); ++paragraph)
                    if (item["body"][paragraph].isString())
                        item["body"][paragraph] = trim(item["body"][paragraph].asString());
            }
            if (item.isMember("lines") && item["lines"].isArray()) {
                for (Json::ArrayIndex line = 0; line < item["lines"].size(); ++line) {
                    auto &entry = item["lines"][line];
                    if (entry.isObject() && entry.isMember("label") && entry["label"].isString())
                        entry["label"] = trim(entry["label"].asString());
                }
            }
            if (item.isMember("notes") && item["notes"].isArray()) {
                for (Json::ArrayIndex note = 0; note < item["notes"].size(); ++note) {
                    auto &entry = item["notes"][note];
                    if (!entry.isObject()) continue;
                    for (const auto *key : {"number", "title"})
                        if (entry.isMember(key) && entry[key].isString()) entry[key] = trim(entry[key].asString());
                    if (entry.isMember("body") && entry["body"].isArray()) {
                        for (Json::ArrayIndex paragraph = 0; paragraph < entry["body"].size(); ++paragraph)
                            if (entry["body"][paragraph].isString())
                                entry["body"][paragraph] = trim(entry["body"][paragraph].asString());
                    }
                }
            }
        }
    }
    return structure;
}
} // namespace business_desk::domain_services::annual_report_template
