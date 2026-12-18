#pragma once
#include "db.hpp"
#include <string>

namespace campus {
Json one(Db &db, const std::string &sql, const Params &params = {});
void admin(const Json &user);
bool terminal(const Json &b);
void audit(Db &db, const Json &user, const Json &businessId, const std::string &action,
           const std::string &result, long long now);
Json business(Db &db, long long id);
Json task(Db &db, long long id);
void owner(const Json &user, const Json &b);
void merchant(Db &db, const Json &user, const Json &b);
void courier(const Json &user, const Json &t);
Json view(Db &db, long long id);
void canView(Db &db, const Json &user, const Json &b);
void refund(Db &db, const Json &b, const std::string &reason, long long now, bool fail = false);
void settle(Db &db, const Json &b, long long now);
void cancel(Db &db, const Json &b, const std::string &reason, long long now, bool fail = false,
            bool doRefund = true);
void validateAddress(Db &db, const Json &body);
} // namespace campus
