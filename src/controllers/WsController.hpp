#pragma once

#include <drogon/WebSocketController.h>
#include <drogon/WebSocketConnection.h>
#include <drogon/HttpRequest.h>

#include "db/IDatabase.hpp"

class WsController : public drogon::WebSocketController<WsController, false> {
public:
    WS_PATH_LIST_BEGIN
    WS_PATH_ADD("/ws");
    WS_PATH_LIST_END

    explicit WsController(IDatabase& db) : db_(db) {}

    void handleNewMessage(const drogon::WebSocketConnectionPtr& conn, std::string&& message,
                          const drogon::WebSocketMessageType& type) override;
    void handleNewConnection(const drogon::HttpRequestPtr& req, const drogon::WebSocketConnectionPtr& conn) override;
    void handleConnectionClosed(const drogon::WebSocketConnectionPtr& conn) override;

private:
    void sendJson(const drogon::WebSocketConnectionPtr& conn, const Json::Value& payload);
    void sendError(const drogon::WebSocketConnectionPtr& conn, const std::string& message);
    void handlePrivateMessage(int64_t userId, const Json::Value& msg);
    void handleRead(int64_t userId, const Json::Value& msg);
    IDatabase& db_;
};
