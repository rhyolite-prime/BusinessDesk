#include "ScheduledActivityController.h"

#include "domain_services/payroll/PayrollProcessingService.h"

#include <drogon/drogon.h>

#include <cstdlib>
#include <string>

namespace {

drogon::HttpResponsePtr json(int status, const Json::Value &body) {
  auto response = drogon::HttpResponse::newHttpJsonResponse(body);
  response->setStatusCode(static_cast<drogon::HttpStatusCode>(status));
  response->addHeader("Cache-Control", "no-store");
  return response;
}

// Constant-time-ish comparison for the scheduler secret.
bool secretMatches(const std::string &provided, const std::string &expected) {
  if (expected.empty() || provided.size() != expected.size())
    return false;
  unsigned char diff = 0;
  for (std::size_t i = 0; i < expected.size(); ++i)
    diff |= static_cast<unsigned char>(provided[i] ^ expected[i]);
  return diff == 0;
}

} // namespace

drogon::Task<drogon::HttpResponsePtr>
ScheduledActivityController::run(drogon::HttpRequestPtr req) {
  const auto &config = drogon::app().getCustomConfig();
  std::string secret;
  if (config.isMember("QuartzSchedulerApi") &&
      config["QuartzSchedulerApi"].isMember("WebhookSecret"))
    secret = config["QuartzSchedulerApi"]["WebhookSecret"].asString();
  if (const char *env = std::getenv("PAYROLL_SCHEDULER_SECRET");
      env != nullptr && *env != '\0')
    secret = env;
  if (secret.empty()) {
    Json::Value body;
    body["success"] = false;
    body["error"]["code"] = "not_configured";
    body["error"]["message"] =
        "Set QuartzSchedulerApi.WebhookSecret before enabling scheduled runs.";
    co_return json(503, body);
  }

  const auto provided = req->getHeader("X-Scheduler-Key");
  if (!secretMatches(provided, secret)) {
    Json::Value body;
    body["success"] = false;
    body["error"]["code"] = "forbidden";
    body["error"]["message"] = "Invalid scheduler key.";
    co_return json(403, body);
  }

  Json::Value request;
  if (req->getJsonObject())
    request = *req->getJsonObject();
  std::string uniqueId = request.isMember("uniqueId") &&
                                 request["uniqueId"].isString()
                             ? request["uniqueId"].asString()
                             : std::string();
  if (uniqueId.empty() && request.isMember("customData") &&
      request["customData"].isObject() &&
      request["customData"].isMember("uniqueId") &&
      request["customData"]["uniqueId"].isString())
    uniqueId = request["customData"]["uniqueId"].asString();

  if (uniqueId.rfind("payroll-schedule:", 0) == 0) {
    const auto scheduleId = uniqueId.substr(std::string("payroll-schedule:").size());
    const auto result =
        co_await business_desk::domain_services::PayrollProcessingService::
            triggerSchedule(scheduleId, business_desk::utils::AuditIdentity{},
                            "scheduler");
    // The occurrence has already been consumed (next_run_at moved on) and the
    // failure is recorded on the schedule, so always answer 2xx: a scheduler
    // retry would process the same period twice.
    Json::Value body;
    body["success"] = result.success;
    if (!result.success)
      body["error"] = result.error;
    body["result"] = result.result;
    co_return json(200, body);
  }

  if (uniqueId == "payroll-schedules-tick") {
    const auto result =
        co_await business_desk::domain_services::PayrollProcessingService::
            runDueSchedules();
    Json::Value body;
    body["success"] = result.success;
    body["result"] = result.result;
    if (!result.success)
      body["error"] = result.error;
    co_return json(200, body);
  }

  Json::Value body;
  body["success"] = false;
  body["error"]["code"] = "validation_error";
  body["error"]["message"] = "Unknown scheduled activity.";
  co_return json(400, body);
}
