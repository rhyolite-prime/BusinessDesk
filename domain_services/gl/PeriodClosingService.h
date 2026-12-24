#pragma once
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"
#include <drogon/drogon.h>
namespace business_desk::domain_services {
// Guided accounting-period closing workflow (GL Period Closing Procedures,
// report-templates/GL_Period_Closing_Procedures.pdf). A close run collects
// the validation-engine outcomes, the reviewed trial-balance snapshot and
// the nominal-account closing policy behind the scenes; execution re-checks
// everything and atomically posts any closing journal, locks the period and
// records the audit evidence. See docs/accounting-periods.md.
class PeriodClosingService {
public:
  static drogon::Task<dto::BaseApiResponse>
  execute(std::string op, std::string periodId, std::string runId,
          std::string unit, Json::Value body, utils::AuditIdentity who);
};
} // namespace business_desk::domain_services
