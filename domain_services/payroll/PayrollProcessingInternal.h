//
// Internal entry points shared by the payroll processing service and the
// payroll scheduler. Not a public API surface.
//

#ifndef BUSINESSDESKAPI_PAYROLLPROCESSINGINTERNAL_H
#define BUSINESSDESKAPI_PAYROLLPROCESSINGINTERNAL_H

#include "dto/BaseApiResponse.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services::payroll_internal {

// Calculates and stores a payroll run for one period. Used by the interactive
// processing endpoint and by scheduled runs. Prerequisites are re-evaluated
// server-side: with enforceChecklist a blocking check refuses the run, and
// without it the blockers are recorded on the run and processing continues
// (that is what a schedule with require_checklist=false asks for). A period
// without a pay calendar or without eligible employees is always refused,
// because the calculation itself cannot proceed.
//
// actorUserId may be empty for a scheduled run; the auditing column is then
// left NULL.
drogon::Task<dto::BaseApiResponse>
processRun(const std::string &tenant, const std::string &unit,
           const std::string &actorUserId, int month, int year,
           const std::string &triggerSource, const std::string &scheduleId,
           const std::string &notes, bool enforceChecklist = true);

} // namespace business_desk::domain_services::payroll_internal

#endif // BUSINESSDESKAPI_PAYROLLPROCESSINGINTERNAL_H
