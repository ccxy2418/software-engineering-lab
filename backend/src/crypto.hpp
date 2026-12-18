#pragma once
#include <cstddef>
#include <string>

namespace campus {
std::string hex(const unsigned char *bytes, size_t n);
std::string randomToken();
std::string sha256(const std::string &value);
std::string passwordHash(const std::string &password, const std::string &salt);
bool constantEqual(const std::string &a, const std::string &b);
long long unixTime();
} // namespace campus
