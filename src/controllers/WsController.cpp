#include "controllers/WsController.hpp"
#include "realtime/RealtimeHub.hpp"
#include "auth/JwtUtil.hpp"
#include "common/Time.hpp"

#include <json/json.h>
#include <jsoncpp/json/json.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace {

Json::Value buildMessageJson(const MessageItem& m) {
    Json::Value v;
    v["id"] = (Json::Int64)m.id;
    v["senderId"] = (Json::Int64)m.senderId;
    v["receiverId"] = (Json::Int64)m.receiverId;
    v["content"] = m.content;
    v["isRead"] = m.isRead;
    v["createdAt"] = (Json::Int64)m.createdAt;
    return v;
}

std::string trimText(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

} // namespace

void WsController::sendJson(const drogon::WebSocketConnectionPtr& conn, const Json::Value& payload) {
    if (!conn) return;
    Json::StreamWriterBuilder wb;
    wb["indentation"] = "";
    conn->send(Json::writeString(wb, payload));
}

void WsController::sendError(const drogon::WebSocketConnectionPtr& conn, const std::string& message) {
    Json::Value ev;
    ev["type"] = "error";
    ev["message"] = message;
    sendJson(conn, ev);
}

void WsController::handleNewConnection(const drogon::HttpRequestPtr& req, const drogon::WebSocketConnectionPtr& conn) {
    std::string token = req->getParameter("token");
    if (token.empty()) {
        const std::string auth = req->getHeader("Authorization");
        if (auth.rfind("Bearer ", 0) == 0) token = auth.substr(7);
    }
    std::optional<JwtUtil::Claims> claims;
    if (!token.empty()) claims = JwtUtil::verifyAccessToken(token);
    if (!claims) {
        Json::Value ev;
        ev["type"] = "error";
        ev["message"] = "未登录或 Token 已过期";
        sendJson(conn, ev);
        conn->forceClose();
        return;
    }
    RealtimeHub::instance().add(claims->userId, conn);
    Json::Value hello;
    hello["type"] = "hello";
    hello["userId"] = (Json::Int64)claims->userId;
    try {
        hello["unreadMessages"] = db_.messaging().unreadMessageCount(claims->userId);
        hello["unreadNotifications"] = db_.messaging().unreadNotificationCount(claims->userId);
    } catch (...) {
        hello["unreadMessages"] = 0;
        hello["unreadNotifications"] = 0;
    }
    sendJson(conn, hello);
}

void WsController::handleConnectionClosed(const drogon::WebSocketConnectionPtr& conn) {
    RealtimeHub::instance().remove(conn);
}

void WsController::handleNewMessage(const drogon::WebSocketConnectionPtr& conn, std::string&& message,
                                    const drogon::WebSocketMessageType& type) {
    if (type != drogon::WebSocketMessageType::Text) return;
    const int64_t userId = RealtimeHub::instance().userIdOf(conn);
    if (userId <= 0) return;

    Json::CharReaderBuilder rb;
    Json::Value msg;
    std::string errs;
    std::unique_ptr<Json::CharReader> reader(rb.newCharReader());
    if (!reader->parse(message.data(), message.data() + message.size(), &msg, &errs) || !msg.isObject()) {
        sendError(conn, "消息格式错误");
        return;
    }
    const std::string kind = msg.get("type", "").asString();
    try {
        if (kind == "ping") {
            Json::Value pong;
            pong["type"] = "pong";
            sendJson(conn, pong);
        } else if (kind == "pm") {
            handlePrivateMessage(userId, msg);
        } else if (kind == "read") {
            handleRead(userId, msg);
        } else if (kind == "notifications_read") {
            db_.messaging().markNotificationsRead(userId);
            Json::Value ev;
            ev["type"] = "notifications_read_ok";
            sendJson(conn, ev);
        } else {
            sendError(conn, "未知的消息类型");
        }
    } catch (const std::exception& e) {
        sendError(conn, std::string("处理失败：") + e.what());
    }
}

void WsController::handlePrivateMessage(int64_t userId, const Json::Value& msg) {
    const int64_t to = msg.get("to", 0).asInt64();
    std::string content = trimText(msg.get("content", "").asString());
    auto fail = [&](const std::string& message) {
        Json::Value ev;
        ev["type"] = "pm_error";
        ev["message"] = message;
        RealtimeHub::instance().sendTo(userId, ev);
    };
    if (to <= 0 || to == userId) { fail("不能给自己发私信"); return; }
    if (content.empty()) { fail("私信内容不能为空"); return; }
    if (content.size() > 3000) { fail("私信内容太长了"); return; }
    auto target = db_.users().findById(to);
    if (!target || target->id == 0 || target->status == 2) { fail("对方不存在"); return; }
    const bool mutual = db_.users().isFollowing(userId, to) && db_.users().isFollowing(to, userId);
    if (!mutual) {
        const int streak = db_.messaging().countUnansweredFrom(userId, to);
        if (streak >= 3) {
            fail("你们还没有互关，最多连发 3 条私信，等对方回复或互关后才能继续发");
            return;
        }
    }
    auto me = db_.users().findById(userId);
    const std::string myName = (me && !me->username.empty()) ? me->username : "同学";
    const int64_t now = timeutil::now();
    MessageItem item;
    item.id = db_.messaging().addMessage(userId, to, content, now);
    item.senderId = userId;
    item.receiverId = to;
    item.content = content;
    item.isRead = false;
    item.createdAt = now;

    Json::Value sent;
    sent["type"] = "pm_sent";
    sent["message"] = buildMessageJson(item);
    RealtimeHub::instance().sendTo(userId, sent);

    Json::Value push;
    push["type"] = "pm";
    push["message"] = buildMessageJson(item);
    push["fromName"] = myName;
    push["unread"] = db_.messaging().unreadMessageCount(to);
    RealtimeHub::instance().sendTo(to, push);
}

void WsController::handleRead(int64_t userId, const Json::Value& msg) {
    const int64_t peer = msg.get("peer", 0).asInt64();
    if (peer <= 0) return;
    const int changed = db_.messaging().markMessagesRead(userId, peer);
    Json::Value ev;
    ev["type"] = "read_ok";
    ev["peer"] = (Json::Int64)peer;
    ev["changed"] = changed;
    RealtimeHub::instance().sendTo(userId, ev);
    if (changed > 0) {
        Json::Value receipt;
        receipt["type"] = "read_receipt";
        receipt["readerId"] = (Json::Int64)userId;
        receipt["count"] = changed;
        RealtimeHub::instance().sendTo(peer, receipt);
    }
}
