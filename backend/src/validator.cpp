#include "validator.hpp"
#include <algorithm>
#include <limits>
#include <regex>
#include <set>

namespace campus {
long long integer(const Json &body, const std::string &name, long long min, long long max) {
    require(body.is_object() && body.contains(name) && body[name].is_number_integer(), 400,
            "INVALID_FIELD", name + " must be an integer");
    if (body[name].is_number_unsigned()) {
        require(body[name].get<unsigned long long>() <=
                    static_cast<unsigned long long>(std::numeric_limits<long long>::max()),
                400, "INVALID_FIELD", name + " out of range");
    }
    long long result = body[name].get<long long>();
    require(result >= min && result <= max, 400, "INVALID_FIELD", name + " out of range");
    return result;
}

std::string stringField(const Json &body, const std::string &name, size_t max) {
    require(body.is_object() && body.contains(name) && body[name].is_string(), 400, "INVALID_FIELD",
            name + " must be text");
    auto result = body[name].get<std::string>();
    require(!result.empty() && result.size() <= max && result.find('\0') == std::string::npos, 400,
            "INVALID_FIELD", name + " empty or too long");
    require(result.find_first_not_of(" \t\r\n") != std::string::npos, 400, "INVALID_FIELD",
            name + " must not be blank");
    return result;
}

bool flag(const Json &body, const std::string &name, bool fallback) {
    if (!body.is_object() || !body.contains(name))
        return fallback;
    require(body[name].is_boolean(), 400, "INVALID_FIELD", name + " must be boolean");
    return body[name].get<bool>();
}

long long parseId(const std::string &raw) {
    require(!raw.empty() && raw.size() <= 18, 400, "INVALID_ID", "Resource ID out of range");
    for (char ch : raw) {
        require(ch >= '0' && ch <= '9', 400, "INVALID_ID", "Resource ID must be numeric");
    }
    long long id = 0;
    try {
        id = std::stoll(raw);
    } catch (const std::exception &) {
        throw Error(400, "INVALID_ID", "Resource ID out of range");
    }
    require(id >= 1, 400, "INVALID_ID", "Resource ID must be positive");
    return id;
}

Json parseQueryParams(const std::vector<std::pair<std::string, std::string>> &rawParams) {
    static const std::set<std::string> numeric = {"store_id", "price_min", "price_max",
                                                  "on_sale",  "open",      "offset",
                                                  "area_id",  "fee_min",   "fee_max"};
    static const std::regex numericPattern("[0-9]{1,10}");
    Json input = Json::object();
    for (const auto &parameter : rawParams) {
        require(!input.contains(parameter.first), 400, "DUPLICATE_PARAMETER",
                "Duplicate query parameter");
        if (numeric.count(parameter.first)) {
            require(std::regex_match(parameter.second, numericPattern), 400, "INVALID_PARAMETER",
                    "Integer query parameter required");
            input[parameter.first] = std::stoll(parameter.second);
        } else {
            input[parameter.first] = parameter.second;
        }
    }
    return input;
}

OrderQuoteResult computeOrderQuote(long long storeId, bool storeOpen, long long deliveryFee,
                                   const Json &body,
                                   const std::function<QuoteDish(long long)> &loadDish) {
    require(storeOpen, 409, "STORE_CLOSED", "Store closed");
    require(body.is_object() && body.contains("items") && body["items"].is_array() &&
                !body["items"].empty() && body["items"].size() <= 100,
            400, "INVALID_ITEMS", "1-100 order items required");
    require(integer(body, "expected_delivery_fee", 0, 10000) == deliveryFee, 409, "PRICE_CHANGED",
            "Delivery fee changed; confirm latest quote");

    Json items = Json::array();
    Json lines = Json::array();
    std::set<long long> seen;
    long long amount = deliveryFee;

    for (const auto &item : body["items"]) {
        auto id = integer(item, "dish_id", 1, 1000000000);
        auto qty = integer(item, "quantity", 1, 1000);
        require(seen.insert(id).second, 400, "DUPLICATE_ITEM", "Merge duplicate dish entries");
        QuoteDish dish = loadDish(id);
        require(dish.storeId == storeId, 400, "CROSS_STORE", "One store per order");
        require(dish.onSale && dish.stock >= qty, 409, "OUT_OF_STOCK",
                "Dish unavailable or insufficient stock");
        require(integer(item, "expected_price", 1, 1000000) == dish.price, 409, "PRICE_CHANGED",
                "Dish price changed; confirm latest quote");

        long long subtotal = dish.price * qty;
        items.push_back({{"id", dish.id},
                         {"name", dish.name},
                         {"price", dish.price},
                         {"quantity", qty}});
        lines.push_back({{"dish_id", dish.id},
                         {"name", dish.name},
                         {"price", dish.price},
                         {"quantity", qty},
                         {"subtotal", subtotal}});
        amount += subtotal;
    }

    return OrderQuoteResult{std::move(items), std::move(lines), amount - deliveryFee, deliveryFee,
                            amount};
}
} // namespace campus
