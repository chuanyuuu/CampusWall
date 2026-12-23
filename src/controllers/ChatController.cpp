#include "controllers/ChatController.hpp"
#include "common/Response.hpp"
#include "realtime/RealtimeHub.hpp"

#include <json/json.h>
#include <jsoncpp/json/json.h>

#include <cstdlib>
#include <string>

namespace {

int64_t viewerOf(const drogon::HttpRequestPtr& req) {
    const std::string raw = req->attributes()->get<std::string>("userId");
    if (raw.empty()) return 0;
    try { return std::stoll(raw); } catch (...) { return 0; }
}

Json::Value messageToJson(const MessageItem& m) {
    Json::Value v;
    v["id"] = (Json::Int64)m.id;
    v["senderId"] = (Json::Int64)m.senderId;
    v["receiverId"] = (Json::Int64)m.receiverId;
    v["content"] = m.content;
    v["isRead"] = m.isRead;
    v["createdAt"] = (Json::Int64)m.createdAt;
    return v;
}

Json::Value notificationToJson(const NotificationItem& n) {
    Json::Value v;
    v["id"] = (Json::Int64)n.id;
    v["kind"] = n.type;
    v["actorId"] = (Json::Int64)n.actorId;
    v["actorName"] = n.actorName;
    v["threadId"] = (Json::Int64)n.threadId;
    v["threadTitle"] = n.threadTitle;
    v["content"] = n.content;
    v["isRead"] = n.isRead;
    v["createdAt"] = (Json::Int64)n.createdAt;
    return v;
}

} // namespace

void ChatController::conversations(const drogon::HttpRequestPtr& req, ChatCallback&& callback) {
    const int64_t userId = viewerOf(req);
    if (userId <= 0) { callback(Response::unauthorized()); return; }
    try {
        Json::Value arr(Json::arrayValue);
        for (const auto& c : db_.messaging().listConversations(userId)) {
            Json::Value v;
            v["peerId"] = (Json::Int64)c.peerId;
            v["peerName"] = c.peerName;
            v["lastMessage"] = c.lastMessage;
            v["lastAt"] = (Json::Int64)c.lastAt;
            v["unread"] = c.unread;
            try {
                v["isMutual"] = db_.users().isFollowing(userId, c.peerId) && db_.users().isFollowing(c.peerId, userId);
            } catch (...) {
                v["isMutual"] = false;
            }
            arr.append(v);
        }
        Json::Value res;
        res["conversations"] = arr;
        res["unreadTotal"] = db_.messaging().unreadMessageCount(userId);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::json(500, Json::Value{std::string("加载失败：") + e.what()}));
    }
}

void ChatController::history(const drogon::HttpRequestPtr& req, ChatCallback&& callback, int64_t peerId) {
    const int64_t userId = viewerOf(req);
    if (userId <= 0) { callback(Response::unauthorized()); return; }
    if (peerId <= 0) { callback(Response::badRequest("对方不存在")); return; }
    try {
        int64_t before = 0;
        const std::string beforeRaw = req->getParameter("before");
        if (!beforeRaw.empty()) before = std::atoll(beforeRaw.c_str());
        int limit = 30;
        const std::string limitRaw = req->getParameter("limit");
        if (!limitRaw.empty()) limit = std::atoi(limitRaw.c_str());

        auto peer = db_.users().findById(peerId);
        Json::Value peerJson;
        peerJson["id"] = (Json::Int64)peerId;
        peerJson["username"] = (peer && !peer->username.empty()) ? peer->username : "未知用户";
        const bool iFollow = db_.users().isFollowing(userId, peerId);
        const bool peerFollow = db_.users().isFollowing(peerId, userId);
        const bool mutual = iFollow && peerFollow;
        const int unanswered = db_.messaging().countUnansweredFrom(userId, peerId);
        peerJson["isFollowing"] = iFollow;
        peerJson["followsMe"] = peerFollow;
        peerJson["isMutual"] = mutual;

        Json::Value arr(Json::arrayValue);
        for (const auto& m : db_.messaging().listMessages(userId, peerId, before, limit)) {
            arr.append(messageToJson(m));
        }
        Json::Value res;
        res["peer"] = peerJson;
        res["messages"] = arr;
        res["mutual"] = mutual;
        res["unanswered"] = unanswered;
        res["canSend"] = mutual || unanswered < 3;
        res["limit"] = 3;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::json(500, Json::Value{std::string("加载失败：") + e.what()}));
    }
}

void ChatController::markRead(const drogon::HttpRequestPtr& req, ChatCallback&& callback) {
    const int64_t userId = viewerOf(req);
    if (userId <= 0) { callback(Response::unauthorized()); return; }
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    const int64_t peer = (*json).get("peerId", 0).asInt64();
    if (peer <= 0) { callback(Response::badRequest("缺少 peerId")); return; }
    try {
        const int changed = db_.messaging().markMessagesRead(userId, peer);
        if (changed > 0) {
            Json::Value ev;
            ev["type"] = "read_receipt";
            ev["readerId"] = (Json::Int64)userId;
            ev["count"] = changed;
            RealtimeHub::instance().sendTo(peer, ev);
        }
        Json::Value res;
        res["ok"] = true;
        res["changed"] = changed;
        res["unreadTotal"] = db_.messaging().unreadMessageCount(userId);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::json(500, Json::Value{std::string("操作失败：") + e.what()}));
    }
}

void ChatController::listNotifications(const drogon::HttpRequestPtr& req, ChatCallback&& callback) {
    const int64_t userId = viewerOf(req);
    if (userId <= 0) { callback(Response::unauthorized()); return; }
    try {
        int limit = 30;
        const std::string limitRaw = req->getParameter("limit");
        if (!limitRaw.empty()) limit = std::atoi(limitRaw.c_str());
        Json::Value arr(Json::arrayValue);
        for (const auto& n : db_.messaging().listNotifications(userId, limit)) arr.append(notificationToJson(n));
        Json::Value res;
        res["notifications"] = arr;
        res["unread"] = db_.messaging().unreadNotificationCount(userId);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::json(500, Json::Value{std::string("加载失败：") + e.what()}));
    }
}

void ChatController::markNotificationsRead(const drogon::HttpRequestPtr& req, ChatCallback&& callback) {
    const int64_t userId = viewerOf(req);
    if (userId <= 0) { callback(Response::unauthorized()); return; }
    try {
        const int changed = db_.messaging().markNotificationsRead(userId);
        Json::Value res;
        res["ok"] = true;
        res["changed"] = changed;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::json(500, Json::Value{std::string("操作失败：") + e.what()}));
    }
}
