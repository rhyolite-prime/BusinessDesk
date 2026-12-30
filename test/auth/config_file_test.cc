#include "utils/ConfigFile.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    const auto originalDirectory = fs::current_path();
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto testDirectory = fs::temp_directory_path() /
        ("businessdesk-config-test-" + std::to_string(suffix));
    fs::create_directories(testDirectory);

    try {
        fs::current_path(testDirectory);
        std::ofstream("config.json") << "{}";
        std::ofstream("config.local.json") << "{}";

        check(business_desk::utils::selectConfigFile("", "") == "config.local.json",
              "local configuration must override the committed configuration");
        check(business_desk::utils::selectConfigFile("explicit.json", "") == "explicit.json",
              "explicit command-line configuration must win");
        check(business_desk::utils::selectConfigFile("", "environment.json") == "environment.json",
              "environment configuration must win over discovery");
        check(business_desk::utils::selectConfigFile("explicit.json", "environment.json") == "explicit.json",
              "command-line configuration must win over environment");

        fs::remove("config.local.json");
        check(business_desk::utils::selectConfigFile("", "") == "config.json",
              "committed configuration remains a fallback");
        fs::remove("config.json");
        check(business_desk::utils::selectConfigFile("", "").empty(),
              "missing configuration is reported to the caller");
    } catch (...) {
        fs::current_path(originalDirectory);
        fs::remove_all(testDirectory);
        throw;
    }

    fs::current_path(originalDirectory);
    fs::remove_all(testDirectory);
    std::cout << "5 configuration-selection checks passed\n";
    return 0;
}
