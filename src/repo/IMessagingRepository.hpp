#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct MessageItem {
    int64_t id = 0;
    int64_t senderId = 0;
    int64_t receiverId = 0;
    std::string content;
    bool isRead = false;
    int64_t createdAt = 0;
};

struct ConversationItem {
    int64_t peerId = 0;
    std::string peerName;
    std::string lastMessage;
    int64_t lastAt = 0;
    int unread = 0;
};

struct NotificationItem {
    int64_t id = 0;
    int64_t userId = 0;
    int64_t actorId = 0;
    std::string actorName;
    std::string type;
    int64_t threadId = 0;
    std::string threadTitle;
    std::string content;
    bool isRead = false;
    int64_t createdAt = 0;
};

class IMessagingRepository {
public:
    virtual ~IMessagingRepository() = default;

    virtual int64_t addMessage(int64_t senderId, int64_t receiverId, const std::string& content, int64_t createdAt) = 0;
    virtual std::vector<MessageItem> listMessages(int64_t userId, int64_t peerId, int64_t beforeId, int limit) = 0;
    virtual std::vector<ConversationItem> listConversations(int64_t userId) = 0;
    virtual int markMessagesRead(int64_t userId, int64_t peerId) = 0;
    virtual int unreadMessageCount(int64_t userId) = 0;
    virtual int countUnansweredFrom(int64_t senderId, int64_t receiverId) = 0;

    virtual int64_t addNotification(int64_t userId, int64_t actorId, const std::string& actorName,
                                    const std::string& type, int64_t threadId, const std::string& threadTitle,
                                    const std::string& content, int64_t createdAt) = 0;
    virtual std::vector<NotificationItem> listNotifications(int64_t userId, int limit) = 0;
    virtual int markNotificationsRead(int64_t userId) = 0;
    virtual int unreadNotificationCount(int64_t userId) = 0;
};
