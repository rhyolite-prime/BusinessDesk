#pragma once

#include <filesystem>
#include <string>

namespace business_desk::utils {

// Select the configuration that the running server should actually use. An
// explicit path is useful for containers and deployment secret managers;
// otherwise a local, git-ignored configuration takes precedence over the
// committed example/default configuration.
inline std::string selectConfigFile(const std::string &explicitPath, const char *environmentPath) {
    if (!explicitPath.empty()) return explicitPath;
    if (environmentPath && *environmentPath) return environmentPath;

    for (const char *candidate : {
             "config.local.json", "../config.local.json",
             "config.json", "../config.json"}) {
        if (std::filesystem::exists(candidate)) return candidate;
    }
    return {};
}

} // namespace business_desk::utils
