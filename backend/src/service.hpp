#pragma once
#include "db.hpp"
#include <functional>

namespace campus {
class Service {
    std::string path_;
    std::function<long long()> clock_;
    Json route(Db &db, const Json &user, const std::string &method, const std::string &path,
               const Json &body, long long now);

  public:
    explicit Service(std::string path, std::function<long long()> clock = unixTime)
        : path_(std::move(path)), clock_(std::move(clock)) {}
    Json request(const std::string &method, const std::string &path, const std::string &token,
                 const std::string &key, const Json &body = Json::object());
    void maintenance();
};
}
