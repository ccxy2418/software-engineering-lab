#pragma once
#include "json.hpp"
#include "sqlite3.h"
#include <stdexcept>
#include <string>
#include <vector>

namespace campus {
using Json = nlohmann::json;
using Params = std::vector<Json>;
struct Error : std::runtime_error {
    int status;
    std::string code;
    Error(int status, std::string code, std::string message)
        : std::runtime_error(std::move(message)), status(status), code(std::move(code)) {}
};
void require(bool ok, int status, const std::string &code, const std::string &message);
class Db {
    sqlite3 *handle_ = nullptr;

  public:
    explicit Db(const std::string &path);
    ~Db();
    Db(const Db &) = delete;
    Db &operator=(const Db &) = delete;
    Json query(const std::string &sql, const Params &params = {});
    int exec(const std::string &sql, const Params &params = {});
    long long insertId() const;
};
class Transaction {
    Db &db_;
    bool committed_ = false;

  public:
    explicit Transaction(Db &db) : db_(db) { db_.exec("BEGIN IMMEDIATE"); }
    void commit() {
        db_.exec("COMMIT");
        committed_ = true;
    }
    ~Transaction() {
        if (!committed_) {
            try {
                db_.exec("ROLLBACK");
            } catch (...) {
            }
        }
    }
};
std::string randomToken();
std::string sha256(const std::string &value);
std::string passwordHash(const std::string &password, const std::string &salt);
bool constantEqual(const std::string &a, const std::string &b);
long long unixTime();
void initialize(const std::string &path, bool seed);
}
