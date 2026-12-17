#include "db.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <chrono>
#include <memory>

namespace campus {
void require(bool ok, int status, const std::string &code, const std::string &message) {
    if (!ok)
        throw Error(status, code, message);
}
Db::Db(const std::string &path) {
    if (sqlite3_open(path.c_str(), &handle_) != SQLITE_OK) {
        std::string message = handle_ ? sqlite3_errmsg(handle_) : "Cannot allocate database";
        if (handle_)
            sqlite3_close(handle_);
        throw std::runtime_error(message);
    }
    sqlite3_busy_timeout(handle_, 10000);
    exec("PRAGMA foreign_keys=ON");
}
Db::~Db() { sqlite3_close(handle_); }
Json Db::query(const std::string &sql, const Params &params) {
    sqlite3_stmt *raw = nullptr;
    if (sqlite3_prepare_v2(handle_, sql.c_str(), -1, &raw, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(handle_));
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(raw, sqlite3_finalize);
    for (size_t i = 0; i < params.size(); ++i) {
        const auto &v = params[i];
        int index = static_cast<int>(i + 1);
        int rc;
        if (v.is_null())
            rc = sqlite3_bind_null(raw, index);
        else if (v.is_number_integer())
            rc = sqlite3_bind_int64(raw, index, v.get<long long>());
        else if (v.is_boolean())
            rc = sqlite3_bind_int(raw, index, v.get<bool>() ? 1 : 0);
        else {
            auto s = v.is_string() ? v.get<std::string>() : v.dump();
            rc = sqlite3_bind_text(raw, index, s.c_str(), static_cast<int>(s.size()),
                                   SQLITE_TRANSIENT);
        }
        if (rc != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(handle_));
    }
    Json rows = Json::array();
    int rc;
    while ((rc = sqlite3_step(raw)) == SQLITE_ROW) {
        Json row = Json::object();
        for (int i = 0; i < sqlite3_column_count(raw); ++i) {
            std::string name = sqlite3_column_name(raw, i);
            if (sqlite3_column_type(raw, i) == SQLITE_NULL)
                row[name] = nullptr;
            else if (sqlite3_column_type(raw, i) == SQLITE_INTEGER)
                row[name] = sqlite3_column_int64(raw, i);
            else
                row[name] = std::string(reinterpret_cast<const char *>(sqlite3_column_text(raw, i)),
                                        sqlite3_column_bytes(raw, i));
        }
        rows.push_back(std::move(row));
    }
    if (rc != SQLITE_DONE) {
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
            throw Error(503, "DATABASE_BUSY", "Database busy; retry with the same request key");
        if (rc == SQLITE_CONSTRAINT)
            throw Error(409, "CONSTRAINT_CONFLICT", "Unique or relational constraint violated");
        throw std::runtime_error(sqlite3_errmsg(handle_));
    }
    return rows;
}
int Db::exec(const std::string &sql, const Params &params) {
    query(sql, params);
    return sqlite3_changes(handle_);
}
long long Db::insertId() const { return sqlite3_last_insert_rowid(handle_); }
std::string hex(const unsigned char *bytes, size_t n) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (size_t i = 0; i < n; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}
std::string randomToken() {
    unsigned char bytes[32];
    if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        throw std::runtime_error("Secure random generation failed");
    return hex(bytes, sizeof(bytes));
}
std::string passwordHash(const std::string &password, const std::string &salt) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                    BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
        throw std::runtime_error("Password algorithm unavailable");
    unsigned char digest[32];
    auto result = BCryptDeriveKeyPBKDF2(
        algorithm, reinterpret_cast<PUCHAR>(const_cast<char *>(password.data())),
        static_cast<ULONG>(password.size()),
        reinterpret_cast<PUCHAR>(const_cast<char *>(salt.data())), static_cast<ULONG>(salt.size()),
        600000, digest, sizeof(digest), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0)
        throw std::runtime_error("Password hashing failed");
    return hex(digest, sizeof(digest));
}
std::string sha256(const std::string &value) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA256 unavailable");
    unsigned char digest[32];
    auto result = BCryptHash(algorithm, nullptr, 0,
                             reinterpret_cast<PUCHAR>(const_cast<char *>(value.data())),
                             static_cast<ULONG>(value.size()), digest, sizeof(digest));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0)
        throw std::runtime_error("SHA256 failed");
    return hex(digest, sizeof(digest));
}
bool constantEqual(const std::string &a, const std::string &b) {
    if (a.size() != b.size())
        return false;
    unsigned char difference = 0;
    for (size_t i = 0; i < a.size(); ++i)
        difference |= a[i] ^ b[i];
    return difference == 0;
}
long long unixTime() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
void initialize(const std::string &path, bool seed) {
    Db db(path);
    db.exec("PRAGMA journal_mode=WAL");
    Transaction tx(db);
    const std::vector<std::string>
        schema =
            {"CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY,username TEXT UNIQUE NOT NULL,salt TEXT NOT NULL,password_hash TEXT NOT NULL,merchant INTEGER NOT NULL DEFAULT 0,admin INTEGER NOT NULL DEFAULT 0,qualification TEXT NOT NULL DEFAULT 'none',reviewer INTEGER REFERENCES users(id),reviewed_at INTEGER)", "CREATE TABLE IF NOT EXISTS sessions(token TEXT PRIMARY KEY,user_id INTEGER NOT NULL REFERENCES users(id),expires_at INTEGER NOT NULL)", "CREATE TABLE IF NOT EXISTS areas(id INTEGER PRIMARY KEY,name TEXT UNIQUE NOT NULL,active INTEGER NOT NULL DEFAULT 1)", "CREATE TABLE IF NOT EXISTS stores(id INTEGER PRIMARY KEY,owner_id INTEGER NOT NULL REFERENCES users(id),name TEXT NOT NULL,open INTEGER NOT NULL DEFAULT 1,delivery_fee INTEGER NOT NULL CHECK(delivery_fee>=0 AND delivery_fee<=10000))", "CREATE TABLE IF NOT EXISTS dishes(id INTEGER PRIMARY KEY,store_id INTEGER NOT NULL REFERENCES stores(id),name TEXT NOT NULL,category TEXT NOT NULL,price INTEGER NOT NULL CHECK(price BETWEEN 1 AND 1000000),stock INTEGER NOT NULL CHECK(stock BETWEEN 0 AND 1000),on_sale INTEGER NOT NULL DEFAULT 1)", "CREATE TABLE IF NOT EXISTS carts(user_id INTEGER NOT NULL REFERENCES users(id),dish_id INTEGER NOT NULL REFERENCES dishes(id),quantity INTEGER NOT NULL CHECK(quantity BETWEEN 1 AND 1000),PRIMARY KEY(user_id,dish_id))", "CREATE TABLE IF NOT EXISTS businesses(id INTEGER PRIMARY KEY,kind TEXT NOT NULL CHECK(kind IN ('order','errand')),owner_id INTEGER NOT NULL REFERENCES users(id),store_id INTEGER REFERENCES stores(id),state TEXT NOT NULL,amount INTEGER NOT NULL CHECK(amount>0),fee INTEGER NOT NULL CHECK(fee>=0),address TEXT NOT NULL,area_id INTEGER NOT NULL REFERENCES areas(id),created_at INTEGER NOT NULL,paid_at INTEGER,published_at INTEGER,made INTEGER NOT NULL DEFAULT 0,stock_restored INTEGER NOT NULL DEFAULT 0,cabinet TEXT,description TEXT,cancel_pending INTEGER NOT NULL DEFAULT 0,cancel_reason TEXT,exception_reason TEXT,previous_state TEXT,exception_admin INTEGER REFERENCES users(id),resolution TEXT,responsibility TEXT)", "CREATE TABLE IF NOT EXISTS order_items(id INTEGER PRIMARY KEY,business_id INTEGER NOT NULL REFERENCES businesses(id),dish_id INTEGER NOT NULL REFERENCES dishes(id),name TEXT NOT NULL,price INTEGER NOT NULL,quantity INTEGER NOT NULL)", "CREATE TABLE IF NOT EXISTS tasks(id INTEGER PRIMARY KEY,business_id INTEGER UNIQUE NOT NULL REFERENCES businesses(id),courier_id INTEGER REFERENCES users(id),state TEXT NOT NULL,claimed_at INTEGER,picked_at INTEGER,delivered_at INTEGER,completed_at INTEGER,previous_state TEXT)", "CREATE TABLE IF NOT EXISTS payments(business_id INTEGER PRIMARY KEY REFERENCES businesses(id),amount INTEGER NOT NULL CHECK(amount>0),paid_at INTEGER NOT NULL)", "CREATE TABLE IF NOT EXISTS refunds(business_id INTEGER PRIMARY KEY REFERENCES businesses(id),amount INTEGER NOT NULL CHECK(amount>0),state TEXT NOT NULL,reason TEXT NOT NULL,updated_at INTEGER NOT NULL)", "CREATE TABLE IF NOT EXISTS settlements(business_id INTEGER PRIMARY KEY REFERENCES businesses(id),courier_id INTEGER NOT NULL REFERENCES users(id),amount INTEGER NOT NULL CHECK(amount>0),created_at INTEGER NOT NULL)", "CREATE TABLE IF NOT EXISTS secrets(business_id INTEGER PRIMARY KEY REFERENCES businesses(id),pickup_code TEXT NOT NULL,contact TEXT NOT NULL,created_at INTEGER NOT NULL,disclosed INTEGER NOT NULL DEFAULT 0)", "CREATE TABLE IF NOT EXISTS requests(user_id INTEGER NOT NULL REFERENCES users(id),request_key TEXT NOT NULL,route TEXT NOT NULL,body TEXT NOT NULL,result TEXT NOT NULL,PRIMARY KEY(user_id,request_key))", "CREATE TABLE IF NOT EXISTS logs(id INTEGER PRIMARY KEY,user_id INTEGER REFERENCES users(id),business_id INTEGER REFERENCES businesses(id),action TEXT NOT NULL,result TEXT NOT NULL,created_at INTEGER NOT NULL)", "CREATE INDEX IF NOT EXISTS business_owner ON businesses(owner_id,created_at)", "CREATE INDEX IF NOT EXISTS business_timeout ON businesses(state,created_at,paid_at,published_at)", "CREATE INDEX IF NOT EXISTS tasks_courier ON tasks(courier_id,state)", "CREATE INDEX IF NOT EXISTS dishes_store ON dishes(store_id,category,price)", "CREATE INDEX IF NOT EXISTS logs_time ON logs(created_at)"};
    for (const auto &sql : schema)
        db.exec(sql);
    if (seed && db.query("SELECT id FROM users LIMIT 1").empty()) {
        for (const auto &name :
             {"customer", "customer2", "merchant", "courier", "courier2", "admin"}) {
            std::string salt = randomToken();
            db.exec(
                "INSERT INTO users(username,salt,password_hash,merchant,admin,qualification) VALUES(?,?,?,?,?,?)",
                {name, salt, passwordHash("Demo12345!", salt), std::string(name) == "merchant",
                 std::string(name) == "admin",
                 std::string(name).find("courier") == 0 ? "active" : "none"});
        }
        db.exec("INSERT INTO areas(name) VALUES('North dormitory'),('South dormitory')");
        db.exec("INSERT INTO stores(owner_id,name,delivery_fee) VALUES(3,'Campus Kitchen',200)");
        db.exec(
            "INSERT INTO dishes(store_id,name,category,price,stock) VALUES(1,'Chicken rice','Rice',1800,100),(1,'Tomato noodles','Noodles',1200,100)");
    }
    tx.commit();
}
}
