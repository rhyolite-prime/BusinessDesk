//
// Created by Emmanuel Addo-Odame on 17/10/2026.
//

#ifndef BUSINESSDESKAPI_ROLEDTO_H
#define BUSINESSDESKAPI_ROLEDTO_H
#include <json/json.h>
#include <string>
#include <vector>

namespace business_desk::dto {

    class RoleDto {

    public:

        RoleDto() = default;

        void fromJson(const Json::Value& json);

        // Getters
        [[nodiscard]] const std::string& getName() const { return name_; }
        [[nodiscard]] const std::string& getDescription() const { return description_; }
        [[nodiscard]] const std::string& getPartnerId() const { return partner_id_; }
        [[nodiscard]] const std::vector<std::string> &getPermissions() const { return permissions_; }
        [[nodiscard]] bool hasName() const { return has_name_; }
        [[nodiscard]] bool hasDescription() const { return has_description_; }
        [[nodiscard]] bool hasPermissions() const { return has_permissions_; }

        // Setters
        void setName(const std::string& name) { name_ = name; has_name_ = true; }
        void setDescription(const std::string& description) { description_ = description; has_description_ = true; }
        void setPartnerId(const std::string& partner_id) { partner_id_ = partner_id; }
        void setPermissions(const std::vector<std::string> &value) { permissions_ = value; has_permissions_ = true; }

    private:

        std::string name_;
        std::string description_;
        std::string partner_id_;
        std::vector<std::string> permissions_;
        bool has_name_ = false;
        bool has_description_ = false;
        bool has_permissions_ = false;

    };

    inline void RoleDto::fromJson(const Json::Value& json) {

        if (json.isMember("name") && !json["name"].isNull()) {
            name_ = json["name"].asString();
            has_name_ = true;
        }

        if (json.isMember("description")) {
            has_description_ = true;
            if (!json["description"].isNull()) {
                description_ = json["description"].asString();
            } else {
                description_.clear();
            }
        }

        if (json.isMember("partnerId") && !json["partnerId"].isNull()) {
            partner_id_ = json["partnerId"].asString();
        }

        if (json.isMember("permissions") && json["permissions"].isArray()) {
            has_permissions_ = true;
            permissions_.clear();
            for (const auto &ip : json["permissions"]) {
                if (ip.isString()) permissions_.push_back(ip.asString());
            }
        }

    }

}
#endif //BUSINESSDESKAPI_ROLEDTO_H
