#include "repo/sqlite/SqliteRefreshTokenRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"
#include "common/Time.hpp"

#include <stdexcept>

namespace {

RefreshToken mapRt(SqliteStmt& s) {
    RefreshToken rt;
    rt.id         = s.colInt64(0);
    rt.userId     = s.colInt64(1);
    rt.tokenHash  = s.colText(2);
    rt.deviceInfo = s.colText(3);
    rt.expiresAt  = s.colInt64(4);
    rt.revoked    = s.colInt(5);
    rt.createdAt  = s.colInt64(6);
    return rt;
}

constexpr const char* kSelect =
    "SELECT id,user_id,token_hash,device_info,expires_at,revoked,created_at "
    "FROM refresh_tokens ";

} 

int64_t SqliteRefreshTokenRepository::create(const RefreshToken& rt, ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO refresh_tokens(user_id,token_hash,device_info,"
        "expires_at,revoked,created_at) VALUES(?,?,?,?,0,?) "
        "ON CONFLICT(user_id) DO UPDATE SET "
        "  token_hash  = excluded.token_hash,"
        "  device_info = excluded.device_info,"
        "  expires_at  = excluded.expires_at,"
        "  revoked     = 0,"
        "  created_at  = excluded.created_at "
        "RETURNING id");
    s.bindInt64(1, rt.userId)
     .bindText(2, rt.tokenHash)
     .bindText(3, rt.deviceInfo)
     .bindInt64(4, rt.expiresAt)
     .bindInt64(5, rt.createdAt);

    if (!s.stepRow()) {
        throw std::runtime_error("insert refresh_tokens returned no row");
    }
    const int64_t id = s.colInt64(0);
    s.stepDone();
    return id;
}

bool SqliteRefreshTokenRepository::revoke(const std::string& tokenHash, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE refresh_tokens SET revoked=1 "
        "WHERE token_hash=? AND revoked=0");
    s.bindText(1, tokenHash);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int SqliteRefreshTokenRepository::revokeAllByUser(int64_t userId, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE refresh_tokens SET revoked=1 WHERE user_id=? AND revoked=0");
    s.bindInt64(1, userId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteRefreshTokenRepository::deleteExpired(int64_t beforeTs) {
    SqliteStmt s(db_, "DELETE FROM refresh_tokens WHERE expires_at < ?");
    s.bindInt64(1, beforeTs);
    s.stepDone();
    return sqlite3_changes(db_);
}

std::optional<RefreshToken> SqliteRefreshTokenRepository::findByHash(
    const std::string& tokenHash) {
    SqliteStmt s(db_, std::string(kSelect) + "WHERE token_hash=?");
    s.bindText(1, tokenHash);
    if (!s.stepRow()) return std::nullopt;
    return mapRt(s);
}

std::vector<RefreshToken> SqliteRefreshTokenRepository::listActiveByUser(
    int64_t userId) {
    SqliteStmt s(db_, std::string(kSelect) +
        "WHERE user_id=? AND revoked=0 AND expires_at > ? "
        "ORDER BY created_at DESC");
    s.bindInt64(1, userId).bindInt64(2, timeutil::now());
    std::vector<RefreshToken> out;
    while (s.stepRow()) out.push_back(mapRt(s));
    return out;
}