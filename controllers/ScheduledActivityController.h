#pragma once
#include <drogon/HttpController.h>

// Callback used by the external Quartz scheduler (config key
// QuartzSchedulerApi.CallBackUrl). It carries no tenant session, so the shared
// secret in QuartzSchedulerApi.WebhookSecret is the authentication boundary and
// the payload only names a job (customData.uniqueId), never a tenant.
class ScheduledActivityController
    : public drogon::HttpController<ScheduledActivityController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(ScheduledActivityController::run,
                "/api/v1/run-scheduled-activity", drogon::Post);
  METHOD_LIST_END

  drogon::Task<drogon::HttpResponsePtr> run(drogon::HttpRequestPtr req);
};
