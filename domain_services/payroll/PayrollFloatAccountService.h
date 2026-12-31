//
// Payroll float account: funding (with the host-configured platform fee) and
// salary payout into employee bank accounts.
//

#ifndef BUSINESSDESKAPI_PAYROLLFLOATACCOUNTSERVICE_H
#define BUSINESSDESKAPI_PAYROLLFLOATACCOUNTSERVICE_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services {

// One float account per tenant business. Funding credits the amount only: the
// tenant is charged amount + fee, where the fee percentage is owned by the host
// platform (default 3.5%). Payout pays an approved payroll run's net pay from
// the float and marks each pay line paid.
//
// actions (tenant): overview | transactions | fund | payout
//   overview     -> account, host fee, payout-ready runs, recent activity
//   transactions -> funding and payout history
//   fund         -> fund the float (fee computed server-side)
//   payout       -> pay one processed payroll run from the float
class PayrollFloatAccountService {
public:
  static drogon::Task<dto::BaseApiResponse>
  execute(std::string action, Json::Value body, utils::AuditIdentity identity,
          std::string unitId);

  // Pays one payroll run from the float. Used by the float page and by an
  // auto-payout schedule. `actorUserId` may be empty for a scheduled payout.
  static drogon::Task<dto::BaseApiResponse>
  payoutRun(const std::string &tenant, const std::string &unit,
            const std::string &runId, const std::string &actorUserId,
            bool postJournal);

  // Host platform fee. action: get | update. Requires a host session.
  static drogon::Task<dto::BaseApiResponse>
  hostFee(std::string action, Json::Value body,
          utils::AuditIdentity hostIdentity);
};

} // namespace business_desk::domain_services

#endif // BUSINESSDESKAPI_PAYROLLFLOATACCOUNTSERVICE_H
