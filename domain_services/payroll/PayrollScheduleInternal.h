//
// Payroll scheduling: one-off dates and recurrences, registered with the
// external Quartz scheduler. Internal to the payroll processing service.
//

#ifndef BUSINESSDESKAPI_PAYROLLSCHEDULEINTERNAL_H
#define BUSINESSDESKAPI_PAYROLLSCHEDULEINTERNAL_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services::payroll_schedules {

// resource is always "schedules"; action is list | create | update | delete |
// run-now. Every call is scoped to one tenant business and one signed-in user.
drogon::Task<dto::BaseApiResponse>
execute(std::string resource, std::string action, std::string id,
        Json::Value body, utils::AuditIdentity identity, std::string unitId);

// Fires one stored schedule. identity may be empty when the scheduler calls in
// without a session; tenant, business and audit actor then come from the row.
drogon::Task<dto::BaseApiResponse>
trigger(const std::string &scheduleId, const utils::AuditIdentity &identity,
        const std::string &source);

// Fires every active schedule whose next_run_at is due now.
drogon::Task<dto::BaseApiResponse> runDue();

} // namespace business_desk::domain_services::payroll_schedules

#endif // BUSINESSDESKAPI_PAYROLLSCHEDULEINTERNAL_H
