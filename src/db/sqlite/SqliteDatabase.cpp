#include "db/sqlite/SqliteDatabase.hpp"
#include "db/sqlite/SqliteTransaction.hpp"

#include <stdexcept>
#include <string>

SqliteDatabase::SqliteDatabase(const std::string& dbPath) {
    int rc = sqlite3_open_v2(
        dbPath.c_str(), &conn_,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
        nullptr);

    if (rc != SQLITE_OK) {
        std::string msg = conn_ ? sqlite3_errmsg(conn_) : "open failed";
        if (conn_) {
            sqlite3_close(conn_);
            conn_ = nullptr;
        }
        throw std::runtime_error("sqlite open failed: " + msg);
    }

    try {
        initPragmas();
    } catch (...) {
        sqlite3_close(conn_);
        conn_ = nullptr;
        throw;
    }

    try {
        users_        = std::make_unique<SqliteUserRepository>(conn_);
        forums_       = std::make_unique<SqliteForumRepository>(conn_);
        threads_      = std::make_unique<SqliteThreadRepository>(conn_);
        replies_      = std::make_unique<SqliteReplyRepository>(conn_);
        attachments_  = std::make_unique<SqliteAttachmentRepository>(conn_);
        likes_        = std::make_unique<SqliteLikeRepository>(conn_);
        favorites_    = std::make_unique<SqliteFavoriteRepository>(conn_);
        refreshTokens_ = std::make_unique<SqliteRefreshTokenRepository>(conn_);
        emailCodes_   = std::make_unique<SqliteEmailVerificationRepository>(conn_);
        messaging_    = std::make_unique<SqliteMessagingRepository>(conn_);
    } catch (...) {
        users_.reset();
        forums_.reset();
        threads_.reset();
        replies_.reset();
        attachments_.reset();
        likes_.reset();
        favorites_.reset();
        refreshTokens_.reset();
        emailCodes_.reset();
        messaging_.reset();
        sqlite3_close(conn_);
        conn_ = nullptr;
        throw;
    }
}

SqliteDatabase::~SqliteDatabase() {
    users_.reset();
    forums_.reset();
    threads_.reset();
    replies_.reset();
    attachments_.reset();
    likes_.reset();
    favorites_.reset();
    refreshTokens_.reset();
    emailCodes_.reset();
    messaging_.reset();

    if (conn_) {
        sqlite3_close(conn_);
        conn_ = nullptr;
    }
}

std::unique_ptr<ITransaction> SqliteDatabase::beginTransaction() {
    return std::make_unique<SqliteTransaction>(conn_);
}

void SqliteDatabase::initPragmas() {
    static const char* kPragmas[] = {
        "PRAGMA journal_mode=WAL;",
        "PRAGMA busy_timeout=5000;",
        "PRAGMA foreign_keys=ON;",
        "PRAGMA synchronous=NORMAL;",
    };

    for (const char* sql : kPragmas) {
        char* err = nullptr;
        if (sqlite3_exec(conn_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
            std::string msg = err ? err : "pragma failed";
            sqlite3_free(err);
            throw std::runtime_error("sqlite pragma failed: " + msg);
        }
    }
}