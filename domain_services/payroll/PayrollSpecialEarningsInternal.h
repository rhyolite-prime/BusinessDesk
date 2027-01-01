#pragma once
#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services::payroll_special {

// Special earnings (migration 069): named earnings with Excel-like formulas
// ("13th Month" = basic salary*2) processed like Process Pay — the engine
// evaluates the formula per employee for a period and writes the values into
// pay_bonus_onetime_allowances, where the monthly run calculates and posts
// them exactly like the legacy MonthlyBonus rows flagged IsSpecialEarning
// (templates/ProcessPayManager.cs, Process13thMonth).
//
// Resources:
//   special-earnings : list / get / create / update / delete / preview / process
bool isSpecialEarningsResource(const std::string &resource);

drogon::Task<dto::BaseApiResponse> execute(const std::string &resource,
                                           const std::string &action,
                                           const std::string &id,
                                           const Json::Value &body,
                                           const utils::AuditIdentity &who,
                                           const std::string &unit);

} // namespace business_desk::domain_services::payroll_special
