#include "repo/sqlite/SqliteLikeRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

bool SqliteLikeRepository::exists(int64_t userId, int targetType, int64_t targetId) {
    SqliteStmt s(db_,
        "SELECT 1 FROM likes WHERE user_id=? AND target_type=? AND target_id=?");
    s.bindInt64(1, userId).bindInt(2, targetType).bindInt64(3, targetId);
    return s.stepRow();
}

bool SqliteLikeRepository::add(int64_t userId, int targetType,
                               int64_t targetId, int64_t now) {
    SqliteStmt s(db_,
        "INSERT OR IGNORE INTO likes(user_id,target_type,target_id,created_at) "
        "VALUES(?,?,?,?)");
    s.bindInt64(1, userId).bindInt(2, targetType)
     .bindInt64(3, targetId).bindInt64(4, now);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteLikeRepository::remove(int64_t userId, int targetType, int64_t targetId) {
    SqliteStmt s(db_,
        "DELETE FROM likes WHERE user_id=? AND target_type=? AND target_id=?");
    s.bindInt64(1, userId).bindInt(2, targetType).bindInt64(3, targetId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int64_t SqliteLikeRepository::countByTarget(int targetType, int64_t targetId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM likes "
                      "WHERE target_type=? AND target_id=?");
    s.bindInt(1, targetType).bindInt64(2, targetId);
    s.stepRow();
    return s.colInt64(0);
}