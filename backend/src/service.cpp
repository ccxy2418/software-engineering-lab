#include "service.hpp"
#include <algorithm>
#include <limits>
#include <regex>
#include <set>

namespace campus {
namespace {
long long integer(const Json &body, const std::string &name, long long min, long long max) {
    require(body.contains(name) && body[name].is_number_integer(), 400, "INVALID_FIELD",
            name + " must be an integer");
    if (body[name].is_number_unsigned())
        require(body[name].get<unsigned long long>() <=
                    static_cast<unsigned long long>(std::numeric_limits<long long>::max()),
                400, "INVALID_FIELD", name + " out of range");
    long long result = body[name].get<long long>();
    require(result >= min && result <= max, 400, "INVALID_FIELD", name + " out of range");
    return result;
}
std::string stringField(const Json &body, const std::string &name, size_t max = 200) {
    require(body.contains(name) && body[name].is_string(), 400, "INVALID_FIELD",
            name + " must be text");
    auto result = body[name].get<std::string>();
    require(!result.empty() && result.size() <= max && result.find('\0') == std::string::npos, 400,
            "INVALID_FIELD", name + " empty or too long");
    require(result.find_first_not_of(" \t\r\n") != std::string::npos, 400, "INVALID_FIELD",
            name + " must not be blank");
    return result;
}
bool flag(const Json &body, const std::string &name, bool fallback = false) {
    if (!body.contains(name))
        return fallback;
    require(body[name].is_boolean(), 400, "INVALID_FIELD", name + " must be boolean");
    return body[name].get<bool>();
}
Json one(Db &db, const std::string &sql, const Params &params = {}) {
    auto rows = db.query(sql, params);
    require(!rows.empty(), 404, "NOT_FOUND", "Resource not found");
    return rows[0];
}
void admin(const Json &u) { require(u["admin"] == 1, 403, "FORBIDDEN", "Administrator required"); }
bool terminal(const Json &b) { return b["state"] == "completed" || b["state"] == "cancelled"; }
void audit(Db &db, const Json &user, const Json &business, const std::string &action,
           const std::string &result, long long now) {
    db.exec("INSERT INTO logs(user_id,business_id,action,result,created_at) VALUES(?,?,?,?,?)",
            {user, business, action, result, now});
}
Json business(Db &db, long long id) { return one(db, "SELECT * FROM businesses WHERE id=?", {id}); }
Json task(Db &db, long long id) { return one(db, "SELECT * FROM tasks WHERE business_id=?", {id}); }
void owner(const Json &u, const Json &b) {
    require(u["id"] == b["owner_id"], 403, "FORBIDDEN", "Business owner required");
}
void merchant(Db &db, const Json &u, const Json &b) {
    require(!b["store_id"].is_null(), 409, "WRONG_BUSINESS", "Ordinary order required");
    auto store = one(db, "SELECT * FROM stores WHERE id=?", {b["store_id"]});
    require(u["merchant"] == 1 && store["owner_id"] == u["id"], 403, "FORBIDDEN",
            "Store owner required");
}
void courier(const Json &u, const Json &t) {
    require(t["courier_id"] == u["id"], 403, "FORBIDDEN", "Current courier required");
    require(u["qualification"] == "active", 403, "QUALIFICATION_INACTIVE",
            "Courier qualification inactive; contact administrator");
}
Json view(Db &db, long long id) {
    Json b = business(db, id);
    b["items"] =
        db.query("SELECT dish_id,name,price,quantity FROM order_items WHERE business_id=?", {id});
    auto tasks = db.query("SELECT * FROM tasks WHERE business_id=?", {id});
    b["task"] = tasks.empty() ? Json(nullptr) : tasks[0];
    auto payments = db.query("SELECT * FROM payments WHERE business_id=?", {id});
    b["payment"] = payments.empty() ? Json(nullptr) : payments[0];
    auto refunds = db.query("SELECT * FROM refunds WHERE business_id=?", {id});
    b["refund"] = refunds.empty() ? Json(nullptr) : refunds[0];
    auto settlements = db.query("SELECT * FROM settlements WHERE business_id=?", {id});
    b["settlement"] = settlements.empty() ? Json(nullptr) : settlements[0];
    return b;
}
void canView(Db &db, const Json &u, const Json &b) {
    if (u["admin"] == 1 || u["id"] == b["owner_id"])
        return;
    if (!b["store_id"].is_null() &&
        !db.query("SELECT id FROM stores WHERE id=? AND owner_id=?", {b["store_id"], u["id"]})
             .empty())
        return;
    require(
        !db.query("SELECT id FROM tasks WHERE business_id=? AND courier_id=?", {b["id"], u["id"]})
             .empty(),
        403, "FORBIDDEN", "Resource outside account scope");
}
void refund(Db &db, const Json &b, const std::string &reason, long long now, bool fail = false) {
    if (db.query("SELECT business_id FROM payments WHERE business_id=?", {b["id"]}).empty())
        return;
    require(db.query("SELECT business_id FROM settlements WHERE business_id=?", {b["id"]}).empty(),
            409, "ALREADY_SETTLED", "Settlement excludes refund");
    db.exec(
        "INSERT OR IGNORE INTO refunds(business_id,amount,state,reason,updated_at) VALUES(?,?,?,?,?)",
        {b["id"], b["amount"], fail ? "failed" : "refunded", reason, now});
}
void settle(Db &db, const Json &b, long long now) {
    require(db.query("SELECT business_id FROM refunds WHERE business_id=?", {b["id"]}).empty(), 409,
            "REFUND_EXISTS", "Refund decision excludes settlement");
    auto t = task(db, b["id"]);
    require(!t["courier_id"].is_null(), 409, "NO_COURIER", "No courier to settle with");
    one(db, "SELECT business_id FROM payments WHERE business_id=?", {b["id"]});
    db.exec(
        "INSERT OR IGNORE INTO settlements(business_id,courier_id,amount,created_at) VALUES(?,?,?,?)",
        {b["id"], t["courier_id"], b["amount"], now});
}
void cancel(Db &db, const Json &b, const std::string &reason, long long now, bool fail = false,
            bool doRefund = true) {
    require(!terminal(b), 409, "INVALID_STATE", "Business already terminal");
    if (b["kind"] == "order" && b["made"] == 0 && b["stock_restored"] == 0) {
        for (const auto &item :
             db.query("SELECT dish_id,quantity FROM order_items WHERE business_id=?", {b["id"]})) {
            // Stock includes reservations when merchants edit it; restored stock cannot exceed 1000.
            db.exec("UPDATE dishes SET stock=stock+? WHERE id=?",
                    {item["quantity"], item["dish_id"]});
        }
        db.exec("UPDATE businesses SET stock_restored=1 WHERE id=?", {b["id"]});
    }
    db.exec("UPDATE businesses SET state='cancelled',cancel_pending=0,cancel_reason=? WHERE id=?",
            {reason, b["id"]});
    db.exec("UPDATE tasks SET state='cancelled' WHERE business_id=?", {b["id"]});
    if (doRefund)
        refund(db, b, reason, now, fail);
}
void address(Db &db, const Json &body) {
    auto id = integer(body, "area_id", 1, 1000000000);
    require(!db.query("SELECT id FROM areas WHERE id=? AND active=1", {id}).empty(), 400,
            "OUTSIDE_DELIVERY_AREA", "Delivery area unavailable");
    stringField(body, "address");
}
}

Json Service::request(const std::string &method, const std::string &path, const std::string &token,
                      const std::string &key, const Json &body) {
    require(body.is_object(), 400, "INVALID_JSON", "JSON object required");
    auto now = clock_();
    // Expiration is checked even if the scheduler has not yet run.
    maintenance();
    if (method == "GET" && path == "/health")
        return {{"status", "ok"}, {"version", "0.1.0"}};
    if (method == "POST" && path == "/api/auth/register") {
        auto name = stringField(body, "username", 40),
             password = stringField(body, "password", 128);
        require(std::regex_match(name, std::regex("[A-Za-z0-9_]{3,40}")), 400, "INVALID_USERNAME",
                "Use 3-40 letters, digits or underscores");
        require(password.size() >= 8, 400, "WEAK_PASSWORD",
                "At least eight password characters required");
        auto salt = randomToken(), hash = passwordHash(password, salt);
        Db db(path_);
        Transaction tx(db);
        db.exec("INSERT INTO users(username,salt,password_hash) VALUES(?,?,?)", {name, salt, hash});
        auto id = db.insertId();
        audit(db, id, nullptr, "register", "success", now);
        tx.commit();
        return {{"id", id}, {"username", name}};
    }
    if (method == "POST" && path == "/api/auth/login") {
        auto name = stringField(body, "username", 40),
             password = stringField(body, "password", 128);
        Db db(path_);
        auto users = db.query("SELECT * FROM users WHERE username=?", {name});
        auto salt = users.empty() ? std::string(64, '0') : users[0]["salt"].get<std::string>();
        auto hash = passwordHash(password, salt);
        require(!users.empty() && constantEqual(hash, users[0]["password_hash"].get<std::string>()),
                401, "LOGIN_FAILED", "Invalid username or password");
        auto tokenValue = randomToken();
        db.exec("INSERT INTO sessions(token,user_id,expires_at) VALUES(?,?,?)",
                {sha256(tokenValue), users[0]["id"], now + 86400});
        return {{"token", tokenValue}, {"expires_at", now + 86400}, {"user_id", users[0]["id"]}};
    }
    Db db(path_);
    Json userId = nullptr;
    try {
        Transaction tx(db);
        // Lock acquisition may wait behind another writer; deadlines use time after that wait.
        now = clock_();
        auto users = db.query(
            "SELECT u.id,u.username,u.merchant,u.admin,u.qualification FROM sessions s JOIN users u ON u.id=s.user_id WHERE s.token=? AND s.expires_at>?",
            {sha256(token), now});
        require(!users.empty(), 401, "UNAUTHENTICATED", "Valid bearer token required");
        auto u = users[0];
        userId = u["id"];
        if (method == "POST" && path == "/api/auth/logout") {
            db.exec("DELETE FROM sessions WHERE token=?", {sha256(token)});
            tx.commit();
            return {{"logged_out", true}};
        }
        bool mutation = method != "GET";
        std::string fingerprint = sha256(body.dump());
        if (mutation) {
            require(!key.empty() && key.size() <= 128, 400, "REQUEST_KEY_REQUIRED",
                    "Idempotency-Key header required, maximum 128 characters");
            auto existing =
                db.query("SELECT * FROM requests WHERE user_id=? AND request_key=?", {userId, key});
            if (!existing.empty()) {
                require(existing[0]["route"] == method + " " + path &&
                            existing[0]["body"] == fingerprint,
                        409, "REQUEST_KEY_CONFLICT", "Request key reused for different content");
                audit(db, userId, nullptr, path, "replayed", now);
                tx.commit();
                return Json::parse(existing[0]["result"].get<std::string>());
            }
        }
        auto result = route(db, u, method, path, body, now);
        if (mutation)
            db.exec("INSERT INTO requests(user_id,request_key,route,body,result) VALUES(?,?,?,?,?)",
                    {userId, key, method + " " + path, fingerprint, result.dump()});
        audit(db, userId, nullptr, path, "success", now);
        tx.commit();
        return result;
    } catch (const Error &e) {
        // A rejected operation must not lose its audit record with the business rollback.
        try {
            audit(db, userId, nullptr, path, e.code, now);
        } catch (...) {
        }
        throw;
    }
}

Json Service::route(Db &db, const Json &u, const std::string &method, const std::string &path,
                    const Json &p, long long now) {
    auto uid = u["id"];
    if (method == "GET" && path == "/api/me")
        return u;
    if (method == "GET" && path == "/api/areas")
        return db.query("SELECT * FROM areas WHERE active=1");
    if (method == "GET" && path == "/api/stores")
        return db.query("SELECT id,name,open,delivery_fee FROM stores ORDER BY id");
    if (method == "GET" && path == "/api/stores/mine") {
        require(u["merchant"] == 1, 403, "FORBIDDEN", "Merchant role required");
        return db.query("SELECT id,name,open,delivery_fee FROM stores WHERE owner_id=? ORDER BY id",
                        {uid});
    }
    if (method == "GET" && path == "/api/admin/users") {
        admin(u);
        return db.query(
            "SELECT id,username,qualification,reviewer,reviewed_at FROM users ORDER BY id LIMIT 200");
    }
    if (method == "GET" && path == "/api/dishes") {
        std::string sql =
            "SELECT d.*,s.name AS store_name,s.open FROM dishes d JOIN stores s ON s.id=d.store_id WHERE 1=1";
        Params params;
        for (const auto &field : {"store_id", "price_min", "price_max", "on_sale", "open"}) {
            if (!p.contains(field))
                continue;
            long long value = integer(p, field, 0, 1000000000);
            std::string column = field;
            if (column == "price_min")
                sql += " AND d.price>=?";
            else if (column == "price_max")
                sql += " AND d.price<=?";
            else if (column == "open")
                sql += " AND s.open=?";
            else
                sql += " AND d." + column + "=?";
            params.push_back(value);
        }
        if (p.contains("price_min") && p.contains("price_max"))
            require(p["price_min"] <= p["price_max"], 400, "INVALID_RANGE",
                    "Price minimum exceeds maximum");
        if (p.contains("keyword")) {
            sql += " AND instr(d.name,?)>0";
            params.push_back(stringField(p, "keyword"));
        }
        if (p.contains("category")) {
            sql += " AND d.category=?";
            params.push_back(stringField(p, "category"));
        }
        sql += " ORDER BY d.id LIMIT 20 OFFSET ?";
        params.push_back(p.contains("offset") ? integer(p, "offset", 0, 100000000) : 0);
        return db.query(sql, params);
    }
    if (method == "GET" && path == "/api/cart")
        return db.query(
            "SELECT c.dish_id,c.quantity,d.name,d.price,d.store_id,d.stock,d.on_sale FROM carts c JOIN dishes d ON d.id=c.dish_id WHERE c.user_id=? ORDER BY d.store_id,d.id",
            {uid});
    if (method == "POST" && path == "/api/cart") {
        auto dish = integer(p, "dish_id", 1, 1000000000), qty = integer(p, "quantity", 0, 1000);
        one(db, "SELECT id FROM dishes WHERE id=?", {dish});
        if (qty == 0)
            db.exec("DELETE FROM carts WHERE user_id=? AND dish_id=?", {uid, dish});
        else
            db.exec(
                "INSERT INTO carts(user_id,dish_id,quantity) VALUES(?,?,?) ON CONFLICT(user_id,dish_id) DO UPDATE SET quantity=excluded.quantity",
                {uid, dish, qty});
        return {{"saved", true}};
    }
    if (method == "POST" && path == "/api/qualification/apply") {
        require(u["qualification"] == "none" || u["qualification"] == "rejected", 409,
                "INVALID_STATE", "Application unavailable in current state");
        db.exec("UPDATE users SET qualification='pending' WHERE id=?", {uid});
        return {{"qualification", "pending"}};
    }
    std::smatch match;
    if (method == "POST" &&
        std::regex_match(path, match, std::regex("/api/admin/users/([0-9]+)/qualification"))) {
        admin(u);
        auto id = std::stoll(match[1]);
        auto state = stringField(p, "state");
        require(state == "active" || state == "rejected" || state == "disabled", 400,
                "INVALID_FIELD", "state must be active, rejected or disabled");
        one(db, "SELECT id FROM users WHERE id=?", {id});
        db.exec("UPDATE users SET qualification=?,reviewer=?,reviewed_at=? WHERE id=?",
                {state, uid, now, id});
        return {{"qualification", state}};
    }
    if (method == "POST" && path == "/api/admin/areas") {
        admin(u);
        db.exec("INSERT INTO areas(name) VALUES(?)", {stringField(p, "name")});
        return {{"id", db.insertId()}};
    }
    if (method == "POST" && std::regex_match(path, match, std::regex("/api/stores/([0-9]+)"))) {
        auto id = std::stoll(match[1]);
        auto s = one(db, "SELECT * FROM stores WHERE id=?", {id});
        require(u["merchant"] == 1 && s["owner_id"] == uid, 403, "FORBIDDEN",
                "Store owner required");
        auto name = p.contains("name") ? stringField(p, "name") : s["name"].get<std::string>();
        auto fee = p.contains("delivery_fee") ? integer(p, "delivery_fee", 0, 10000)
                                              : s["delivery_fee"].get<long long>();
        db.exec("UPDATE stores SET name=?,open=?,delivery_fee=? WHERE id=?",
                {name, flag(p, "open", s["open"] == 1), fee, id});
        return one(db, "SELECT * FROM stores WHERE id=?", {id});
    }
    if (method == "POST" && path == "/api/dishes") {
        auto store =
            one(db, "SELECT * FROM stores WHERE id=?", {integer(p, "store_id", 1, 1000000000)});
        require(u["merchant"] == 1 && store["owner_id"] == uid, 403, "FORBIDDEN",
                "Store owner required");
        db.exec(
            "INSERT INTO dishes(store_id,name,category,price,stock,on_sale) VALUES(?,?,?,?,?,?)",
            {store["id"], stringField(p, "name"), stringField(p, "category"),
             integer(p, "price", 1, 1000000), integer(p, "stock", 0, 1000),
             flag(p, "on_sale", true)});
        return {{"id", db.insertId()}};
    }
    if (method == "POST" && std::regex_match(path, match, std::regex("/api/dishes/([0-9]+)"))) {
        auto id = std::stoll(match[1]);
        auto d = one(db, "SELECT * FROM dishes WHERE id=?", {id});
        auto store = one(db, "SELECT * FROM stores WHERE id=?", {d["store_id"]});
        require(u["merchant"] == 1 && store["owner_id"] == uid, 403, "FORBIDDEN",
                "Store owner required");
        auto stock =
            p.contains("stock") ? integer(p, "stock", 0, 1000) : d["stock"].get<long long>();
        auto reserved = one(
            db,
            "SELECT COALESCE(SUM(i.quantity),0) AS n FROM order_items i JOIN businesses b ON b.id=i.business_id WHERE i.dish_id=? AND b.made=0 AND b.state IN ('pending_payment','pending_accept')",
            {id});
        require(stock + reserved["n"].get<long long>() <= 1000, 409, "STOCK_CAPACITY",
                "Available stock plus refundable reservations must not exceed 1000");
        db.exec("UPDATE dishes SET name=?,category=?,price=?,stock=?,on_sale=? WHERE id=?",
                {p.contains("name") ? Json(stringField(p, "name")) : d["name"],
                 p.contains("category") ? Json(stringField(p, "category")) : d["category"],
                 p.contains("price") ? Json(integer(p, "price", 1, 1000000)) : d["price"], stock,
                 flag(p, "on_sale", d["on_sale"] == 1), id});
        return one(db, "SELECT * FROM dishes WHERE id=?", {id});
    }
    if (method == "POST" && (path == "/api/orders" || path == "/api/orders/quote")) {
        address(db, p);
        auto store =
            one(db, "SELECT * FROM stores WHERE id=?", {integer(p, "store_id", 1, 1000000000)});
        require(store["open"] == 1, 409, "STORE_CLOSED", "Store closed");
        require(p.contains("items") && p["items"].is_array() && !p["items"].empty() &&
                    p["items"].size() <= 100,
                400, "INVALID_ITEMS", "1-100 order items required");
        require(integer(p, "expected_delivery_fee", 0, 10000) == store["delivery_fee"], 409,
                "PRICE_CHANGED", "Delivery fee changed; confirm latest quote");
        Json items = Json::array();
        std::set<long long> seen;
        long long amount = store["delivery_fee"];
        for (const auto &item : p["items"]) {
            auto id = integer(item, "dish_id", 1, 1000000000),
                 qty = integer(item, "quantity", 1, 1000);
            require(seen.insert(id).second, 400, "DUPLICATE_ITEM", "Merge duplicate dish entries");
            auto d = one(db, "SELECT * FROM dishes WHERE id=?", {id});
            require(d["store_id"] == store["id"], 400, "CROSS_STORE", "One store per order");
            require(d["on_sale"] == 1 && d["stock"].get<long long>() >= qty, 409, "OUT_OF_STOCK",
                    "Dish unavailable or insufficient stock");
            require(integer(item, "expected_price", 1, 1000000) == d["price"], 409, "PRICE_CHANGED",
                    "Dish price changed; confirm latest quote");
            d["quantity"] = qty;
            items.push_back(d);
            amount += d["price"].get<long long>() * qty;
        }
        if (path == "/api/orders/quote") {
            Json lines = Json::array();
            for (const auto &item : items)
                lines.push_back({{"dish_id", item["id"]},
                                 {"name", item["name"]},
                                 {"price", item["price"]},
                                 {"quantity", item["quantity"]},
                                 {"subtotal", item["price"].get<long long>() *
                                                  item["quantity"].get<long long>()}});
            return {{"items", lines},
                    {"amount", amount},
                    {"fee", store["delivery_fee"]},
                    {"goods_amount", amount - store["delivery_fee"].get<long long>()}};
        }
        db.exec(
            "INSERT INTO businesses(kind,owner_id,store_id,state,amount,fee,address,area_id,created_at) VALUES('order',?,?,'pending_payment',?,?,?,?,?)",
            {uid, store["id"], amount, store["delivery_fee"], p["address"], p["area_id"], now});
        auto id = db.insertId();
        for (const auto &item : items) {
            auto count = db.exec("UPDATE dishes SET stock=stock-? WHERE id=? AND stock>=?",
                                 {item["quantity"], item["id"], item["quantity"]});
            require(count == 1, 409, "OUT_OF_STOCK", "Stock exhausted");
            db.exec(
                "INSERT INTO order_items(business_id,dish_id,name,price,quantity) VALUES(?,?,?,?,?)",
                {id, item["id"], item["name"], item["price"], item["quantity"]});
            db.exec("DELETE FROM carts WHERE user_id=? AND dish_id=?", {uid, item["id"]});
        }
        audit(db, uid, id, "create_order", "pending_payment", now);
        return view(db, id);
    }
    if (method == "POST" && path == "/api/errands") {
        address(db, p);
        require(flag(p, "meal_in_cabinet"), 400, "NOT_IN_CABINET",
                "Meal must already be in cabinet");
        require(!p.contains("photo"), 501, "PHOTO_NOT_IMPLEMENTED",
                "Photo upload is not implemented in v0.1");
        auto cabinet = stringField(p, "cabinet"), code = stringField(p, "pickup_code", 100),
             contact = stringField(p, "contact", 100),
             description = stringField(p, "description", 500);
        auto fee = integer(p, "fee", 1, 10000);
        require(!flag(p, "simulate_payment_failure"), 409, "PAYMENT_FAILED",
                "Simulated payment failed; nothing published");
        auto matches = db.query(
            "SELECT b.id,b.owner_id,b.state,s.disclosed FROM businesses b JOIN secrets s ON b.id=s.business_id WHERE b.cabinet=? AND s.pickup_code=?",
            {cabinet, code});
        for (const auto &old : matches) {
            require(old["state"] == "cancelled" || old["state"] == "completed", 409,
                    "DUPLICATE_CREDENTIAL",
                    "Existing task uses this credential; administrator review required");
            require(old["disclosed"] == 0, 409, "CREDENTIAL_DISCLOSED",
                    "Credential already disclosed; new-task verification is not available in v0.1");
        }
        // V0.1 deliberately blocks reissue for the same owner/cabinet after disclosure,
        // including after secret cleanup; changing text is not proof of a physical code change.
        require(
            db.query(
                  "SELECT b.id FROM businesses b JOIN tasks t ON t.business_id=b.id WHERE b.owner_id=? AND b.cabinet=? AND t.courier_id IS NOT NULL AND b.state IN ('cancelled','exception')",
                  {uid, cabinet})
                .empty(),
            409, "REISSUE_REVIEW_REQUIRED",
            "Reissue requires verified replacement; not supported in v0.1");
        db.exec(
            "INSERT INTO businesses(kind,owner_id,state,amount,fee,address,area_id,created_at,paid_at,published_at,cabinet,description) VALUES('errand',?,'waiting_claim',?,?,?,?,?,?,?,?,?)",
            {uid, fee, fee, p["address"], p["area_id"], now, now, now, cabinet, description});
        auto id = db.insertId();
        db.exec("INSERT INTO payments(business_id,amount,paid_at) VALUES(?,?,?)", {id, fee, now});
        db.exec("INSERT INTO secrets(business_id,pickup_code,contact,created_at) VALUES(?,?,?,?)",
                {id, code, contact, now});
        db.exec("INSERT INTO tasks(business_id,state) VALUES(?,'waiting_claim')", {id});
        audit(db, uid, id, "publish_errand", "waiting_claim", now);
        return view(db, id);
    }
    if (method == "GET" && (path == "/api/orders" || path == "/api/errands")) {
        std::string sql =
            "SELECT b.*,r.state AS refund_state FROM businesses b LEFT JOIN stores s ON s.id=b.store_id LEFT JOIN tasks t ON t.business_id=b.id LEFT JOIN refunds r ON r.business_id=b.id WHERE b.kind=? AND (b.owner_id=? OR s.owner_id=? OR t.courier_id=? OR ?=1)";
        Params params = {path == "/api/orders" ? "order" : "errand", uid, uid, uid, u["admin"]};
        if (p.contains("scope")) {
            auto scope = stringField(p, "scope");
            require(scope == "owner" || scope == "merchant", 400, "INVALID_SCOPE",
                    "Choose owner or merchant");
            if (scope == "merchant")
                require(u["merchant"] == 1, 403, "FORBIDDEN", "Merchant role required");
            sql += scope == "owner" ? " AND b.owner_id=?" : " AND s.owner_id=?";
            params.push_back(uid);
        }
        if (p.contains("state")) {
            sql += " AND b.state=?";
            params.push_back(stringField(p, "state"));
        }
        sql += " ORDER BY b.id DESC LIMIT 100";
        return db.query(sql, params);
    }
    if (method == "GET" && path == "/api/tasks/hall") {
        require(u["qualification"] == "active", 403, "QUALIFICATION_INACTIVE",
                "Active qualification required");
        std::string sql =
            "SELECT t.id,t.business_id,b.kind,b.cabinet,b.area_id,b.fee,b.published_at,b.created_at,s.name AS store_name FROM tasks t JOIN businesses b ON b.id=t.business_id LEFT JOIN stores s ON s.id=b.store_id WHERE t.state='waiting_claim' AND b.owner_id<>? AND b.state IN ('waiting_claim','preparing','ready')";
        Params params = {uid};
        for (const auto &field : {"cabinet", "area_id", "fee_min", "fee_max", "kind"})
            if (p.contains(field)) {
                std::string f = field;
                if (f == "fee_min")
                    sql += " AND b.fee>=?";
                else if (f == "fee_max")
                    sql += " AND b.fee<=?";
                else
                    sql += " AND b." + f + "=?";
                params.push_back(f == "cabinet" || f == "kind"
                                     ? Json(stringField(p, f))
                                     : Json(integer(p, f, 0, 1000000000)));
            }
        if (p.contains("fee_min") && p.contains("fee_max"))
            require(p["fee_min"] <= p["fee_max"], 400, "INVALID_RANGE",
                    "Fee minimum exceeds maximum");
        return db.query(sql + " ORDER BY t.id LIMIT 100", params);
    }
    if (method == "GET" && path == "/api/tasks/mine")
        return db.query(
            "SELECT t.*,b.kind,b.state AS business_state FROM tasks t JOIN businesses b ON b.id=t.business_id WHERE t.courier_id=? ORDER BY t.id DESC LIMIT 100",
            {uid});
    if (method == "GET" && path == "/api/admin/logs") {
        admin(u);
        return db.query("SELECT * FROM logs WHERE created_at>? ORDER BY id DESC LIMIT 200",
                        {now - 604800});
    }
    if (method == "GET" && path == "/api/admin/summary") {
        admin(u);
        return db.query(
            "SELECT b.kind,COUNT(*) AS count,COALESCE(SUM(p.amount),0) AS paid,COALESCE(SUM(CASE WHEN r.state='refunded' THEN r.amount ELSE 0 END),0) AS refunded,COALESCE(SUM(s.amount),0) AS settled,COALESCE(SUM(p.amount),0)-COALESCE(SUM(CASE WHEN r.state='refunded' THEN r.amount ELSE 0 END),0) AS net_received FROM businesses b LEFT JOIN payments p ON p.business_id=b.id LEFT JOIN refunds r ON r.business_id=b.id LEFT JOIN settlements s ON s.business_id=b.id GROUP BY b.kind");
    }
    if (std::regex_match(path, match,
                         std::regex("/api/(orders|errands)/([0-9]+)(?:/([a-z-]+))?"))) {
        auto id = std::stoll(match[2]);
        std::string action = match[3];
        auto b = business(db, id);
        require(b["kind"] == (match[1] == "orders" ? "order" : "errand"), 404, "NOT_FOUND",
                "Business type mismatch");
        if (method == "GET" && action.empty()) {
            canView(db, u, b);
            return view(db, id);
        }
        if (method == "GET" && action == "credentials") {
            require(b["kind"] == "errand", 404, "NOT_FOUND",
                    "No cabinet credentials for ordinary orders");
            auto t = task(db, id);
            bool allowed =
                uid == b["owner_id"] ||
                (!terminal(b) && u["qualification"] == "active" && t["courier_id"] == uid) ||
                (u["admin"] == 1 && b["state"] == "exception" && b["exception_admin"] == uid);
            require(allowed, 403, "FORBIDDEN", "No permission for private credentials");
            auto secrets = db.query(
                "SELECT pickup_code,contact,created_at FROM secrets WHERE business_id=? AND created_at>?",
                {id, now - 604800});
            require(!secrets.empty(), 410, "CREDENTIAL_EXPIRED", "Credential expired or deleted");
            if (uid == t["courier_id"])
                db.exec("UPDATE secrets SET disclosed=1 WHERE business_id=?", {id});
            audit(db, uid, id, "read_credentials", "success", now);
            return secrets[0];
        }
        require(method == "POST", 404, "NOT_FOUND", "Unknown endpoint");
        std::string previous = b["state"];
        if (action == "pay") {
            owner(u, b);
            require(b["kind"] == "order", 409, "WRONG_BUSINESS", "Errands are paid when published");
            if (!db.query("SELECT business_id FROM payments WHERE business_id=?", {id}).empty()) {
                require(b["state"] != "cancelled" && b["state"] != "completed", 409,
                        "INVALID_STATE", "Terminal orders cannot be paid");
                return view(db, id);
            }
            require(b["state"] == "pending_payment" && now < b["created_at"].get<long long>() + 600,
                    409, "INVALID_STATE", "Not payable");
            require(!flag(p, "simulate_failure"), 409, "PAYMENT_FAILED",
                    "Simulated payment failed");
            db.exec("INSERT INTO payments(business_id,amount,paid_at) VALUES(?,?,?)",
                    {id, b["amount"], now});
            db.exec("UPDATE businesses SET state='pending_accept',paid_at=? WHERE id=?", {now, id});
        } else if (action == "accept" || action == "ready" || action == "reject") {
            merchant(db, u, b);
            if (action == "accept") {
                require(b["state"] == "pending_accept" && now < b["paid_at"].get<long long>() + 300,
                        409, "INVALID_STATE", "Order cannot be accepted");
                db.exec("UPDATE businesses SET state='preparing',made=1 WHERE id=?", {id});
                db.exec("INSERT INTO tasks(business_id,state) VALUES(?,'waiting_claim')", {id});
            } else if (action == "ready") {
                require(b["state"] == "preparing", 409, "INVALID_STATE", "Order not preparing");
                db.exec("UPDATE businesses SET state='ready' WHERE id=?", {id});
            } else {
                require(b["state"] == "pending_accept", 409, "INVALID_STATE",
                        "Only unaccepted orders can be rejected");
                cancel(db, b, stringField(p, "reason"), now, flag(p, "simulate_refund_failure"));
            }
        } else if (action == "cancel") {
            owner(u, b);
            auto reason = stringField(p, "reason");
            require(!terminal(b) && b["state"] != "exception", 409, "INVALID_STATE",
                    "Cancellation unavailable");
            bool direct = b["state"] == "pending_payment" || b["state"] == "pending_accept" ||
                          b["state"] == "waiting_claim";
            if (direct)
                cancel(db, b, reason, now, flag(p, "simulate_refund_failure"));
            else {
                require(
                    b["state"] == "preparing" || b["state"] == "ready" || b["state"] == "claimed",
                    409, "EXCEPTION_REQUIRED", "After pickup use administrator exception handling");
                db.exec("UPDATE businesses SET cancel_pending=1,cancel_reason=? WHERE id=?",
                        {reason, id});
            }
        } else if (action == "decide-cancel") {
            if (b["kind"] == "order")
                merchant(db, u, b);
            else
                courier(u, task(db, id));
            require(b["cancel_pending"] == 1 && (b["state"] == "preparing" ||
                                                 b["state"] == "ready" || b["state"] == "claimed"),
                    409, "INVALID_STATE", "No cancellable pending application");
            auto reason = stringField(p, "reason");
            if (flag(p, "approve"))
                cancel(db, b, reason, now, flag(p, "simulate_refund_failure"));
            else
                db.exec("UPDATE businesses SET cancel_pending=0,cancel_reason=? WHERE id=?",
                        {reason, id});
        } else if (action == "claim") {
            require(u["qualification"] == "active", 403, "QUALIFICATION_INACTIVE",
                    "Active courier qualification required");
            require(uid != b["owner_id"], 403, "SELF_CLAIM", "Cannot claim your own order");
            require(b["state"] == "preparing" || b["state"] == "ready" ||
                        b["state"] == "waiting_claim",
                    409, "INVALID_STATE", "Task cannot be claimed");
            if (b["kind"] == "errand")
                require(now < b["published_at"].get<long long>() + 1800, 409, "CLAIM_EXPIRED",
                        "Claim deadline passed");
            auto count = db.exec(
                "UPDATE tasks SET courier_id=?,state='claimed',claimed_at=? WHERE business_id=? AND state='waiting_claim' AND courier_id IS NULL",
                {uid, now, id});
            require(count == 1, 409, "ALREADY_CLAIMED", "Task already claimed or unavailable");
            if (b["kind"] == "errand")
                db.exec("UPDATE businesses SET state='claimed' WHERE id=?", {id});
        } else if (action == "pickup" || action == "deliver") {
            auto t = task(db, id);
            courier(u, t);
            if (action == "pickup") {
                require(t["state"] == "claimed" &&
                            (b["state"] == "ready" || b["state"] == "claimed"),
                        409, "INVALID_STATE", "Task not ready for pickup");
                if (b["kind"] == "errand") {
                    require(
                        !db.query(
                               "SELECT business_id FROM secrets WHERE business_id=? AND created_at>?",
                               {id, now - 604800})
                             .empty(),
                        410, "CREDENTIAL_EXPIRED", "Pickup credential expired");
                    db.exec("UPDATE secrets SET disclosed=1 WHERE business_id=?", {id});
                }
                db.exec("UPDATE tasks SET state='delivering',picked_at=? WHERE business_id=?",
                        {now, id});
                db.exec("UPDATE businesses SET state='delivering',cancel_pending=0 WHERE id=?",
                        {id});
            } else {
                if (t["state"] == "delivered" || t["state"] == "completed")
                    return view(db, id);
                require(t["state"] == "delivering" && b["state"] == "delivering", 409,
                        "INVALID_STATE", "Task not delivering");
                db.exec("UPDATE tasks SET state='delivered',delivered_at=? WHERE business_id=?",
                        {now, id});
                db.exec("UPDATE businesses SET state='delivered' WHERE id=?", {id});
            }
        } else if (action == "complete") {
            owner(u, b);
            if (b["state"] == "completed")
                return view(db, id);
            require(b["state"] == "delivered", 409, "INVALID_STATE",
                    "Task must be delivered first");
            db.exec("UPDATE tasks SET state='completed',completed_at=? WHERE business_id=?",
                    {now, id});
            db.exec("UPDATE businesses SET state='completed' WHERE id=?", {id});
            if (b["kind"] == "errand")
                settle(db, b, now);
        } else if (action == "exception") {
            auto t = task(db, id);
            require(u["admin"] == 1 || t["courier_id"] == uid, 403, "FORBIDDEN",
                    "Assigned courier or administrator required");
            require(!terminal(b) && b["state"] != "exception", 409, "INVALID_STATE",
                    "Cannot report exception in current state");
            db.exec(
                "UPDATE businesses SET previous_state=state,state='exception',exception_reason=?,cancel_pending=0 WHERE id=?",
                {stringField(p, "reason"), id});
            db.exec("UPDATE tasks SET previous_state=state,state='exception' WHERE business_id=?",
                    {id});
        } else if (action == "assign-exception") {
            admin(u);
            require(b["state"] == "exception", 409, "INVALID_STATE", "No open exception");
            require(b["exception_admin"].is_null() || b["exception_admin"] == uid, 409, "ASSIGNED",
                    "Exception assigned to another administrator");
            db.exec("UPDATE businesses SET exception_admin=? WHERE id=?", {uid, id});
        } else if (action == "resolve") {
            admin(u);
            require(b["state"] == "exception" && b["exception_admin"] == uid, 403, "FORBIDDEN",
                    "Take ownership of this exception first");
            auto decision = stringField(p, "decision"), reason = stringField(p, "reason"),
                 responsibility = stringField(p, "responsibility");
            require(decision == "resume" || decision == "refund" || decision == "no_refund", 400,
                    "INVALID_DECISION", "Choose resume, refund or no_refund");
            if (decision == "resume") {
                require(b["kind"] == "order", 409, "ERRAND_CANNOT_RESUME",
                        "Cabinet exceptions cannot resume");
                auto t = task(db, id);
                require(!t["courier_id"].is_null() &&
                            !db.query("SELECT id FROM users WHERE id=? AND qualification='active'",
                                      {t["courier_id"]})
                                 .empty(),
                        409, "NO_ACTIVE_COURIER", "Original courier must remain active");
                db.exec("UPDATE businesses SET state=previous_state WHERE id=?", {id});
                db.exec("UPDATE tasks SET state=previous_state WHERE business_id=?", {id});
            } else {
                if (b["kind"] == "errand" && decision == "no_refund") {
                    auto t = task(db, id);
                    require(!t["picked_at"].is_null(), 409, "REFUND_REQUIRED",
                            "Before pickup a full refund is required");
                }
                require(!(b["kind"] == "order" && responsibility == "merchant" &&
                          decision == "no_refund"),
                        409, "REFUND_REQUIRED", "Merchant failure requires full refund");
                cancel(db, b, reason, now, flag(p, "simulate_refund_failure"),
                       decision == "refund");
                if (b["kind"] == "errand" && decision == "no_refund")
                    settle(db, b, now);
            }
            db.exec("UPDATE businesses SET resolution=?,responsibility=? WHERE id=?",
                    {decision + ": " + reason, responsibility, id});
        } else if (action == "retry-refund") {
            admin(u);
            auto r = one(db, "SELECT * FROM refunds WHERE business_id=?", {id});
            require(
                db.query("SELECT business_id FROM settlements WHERE business_id=?", {id}).empty(),
                409, "ALREADY_SETTLED", "Cannot refund settlement");
            if (r["state"] != "refunded")
                db.exec("UPDATE refunds SET state=?,updated_at=? WHERE business_id=?",
                        {flag(p, "simulate_failure") ? "failed" : "refunded", now, id});
        } else
            throw Error(404, "NOT_FOUND", "Unknown operation");
        auto result = view(db, id);
        audit(db, uid, id, action, previous + " -> " + result["state"].get<std::string>(), now);
        return result;
    }
    throw Error(404, "NOT_FOUND", "Unknown endpoint");
}

void Service::maintenance() {
    Db db(path_);
    Transaction tx(db);
    auto now = clock_();
    auto expired = db.query(
        "SELECT * FROM businesses WHERE (state='pending_payment' AND created_at<=?) OR (state='pending_accept' AND paid_at<=?) OR (kind='errand' AND state='waiting_claim' AND published_at<=?)",
        {now - 600, now - 300, now - 1800});
    for (const auto &b : expired) {
        std::string reason = b["state"] == "pending_payment"  ? "payment_timeout"
                             : b["state"] == "pending_accept" ? "accept_timeout"
                                                              : "claim_timeout";
        cancel(db, b, reason, now);
        audit(db, nullptr, b["id"], reason, "cancelled", now);
    }
    auto secretExpired = db.query(
        "SELECT b.* FROM secrets s JOIN businesses b ON b.id=s.business_id WHERE s.created_at<=? AND b.state NOT IN ('completed','cancelled','exception')",
        {now - 604800});
    for (const auto &b : secretExpired) {
        db.exec(
            "UPDATE businesses SET previous_state=state,state='exception',exception_reason='credential_expired',cancel_pending=0 WHERE id=?",
            {b["id"]});
        db.exec("UPDATE tasks SET previous_state=state,state='exception' WHERE business_id=?",
                {b["id"]});
        audit(db, nullptr, b["id"], "credential_expired", "exception", now);
    }
    db.exec("DELETE FROM secrets WHERE created_at<=?", {now - 604800});
    db.exec("DELETE FROM logs WHERE created_at<=?", {now - 604800});
    db.exec("DELETE FROM sessions WHERE expires_at<=?", {now});
    tx.commit();
}
}
