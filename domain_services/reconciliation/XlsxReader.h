#pragma once

#include <json/value.h>
#include <string>
#include <vector>

namespace business_desk::domain_services::reconciliation {

struct ExcelRecord {
    int rowNumber = 0;
    std::vector<std::string> values;
};

struct ExcelSheet {
    std::string name;
    std::vector<std::string> headers;
    std::vector<ExcelRecord> records;
};

/** Read the first worksheet (or a named worksheet) from an XLSX/XLSM zip. */
ExcelSheet readXlsx(const std::string &data, const std::string &sheetName = {});

/** API representation used by the preview endpoint. */
Json::Value excelPreviewJson(const ExcelSheet &sheet, const std::string &fileName);

} // namespace business_desk::domain_services::reconciliation
