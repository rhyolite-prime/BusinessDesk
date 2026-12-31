//
// Created by Emmanuel Addo-Odame on 15/10/2026.
//

#ifndef BUSINESSDESKAPI_PAYROLLSERVICE_H
#define BUSINESSDESKAPI_PAYROLLSERVICE_H

#include "dto/BaseApiResponse.h"
#include "utils/AuditUtil.h"

#include <drogon/drogon.h>

#include <string>

namespace business_desk::domain_services {

// Payroll setups use cases. One service owns every payroll setup resource:
// employee categories/ranks/statuses, loan types, gratuity, IRS signature,
// tax reliefs, tax tables and their history, allowance/deduction/overtime/
// benefit-in-kind types and rates, salary grades and notches, pay calendars
// and the pay month singleton. It also owns the employee-record resources
// (salary info, days worked, allowances/deductions, benefits in kind, SSNIT,
// overtime, reliefs, loans and approvals, salary advances, repayment
// schedules and amortization, bonus/one-time and one-time deductions), whose
// lists join employee and setup-type names at read time.
class PayrollService {
public:
  // resource: URL segment, e.g. "employee-categories", "allowance-types".
  // action: list | get | create | update | delete | save | restore.
  // unitId: the accounting unit (business) whose setups are read or written.
  // It is checked against the tenant and the signed-in user before use.
  static drogon::Task<dto::BaseApiResponse>
  execute(std::string resource, std::string action, std::string id,
          Json::Value body, utils::AuditIdentity identity, std::string unitId);
};

} // namespace business_desk::domain_services

#endif // BUSINESSDESKAPI_PAYROLLSERVICE_H
