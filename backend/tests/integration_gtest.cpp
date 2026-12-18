#include "crypto.hpp"
#include "db.hpp"
#include "order_ops.hpp"
#include "service.hpp"
#include "validator.hpp"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

using namespace campus;

namespace {
class TempDbGuard {
    std::string path_;

  public:
    explicit TempDbGuard(const std::string &prefix)
        : path_(prefix + "-" + randomToken().substr(0, 12) + ".db") {}
    const std::string &path() const { return path_; }
    ~TempDbGuard() {
        std::remove(path_.c_str());
        std::remove((path_ + "-wal").c_str());
        std::remove((path_ + "-shm").c_str());
    }
};

template <class Fn>
void expectErrorCode(const std::string &expectedCode, Fn &&fn) {
    try {
        fn();
        FAIL() << "Expected error code: " << expectedCode;
    } catch (const Error &e) {
        EXPECT_EQ(e.code, expectedCode);
    }
}
} // namespace

// ============================================================================
// Bottom-Up Incremental Integration Testing across 5 Core Modules:
//   M1: crypto    (SHA-256, PBKDF2-HMAC-SHA256, CSPRNG, constant-time compare)
//   M2: db        (SQLite RAII connection, Transaction rollback, schema init)
//   M3: validator (Input validation, parseId, parseQueryParams, computeOrderQuote)
//   M4: order_ops (Authorization guards, cancel/refund/settle mutual exclusion)
//   M5: service   (Full Service::request / route / maintenance with Clock Stub)
// ============================================================================

// Stage 1: M1 (crypto) standalone driver
TEST(BottomUpIntegration, Stage1_CryptoModule) {
    std::string t1 = randomToken();
    std::string t2 = randomToken();
    EXPECT_EQ(t1.size(), 64u);
    EXPECT_EQ(t2.size(), 64u);
    EXPECT_NE(t1, t2);

    // SHA-256 known test vector for "abc"
    EXPECT_EQ(sha256("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    std::string h1 = passwordHash("Demo12345!", "fixed-salt");
    std::string h2 = passwordHash("Demo12345!", "fixed-salt");
    std::string h3 = passwordHash("Wrong12345!", "fixed-salt");
    EXPECT_EQ(h1.size(), 64u);
    EXPECT_TRUE(constantEqual(h1, h2));
    EXPECT_FALSE(constantEqual(h1, h3));
    EXPECT_FALSE(constantEqual(h1, "short"));
}

// Stage 2: M1 (crypto) + M2 (db) — Schema init, Transaction rollback, CWE-401/CWE-476 fix regression
TEST(BottomUpIntegration, Stage2_CryptoAndDbModule) {
    TempDbGuard dbGuard("int-stage2");
    initialize(dbGuard.path(), true);

    Db db(dbGuard.path());
    auto users = db.query("SELECT id,username,admin FROM users ORDER BY id");
    ASSERT_EQ(users.size(), 6u);
    EXPECT_EQ(users[0]["username"], "customer");
    EXPECT_EQ(users[5]["admin"], 1);

    // Verify RAII Transaction rolls back uncommitted write
    {
        Transaction tx(db);
        db.exec("INSERT INTO areas(name) VALUES(?)", {"Transient Area"});
        // tx destroyed without commit() -> automatic ROLLBACK
    }
    EXPECT_TRUE(db.query("SELECT id FROM areas WHERE name='Transient Area'").empty());

    // Regression for Fix #1 (CWE-401): opening a corrupted non-DB file triggers exception
    // inside Db::Db on PRAGMA foreign_keys=ON; handle must be safely closed so file can be removed.
    std::string corruptPath = "corrupt-" + randomToken().substr(0, 8) + ".db";
    {
        std::ofstream out(corruptPath, std::ios::binary);
        out << "NOT_A_VALID_SQLITE_DATABASE_HEADER_CONTENT_1234567890";
    }
    EXPECT_THROW({ Db badDb(corruptPath); }, std::runtime_error);
    EXPECT_EQ(std::remove(corruptPath.c_str()), 0)
        << "SQLite handle was leaked and kept the corrupt file locked on Windows";
}

// Stage 3: M1 + M2 + M3 (validator) — DB-backed Order Quote + Query/ID Parsing
TEST(BottomUpIntegration, Stage3_DbAndValidatorModule) {
    TempDbGuard dbGuard("int-stage3");
    initialize(dbGuard.path(), true);
    Db db(dbGuard.path());

    // Simulate HTTP query parsing -> DB lookup
    auto queryInput = parseQueryParams({{"store_id", "1"}, {"price_min", "1000"}, {"price_max", "2000"}});
    auto rows = db.query("SELECT * FROM dishes WHERE store_id=? AND price>=? AND price<=? ORDER BY id",
                         {queryInput["store_id"], queryInput["price_min"], queryInput["price_max"]});
    ASSERT_EQ(rows.size(), 2u);

    auto store = db.query("SELECT * FROM stores WHERE id=?", {parseId("1")})[0];
    Json orderReq = {
        {"expected_delivery_fee", 200},
        {"items", Json::array({{{"dish_id", 1}, {"quantity", 2}, {"expected_price", 1800}},
                               {{"dish_id", 2}, {"quantity", 1}, {"expected_price", 1200}}})}};
    auto quote = computeOrderQuote(
        store["id"].get<long long>(), store["open"] == 1, store["delivery_fee"].get<long long>(),
        orderReq, [&](long long dishId) {
            auto d = one(db, "SELECT * FROM dishes WHERE id=?", {dishId});
            return QuoteDish{d["id"].get<long long>(), d["store_id"].get<long long>(),
                             d["name"].get<std::string>(), d["price"].get<long long>(),
                             d["stock"].get<long long>(), d["on_sale"] == 1};
        });
    EXPECT_EQ(quote.goodsAmount, 4800);
    EXPECT_EQ(quote.fee, 200);
    EXPECT_EQ(quote.amount, 5000);
}

// Stage 4: M1 + M2 + M3 + M4 (order_ops) — Address guard, cancel restock, refund/settle mutual exclusion
TEST(BottomUpIntegration, Stage4_WithOrderOpsModule) {
    TempDbGuard dbGuard("int-stage4");
    initialize(dbGuard.path(), true);
    Db db(dbGuard.path());

    validateAddress(db, Json{{"area_id", 1}, {"address", "North Dorm 302"}});
    expectErrorCode("OUTSIDE_DELIVERY_AREA",
                    [&] { validateAddress(db, Json{{"area_id", 99}, {"address", "Outside"}}); });

    // Create an unmade order + payment directly and exercise cancel() + restock + refund
    const long long now = 1800000000;
    {
        Transaction tx(db);
        db.exec("UPDATE dishes SET stock=stock-3 WHERE id=1");
        db.exec("INSERT INTO businesses(kind,owner_id,store_id,state,amount,fee,address,area_id,created_at) "
                "VALUES('order',1,1,'pending_accept',5600,200,'Dorm 302',1,?)",
                {now});
        long long bid = db.insertId();
        db.exec("INSERT INTO order_items(business_id,dish_id,name,price,quantity) "
                "VALUES(?,1,'Chicken rice',1800,3)",
                {bid});
        db.exec("INSERT INTO payments(business_id,amount,paid_at) VALUES(?,5600,?)", {bid, now});
        db.exec("INSERT INTO tasks(business_id,courier_id,state) VALUES(?,4,'claimed')", {bid});

        auto b = business(db, bid);
        cancel(db, b, "merchant_rejected", now);
        // Stock restored from 97 back to 100
        EXPECT_EQ(one(db, "SELECT stock FROM dishes WHERE id=1")["stock"], 100);
        // Refund recorded -> settle() must be rejected due to mutual exclusion
        auto updated = view(db, bid);
        EXPECT_EQ(updated["state"], "cancelled");
        EXPECT_EQ(updated["refund"]["state"], "refunded");
        expectErrorCode("REFUND_EXISTS", [&] { settle(db, updated, now); });
        tx.commit();
    }
}

// Stage 5: Full 5-Module Integration (M1..M5 Service) with Controllable Clock Stub & Regression Checks
TEST(BottomUpIntegration, Stage5_FullServiceAndFixRegressions) {
    TempDbGuard dbGuard("int-stage5");
    initialize(dbGuard.path(), true);

    // Stub module: deterministic controllable clock
    std::atomic<long long> fakeClock{1800000000};
    Service service(dbGuard.path(), [&] { return fakeClock.load(); });

    // Seed a second administrator so we can verify multi-admin exception handoff (Fix #4)
    {
        Db db(dbGuard.path());
        std::string salt = randomToken();
        db.exec("INSERT INTO users(username,salt,password_hash,merchant,admin,qualification) "
                "VALUES('admin2',?,?,0,1,'none')",
                {salt, passwordHash("Demo12345!", salt)});
    }

    auto login = [&](const std::string &u) {
        return service
            .request("POST", "/api/auth/login", "", "",
                     {{"username", u}, {"password", "Demo12345!"}})["token"]
            .get<std::string>();
    };
    auto customer = login("customer");
    auto merchant = login("merchant");
    auto courier = login("courier");
    auto admin1 = login("admin");
    auto admin2 = login("admin2");

    int seq = 0;
    auto post = [&](const std::string &tok, const std::string &path, Json body = Json::object()) {
        return service.request("POST", path, tok, "int-" + std::to_string(++seq), body);
    };
    auto get = [&](const std::string &tok, const std::string &path) {
        return service.request("GET", path, tok, "");
    };

    // Regression for Fix #3 (CWE-20): overlong numeric path ID returns 400 INVALID_ID (not 500)
    expectErrorCode("INVALID_ID",
                    [&] { get(customer, "/api/orders/99999999999999999999999999"); });
    expectErrorCode("INVALID_ID",
                    [&] { post(merchant, "/api/dishes/99999999999999999999999999", {{"stock", 10}}); });

    // Create, pay, accept, claim an ordinary order
    Json orderBody = {
        {"store_id", 1},
        {"area_id", 1},
        {"address", "North Dorm 202"},
        {"expected_delivery_fee", 200},
        {"items", Json::array({{{"dish_id", 1}, {"quantity", 1}, {"expected_price", 1800}}})}};
    auto order = post(customer, "/api/orders", orderBody);
    std::string orderUrl = "/api/orders/" + std::to_string(order["id"].get<long long>());
    post(customer, orderUrl + "/pay");
    post(merchant, orderUrl + "/accept");
    post(courier, orderUrl + "/claim");

    // Regression for Fix #6 (CWE-840): decide-cancel without explicit boolean `approve` -> 400
    post(customer, orderUrl + "/cancel", {{"reason", "Need to change item"}});
    expectErrorCode("INVALID_FIELD", [&] {
        post(merchant, orderUrl + "/decide-cancel", {{"reason", "Forgot approve field"}});
    });
    // Explicitly reject cancel so order stays in `preparing`
    auto afterReject = post(merchant, orderUrl + "/decide-cancel",
                            {{"approve", false}, {"reason", "Already cooking"}});
    EXPECT_EQ(afterReject["cancel_pending"], 0);
    EXPECT_EQ(afterReject["state"], "preparing");

    // Regression for Fix #4 (CWE-372): exception -> admin1 assigns -> resume -> 2nd exception -> admin2 assigns!
    post(courier, orderUrl + "/exception", {{"reason", "Temporary road block"}});
    post(admin1, orderUrl + "/assign-exception");
    auto resumed = post(admin1, orderUrl + "/resolve",
                        {{"decision", "resume"},
                         {"reason", "Road cleared"},
                         {"responsibility", "none"}});
    EXPECT_EQ(resumed["state"], "preparing");
    EXPECT_TRUE(resumed["exception_admin"].is_null());

    // Second exception happens later; admin2 MUST be able to claim ownership cleanly
    post(courier, orderUrl + "/exception", {{"reason", "Meal spilled"}});
    auto reassigned = post(admin2, orderUrl + "/assign-exception");
    EXPECT_EQ(reassigned["state"], "exception");
    auto finalResolved = post(admin2, orderUrl + "/resolve",
                              {{"decision", "refund"},
                               {"reason", "Confirmed spill"},
                               {"responsibility", "courier"}});
    EXPECT_EQ(finalResolved["state"], "cancelled");
    EXPECT_EQ(finalResolved["refund"]["state"], "refunded");

    // Stub clock advance: verify maintenance() cancels unpaid order after 600s
    auto unpaid = post(customer, "/api/orders", orderBody);
    std::string unpaidUrl = "/api/orders/" + std::to_string(unpaid["id"].get<long long>());
    fakeClock += 600;
    service.maintenance();
    EXPECT_EQ(get(customer, unpaidUrl)["state"], "cancelled");
}
