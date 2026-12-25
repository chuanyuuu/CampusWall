#include "DatabaseFactory.hpp"

#include <sqlite3.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "db/sqlite/SqliteDatabase.hpp"
#include "db/sqlite/SqliteMigrator.hpp"

namespace {
const std::vector<std::string> kMigrationFiles = {
    "sql/sqlite/001_init.sql",
    "sql/sqlite/002_index.sql",
    "sql/sqlite/003_seed_forums.sql",
    "sql/sqlite/004_seed_guest_user.sql",
    "sql/sqlite/005_add_user_bio.sql",
    "sql/sqlite/006_messages_notifications.sql",
    "sql/sqlite/007_follows.sql",
    "sql/sqlite/008_email_verification_codes.sql",
};

void migrate(const std::string& dbPath) {
    sqlite3* conn = nullptr;
    const int rc = sqlite3_open_v2(dbPath.c_str(), &conn,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                                   nullptr);
    if (rc != SQLITE_OK) {
        const std::string msg = conn ? sqlite3_errmsg(conn) : "out of memory";
        if (conn) {
            sqlite3_close(conn);
        }
        throw std::runtime_error("sqlite open failed while migrating '" + dbPath +
                                 "': " + msg);
    }

    sqlite3_busy_timeout(conn, 5000);

    try {
        SqliteMigrator migrator(conn);
        migrator.run(kMigrationFiles);
    } catch (...) {
        sqlite3_close(conn);
        throw;
    }

    sqlite3_close(conn);
}

}  

std::unique_ptr<IDatabase> createDatabase(const DbConfig& cfg) {
    if (cfg.backend == "sqlite") {
        migrate(cfg.sqlitePath);
        return std::make_unique<SqliteDatabase>(cfg.sqlitePath);
    }
    throw std::invalid_argument("Unsupported database backend: " + cfg.backend);
}
