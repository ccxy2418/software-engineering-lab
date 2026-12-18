#pragma once
#include "db.hpp"
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace campus {
struct QuoteDish {
    long long id = 0;
    long long storeId = 0;
    std::string name;
    long long price = 0;
    long long stock = 0;
    bool onSale = false;
};

struct OrderQuoteResult {
    Json items;
    Json lines;
    long long goodsAmount = 0;
    long long fee = 0;
    long long amount = 0;
};

long long integer(const Json &body, const std::string &name, long long min, long long max);
std::string stringField(const Json &body, const std::string &name, size_t max = 200);
bool flag(const Json &body, const std::string &name, bool fallback = false);
long long parseId(const std::string &raw);
Json parseQueryParams(const std::vector<std::pair<std::string, std::string>> &rawParams);
OrderQuoteResult computeOrderQuote(long long storeId, bool storeOpen, long long deliveryFee,
                                   const Json &body,
                                   const std::function<QuoteDish(long long)> &loadDish);
} // namespace campus
