#include "repo/sqlite/SqliteAttachmentRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

namespace {

std::string buildIn(size_t n) {
    if (n == 0) return "";
    std::string s = "?";
    for (size_t i = 1; i < n; ++i) s += ",?";
    return s;
}

constexpr const char* kSelectFull =
    "SELECT id,user_id,thread_id,reply_id,real_filename,storage_key,mime_type,"
    "file_size,sha256,width,height,duration_ms,poster_key,status,is_deleted,"
    "created_at,updated_at FROM attachments ";

Attachment mapAttachment(SqliteStmt& s) {
    Attachment a;
    a.id           = s.colInt64(0);
    a.userId       = s.colInt64(1);
    a.threadId     = s.colOptInt64(2);
    a.replyId      = s.colOptInt64(3);
    a.realFilename = s.colText(4);
    a.storageKey   = s.colText(5);
    a.mimeType     = s.colText(6);
    a.fileSize     = s.colInt64(7);
    a.sha256       = s.colText(8);
    a.width        = s.colInt(9);
    a.height       = s.colInt(10);
    a.durationMs   = s.colInt(11);
    a.posterKey    = s.colText(12);
    a.status       = s.colInt(13);
    a.isDeleted    = s.colInt(14);
    a.createdAt    = s.colInt64(15);
    a.updatedAt    = s.colInt64(16);
    return a;
}

} 

int64_t SqliteAttachmentRepository::createPlaceholder(const Attachment& a,
                                                      ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO attachments(user_id,thread_id,reply_id,real_filename,"
        "storage_key,mime_type,file_size,sha256,width,height,duration_ms,"
        "poster_key,status,is_deleted,created_at,updated_at) "
        "VALUES(?,NULL,NULL,?,?,?,?,?,?,?,?,?,0,0,?,?)");
    s.bindInt64(1, a.userId)
     .bindText(2, a.realFilename)
     .bindText(3, a.storageKey)
     .bindText(4, a.mimeType)
     .bindInt64(5, a.fileSize)
     .bindText(6, a.sha256)
     .bindInt(7, a.width)
     .bindInt(8, a.height)
     .bindInt(9, a.durationMs)
     .bindText(10, a.posterKey)
     .bindInt64(11, a.createdAt)
     .bindInt64(12, a.updatedAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::vector<AttachmentBrief> SqliteAttachmentRepository::findBrief(
    int64_t userId, const std::vector<int64_t>& ids, int status) {
    if (ids.empty()) return {};
    std::string extra = (status == 1)
        ? "AND thread_id IS NULL AND reply_id IS NULL "
        : "";
    SqliteStmt s(db_,
        "SELECT id,user_id,thread_id,reply_id,status,is_deleted "
        "FROM attachments WHERE id IN (" + buildIn(ids.size()) + ") "
        "AND user_id=? AND status=" + std::to_string(status) +
        " " + extra + "AND is_deleted=0");
    int i = 1;
    for (auto id : ids) s.bindInt64(i++, id);
    s.bindInt64(i, userId);

    std::vector<AttachmentBrief> out;
    while (s.stepRow()) {
        AttachmentBrief b;
        b.id        = s.colInt64(0);
        b.userId    = s.colInt64(1);
        b.threadId  = s.colOptInt64(2);
        b.replyId   = s.colOptInt64(3);
        b.status    = s.colInt(4);
        b.isDeleted = s.colInt(5);
        out.push_back(b);
    }
    return out;
}

std::vector<AttachmentBrief> SqliteAttachmentRepository::findPending(
    int64_t userId, const std::vector<int64_t>& ids) {
    return findBrief(userId, ids, /*status=*/0);
}

std::vector<AttachmentBrief> SqliteAttachmentRepository::findForBind(
    int64_t userId, const std::vector<int64_t>& ids) {
    return findBrief(userId, ids, /*status=*/1);
}

int SqliteAttachmentRepository::markReady(
    int64_t userId, const std::vector<int64_t>& ids, int64_t now) {
    if (ids.empty()) return 0;
    SqliteStmt s(db_,
        "UPDATE attachments SET status=1,updated_at=? "
        "WHERE id IN (" + buildIn(ids.size()) + ") "
        "AND user_id=? AND status=0 AND is_deleted=0");
    int i = 1;
    s.bindInt64(i++, now);
    for (auto id : ids) s.bindInt64(i++, id);
    s.bindInt64(i, userId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteAttachmentRepository::bindToThread(
    int64_t threadId, int64_t userId, const std::vector<int64_t>& ids,
    int64_t now, ITransaction*) {
    if (ids.empty()) return 0;
    SqliteStmt s(db_,
        "UPDATE attachments SET thread_id=?,status=2,updated_at=? "
        "WHERE id IN (" + buildIn(ids.size()) + ") "
        "AND user_id=? AND thread_id IS NULL AND reply_id IS NULL "
        "AND status=1 AND is_deleted=0");
    int i = 1;
    s.bindInt64(i++, threadId);
    s.bindInt64(i++, now);
    for (auto id : ids) s.bindInt64(i++, id);
    s.bindInt64(i, userId);
    s.stepDone();
    return sqlite3_changes(db_);
}

std::vector<Attachment> SqliteAttachmentRepository::findByThread(int64_t threadId) {
    SqliteStmt s(db_, std::string(kSelectFull) +
        "WHERE thread_id=? AND status=2 AND is_deleted=0 ORDER BY id ASC");
    s.bindInt64(1, threadId);
    std::vector<Attachment> out;
    while (s.stepRow()) out.push_back(mapAttachment(s));
    return out;
}

std::optional<Attachment> SqliteAttachmentRepository::findById(int64_t id) {
    SqliteStmt s(db_, std::string(kSelectFull) + "WHERE id=? AND is_deleted=0");
    s.bindInt64(1, id);
    if (!s.stepRow()) return std::nullopt;
    return mapAttachment(s);
}

std::optional<std::string> SqliteAttachmentRepository::findCoverKey(int64_t threadId) {
    SqliteStmt s(db_,
        "SELECT storage_key FROM attachments "
        "WHERE thread_id=? AND status=2 AND is_deleted=0 "
        "AND mime_type LIKE 'image/%' ORDER BY id ASC LIMIT 1");
    s.bindInt64(1, threadId);
    if (!s.stepRow()) return std::nullopt;
    return s.colText(0);
}

std::vector<Attachment> SqliteAttachmentRepository::findOrphans(
    int64_t beforeTs, int limit) {
    SqliteStmt s(db_, std::string(kSelectFull) +
        "WHERE thread_id IS NULL AND reply_id IS NULL "
        "AND status IN (0,1) AND is_deleted=0 AND created_at < ? "
        "ORDER BY created_at ASC LIMIT ?");
    s.bindInt64(1, beforeTs).bindInt(2, limit);
    std::vector<Attachment> out;
    while (s.stepRow()) out.push_back(mapAttachment(s));
    return out;
}

bool SqliteAttachmentRepository::hardDelete(int64_t id, ITransaction*) {
    SqliteStmt s(db_, "DELETE FROM attachments WHERE id=?");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int SqliteAttachmentRepository::softDeleteByForum(int64_t forumId, int64_t now, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE attachments SET is_deleted = 1, updated_at = ? "
        "WHERE thread_id IN (SELECT id FROM threads WHERE forum_id = ?) "
        "  AND is_deleted = 0");
    s.bindInt64(1, now).bindInt64(2, forumId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteAttachmentRepository::softDeleteByThread(int64_t threadId, int64_t now,
                                                   ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE attachments SET is_deleted = 1, updated_at = ? "
        "WHERE thread_id = ? AND is_deleted = 0");
    s.bindInt64(1, now).bindInt64(2, threadId);
    s.stepDone();
    return sqlite3_changes(db_);
}