#pragma once

#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>

#include <functional>

#include "db/IDatabase.hpp"

using ChatCallback = std::function<void(const drogon::HttpResponsePtr&)>;

class ChatController : public drogon::HttpController<ChatController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ChatController::conversations, "/api/messages/conversations", drogon::Get, "AuthFilter");
    ADD_METHOD_TO(ChatController::history, "/api/messages/with/{1}", drogon::Get, "AuthFilter");
    ADD_METHOD_TO(ChatController::markRead, "/api/messages/read", drogon::Post, "AuthFilter");
    ADD_METHOD_TO(ChatController::listNotifications, "/api/notifications", drogon::Get, "AuthFilter");
    ADD_METHOD_TO(ChatController::markNotificationsRead, "/api/notifications/read", drogon::Post, "AuthFilter");
    METHOD_LIST_END

    explicit ChatController(IDatabase& db) : db_(db) {}

    void conversations(const drogon::HttpRequestPtr& req, ChatCallback&& callback);
    void history(const drogon::HttpRequestPtr& req, ChatCallback&& callback, int64_t peerId);
    void markRead(const drogon::HttpRequestPtr& req, ChatCallback&& callback);
    void listNotifications(const drogon::HttpRequestPtr& req, ChatCallback&& callback);
    void markNotificationsRead(const drogon::HttpRequestPtr& req, ChatCallback&& callback);

private:
    IDatabase& db_;
};
