#include "service.hpp"
#include <atomic>
#include <cstdio>
#include <future>
#include <iostream>

using namespace campus;
int checks = 0;
void check(bool value, const std::string &message) {
    ++checks;
    if (!value)
        throw std::runtime_error("CHECK FAILED: " + message);
}
template <class Fn> void fails(const std::string &code, Fn action) {
    try {
        action();
    } catch (const Error &e) {
        check(e.code == code, "expected " + code + ", got " + e.code);
        return;
    }
    throw std::runtime_error("Expected failure: " + code);
}
int main() {
    std::string database = "test-" + randomToken().substr(0, 12) + ".db";
    int result = 0;
    try {
        initialize(database, true);
        std::atomic<long long> now{1800000000};
        Service service(database, [&] { return now.load(); });
        auto login = [&](const std::string &name) {
            return service
                .request("POST", "/api/auth/login", "", "",
                         {{"username", name}, {"password", "Demo12345!"}})["token"]
                .get<std::string>();
        };
        auto customer = login("customer"), customer2 = login("customer2"),
             merchant = login("merchant"), rider = login("courier"), rider2 = login("courier2"),
             administrator = login("admin");
        int seq = 0;
        auto post = [&](const std::string &token, const std::string &route,
                        Json p = Json::object()) {
            return service.request("POST", route, token, "test-" + std::to_string(++seq), p);
        };
        auto get = [&](const std::string &token, const std::string &route) {
            return service.request("GET", route, token, "");
        };
        auto orderBody = [](int qty = 1) {
            return Json{
                {"store_id", 1},
                {"area_id", 1},
                {"address", "North dormitory 101"},
                {"expected_delivery_fee", 200},
                {"items",
                 Json::array({{{"dish_id", 1}, {"quantity", qty}, {"expected_price", 1800}}})}};
        };
        auto errandBody = [](const std::string &code) {
            return Json{{"cabinet", "North Gate"},
                        {"pickup_code", code},
                        {"contact", "13800000000"},
                        {"description", "Lunch"},
                        {"area_id", 1},
                        {"address", "North dormitory 101"},
                        {"fee", 300},
                        {"meal_in_cabinet", true}};
        };
        auto url = [](const Json &b) {
            return "/api/" + std::string(b["kind"] == "order" ? "orders/" : "errands/") +
                   std::to_string(b["id"].get<long long>());
        };
        fails("UNAUTHENTICATED", [&] { get("", "/api/orders"); });
        fails("FORBIDDEN", [&] { get(customer, "/api/stores/mine"); });
        fails("FORBIDDEN", [&] { get(customer, "/api/admin/users"); });
        check(get(merchant, "/api/stores/mine").size() == 1, "merchant stores scoped to owner");
        auto users = get(administrator, "/api/admin/users");
        check(users.size() == 6 && !users[0].contains("password_hash") &&
                  !users[0].contains("salt"),
              "review list excludes authentication secrets");
        auto quote = post(customer, "/api/orders/quote", orderBody());
        check(quote["amount"] == 2000 && quote["goods_amount"] == 1800 &&
                  get(customer, "/api/dishes")[0]["stock"] == 100,
              "quote uses server totals without stock reservation");
        fails("FORBIDDEN", [&] { post(customer, "/api/dishes/1", {{"price", 1}}); });
        fails("INVALID_FIELD", [&] { post(merchant, "/api/dishes/1", {{"stock", 1.5}}); });
        fails("PRICE_CHANGED", [&] {
            auto p = orderBody();
            p["items"][0]["expected_price"] = 1700;
            post(customer, "/api/orders", p);
        });
        auto o = service.request("POST", "/api/orders", customer, "create-order", orderBody());
        auto again = service.request("POST", "/api/orders", customer, "create-order", orderBody());
        check(o["id"] == again["id"], "same key returns original order");
        check(service.request("GET", "/api/orders", merchant, "", {{"scope", "owner"}}).empty(),
              "owner scope excludes store orders");
        check(service.request("GET", "/api/orders", merchant, "", {{"scope", "merchant"}}).size() ==
                  1,
              "merchant scope includes store orders");
        fails("REQUEST_KEY_CONFLICT", [&] {
            service.request("POST", "/api/orders", customer, "create-order", orderBody(2));
        });
        fails("FORBIDDEN", [&] { get(customer2, url(o)); });
        check(get(customer, "/api/dishes")[0]["stock"] == 99, "single stock deduction");
        post(customer, url(o) + "/pay");
        post(merchant, url(o) + "/accept");
        post(rider, url(o) + "/claim");
        check(get(customer, url(o))["state"] == "preparing", "claim preserves preparation state");
        fails("INVALID_STATE", [&] { post(rider, url(o) + "/pickup"); });
        post(merchant, url(o) + "/ready");
        post(rider, url(o) + "/pickup");
        fails("FORBIDDEN", [&] { post(rider2, url(o) + "/deliver"); });
        post(rider, url(o) + "/deliver");
        post(customer, url(o) + "/complete");
        post(customer, url(o) + "/complete");
        check(get(customer, url(o))["state"] == "completed", "ordinary order complete");

        auto prepared = post(customer, "/api/orders", orderBody());
        post(customer, url(prepared) + "/pay");
        post(merchant, url(prepared) + "/accept");
        post(customer, url(prepared) + "/cancel", {{"reason", "Changed plan"}});
        auto cancelled =
            post(merchant, url(prepared) + "/decide-cancel",
                 {{"approve", true}, {"reason", "Approved"}, {"simulate_refund_failure", true}});
        check(cancelled["state"] == "cancelled" && cancelled["refund"]["state"] == "failed",
              "cancel independent of failed refund");
        check(get(customer, "/api/dishes")[0]["stock"] == 98,
              "prepared cancellation does not restock");
        post(administrator, url(prepared) + "/retry-refund");
        post(administrator, url(prepared) + "/retry-refund");
        check(get(customer, url(prepared))["refund"]["state"] == "refunded", "refund retry stable");

        auto unpaid = post(customer, "/api/orders", orderBody());
        now += 600;
        service.maintenance();
        service.maintenance();
        check(get(customer, url(unpaid))["state"] == "cancelled", "payment timeout boundary");
        check(get(customer, "/api/dishes")[0]["stock"] == 98, "restock exactly once");
        fails("INVALID_STATE", [&] { post(customer, url(unpaid) + "/pay"); });
        auto unaccepted = post(customer, "/api/orders", orderBody());
        post(customer, url(unaccepted) + "/pay");
        now += 300;
        check(get(customer, url(unaccepted))["refund"]["state"] == "refunded",
              "merchant acceptance timeout refunds");

        auto e = post(customer, "/api/errands", errandBody("abc123"));
        auto hall = get(rider, "/api/tasks/hall");
        check(hall.dump().find("abc123") == std::string::npos &&
                  hall.dump().find("13800000000") == std::string::npos,
              "hall excludes secrets");
        fails("FORBIDDEN", [&] { get(rider, url(e) + "/credentials"); });
        fails("FORBIDDEN", [&] { get(administrator, url(e) + "/credentials"); });
        post(administrator, "/api/admin/users/1/qualification", {{"state", "active"}});
        fails("SELF_CLAIM", [&] { post(customer, url(e) + "/claim"); });
        auto race = [&](std::string token, std::string key) {
            try {
                service.request("POST", url(e) + "/claim", token, key);
                return true;
            } catch (const Error &error) {
                if (error.status == 409)
                    return false;
                throw;
            }
        };
        auto a = std::async(std::launch::async, race, rider, "race-a");
        auto b = std::async(std::launch::async, race, rider2, "race-b");
        bool aWon = a.get(), bWon = b.get();
        check(aWon != bWon, "one winner under concurrent claim");
        auto winner = aWon ? rider : rider2, loser = aWon ? rider2 : rider;
        check(get(winner, url(e) + "/credentials")["pickup_code"] == "abc123",
              "winner can access secret");
        fails("FORBIDDEN", [&] { get(loser, url(e) + "/credentials"); });
        post(winner, url(e) + "/pickup");
        post(winner, url(e) + "/deliver");
        post(customer, url(e) + "/complete");
        post(customer, url(e) + "/complete");
        check(get(customer, url(e))["settlement"]["amount"] == 300,
              "one settlement after customer completion");

        auto timeout = post(customer, "/api/errands", errandBody("timeout"));
        now += 1800;
        check(get(customer, url(timeout))["refund"]["amount"] == 300,
              "unclaimed errand timeout refund");
        auto exception = post(customer, "/api/errands", errandBody("exception"));
        post(rider, url(exception) + "/claim");
        post(rider, url(exception) + "/pickup");
        post(rider, url(exception) + "/exception", {{"reason", "Meal lost"}});
        post(administrator, url(exception) + "/assign-exception");
        check(get(administrator, url(exception) + "/credentials")["pickup_code"] == "exception",
              "assigned exception admin reads credentials");
        fails("ERRAND_CANNOT_RESUME", [&] {
            post(administrator, url(exception) + "/resolve",
                 {{"decision", "resume"}, {"reason", "Try again"}, {"responsibility", "courier"}});
        });
        auto resolved = post(administrator, url(exception) + "/resolve",
                             {{"decision", "no_refund"},
                              {"reason", "Verified decision"},
                              {"responsibility", "customer"}});
        check(resolved["state"] == "cancelled" && resolved["settlement"]["amount"] == 300 &&
                  resolved["refund"].is_null(),
              "exception no-refund settlement");
        fails("FORBIDDEN", [&] { get(rider, url(exception) + "/credentials"); });
        fails("CREDENTIAL_DISCLOSED",
              [&] { post(customer, "/api/errands", errandBody("exception")); });
        fails("REISSUE_REVIEW_REQUIRED",
              [&] { post(customer, "/api/errands", errandBody("different-code")); });

        // Inject a real SQL failure after stock and business writes, then retry after recovery.
        {
            Db db(database);
            db.exec(
                "CREATE TRIGGER fail_item BEFORE INSERT ON order_items BEGIN SELECT RAISE(ABORT,'injected failure'); END");
        }
        fails("CONSTRAINT_CONFLICT", [&] {
            service.request("POST", "/api/orders", customer, "fault-retry", orderBody());
        });
        check(get(customer, "/api/dishes")[0]["stock"] == 98,
              "failed transaction restores inventory");
        {
            Db db(database);
            db.exec("DROP TRIGGER fail_item");
        }
        auto recovered =
            service.request("POST", "/api/orders", customer, "fault-retry", orderBody());
        Service restarted(database, [&] { return now.load(); });
        check(restarted.request("POST", "/api/orders", customer, "fault-retry",
                                orderBody())["id"] == recovered["id"],
              "idempotency survives service restart");

        // Last item race with distinct customers and database connections.
        post(customer, url(recovered) + "/cancel", {{"reason", "release reservation"}});
        post(merchant, "/api/dishes/1", {{"stock", 1}});
        auto stockRace = [&](std::string token, std::string key) {
            try {
                service.request("POST", "/api/orders", token, key, orderBody());
                return true;
            } catch (const Error &error) {
                if (error.code == "OUT_OF_STOCK")
                    return false;
                throw;
            }
        };
        auto s1 = std::async(std::launch::async, stockRace, customer, "stock-a");
        auto s2 = std::async(std::launch::async, stockRace, customer2, "stock-b");
        check(s1.get() != s2.get(), "last item only sold once");
        check(get(customer, "/api/dishes")[0]["stock"] == 0, "inventory never negative");

        // Credential expiry is enforced on reads, without relying on scheduler timing.
        auto expiryBody = errandBody("expiry");
        expiryBody["cabinet"] = "South Gate";
        auto expiring = post(customer2, "/api/errands", expiryBody);
        post(rider, url(expiring) + "/claim");
        now += 604800;
        Service later(database, [&] { return now.load(); });
        auto fresh = later
                         .request("POST", "/api/auth/login", "", "",
                                  {{"username", "customer2"}, {"password", "Demo12345!"}})["token"]
                         .get<std::string>();
        fails("CREDENTIAL_EXPIRED",
              [&] { later.request("GET", url(expiring) + "/credentials", fresh, ""); });
        check(later.request("GET", url(expiring), fresh, "")["state"] == "exception",
              "unfinished expired task enters exception");
        {
            Db db(database);
            check(db.query("SELECT * FROM secrets").empty(), "expired secrets physically removed");
            check(db.query("SELECT * FROM payments").size() >= 5, "funds records survive cleanup");
            check(
                db.query(
                      "SELECT * FROM requests WHERE body LIKE '%abc123%' OR result LIKE '%abc123%'")
                    .empty(),
                "idempotency records do not retain credentials");
        }
        std::cout
            << "PASS: " << checks
            << " business checks including concurrency, rollback, timeouts and authorization\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    std::remove(database.c_str());
    std::remove((database + "-wal").c_str());
    std::remove((database + "-shm").c_str());
    return result;
}
