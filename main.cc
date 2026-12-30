#include <drogon/drogon.h>
#include "utils/ConfigFile.h"
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char *argv[]) {
    const std::string explicitPath = argc > 1 && argv[1] ? argv[1] : "";
    const char *environmentPath = std::getenv("BUSINESSDESK_CONFIG");
    const auto configPath = business_desk::utils::selectConfigFile(explicitPath, environmentPath);
    const bool hasExplicitPath = !explicitPath.empty() || (environmentPath && *environmentPath);

    if (hasExplicitPath && (configPath.empty() || !std::filesystem::exists(configPath))) {
        std::cerr << "Drogon config not found: " << configPath << std::endl;
        return 2;
    }
    if (configPath.empty()) {
        std::cerr << "Warning: Could not find config.json or config.local.json" << std::endl;
    } else {
        try {
            drogon::app().loadConfigFile(configPath);
        } catch (const std::exception &error) {
            std::cerr << "BusinessDesk API failed to load config " << configPath
                      << ": " << error.what() << std::endl;
            return 1;
        }
    }

    drogon::app().registerPostHandlingAdvice(
      [](const drogon::HttpRequestPtr &req,
         const drogon::HttpResponsePtr &resp) {
        // Array of allowed origins
        const std::vector<std::string> allowedOrigins = {
            "http://localhost:5005",
            "https://erp.rhyoliteprime.com"
        };

        auto origin = req->getHeader("Origin");

        if (std::find(allowedOrigins.begin(), allowedOrigins.end(), origin) != allowedOrigins.end()) {
          resp->addHeader("Access-Control-Allow-Origin", origin);
          resp->addHeader("Access-Control-Allow-Credentials", "true");
        }

        // Add CORS headers to every response
        resp->addHeader("Access-Control-Allow-Methods",
                        "GET, POST, PUT, DELETE, OPTIONS");
        resp->addHeader("Access-Control-Allow-Headers",
                        "Content-Type, Authorization, Referer, User-Agent, "
                        "Accept, X-Requested-With, Origin");
      });

    drogon::app().run();
    return 0;
}
