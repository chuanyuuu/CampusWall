#include "repo/sqlite/SqliteMessagingRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

#include <algorithm>
#include <stdexcept>

int64_t SqliteMessagingRepository::addMessage(int64_t senderId, int64_t receiverId, const std::string& content, int64_t createdAt) {
    SqliteStmt s(db_, "INSERT INTO messages(sender_id,receiver_id,content,is_read,created_at) VALUES(?,?,?,0,?)");
    s.bindInt64(1, senderId).bindInt64(2, receiverId).bindText(3, content).bindInt64(4, createdAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::vector<MessageItem> SqliteMessagingRepository::listMessages(int64_t userId, int64_t peerId, int64_t beforeId, int limit) {
    const int lim = limit > 0 && limit <= 100 ? limit : 30;
    std::string sql =
        "SELECT id,sender_id,receiver_id,content,is_read,created_at FROM messages "
        "WHERE ((sender_id=? AND receiver_id=?) OR (sender_id=? AND receiver_id=?))";
    if (beforeId > 0) sql += " AND id < ?";
    sql += " ORDER BY id DESC LIMIT ?";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId).bindInt64(2, peerId).bindInt64(3, peerId).bindInt64(4, userId);
    int idx = 5;
    if (beforeId > 0) s.bindInt64(idx++, beforeId);
    s.bindInt(idx, lim);
    std::vector<MessageItem> out;
    while (s.stepRow()) {
        MessageItem m;
        m.id = s.colInt64(0);
        m.senderId = s.colInt64(1);
        m.receiverId = s.colInt64(2);
        m.content = s.colText(3);
        m.isRead = s.colInt(4) != 0;
        m.createdAt = s.colInt64(5);
        out.push_back(std::move(m));
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::vector<ConversationItem> SqliteMessagingRepository::listConversations(int64_t userId) {
    const char* sql =
        "WITH pairs AS ("
        "  SELECT CASE WHEN sender_id=? THEN receiver_id ELSE sender_id END AS peer_id, id, receiver_id, is_read, content, created_at "
        "  FROM messages WHERE sender_id=? OR receiver_id=?"
        ") "
        "SELECT p.peer_id, u.username, "
        "  (SELECT content FROM pairs p2 WHERE p2.peer_id=p.peer_id ORDER BY p2.id DESC LIMIT 1), "
        "  MAX(p.id) AS last_id, "
        "  (SELECT created_at FROM pairs p4 WHERE p4.peer_id=p.peer_id ORDER BY p4.id DESC LIMIT 1), "
        "  (SELECT COUNT(*) FROM pairs p3 WHERE p3.peer_id=p.peer_id AND p3.receiver_id=? AND p3.is_read=0) "
        "FROM pairs p JOIN users u ON u.id = p.peer_id "
        "GROUP BY p.peer_id ORDER BY last_id DESC LIMIT 50";
    SqliteStmt s(db_, sql);
    s.bindInt64(1, userId).bindInt64(2, userId).bindInt64(3, userId).bindInt64(4, userId);
    std::vector<ConversationItem> out;
    while (s.stepRow()) {
        ConversationItem c;
        c.peerId = s.colInt64(0);
        c.peerName = s.colText(1);
        c.lastMessage = s.colText(2);
        c.lastAt = s.colInt64(4);
        c.unread = s.colInt(5);
        out.push_back(std::move(c));
    }
    return out;
}

int SqliteMessagingRepository::markMessagesRead(int64_t userId, int64_t peerId) {
    SqliteStmt s(db_, "UPDATE messages SET is_read=1 WHERE receiver_id=? AND sender_id=? AND is_read=0");
    s.bindInt64(1, userId).bindInt64(2, peerId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteMessagingRepository::unreadMessageCount(int64_t userId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM messages WHERE receiver_id=? AND is_read=0");
    s.bindInt64(1, userId);
    if (!s.stepRow()) return 0;
    return static_cast<int>(s.colInt64(0));
}

int SqliteMessagingRepository::countUnansweredFrom(int64_t senderId, int64_t receiverId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM messages WHERE sender_id=? AND receiver_id=? AND id > COALESCE((SELECT MAX(id) FROM messages WHERE sender_id=? AND receiver_id=?), 0)");
    s.bindInt64(1, senderId).bindInt64(2, receiverId).bindInt64(3, receiverId).bindInt64(4, senderId);
    if (!s.stepRow()) return 0;
    return static_cast<int>(s.colInt64(0));
}

int64_t SqliteMessagingRepository::addNotification(int64_t userId, int64_t actorId, const std::string& actorName,
                                                   const std::string& type, int64_t threadId, const std::string& threadTitle,
                                                   const std::string& content, int64_t createdAt) {
    SqliteStmt s(db_, "INSERT INTO notifications(user_id,actor_id,actor_name,type,thread_id,thread_title,content,is_read,created_at) VALUES(?,?,?,?,?,?,?,0,?)");
    s.bindInt64(1, userId).bindInt64(2, actorId).bindText(3, actorName).bindText(4, type)
     .bindInt64(5, threadId).bindText(6, threadTitle).bindText(7, content).bindInt64(8, createdAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::vector<NotificationItem> SqliteMessagingRepository::listNotifications(int64_t userId, int limit) {
    const int lim = limit > 0 && limit <= 100 ? limit : 30;
    SqliteStmt s(db_, "SELECT id,user_id,actor_id,actor_name,type,thread_id,thread_title,content,is_read,created_at FROM notifications WHERE user_id=? ORDER BY id DESC LIMIT ?");
    s.bindInt64(1, userId).bindInt(2, lim);
    std::vector<NotificationItem> out;
    while (s.stepRow()) {
        NotificationItem n;
        n.id = s.colInt64(0);
        n.userId = s.colInt64(1);
        n.actorId = s.colInt64(2);
        n.actorName = s.colText(3);
        n.type = s.colText(4);
        n.threadId = s.colInt64(5);
        n.threadTitle = s.colText(6);
        n.content = s.colText(7);
        n.isRead = s.colInt(8) != 0;
        n.createdAt = s.colInt64(9);
        out.push_back(std::move(n));
    }
    return out;
}

int SqliteMessagingRepository::markNotificationsRead(int64_t userId) {
    SqliteStmt s(db_, "UPDATE notifications SET is_read=1 WHERE user_id=? AND is_read=0");
    s.bindInt64(1, userId);
    s.stepDone();
    return sqlite3_changes(db_);
}

int SqliteMessagingRepository::unreadNotificationCount(int64_t userId) {
    SqliteStmt s(db_, "SELECT COUNT(*) FROM notifications WHERE user_id=? AND is_read=0");
    s.bindInt64(1, userId);
    if (!s.stepRow()) return 0;
    return static_cast<int>(s.colInt64(0));
}
