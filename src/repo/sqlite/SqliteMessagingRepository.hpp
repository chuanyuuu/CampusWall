#pragma once

#include <sqlite3.h>
#include "repo/IMessagingRepository.hpp"

class SqliteMessagingRepository : public IMessagingRepository {
public:
    explicit SqliteMessagingRepository(sqlite3* db) : db_(db) {}

    int64_t addMessage(int64_t senderId, int64_t receiverId, const std::string& content, int64_t createdAt) override;
    std::vector<MessageItem> listMessages(int64_t userId, int64_t peerId, int64_t beforeId, int limit) override;
    std::vector<ConversationItem> listConversations(int64_t userId) override;
    int markMessagesRead(int64_t userId, int64_t peerId) override;
    int unreadMessageCount(int64_t userId) override;
    int countUnansweredFrom(int64_t senderId, int64_t receiverId) override;

    int64_t addNotification(int64_t userId, int64_t actorId, const std::string& actorName,
                            const std::string& type, int64_t threadId, const std::string& threadTitle,
                            const std::string& content, int64_t createdAt) override;
    std::vector<NotificationItem> listNotifications(int64_t userId, int limit) override;
    int markNotificationsRead(int64_t userId) override;
    int unreadNotificationCount(int64_t userId) override;

private:
    sqlite3* db_;
};
