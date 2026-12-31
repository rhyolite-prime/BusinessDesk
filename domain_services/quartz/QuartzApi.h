//
// Created by Emmanuel Addo-Odame on 31/12/2026.
//

#ifndef BUSINESSDESKAPI_QUARTZAPI_H
#define BUSINESSDESKAPI_QUARTZAPI_H

#include "dto/QuartzJobDto.h"
#include <drogon/drogon.h>

namespace business_desk::services {

    class QuartzApi {
    public:
        drogon::Task<bool> scheduleJob(const dto::QuartzJobDto &dto);
    };

}
#endif //BUSINESSDESKAPI_QUARTZAPI_H
