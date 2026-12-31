#pragma once
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services::payroll_increments {

// Resources backed by migration 066 (salary increments):
//   salary-increment-candidates : read-only employee preview scope
//   salary-increment-batches    : read-only posted increment batches
//   salary-increment-history    : read-only per-employee increment history
//   salary-increments           : POST processes and posts an increment batch
bool isIncrementResource(const std::string &resource);

drogon::Task<dto::BaseApiResponse> execute(const std::string &resource,
                                           const std::string &action,
                                           const std::string &id,
                                           const Json::Value &body,
                                           const utils::AuditIdentity &who,
                                           const std::string &unit);

} // namespace business_desk::domain_services::payroll_increments
