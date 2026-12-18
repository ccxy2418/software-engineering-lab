#include "validator.hpp"
#include <iostream>
#include <iterator>
#include <map>
#include <regex>
#include <string>
#include <utility>
#include <vector>

using namespace campus;

namespace {
std::function<QuoteDish(long long)> mockCatalog() {
    static const std::map<long long, QuoteDish> dishes = {
        {1, QuoteDish{1, 1, "Chicken rice", 1800, 100, true}},
        {2, QuoteDish{2, 1, "Tomato noodles", 1200, 50, true}},
    };
    return [](long long dishId) -> QuoteDish {
        auto it = dishes.find(dishId);
        require(it != dishes.end(), 404, "NOT_FOUND", "Resource not found");
        return it->second;
    };
}

// Mirrors the exact Lab 3 baseline route ID extraction (backend/src/service.cpp:518-519)
// vs. the Lab 4 fixed parseId() helper (backend/src/validator.cpp).
long long extractBusinessId(const std::string &path) {
    static const std::regex routeRegex("/api/(orders|errands)/([0-9]+)(?:/([a-z-]+))?");
    std::smatch match;
    if (!std::regex_match(path, match, routeRegex))
        return -1;
#ifdef FUZZ_PREFIX_BASELINE
    // Original Lab 3 code: unbounded [0-9]+ passed straight to std::stoll()
    // Throws uncaught std::out_of_range (SIGABRT) when numeric ID > LLONG_MAX!
    return std::stoll(match[2].str());
#else
    // Lab 4 fixed code: bounded parseId() throws campus::Error(400, "INVALID_ID", ...)
    return parseId(match[2].str());
#endif
}

std::vector<std::pair<std::string, std::string>> splitQuery(const std::string &query) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        std::string pair =
            (amp == std::string::npos) ? query.substr(pos) : query.substr(pos, amp - pos);
        if (!pair.empty()) {
            size_t eq = pair.find('=');
            if (eq == std::string::npos)
                out.emplace_back(pair, "");
            else
                out.emplace_back(pair.substr(0, eq), pair.substr(eq + 1));
        }
        if (amp == std::string::npos)
            break;
        pos = amp + 1;
    }
    return out;
}
} // namespace

int main() {
    std::string raw((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    if (raw.empty() || raw.size() > 65536)
        return 0;

    size_t nl = raw.find('\n');
    std::string firstLine = (nl == std::string::npos) ? raw : raw.substr(0, nl);
    std::string payload = (nl == std::string::npos) ? "" : raw.substr(nl + 1);

    // Strip optional CR from CRLF line endings
    if (!firstLine.empty() && firstLine.back() == '\r')
        firstLine.pop_back();

    try {
        // 1. Exercise route ID extraction (where pre-fix service.cpp:519 crashes on >19-digit IDs)
        size_t qmark = firstLine.find('?');
        std::string path = (qmark == std::string::npos) ? firstLine : firstLine.substr(0, qmark);
        std::string query = (qmark == std::string::npos) ? "" : firstLine.substr(qmark + 1);

        (void)extractBusinessId(path);

        // 2. Exercise HTTP GET query parameter parsing
        if (!query.empty()) {
            (void)parseQueryParams(splitQuery(query));
        }

        // 3. Exercise JSON order quote validation & calculation
        if (!payload.empty()) {
            Json body = Json::parse(payload);
            if (body.is_object()) {
                (void)computeOrderQuote(1, true, 200, body, mockCatalog());
            }
        }
    } catch (const campus::Error &) {
        // Expected domain validation error (HTTP 4xx)
        return 0;
    } catch (const campus::Json::exception &) {
        // Expected JSON syntax/type error (HTTP 400)
        return 0;
    }
    // Note: Uncaught std::out_of_range / std::exception is intentionally NOT swallowed here,
    // matching Service::request() where std::stoll overflow escapes domain error handling!
    return 0;
}
