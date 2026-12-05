#include "db/sqlite/SqliteTransaction.hpp"

#include <stdexcept>
#include <string>

SqliteTransaction::SqliteTransaction(sqlite3* db) : db_(db) {
    // BEGIN IMMEDIATE：立刻拿写锁，防止"读-校验-写"之间被插队。
    // 失败（如 SQLITE_BUSY）直接抛异常，调用方拿不到半成品 tx。
    exec("BEGIN IMMEDIATE;");
}

SqliteTransaction::~SqliteTransaction() {
    if (active_) {
        try {
            exec("ROLLBACK;");
        } catch (...) {
            // 忽略：析构里抛异常会 std::terminate
        }
    }
}

void SqliteTransaction::commit() {
    exec("COMMIT;");
    active_ = false;
}

void SqliteTransaction::rollback() {
    exec("ROLLBACK;");
    active_ = false;
}

void SqliteTransaction::exec(const char* sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "sqlite transaction error";
        sqlite3_free(err);
        throw std::runtime_error(msg);
    }
}