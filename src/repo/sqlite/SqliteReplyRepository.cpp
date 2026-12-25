#include "repo/sqlite/SqliteReplyRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

int64_t SqliteReplyRepository::create(const Reply& r, ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO replies(thread_id,user_id,parent_reply_id,content,"
        "is_anonymous,is_deleted,created_at) VALUES(?,?,?,?,?,0,?)");
    s.bindInt64(1, r.threadId)
     .bindInt64(2, r.userId)
     .bindOptInt64(3, r.parentReplyId)
     .bindText(4, r.content)
     .bindInt(5, r.isAnonymous)
     .bindInt64(6, r.createdAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::optional<Reply> SqliteReplyRepository::findById(int64_t id) {
    SqliteStmt s(db_,
        "SELECT id,thread_id,user_id,parent_reply_id,content,is_anonymous,"
        "is_deleted,created_at FROM replies WHERE id=? AND is_deleted=0");
    s.bindInt64(1, id);
    if (!s.stepRow()) return std::nullopt;
    Reply r;
    r.id            = s.colInt64(0);
    r.threadId      = s.colInt64(1);
    r.userId        = s.colInt64(2);
    r.parentReplyId = s.colOptInt64(3);
    r.content       = s.colText(4);
    r.isAnonymous   = s.colInt(5);
    r.isDeleted     = s.colInt(6);
    r.createdAt     = s.colInt64(7);
    return r;
}

std::vector<ReplyListItem> SqliteReplyRepository::listByThread(
    int64_t threadId, Cursor c, int limit) {
    SqliteStmt s(db_,
        "SELECT r.id,r.user_id,u.username,COALESCE(u.avatar_key,''),"
        "r.parent_reply_id,r.content,r.is_anonymous,r.created_at "
        "FROM replies r JOIN users u ON u.id=r.user_id "
        "WHERE r.thread_id=? AND r.is_deleted=0 "
        "AND (r.created_at,r.id) > (?,?) "
        "ORDER BY r.created_at ASC, r.id ASC LIMIT ?");
    s.bindInt64(1, threadId)
     .bindInt64(2, c.createdAt)
     .bindInt64(3, c.id)
     .bindInt(4, limit);

    std::vector<ReplyListItem> out;
    while (s.stepRow()) {
        ReplyListItem x;
        x.id            = s.colInt64(0);
        x.userId        = s.colInt64(1);
        x.isAnonymous   = s.colInt(6);
        x.username      = x.isAnonymous ? "" : s.colText(2);
        x.avatarKey     = x.isAnonymous ? "" : s.colText(3);
        x.parentReplyId = s.colOptInt64(4);
        x.content       = s.colText(5);
        x.createdAt     = s.colInt64(7);
        out.push_back(std::move(x));
    }
    return out;
}

bool SqliteReplyRepository::softDelete(int64_t id, ITransaction*) {
    SqliteStmt s(db_, "UPDATE replies SET is_deleted=1 WHERE id=? AND is_deleted=0");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int SqliteReplyRepository::reparentChildren(int64_t oldParentId,
                                               std::optional<int64_t> newParentId,
                                               ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE replies SET parent_reply_id=? "
        "WHERE parent_reply_id=? AND is_deleted=0");
    s.bindOptInt64(1, newParentId).bindInt64(2, oldParentId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int64_t SqliteReplyRepository::countByThread(int64_t threadId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM replies "
                      "WHERE thread_id=? AND is_deleted=0");
    s.bindInt64(1, threadId);
    s.stepRow();
    return s.colInt64(0);
}


int SqliteReplyRepository::softDeleteByForum(int64_t forumId, ITransaction* ) {
    SqliteStmt s(db_,
        "UPDATE replies SET is_deleted = 1 "
        "WHERE thread_id IN (SELECT id FROM threads WHERE forum_id = ?) "
        "  AND is_deleted = 0");
    s.bindInt64(1, forumId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteReplyRepository::softDeleteByThread(int64_t threadId, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE replies SET is_deleted = 1 "
        "WHERE thread_id = ? AND is_deleted = 0");
    s.bindInt64(1, threadId);
    s.stepDone();
    return sqlite3_changes(db_);
}