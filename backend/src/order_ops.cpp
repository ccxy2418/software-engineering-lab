#include "order_ops.hpp"
#include "validator.hpp"

namespace campus {
Json one(Db &db, const std::string &sql, const Params &params) {
    auto rows = db.query(sql, params);
    require(!rows.empty(), 404, "NOT_FOUND", "Resource not found");
    return rows[0];
}

void admin(const Json &user) {
    require(user["admin"] == 1, 403, "FORBIDDEN", "Administrator required");
}

bool terminal(const Json &b) {
    return b["state"] == "completed" || b["state"] == "cancelled";
}

void audit(Db &db, const Json &user, const Json &businessId, const std::string &action,
           const std::string &result, long long now) {
    db.exec("INSERT INTO logs(user_id,business_id,action,result,created_at) VALUES(?,?,?,?,?)",
            {user, businessId, action, result, now});
}

Json business(Db &db, long long id) {
    return one(db, "SELECT * FROM businesses WHERE id=?", {id});
}

Json task(Db &db, long long id) {
    return one(db, "SELECT * FROM tasks WHERE business_id=?", {id});
}

void owner(const Json &user, const Json &b) {
    require(user["id"] == b["owner_id"], 403, "FORBIDDEN", "Business owner required");
}

void merchant(Db &db, const Json &user, const Json &b) {
    require(!b["store_id"].is_null(), 409, "WRONG_BUSINESS", "Ordinary order required");
    auto store = one(db, "SELECT * FROM stores WHERE id=?", {b["store_id"]});
    require(user["merchant"] == 1 && store["owner_id"] == user["id"], 403, "FORBIDDEN",
            "Store owner required");
}

void courier(const Json &user, const Json &t) {
    require(t["courier_id"] == user["id"], 403, "FORBIDDEN", "Current courier required");
    require(user["qualification"] == "active", 403, "QUALIFICATION_INACTIVE",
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

void canView(Db &db, const Json &user, const Json &b) {
    if (user["admin"] == 1 || user["id"] == b["owner_id"])
        return;
    if (!b["store_id"].is_null() &&
        !db.query("SELECT id FROM stores WHERE id=? AND owner_id=?", {b["store_id"], user["id"]})
             .empty())
        return;
    require(!db.query("SELECT id FROM tasks WHERE business_id=? AND courier_id=?",
                      {b["id"], user["id"]})
                 .empty(),
            403, "FORBIDDEN", "Resource outside account scope");
}

void refund(Db &db, const Json &b, const std::string &reason, long long now, bool fail) {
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

void cancel(Db &db, const Json &b, const std::string &reason, long long now, bool fail,
            bool doRefund) {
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

void validateAddress(Db &db, const Json &body) {
    auto id = integer(body, "area_id", 1, 1000000000);
    require(!db.query("SELECT id FROM areas WHERE id=? AND active=1", {id}).empty(), 400,
            "OUTSIDE_DELIVERY_AREA", "Delivery area unavailable");
    stringField(body, "address");
}
} // namespace campus
