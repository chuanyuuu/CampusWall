#include "repo/sqlite/SqliteThreadRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

namespace {

Thread mapThread(SqliteStmt& s) {
    Thread t;
    t.id            = s.colInt64(0);
    t.forumId       = s.colInt64(1);
    t.userId        = s.colInt64(2);
    t.title         = s.colText(3);
    t.content       = s.colText(4);
    t.isAnonymous   = s.colInt(5);
    t.isOfficial    = s.colInt(6);
    t.isPinned      = s.colInt(7);
    t.views         = s.colInt64(8);
    t.replyCount    = s.colInt64(9);
    t.likeCount     = s.colInt64(10);
    t.favoriteCount = s.colInt64(11);
    t.isDeleted     = s.colInt(12);
    t.createdAt     = s.colInt64(13);
    t.updatedAt     = s.colInt64(14);
    return t;
}

ThreadListItem mapListItem(SqliteStmt& s) {
    ThreadListItem x;
    x.id          = s.colInt64(0);
    x.userId      = s.colInt64(1);
    x.title       = s.colText(2);
    x.isAnonymous = s.colInt(3);
    x.isOfficial  = s.colInt(4);
    x.isPinned    = s.colInt(5);
    x.replyCount  = s.colInt64(6);
    x.likeCount   = s.colInt64(7);
    x.coverKey    = s.colText(8);
    x.createdAt   = s.colInt64(9);
    x.forumId     = s.colInt64(10);
    x.isLiked     = false;
    x.isFavorited = false;
    return x;
}

constexpr const char* kListSelect =
    "SELECT t.id,t.user_id,t.title,t.is_anonymous,t.is_official,t.is_pinned,"
    "t.reply_count,t.like_count,"
    "COALESCE((SELECT a.storage_key FROM attachments a "
    "  WHERE a.thread_id=t.id AND a.status=2 AND a.is_deleted=0 "
    "  AND a.mime_type LIKE 'image/%' ORDER BY a.id LIMIT 1),''),"
    "t.created_at,t.forum_id ";

}

int64_t SqliteThreadRepository::create(const Thread& t, ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO threads(forum_id,user_id,title,content,is_anonymous,"
        "is_official,is_pinned,views,reply_count,like_count,favorite_count,"
        "is_deleted,created_at,updated_at) "
        "VALUES(?,?,?,?,?,?,?,0,0,0,0,0,?,?)");
    s.bindInt64(1, t.forumId)
     .bindInt64(2, t.userId)
     .bindText(3, t.title)
     .bindText(4, t.content)
     .bindInt(5, t.isAnonymous)
     .bindInt(6, t.isOfficial)
     .bindInt(7, t.isPinned)
     .bindInt64(8, t.createdAt)
     .bindInt64(9, t.updatedAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::optional<Thread> SqliteThreadRepository::findById(int64_t id) {
    SqliteStmt s(db_,
        "SELECT id,forum_id,user_id,title,content,is_anonymous,is_official,"
        "is_pinned,views,reply_count,like_count,favorite_count,is_deleted,"
        "created_at,updated_at FROM threads WHERE id=? AND is_deleted=0");
    s.bindInt64(1, id);
    if (!s.stepRow()) return std::nullopt;
    return mapThread(s);
}

std::vector<ThreadListItem> SqliteThreadRepository::list(
    const ThreadListQuery& q, int64_t viewerId) {
    std::string sql =
        "SELECT t.id,t.user_id,t.title,t.is_anonymous,t.is_official,t.is_pinned,"
        "t.reply_count,t.like_count,"
        "COALESCE((SELECT a.storage_key FROM attachments a "
        "  WHERE a.thread_id=t.id AND a.status=2 AND a.is_deleted=0 "
        "  AND a.mime_type LIKE 'image/%' ORDER BY a.id LIMIT 1),''),"
        "t.created_at,t.forum_id,"
        "EXISTS(SELECT 1 FROM likes l WHERE l.user_id=? AND l.target_type=1 AND l.target_id=t.id),"
        "EXISTS(SELECT 1 FROM favorites f WHERE f.user_id=? AND f.thread_id=t.id) "
        "FROM threads t WHERE t.is_deleted=0 ";
    if (q.forumId > 0) sql += "AND t.forum_id=? ";
    if (q.cursor) sql += "AND (t.created_at,t.id) < (?,?) ";
    sql += "ORDER BY t.is_pinned DESC, t.created_at DESC, t.id DESC LIMIT ?";

    SqliteStmt s(db_, sql);
    int i = 1;
    s.bindInt64(i++, viewerId);
    s.bindInt64(i++, viewerId);
    if (q.forumId > 0) {
        s.bindInt64(i++, q.forumId);
    }
    if (q.cursor) {
        s.bindInt64(i++, q.cursor->createdAt);
        s.bindInt64(i++, q.cursor->id);
    }
    s.bindInt(i, q.limit);

    std::vector<ThreadListItem> out;
    while (s.stepRow()) {
        ThreadListItem x;
        x.id          = s.colInt64(0);
        x.userId      = s.colInt64(1);
        x.title       = s.colText(2);
        x.isAnonymous = s.colInt(3);
        x.isOfficial  = s.colInt(4);
        x.isPinned    = s.colInt(5);
        x.replyCount  = s.colInt64(6);
        x.likeCount   = s.colInt64(7);
        x.coverKey    = s.colText(8);
        x.createdAt   = s.colInt64(9);
        x.forumId     = s.colInt64(10);
        x.isLiked     = s.colInt(11) != 0;
        x.isFavorited = s.colInt(12) != 0;
        out.push_back(std::move(x));
    }
    return out;
}

std::vector<ThreadListItem> SqliteThreadRepository::search(
    const std::string& keyword, 
    int64_t viewerId, 
    std::optional<Cursor> cursor, 
    int limit) 
{
    std::string sql = 
        "SELECT t.id, t.user_id, t.title, t.is_anonymous, t.reply_count, t.like_count, t.created_at, "
        "COALESCE((SELECT a.storage_key FROM attachments a "
        "          WHERE a.thread_id = t.id AND a.status = 2 AND a.is_deleted = 0 "
        "          AND a.mime_type LIKE 'image/%' ORDER BY a.id LIMIT 1), '') AS cover_key, "
        "EXISTS(SELECT 1 FROM likes l WHERE l.user_id = ? AND l.target_type = 1 AND l.target_id = t.id) AS is_liked, "
        "EXISTS(SELECT 1 FROM favorites f WHERE f.user_id = ? AND f.thread_id = t.id) AS is_favorited, "
        "t.forum_id "
        "FROM threads t "
        "WHERE t.is_deleted = 0 AND (t.title LIKE ? OR t.content LIKE ?) ";

    if (cursor.has_value()) {
        sql += "AND (t.created_at, t.id) < (?, ?) ";
    }
    
    sql += "ORDER BY t.created_at DESC, t.id DESC LIMIT ?";

    SqliteStmt s(db_, sql);
    int i = 1;
    
    s.bindInt64(i++, viewerId);
    s.bindInt64(i++, viewerId);
    
    std::string likeKeyword = "%" + keyword + "%";
    s.bindText(i++, likeKeyword); 
    s.bindText(i++, likeKeyword);
    
    if (cursor.has_value()) {
        s.bindInt64(i++, cursor->createdAt);
        s.bindInt64(i++, cursor->id);
    }
    
    s.bindInt(i++, limit);

    std::vector<ThreadListItem> out;
    while (s.stepRow()) {
        ThreadListItem item;
        item.id          = s.colInt64(0);
        item.userId      = s.colInt64(1);
        item.title       = s.colText(2);
        item.isAnonymous = s.colInt(3);
        item.replyCount  = s.colInt64(4);
        item.likeCount   = s.colInt64(5);
        item.createdAt   = s.colInt64(6);
        item.coverKey    = s.colText(7);
        item.isLiked     = s.colInt(8) != 0;
        item.isFavorited = s.colInt(9) != 0;
        item.forumId     = s.colInt64(10);
        
        out.push_back(std::move(item));
    }
    
    return out;
}

std::vector<ThreadListItem> SqliteThreadRepository::listByUser(
    int64_t userId, Cursor c, int limit) {
    std::string sql = std::string(kListSelect) +
        "FROM threads t WHERE t.user_id=? AND t.is_deleted=0 "
        "AND (t.created_at,t.id) < (?,?) "
        "ORDER BY t.created_at DESC, t.id DESC LIMIT ?";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId)
     .bindInt64(2, c.createdAt)
     .bindInt64(3, c.id)
     .bindInt(4, limit);
    std::vector<ThreadListItem> out;
    while (s.stepRow()) out.push_back(mapListItem(s));
    return out;
}

std::vector<ThreadListItem> SqliteThreadRepository::listPublicByUser(
    int64_t userId, Cursor c, int limit) {
    std::string sql = std::string(kListSelect) +
        "FROM threads t WHERE t.user_id=? AND t.is_deleted=0 AND t.is_anonymous=0 "
        "AND (t.created_at,t.id) < (?,?) "
        "ORDER BY t.created_at DESC, t.id DESC LIMIT ?";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId)
     .bindInt64(2, c.createdAt)
     .bindInt64(3, c.id)
     .bindInt(4, limit);
    std::vector<ThreadListItem> out;
    while (s.stepRow()) out.push_back(mapListItem(s));
    return out;
}

std::vector<ThreadListItem> SqliteThreadRepository::listLikedByUser(
    int64_t userId, Cursor c, int limit) {
    std::string sql = std::string(kListSelect) +
        "FROM threads t JOIN likes l ON l.target_id=t.id AND l.target_type=1 "
        "WHERE l.user_id=? AND t.is_deleted=0 "
        "AND (t.created_at,t.id) < (?,?) "
        "ORDER BY t.created_at DESC, t.id DESC LIMIT ?";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId)
     .bindInt64(2, c.createdAt)
     .bindInt64(3, c.id)
     .bindInt(4, limit);
    std::vector<ThreadListItem> out;
    while (s.stepRow()) out.push_back(mapListItem(s));
    return out;
}

std::vector<ThreadListItem> SqliteThreadRepository::listFavoritedByUser(
    int64_t userId, Cursor c, int limit) {
    std::string sql = std::string(kListSelect) +
        "FROM threads t JOIN favorites f ON f.thread_id=t.id "
        "WHERE f.user_id=? AND t.is_deleted=0 "
        "AND (t.created_at,t.id) < (?,?) "
        "ORDER BY t.created_at DESC, t.id DESC LIMIT ?";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId)
     .bindInt64(2, c.createdAt)
     .bindInt64(3, c.id)
     .bindInt(4, limit);
    std::vector<ThreadListItem> out;
    while (s.stepRow()) out.push_back(mapListItem(s));
    return out;
}

bool SqliteThreadRepository::softDelete(int64_t id, int64_t now, ITransaction*) {
    SqliteStmt s(db_, "UPDATE threads SET is_deleted=1,updated_at=? "
                      "WHERE id=? AND is_deleted=0");
    s.bindInt64(1, now).bindInt64(2, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteThreadRepository::incrReplyCount(int64_t id, int delta, int64_t now,
                                            ITransaction*) {
    SqliteStmt s(db_, "UPDATE threads SET reply_count=reply_count+?,updated_at=? "
                      "WHERE id=? AND is_deleted=0");
    s.bindInt(1, delta).bindInt64(2, now).bindInt64(3, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteThreadRepository::incrLikeCount(int64_t id, int delta, ITransaction*) {
    SqliteStmt s(db_, "UPDATE threads SET like_count=like_count+? WHERE id=?");
    s.bindInt(1, delta).bindInt64(2, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteThreadRepository::incrFavoriteCount(int64_t id, int delta, ITransaction*) {
    SqliteStmt s(db_, "UPDATE threads SET favorite_count=favorite_count+? "
                      "WHERE id=? AND is_deleted=0");
    s.bindInt(1, delta).bindInt64(2, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteThreadRepository::incrViewCount(int64_t id) {
    SqliteStmt s(db_, "UPDATE threads SET views=views+1 WHERE id=?");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int64_t SqliteThreadRepository::countByForum(int64_t forumId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM threads "
                      "WHERE forum_id=? AND is_deleted=0");
    s.bindInt64(1, forumId);
    s.stepRow();
    return s.colInt64(0);
}

int SqliteThreadRepository::softDeleteByForum(int64_t forumId, int64_t now, ITransaction* ) {
    SqliteStmt s(db_,
        "UPDATE threads SET is_deleted = 1, updated_at = ? "
        "WHERE forum_id = ? AND is_deleted = 0");
    s.bindInt64(1, now).bindInt64(2, forumId);
    s.stepDone();
    return sqlite3_changes(db_);
}
