#include "repo/sqlite/SqliteUserRepository.hpp"
#include "common/Time.hpp"
#include "db/sqlite/SqliteStmt.hpp"
#include "models/User.hpp"
#include <optional>

namespace {

constexpr const char* kSelect =
    "SELECT id,username,password_hash,salt,bio,email,avatar_key,role,status,"
    "used_bytes,created_at,updated_at FROM users WHERE ";

User mapUser(SqliteStmt& s) {
    User u;
    u.id           = s.colInt64(0);
    u.username     = s.colText(1);
    u.passwordHash = s.colText(2);
    u.salt         = s.colText(3);
    u.bio          = s.colText(4);
    u.email        = s.colText(5);
    u.avatarKey    = s.colText(6);
    u.role         = s.colInt(7);
    u.status       = s.colInt(8);
    u.usedBytes    = s.colInt64(9);
    u.createdAt    = s.colInt64(10);
    u.updatedAt    = s.colInt64(11);
    return u;
}

}

std::optional<User> SqliteUserRepository::findById(int64_t id) {
    SqliteStmt s(db_, std::string(kSelect) + "id=?");
    s.bindInt64(1, id);
    if (!s.stepRow()) return std::nullopt;
    return mapUser(s);
}

std::optional<User> SqliteUserRepository::findByEmail(const std::string& email) {
    SqliteStmt s(db_, std::string(kSelect) + "email=?");
    s.bindText(1, email);
    if (!s.stepRow()) return std::nullopt;
    return mapUser(s);
}

std::optional<User> SqliteUserRepository::findByUsername(const std::string& name) {
    SqliteStmt s(db_, std::string(kSelect) + "username=?");
    s.bindText(1, name);
    if (!s.stepRow()) return std::nullopt;
    return mapUser(s);
}

std::vector<User> SqliteUserRepository::searchByUsername(const std::string& keyword, int limit) {
    std::vector<User> out;
    std::string escaped;
    escaped.reserve(keyword.size() + 8);
    for (char c : keyword) {
        if (c == '%' || c == '_' || c == '\\') escaped += '\\';
        escaped += c;
    }
    const std::string like = "%" + escaped + "%";
    const int lim = limit > 0 && limit <= 20 ? limit : 8;
    SqliteStmt s(db_, std::string(kSelect) + "username LIKE ? ESCAPE '\\' AND status=0 AND id>0 ORDER BY id ASC LIMIT ?");
    s.bindText(1, like);
    s.bindInt(2, lim);
    while (s.stepRow()) out.push_back(mapUser(s));
    return out;
}

int64_t SqliteUserRepository::create(const User& u, ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO users(username,password_hash,salt,bio,email,avatar_key,"
        "role,status,used_bytes,created_at,updated_at) "
        "VALUES(?,?,?,?,?,?,?,?,0,?,?)");
    s.bindText(1, u.username)
     .bindText(2, u.passwordHash)
     .bindText(3, u.salt)
     .bindText(4, u.bio)
     .bindText(5, u.email)
     .bindText(6, u.avatarKey)
     .bindInt(7, u.role)
     .bindInt(8, u.status)
     .bindInt64(9, u.createdAt)
     .bindInt64(10, u.updatedAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

bool SqliteUserRepository::updateAvatar(int64_t userId, const std::string& key) {
    SqliteStmt s(db_, "UPDATE users SET avatar_key=?,updated_at=? WHERE id=?");
    s.bindText(1, key).bindInt64(2, timeutil::now()).bindInt64(3, userId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteUserRepository::updatePassword(int64_t userId, const std::string& hash,
                                          const std::string& salt) {
    SqliteStmt s(db_, "UPDATE users SET password_hash=?,salt=?,updated_at=? WHERE id=?");
    s.bindText(1, hash).bindText(2, salt).bindInt64(3, timeutil::now()).bindInt64(4, userId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteUserRepository::updateBio(int64_t userId, std::string newBio) {
    SqliteStmt s(db_, "UPDATE users SET bio=?,updated_at=? WHERE id=?");
    s.bindText(1, newBio).bindInt64(2, timeutil::now()).bindInt64(3, userId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteUserRepository::updateUserName(int64_t userId, std::string newName) {
    SqliteStmt s(db_, "UPDATE users SET username=?,updated_at=? WHERE id=?");
    s.bindText(1, newName).bindInt64(2, timeutil::now()).bindInt64(3, userId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteUserRepository::isFollowing(int64_t followerId, int64_t followeeId) {
    SqliteStmt s(db_, "SELECT 1 FROM follows WHERE follower_id=? AND followee_id=? LIMIT 1");
    s.bindInt64(1, followerId).bindInt64(2, followeeId);
    return s.stepRow();
}

bool SqliteUserRepository::insertFollow(int64_t followerId, int64_t followeeId, int64_t createdAt) {
    SqliteStmt s(db_, "INSERT OR IGNORE INTO follows(follower_id,followee_id,created_at) VALUES(?,?,?)");
    s.bindInt64(1, followerId).bindInt64(2, followeeId).bindInt64(3, createdAt);
    s.stepDone();
    return sqlite3_changes(db_) > 0;
}

bool SqliteUserRepository::removeFollow(int64_t followerId, int64_t followeeId) {
    SqliteStmt s(db_, "DELETE FROM follows WHERE follower_id=? AND followee_id=?");
    s.bindInt64(1, followerId).bindInt64(2, followeeId);
    s.stepDone();
    return sqlite3_changes(db_) > 0;
}

int64_t SqliteUserRepository::countFollowers(int64_t userId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM follows WHERE followee_id=?");
    s.bindInt64(1, userId);
    if (!s.stepRow()) return 0;
    return s.colInt64(0);
}

int64_t SqliteUserRepository::countFollowing(int64_t userId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM follows WHERE follower_id=?");
    s.bindInt64(1, userId);
    if (!s.stepRow()) return 0;
    return s.colInt64(0);
}
