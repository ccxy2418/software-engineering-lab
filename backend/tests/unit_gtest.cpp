#include "validator.hpp"
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <string>

using namespace campus;

namespace {
template <class Fn>
void expectError(const std::string &expectedCode, int expectedStatus, Fn &&fn) {
    try {
        fn();
        FAIL() << "Expected campus::Error with code " << expectedCode;
    } catch (const Error &e) {
        EXPECT_EQ(e.code, expectedCode);
        EXPECT_EQ(e.status, expectedStatus);
    }
}

std::function<QuoteDish(long long)> makeCatalog() {
    static const std::map<long long, QuoteDish> dishes = {
        {1, QuoteDish{1, 1, "Chicken rice", 1800, 100, true}},
        {2, QuoteDish{2, 1, "Tomato noodles", 1200, 5, true}},
        {3, QuoteDish{3, 1, "Sold out soup", 800, 0, true}},
        {4, QuoteDish{4, 1, "Off sale tea", 500, 50, false}},
        {5, QuoteDish{5, 2, "Other store burger", 2500, 20, true}},
    };
    return [](long long dishId) -> QuoteDish {
        auto it = dishes.find(dishId);
        require(it != dishes.end(), 404, "NOT_FOUND", "Resource not found");
        return it->second;
    };
}
} // namespace

// ============================================================================
// 1. integer() — Equivalence Classes & Boundary Values
// ============================================================================
TEST(ValidatorIntegerTest, ValidBoundariesAndTypicalValues) {
    EXPECT_EQ(integer(Json{{"x", 1}}, "x", 1, 1000), 1);
    EXPECT_EQ(integer(Json{{"x", 500}}, "x", 1, 1000), 500);
    EXPECT_EQ(integer(Json{{"x", 1000}}, "x", 1, 1000), 1000);
    EXPECT_EQ(integer(Json{{"x", 0}}, "x", 0, 10000), 0);
}

TEST(ValidatorIntegerTest, RejectsMissingNonObjectAndWrongTypes) {
    expectError("INVALID_FIELD", 400, [&] { integer(Json::array(), "x", 1, 10); });
    expectError("INVALID_FIELD", 400, [&] { integer(Json::object(), "x", 1, 10); });
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", 1.5}}, "x", 1, 10); });
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", "5"}}, "x", 1, 10); });
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", true}}, "x", 0, 1); });
}

TEST(ValidatorIntegerTest, RejectsOutOfRangeAndUnsignedOverflow) {
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", 0}}, "x", 1, 1000); });
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", 1001}}, "x", 1, 1000); });
    unsigned long long tooLarge =
        static_cast<unsigned long long>(std::numeric_limits<long long>::max()) + 1ULL;
    expectError("INVALID_FIELD", 400, [&] { integer(Json{{"x", tooLarge}}, "x", 0, 1000000); });
}

// ============================================================================
// 2. stringField() & flag() — Equivalence Classes & Boundaries
// ============================================================================
TEST(ValidatorStringFieldTest, ValidNormalAndMaxLength) {
    EXPECT_EQ(stringField(Json{{"s", "Dorm 101"}}, "s", 200), "Dorm 101");
    std::string exactMax(20, 'a');
    EXPECT_EQ(stringField(Json{{"s", exactMax}}, "s", 20), exactMax);
}

TEST(ValidatorStringFieldTest, RejectsInvalidTypeEmptyBlankTooLongAndNulByte) {
    expectError("INVALID_FIELD", 400, [&] { stringField(Json::object(), "s", 10); });
    expectError("INVALID_FIELD", 400, [&] { stringField(Json{{"s", 123}}, "s", 10); });
    expectError("INVALID_FIELD", 400, [&] { stringField(Json{{"s", ""}}, "s", 10); });
    expectError("INVALID_FIELD", 400, [&] { stringField(Json{{"s", "   \t\r\n"}}, "s", 10); });
    expectError("INVALID_FIELD", 400, [&] { stringField(Json{{"s", "123456"}}, "s", 5); });
    std::string withNul("ab\0cd", 5);
    expectError("INVALID_FIELD", 400, [&] { stringField(Json{{"s", withNul}}, "s", 10); });
}

TEST(ValidatorFlagTest, HandlesMissingFallbackTrueFalseAndTypeError) {
    EXPECT_FALSE(flag(Json::object(), "open", false));
    EXPECT_TRUE(flag(Json::object(), "open", true));
    EXPECT_TRUE(flag(Json::array(), "open", true));
    EXPECT_TRUE(flag(Json{{"open", true}}, "open", false));
    EXPECT_FALSE(flag(Json{{"open", false}}, "open", true));
    expectError("INVALID_FIELD", 400, [&] { flag(Json{{"open", 1}}, "open", false); });
}

// ============================================================================
// 3. parseId() — Regression for CWE-20 / CWE-755 Path ID Overflow Fix
// ============================================================================
TEST(ValidatorParseIdTest, ValidPositiveBoundaries) {
    EXPECT_EQ(parseId("1"), 1);
    EXPECT_EQ(parseId("42"), 42);
    EXPECT_EQ(parseId("999999999999999999"), 999999999999999999LL); // 18 digits (upper bound)
}

TEST(ValidatorParseIdTest, RejectsZeroEmptyNonDigitAndOverflowLength) {
    expectError("INVALID_ID", 400, [&] { parseId(""); });
    expectError("INVALID_ID", 400, [&] { parseId("0"); });
    expectError("INVALID_ID", 400, [&] { parseId("000"); });
    expectError("INVALID_ID", 400, [&] { parseId("-1"); });
    expectError("INVALID_ID", 400, [&] { parseId("12a3"); });
    expectError("INVALID_ID", 400, [&] { parseId("1000000000000000000"); });        // 19 digits
    expectError("INVALID_ID", 400, [&] { parseId("99999999999999999999999999"); }); // > LLONG_MAX
}

// ============================================================================
// 4. parseQueryParams() — HTTP GET Query Validation
// ============================================================================
TEST(ValidatorQueryParamsTest, ParsesMixedNumericAndTextParameters) {
    auto out = parseQueryParams({{"store_id", "1"},
                                 {"price_min", "0"},
                                 {"price_max", "9999999999"},
                                 {"keyword", "Rice"}});
    EXPECT_EQ(out["store_id"], 1);
    EXPECT_EQ(out["price_min"], 0);
    EXPECT_EQ(out["price_max"], 9999999999LL);
    EXPECT_EQ(out["keyword"], "Rice");
}

TEST(ValidatorQueryParamsTest, RejectsDuplicateAndMalformedNumericParameters) {
    expectError("DUPLICATE_PARAMETER", 400,
                [&] { parseQueryParams({{"store_id", "1"}, {"store_id", "2"}}); });
    expectError("INVALID_PARAMETER", 400, [&] { parseQueryParams({{"price_min", "-10"}}); });
    expectError("INVALID_PARAMETER", 400, [&] { parseQueryParams({{"price_max", "12abc"}}); });
    expectError("INVALID_PARAMETER", 400,
                [&] { parseQueryParams({{"offset", "12345678901"}}); }); // 11 digits (>10)
}

// ============================================================================
// 5. computeOrderQuote() — Core Sub-Feature (Equivalence + Boundary + White-Box)
// ============================================================================
TEST(OrderQuoteUnitTest, ValidSingleAndMultipleItemsCalculation) {
    Json body = {{"expected_delivery_fee", 200},
                 {"items",
                  Json::array({{{"dish_id", 1}, {"quantity", 2}, {"expected_price", 1800}},
                               {{"dish_id", 2}, {"quantity", 5}, {"expected_price", 1200}}})}};
    auto res = computeOrderQuote(1, true, 200, body, makeCatalog());
    EXPECT_EQ(res.fee, 200);
    EXPECT_EQ(res.goodsAmount, 2 * 1800 + 5 * 1200); // 9600
    EXPECT_EQ(res.amount, 9800);
    ASSERT_EQ(res.lines.size(), 2u);
    EXPECT_EQ(res.lines[0]["subtotal"], 3600);
    EXPECT_EQ(res.lines[1]["subtotal"], 6000);
}

TEST(OrderQuoteUnitTest, ValidZeroDeliveryFeeAndExactStockBoundary) {
    Json body = {{"expected_delivery_fee", 0},
                 {"items", Json::array({{{"dish_id", 2}, {"quantity", 5}, {"expected_price", 1200}}})}};
    auto res = computeOrderQuote(1, true, 0, body, makeCatalog());
    EXPECT_EQ(res.fee, 0);
    EXPECT_EQ(res.goodsAmount, 6000);
    EXPECT_EQ(res.amount, 6000);
}

TEST(OrderQuoteUnitTest, ValidMax100DistinctItemsBoundary) {
    Json items = Json::array();
    for (int i = 1; i <= 100; ++i) {
        items.push_back({{"dish_id", i}, {"quantity", 1}, {"expected_price", 100}});
    }
    Json body = {{"expected_delivery_fee", 10000}, {"items", items}};
    auto res = computeOrderQuote(1, true, 10000, body, [](long long id) {
        return QuoteDish{id, 1, "Dish", 100, 10, true};
    });
    EXPECT_EQ(res.lines.size(), 100u);
    EXPECT_EQ(res.goodsAmount, 10000);
    EXPECT_EQ(res.amount, 20000);
}

TEST(OrderQuoteUnitTest, RejectsStoreClosed) {
    Json body = {{"expected_delivery_fee", 200},
                 {"items", Json::array({{{"dish_id", 1}, {"quantity", 1}, {"expected_price", 1800}}})}};
    expectError("STORE_CLOSED", 409, [&] { computeOrderQuote(1, false, 200, body, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsInvalidItemsEmptyMissingOrOver100) {
    expectError("INVALID_ITEMS", 400, [&] {
        computeOrderQuote(1, true, 200, Json{{"expected_delivery_fee", 200}}, makeCatalog());
    });
    expectError("INVALID_ITEMS", 400, [&] {
        computeOrderQuote(1, true, 200,
                          Json{{"expected_delivery_fee", 200}, {"items", Json::array()}},
                          makeCatalog());
    });
    expectError("INVALID_ITEMS", 400, [&] {
        computeOrderQuote(1, true, 200, Json{{"expected_delivery_fee", 200}, {"items", "bad"}},
                          makeCatalog());
    });

    Json tooMany = Json::array();
    for (int i = 1; i <= 101; ++i) {
        tooMany.push_back({{"dish_id", i}, {"quantity", 1}, {"expected_price", 100}});
    }
    expectError("INVALID_ITEMS", 400, [&] {
        computeOrderQuote(1, true, 200,
                          Json{{"expected_delivery_fee", 200}, {"items", tooMany}}, makeCatalog());
    });
}

TEST(OrderQuoteUnitTest, RejectsDeliveryFeeMismatch) {
    Json body = {{"expected_delivery_fee", 100},
                 {"items", Json::array({{{"dish_id", 1}, {"quantity", 1}, {"expected_price", 1800}}})}};
    expectError("PRICE_CHANGED", 409, [&] { computeOrderQuote(1, true, 200, body, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsDuplicateDishEntry) {
    Json body = {{"expected_delivery_fee", 200},
                 {"items",
                  Json::array({{{"dish_id", 1}, {"quantity", 1}, {"expected_price", 1800}},
                               {{"dish_id", 1}, {"quantity", 2}, {"expected_price", 1800}}})}};
    expectError("DUPLICATE_ITEM", 400, [&] { computeOrderQuote(1, true, 200, body, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsCrossStoreDish) {
    Json body = {{"expected_delivery_fee", 200},
                 {"items", Json::array({{{"dish_id", 5}, {"quantity", 1}, {"expected_price", 2500}}})}};
    expectError("CROSS_STORE", 400, [&] { computeOrderQuote(1, true, 200, body, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsOffSaleAndInsufficientStock) {
    // Dish 4: onSale == false
    Json offSale = {{"expected_delivery_fee", 200},
                    {"items", Json::array({{{"dish_id", 4}, {"quantity", 1}, {"expected_price", 500}}})}};
    expectError("OUT_OF_STOCK", 409,
                [&] { computeOrderQuote(1, true, 200, offSale, makeCatalog()); });

    // Dish 2: stock == 5, request quantity == 6 (boundary + 1)
    Json overStock = {{"expected_delivery_fee", 200},
                      {"items", Json::array({{{"dish_id", 2}, {"quantity", 6}, {"expected_price", 1200}}})}};
    expectError("OUT_OF_STOCK", 409,
                [&] { computeOrderQuote(1, true, 200, overStock, makeCatalog()); });

    // Dish 3: stock == 0
    Json zeroStock = {{"expected_delivery_fee", 200},
                      {"items", Json::array({{{"dish_id", 3}, {"quantity", 1}, {"expected_price", 800}}})}};
    expectError("OUT_OF_STOCK", 409,
                [&] { computeOrderQuote(1, true, 200, zeroStock, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsDishPriceChangedAndNonExistentDish) {
    Json priceMismatch = {
        {"expected_delivery_fee", 200},
        {"items", Json::array({{{"dish_id", 1}, {"quantity", 1}, {"expected_price", 1700}}})}};
    expectError("PRICE_CHANGED", 409,
                [&] { computeOrderQuote(1, true, 200, priceMismatch, makeCatalog()); });

    Json missingDish = {
        {"expected_delivery_fee", 200},
        {"items", Json::array({{{"dish_id", 999}, {"quantity", 1}, {"expected_price", 100}}})}};
    expectError("NOT_FOUND", 404,
                [&] { computeOrderQuote(1, true, 200, missingDish, makeCatalog()); });
}

TEST(OrderQuoteUnitTest, RejectsInvalidQuantityBoundaries) {
    Json qtyZero = {{"expected_delivery_fee", 200},
                    {"items", Json::array({{{"dish_id", 1}, {"quantity", 0}, {"expected_price", 1800}}})}};
    expectError("INVALID_FIELD", 400,
                [&] { computeOrderQuote(1, true, 200, qtyZero, makeCatalog()); });

    Json qtyOver = {{"expected_delivery_fee", 200},
                    {"items", Json::array({{{"dish_id", 1}, {"quantity", 1001}, {"expected_price", 1800}}})}};
    expectError("INVALID_FIELD", 400,
                [&] { computeOrderQuote(1, true, 200, qtyOver, makeCatalog()); });
}
