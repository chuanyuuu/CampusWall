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
