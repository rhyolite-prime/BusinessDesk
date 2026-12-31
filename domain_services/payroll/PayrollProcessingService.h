//
// Payroll processing: pre-payroll checklist, processing runs, ledger posting
// and scheduling.
//

#ifndef BUSINESSDESKAPI_PAYROLLPROCESSINGSERVICE_H
#define BUSINESSDESKAPI_PAYROLLPROCESSINGSERVICE_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services {

// Payroll run-time use cases, mirroring the legacy TopazERP
// `ProcessPayManager` (templates/ProcessPayManager.cs):
//
//   resource "checklist" (get)       -> evaluates every prerequisite a run needs
//                                       before payroll may be calculated. The
//                                       response drives the six wizard steps.
//   resource "runs"       (list)     -> processed / posted / failed runs.
//   resource "runs"       (get)      -> one run with its employee pay lines.
//   resource "runs"       (create)   -> process payroll for a period: soft delete
//                                       the live results of the previous run for
//                                       that month, recalculate, and store the new
//                                       live result set. Payroll may be run many
//                                       times for the same month.
//   resource "runs"       (preview)  -> proposed journal entries for the run
//                                       (nothing is written).
//   resource "runs"       (post)     -> post the confirmed proposal as one
//                                       balanced GL journal and mark the run
//                                       posted.
//   resource "schedules"  (list|create|update|delete|run-now)
//                                    -> scheduled runs: one-off dates or a
//                                       recurrence, registered with Quartz.
//   resource "posting-accounts" (get|update)
//                                    -> the business's payroll GL mapping.
//
// Scheduled execution has no interactive session, so the scheduler callback
// entry points below resolve tenant, business and actor from the stored
// schedule row instead of from a JWT.
class PayrollProcessingService {
public:
  // action: get | list | create | update | delete | run-now | preview | post.
  // unitId: the business whose payroll is read or processed (checked against
  // the tenant and the signed-in user before use).
  static drogon::Task<dto::BaseApiResponse>
  execute(std::string resource, std::string action, std::string id,
          Json::Value body, utils::AuditIdentity identity, std::string unitId);

  // Runs one stored schedule. Called from the scheduler callback and from the
  // manual "Run now" action (which passes the caller identity for auditing).
  static drogon::Task<dto::BaseApiResponse>
  triggerSchedule(const std::string &scheduleId,
                  const utils::AuditIdentity &identity,
                  const std::string &source);

  // Fires every active schedule whose next_run_at is due. Returns one entry per
  // schedule attempted so the scheduler log shows what happened.
  static drogon::Task<dto::BaseApiResponse> runDueSchedules();
};

} // namespace business_desk::domain_services

#endif // BUSINESSDESKAPI_PAYROLLPROCESSINGSERVICE_H
