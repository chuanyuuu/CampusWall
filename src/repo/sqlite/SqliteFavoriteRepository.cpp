#include "repo/sqlite/SqliteFavoriteRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

bool SqliteFavoriteRepository::exists(int64_t userId, int64_t threadId) {
    SqliteStmt s(db_, "SELECT 1 FROM favorites WHERE user_id=? AND thread_id=?");
    s.bindInt64(1, userId).bindInt64(2, threadId);
    return s.stepRow();
}

bool SqliteFavoriteRepository::add(int64_t userId, int64_t threadId, int64_t now) {
    SqliteStmt s(db_,
        "INSERT OR IGNORE INTO favorites(user_id,thread_id,created_at) "
        "VALUES(?,?,?)");
    s.bindInt64(1, userId).bindInt64(2, threadId).bindInt64(3, now);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteFavoriteRepository::remove(int64_t userId, int64_t threadId) {
    SqliteStmt s(db_, "DELETE FROM favorites WHERE user_id=? AND thread_id=?");
    s.bindInt64(1, userId).bindInt64(2, threadId);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int64_t SqliteFavoriteRepository::countByThread(int64_t threadId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM favorites WHERE thread_id=?");
    s.bindInt64(1, threadId);
    s.stepRow();
    return s.colInt64(0);
}