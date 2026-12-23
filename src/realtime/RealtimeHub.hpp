#pragma once

#include <drogon/HttpAppFramework.h>
#include <drogon/WebSocketConnection.h>
#include <json/json.h>
#include <jsoncpp/json/json.h>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

/** 已登录用户的 WebSocket 连接表：userId -> 连接列表（同一账号允许多个设备/标签页）。 */
class RealtimeHub {
public:
    static RealtimeHub& instance() {
        static RealtimeHub hub;
        return hub;
    }

    void add(int64_t userId, const drogon::WebSocketConnectionPtr& conn) {
        if (!conn || userId <= 0) return;
        std::lock_guard<std::mutex> lock(mutex_);
        userIds_[conn.get()] = userId;
        conns_[userId].push_back(conn);
    }

    void remove(const drogon::WebSocketConnectionPtr& conn) {
        if (!conn) return;
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = userIds_.find(conn.get());
        if (it == userIds_.end()) return;
        const int64_t userId = it->second;
        userIds_.erase(it);
        auto cit = conns_.find(userId);
        if (cit != conns_.end()) {
            auto& list = cit->second;
            list.erase(std::remove_if(list.begin(), list.end(), [&](const drogon::WebSocketConnectionPtr& p) {
                return !p || p.get() == conn.get() || !p->connected();
            }), list.end());
            if (list.empty()) conns_.erase(cit);
        }
    }

    int64_t userIdOf(const drogon::WebSocketConnectionPtr& conn) {
        if (!conn) return 0;
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = userIds_.find(conn.get());
        return it == userIds_.end() ? 0 : it->second;
    }

    void sendTo(int64_t userId, const Json::Value& payload) {
        if (userId <= 0) return;
        std::vector<drogon::WebSocketConnectionPtr> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = conns_.find(userId);
            if (it == conns_.end()) return;
            targets = it->second;
        }
        Json::StreamWriterBuilder wb;
        wb["indentation"] = "";
        const std::string text = Json::writeString(wb, payload);
        for (const auto& conn : targets) {
            if (!conn || !conn->connected()) continue;
            try {
                conn->send(text);
            } catch (...) {
            }
        }
    }

private:
    RealtimeHub() = default;
    std::mutex mutex_;
    std::unordered_map<int64_t, std::vector<drogon::WebSocketConnectionPtr>> conns_;
    std::unordered_map<const void*, int64_t> userIds_;
};
