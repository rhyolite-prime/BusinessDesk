#include "XlsxReader.h"

extern "C" {
#include "miniz.h"
}

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>

namespace business_desk::domain_services::reconciliation {
namespace {

constexpr size_t maxWorkbookBytes = 20 * 1024 * 1024;
constexpr size_t maxXmlBytes = 64 * 1024 * 1024;
constexpr size_t maxWorksheetColumns = 256;
constexpr size_t maxWorksheetRows = 100000;

std::string trim(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string localName(const std::string &name) {
    const auto colon = name.rfind(':');
    return colon == std::string::npos ? name : name.substr(colon + 1);
}

std::string decodeEntities(const std::string &value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size();) {
        if (value[i] != '&') {
            out.push_back(value[i++]);
            continue;
        }
        const auto end = value.find(';', i + 1);
        if (end == std::string::npos || end - i > 16) {
            out.push_back(value[i++]);
            continue;
        }
        const auto entity = value.substr(i + 1, end - i - 1);
        if (entity == "amp") out.push_back('&');
        else if (entity == "lt") out.push_back('<');
        else if (entity == "gt") out.push_back('>');
        else if (entity == "quot") out.push_back('"');
        else if (entity == "apos") out.push_back('\'');
        else if (!entity.empty() && entity[0] == '#') {
            try {
                const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
                const auto number = static_cast<unsigned long>(std::stoul(entity.substr(hex ? 2 : 1), nullptr, hex ? 16 : 10));
                if (number <= 0x10ffff) {
                    if (number <= 0x7f) out.push_back(static_cast<char>(number));
                    else if (number <= 0x7ff) {
                        out.push_back(static_cast<char>(0xc0 | (number >> 6)));
                        out.push_back(static_cast<char>(0x80 | (number & 0x3f)));
                    } else if (number <= 0xffff) {
                        out.push_back(static_cast<char>(0xe0 | (number >> 12)));
                        out.push_back(static_cast<char>(0x80 | ((number >> 6) & 0x3f)));
                        out.push_back(static_cast<char>(0x80 | (number & 0x3f)));
                    } else {
                        out.push_back(static_cast<char>(0xf0 | (number >> 18)));
                        out.push_back(static_cast<char>(0x80 | ((number >> 12) & 0x3f)));
                        out.push_back(static_cast<char>(0x80 | ((number >> 6) & 0x3f)));
                        out.push_back(static_cast<char>(0x80 | (number & 0x3f)));
                    }
                }
            } catch (...) {
                out.append(value, i, end - i + 1);
            }
        } else out.append(value, i, end - i + 1);
        i = end + 1;
    }
    return out;
}

struct XmlNode {
    std::string name;
    std::map<std::string, std::string> attributes;
    std::string text;
    std::vector<XmlNode> children;
};

class XmlParser {
public:
    explicit XmlParser(const std::string &input) : input_(input) {}

    XmlNode parse() {
        skipMisc();
        if (position_ >= input_.size() || input_[position_] != '<') throw std::invalid_argument("Invalid XML document.");
        return parseElement();
    }

private:
    const std::string &input_;
    size_t position_ = 0;

    bool starts(std::string_view value) const {
        return input_.compare(position_, value.size(), value) == 0;
    }

    void skipWhitespace() {
        while (position_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[position_]))) ++position_;
    }

    void skipMisc() {
        while (true) {
            skipWhitespace();
            if (starts("<?")) {
                const auto end = input_.find("?>", position_ + 2);
                if (end == std::string::npos) throw std::invalid_argument("Unclosed XML declaration.");
                position_ = end + 2;
            } else if (starts("<!--")) {
                const auto end = input_.find("-->", position_ + 4);
                if (end == std::string::npos) throw std::invalid_argument("Unclosed XML comment.");
                position_ = end + 3;
            } else break;
        }
    }

    std::string parseName() {
        const auto start = position_;
        while (position_ < input_.size()) {
            const unsigned char c = static_cast<unsigned char>(input_[position_]);
            if (std::isalnum(c) || c == '_' || c == '-' || c == ':' || c == '.') ++position_;
            else break;
        }
        if (start == position_) throw std::invalid_argument("Invalid XML name.");
        return input_.substr(start, position_ - start);
    }

    std::string parseAttributeValue() {
        skipWhitespace();
        if (position_ >= input_.size() || (input_[position_] != '\'' && input_[position_] != '"'))
            throw std::invalid_argument("Invalid XML attribute.");
        const char quote = input_[position_++];
        const auto start = position_;
        const auto end = input_.find(quote, position_);
        if (end == std::string::npos) throw std::invalid_argument("Unclosed XML attribute.");
        position_ = end + 1;
        return decodeEntities(input_.substr(start, end - start));
    }

    XmlNode parseElement() {
        if (position_ >= input_.size() || input_[position_] != '<' || starts("</")) throw std::invalid_argument("Invalid XML element.");
        ++position_;
        XmlNode node;
        node.name = localName(parseName());
        while (true) {
            skipWhitespace();
            if (position_ >= input_.size()) throw std::invalid_argument("Unclosed XML element.");
            if (starts("/>")) {
                position_ += 2;
                return node;
            }
            if (input_[position_] == '>') {
                ++position_;
                break;
            }
            const auto name = parseName();
            skipWhitespace();
            if (position_ >= input_.size() || input_[position_] != '=') throw std::invalid_argument("Invalid XML attribute.");
            ++position_;
            node.attributes[name] = parseAttributeValue();
        }

        while (position_ < input_.size()) {
            if (starts("</")) {
                position_ += 2;
                (void)parseName();
                const auto end = input_.find('>', position_);
                if (end == std::string::npos) throw std::invalid_argument("Unclosed XML closing tag.");
                position_ = end + 1;
                return node;
            }
            if (starts("<!--")) {
                const auto end = input_.find("-->", position_ + 4);
                if (end == std::string::npos) throw std::invalid_argument("Unclosed XML comment.");
                position_ = end + 3;
                continue;
            }
            if (starts("<![CDATA[")) {
                const auto end = input_.find("]]>", position_ + 9);
                if (end == std::string::npos) throw std::invalid_argument("Unclosed CDATA section.");
                node.text.append(input_, position_ + 9, end - position_ - 9);
                position_ = end + 3;
                continue;
            }
            if (input_[position_] == '<') {
                node.children.push_back(parseElement());
                continue;
            }
            const auto end = input_.find('<', position_);
            const auto stop = end == std::string::npos ? input_.size() : end;
            node.text += decodeEntities(input_.substr(position_, stop - position_));
            position_ = stop;
        }
        throw std::invalid_argument("Unclosed XML element.");
    }
};

XmlNode parseXml(const std::string &xml) {
    if (xml.size() > maxXmlBytes) throw std::invalid_argument("Workbook XML part is too large.");
    return XmlParser(xml).parse();
}

const std::string *attribute(const XmlNode &node, const std::string &name) {
    const auto found = node.attributes.find(name);
    return found == node.attributes.end() ? nullptr : &found->second;
}

std::string attributeValue(const XmlNode &node, const std::string &name, const std::string &fallback = {}) {
    const auto *value = attribute(node, name);
    return value ? *value : fallback;
}

void descendants(const XmlNode &node, const std::string &name, std::vector<const XmlNode *> &out) {
    if (node.name == name) out.push_back(&node);
    for (const auto &child : node.children) descendants(child, name, out);
}

std::vector<const XmlNode *> descendants(const XmlNode &node, const std::string &name) {
    std::vector<const XmlNode *> out;
    descendants(node, name, out);
    return out;
}

std::string textContent(const XmlNode &node) {
    std::string out = node.text;
    for (const auto &child : node.children) out += textContent(child);
    return out;
}

std::string joinedText(const XmlNode &node, const std::string &name) {
    std::string out;
    for (const auto *child : descendants(node, name)) out += textContent(*child);
    return out;
}

class ZipArchive {
public:
    explicit ZipArchive(const std::string &data) {
        if (data.empty() || data.size() > maxWorkbookBytes) throw std::invalid_argument("Workbook must be a non-empty XLSX file no larger than 20 MB.");
        if (!mz_zip_reader_init_mem(&archive_, data.data(), data.size(), 0)) throw std::invalid_argument("The selected file is not a valid Excel workbook.");
        active_ = true;
    }

    ~ZipArchive() {
        if (active_) mz_zip_reader_end(&archive_);
    }

    bool contains(const std::string &name) const {
        return mz_zip_reader_locate_file(const_cast<mz_zip_archive *>(&archive_), name.c_str(), nullptr, 0) >= 0;
    }

    std::string read(const std::string &name) const {
        const auto index = mz_zip_reader_locate_file(const_cast<mz_zip_archive *>(&archive_), name.c_str(), nullptr, 0);
        if (index < 0) throw std::invalid_argument("Workbook is missing " + name + ".");
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(const_cast<mz_zip_archive *>(&archive_), static_cast<mz_uint>(index), &stat))
            throw std::invalid_argument("Unable to inspect a workbook component.");
        if (stat.m_uncomp_size > maxXmlBytes) throw std::invalid_argument("A workbook component is too large.");
        size_t size = 0;
        void *memory = mz_zip_reader_extract_file_to_heap(const_cast<mz_zip_archive *>(&archive_), name.c_str(), &size, 0);
        if (!memory) throw std::invalid_argument("Unable to decompress a workbook component.");
        try {
            std::string result(static_cast<const char *>(memory), size);
            mz_free(memory);
            return result;
        } catch (...) {
            mz_free(memory);
            throw;
        }
    }

private:
    mutable mz_zip_archive archive_{};
    bool active_ = false;
};

std::string normalizePath(const std::string &path) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size()) {
        const auto end = path.find('/', start);
        const auto part = path.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!part.empty() && part != ".") {
            if (part == "..") {
                if (!parts.empty()) parts.pop_back();
            } else parts.push_back(part);
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    std::string out;
    for (const auto &part : parts) {
        if (!out.empty()) out.push_back('/');
        out += part;
    }
    return out;
}

std::string relationshipTarget(const std::string &target) {
    if (target.empty()) return {};
    if (target.front() == '/') return normalizePath(target.substr(1));
    if (target.starts_with("xl/")) return normalizePath(target);
    return normalizePath("xl/" + target);
}

int columnNumber(const std::string &reference) {
    int result = 0;
    for (const char c : reference) {
        if (!std::isalpha(static_cast<unsigned char>(c))) break;
        result = result * 26 + (std::toupper(static_cast<unsigned char>(c)) - 'A' + 1);
    }
    return result > 0 ? result - 1 : -1;
}

std::string columnLabel(size_t index) {
    std::string out;
    size_t value = index + 1;
    while (value) {
        --value;
        out.insert(out.begin(), static_cast<char>('A' + value % 26));
        value /= 26;
    }
    return out;
}

std::vector<std::string> uniqueHeaders(const std::vector<std::string> &input) {
    std::map<std::string, int> counts;
    std::vector<std::string> out;
    for (size_t i = 0; i < input.size(); ++i) {
        const auto base = trim(input[i]).empty() ? "Column " + columnLabel(i) : trim(input[i]);
        const int count = ++counts[base];
        out.push_back(count == 1 ? base : base + " (" + std::to_string(count) + ")");
    }
    return out;
}

bool dateFormat(int id, const std::string &code) {
    if ((id >= 14 && id <= 22) || (id >= 45 && id <= 47)) return true;
    auto format = lower(code);
    format.erase(std::remove_if(format.begin(), format.end(), [](char c) { return c == '"' || c == '\\'; }), format.end());
    return format.find("yy") != std::string::npos || format.find("dd") != std::string::npos ||
           format.find("hh") != std::string::npos || format.find("ss") != std::string::npos ||
           (format.find("mm") != std::string::npos && format.find("0") == std::string::npos);
}

std::string excelDate(double serial) {
    if (!std::isfinite(serial)) return {};
    const auto wholeDays = static_cast<long long>(std::floor(serial));
    // Excel's 1900 date system: serial 25569 is 1970-01-01.
    long long z = wholeDays - 25569 + 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = static_cast<long long>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    y += m <= 2;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04lld-%02u-%02u", y, m, d);
    return buffer;
}

struct SheetReference {
    std::string name;
    std::string target;
};

std::vector<SheetReference> workbookSheets(ZipArchive &zip) {
    const auto workbook = parseXml(zip.read("xl/workbook.xml"));
    std::map<std::string, std::string> relationships;
    if (zip.contains("xl/_rels/workbook.xml.rels")) {
        const auto rels = parseXml(zip.read("xl/_rels/workbook.xml.rels"));
        for (const auto *relationship : descendants(rels, "Relationship")) {
            relationships[attributeValue(*relationship, "Id")] = attributeValue(*relationship, "Target");
        }
    }
    std::vector<SheetReference> sheets;
    for (const auto *sheet : descendants(workbook, "sheet")) {
        SheetReference reference;
        reference.name = attributeValue(*sheet, "name");
        auto relationshipId = attributeValue(*sheet, "r:id");
        if (relationshipId.empty()) relationshipId = attributeValue(*sheet, "id");
        reference.target = relationshipTarget(relationships[relationshipId]);
        if (reference.target.empty()) reference.target = "xl/worksheets/sheet" + std::to_string(sheets.size() + 1) + ".xml";
        sheets.push_back(std::move(reference));
    }
    if (sheets.empty()) throw std::invalid_argument("The workbook does not contain a worksheet.");
    return sheets;
}

std::vector<std::string> sharedStrings(ZipArchive &zip) {
    std::vector<std::string> values;
    if (!zip.contains("xl/sharedStrings.xml")) return values;
    const auto root = parseXml(zip.read("xl/sharedStrings.xml"));
    for (const auto *item : descendants(root, "si")) values.push_back(joinedText(*item, "t"));
    return values;
}

std::map<int, bool> dateStyles(ZipArchive &zip) {
    std::map<int, bool> result;
    if (!zip.contains("xl/styles.xml")) return result;
    const auto root = parseXml(zip.read("xl/styles.xml"));
    std::map<int, std::string> customFormats;
    for (const auto *format : descendants(root, "numFmt")) {
        try { customFormats[std::stoi(attributeValue(*format, "numFmtId"))] = attributeValue(*format, "formatCode"); } catch (...) {}
    }
    const auto cellXfs = descendants(root, "cellXfs");
    if (cellXfs.empty()) return result;
    int index = 0;
    for (const auto &xf : cellXfs.front()->children) {
        if (xf.name != "xf") continue;
        int formatId = 0;
        try { formatId = std::stoi(attributeValue(xf, "numFmtId", "0")); } catch (...) {}
        const auto custom = customFormats.find(formatId);
        result[index++] = dateFormat(formatId, custom == customFormats.end() ? std::string{} : custom->second);
    }
    return result;
}

} // namespace

ExcelSheet readXlsx(const std::string &data, const std::string &sheetName) {
    ZipArchive zip(data);
    const auto sheets = workbookSheets(zip);
    const SheetReference *selected = nullptr;
    for (const auto &sheet : sheets) {
        if (!sheetName.empty() && lower(sheet.name) == lower(sheetName)) {
            selected = &sheet;
            break;
        }
    }
    if (!selected && sheetName.empty()) selected = &sheets.front();
    if (!selected) throw std::invalid_argument("The requested worksheet was not found.");

    const auto shared = sharedStrings(zip);
    const auto styles = dateStyles(zip);
    const auto worksheet = parseXml(zip.read(selected->target));
    const auto sheetData = descendants(worksheet, "sheetData");
    if (sheetData.empty()) throw std::invalid_argument("The selected worksheet has no data.");

    struct RawRow {
        int number = 0;
        std::map<size_t, std::string> cells;
    };
    std::vector<RawRow> rows;
    size_t maximumColumn = 0;
    int fallbackRow = 0;
    for (const auto &rowNode : sheetData.front()->children) {
        if (rowNode.name != "row") continue;
        if (rows.size() >= maxWorksheetRows) throw std::invalid_argument("The worksheet has more than 100,000 rows.");
        RawRow row;
        try { row.number = std::stoi(attributeValue(rowNode, "r", std::to_string(++fallbackRow))); } catch (...) { row.number = ++fallbackRow; }
        size_t nextColumn = 0;
        for (const auto &cell : rowNode.children) {
            if (cell.name != "c") continue;
            size_t column = nextColumn;
            const auto reference = attributeValue(cell, "r");
            if (!reference.empty()) {
                const int parsed = columnNumber(reference);
                if (parsed >= 0) column = static_cast<size_t>(parsed);
            }
            if (column >= maxWorksheetColumns) throw std::invalid_argument("The worksheet has more than 256 columns.");
            nextColumn = column + 1;
            maximumColumn = std::max(maximumColumn, column + 1);

            const auto type = attributeValue(cell, "t");
            const XmlNode *valueNode = nullptr;
            for (const auto &child : cell.children) if (child.name == "v") valueNode = &child;
            std::string value;
            if (type == "inlineStr") {
                value = joinedText(cell, "t");
            } else if (valueNode) {
                value = trim(textContent(*valueNode));
                if (type == "s") {
                    try {
                        const auto index = static_cast<size_t>(std::stoull(value));
                        if (index >= shared.size()) throw std::out_of_range("shared string");
                        value = shared[index];
                    } catch (...) { value.clear(); }
                } else if (type == "b") value = value == "1" ? "TRUE" : "FALSE";
                else {
                    int style = 0;
                    try { style = std::stoi(attributeValue(cell, "s", "0")); } catch (...) {}
                    const auto styleIt = styles.find(style);
                    if (styleIt != styles.end() && styleIt->second) {
                        try { value = excelDate(std::stod(value)); } catch (...) {}
                    }
                }
            }
            row.cells[column] = trim(value);
        }
        const bool hasValue = std::any_of(row.cells.begin(), row.cells.end(), [](const auto &entry) { return !entry.second.empty(); });
        if (hasValue) rows.push_back(std::move(row));
    }
    if (rows.empty()) throw std::invalid_argument("The selected worksheet is empty.");

    ExcelSheet result;
    result.name = selected->name;
    const auto &header = rows.front();
    result.headers = uniqueHeaders([&] {
        std::vector<std::string> values;
        for (size_t i = 0; i < maximumColumn; ++i) {
            const auto found = header.cells.find(i);
            values.push_back(found == header.cells.end() ? std::string{} : found->second);
        }
        return values;
    }());
    for (size_t i = 1; i < rows.size(); ++i) {
        ExcelRecord record;
        record.rowNumber = rows[i].number;
        for (size_t column = 0; column < result.headers.size(); ++column) {
            const auto found = rows[i].cells.find(column);
            record.values.push_back(found == rows[i].cells.end() ? std::string{} : found->second);
        }
        result.records.push_back(std::move(record));
    }
    return result;
}

Json::Value excelPreviewJson(const ExcelSheet &sheet, const std::string &fileName) {
    Json::Value result;
    result["fileName"] = fileName;
    result["sheetName"] = sheet.name;
    result["headers"] = Json::arrayValue;
    for (const auto &header : sheet.headers) result["headers"].append(header);
    result["totalRows"] = Json::UInt64(sheet.records.size());
    result["records"] = Json::arrayValue;
    const auto count = std::min<size_t>(10, sheet.records.size());
    for (size_t i = 0; i < count; ++i) {
        const auto &record = sheet.records[i];
        Json::Value row;
        row["rowNumber"] = record.rowNumber;
        row["values"] = Json::objectValue;
        for (size_t column = 0; column < sheet.headers.size(); ++column)
            row["values"][sheet.headers[column]] = record.values[column];
        result["records"].append(std::move(row));
    }
    return result;
}

} // namespace business_desk::domain_services::reconciliation
