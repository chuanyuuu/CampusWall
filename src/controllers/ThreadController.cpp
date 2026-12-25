#include "controllers/ThreadController.hpp"
#include "realtime/RealtimeHub.hpp"
#include "common/Time.hpp"
#include "common/Response.hpp"
#include "models/Cursor.hpp"
#include "service/ThreadService.hpp"
#include "models/User.hpp"
#include <cstdint>
#include <exception>
#include <json/value.h>
#include <optional>
#include <string>
#include <sys/types.h>

namespace {

std::string usernameOfUser(IDatabase& db, int64_t userId) {
    try {
        auto u = db.users().findById(userId);
        if (u && !u->username.empty()) return u->username;
    } catch (...) {
    }
    return "同学";
}

std::string cutUtf8(const std::string& text, size_t maxBytes) {
    if (text.size() <= maxBytes) return text;
    size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    return text.substr(0, cut) + "…";
}

void pushInboxNotification(IDatabase& db, int64_t targetId, int64_t actorId, const std::string& actorName,
                           const std::string& kind, int64_t threadId, const std::string& threadTitle,
                           const std::string& content) {
    if (targetId <= 0 || targetId == actorId) return;
    try {
        const int64_t now = timeutil::now();
        const int64_t id = db.messaging().addNotification(targetId, actorId, actorName, kind, threadId, threadTitle, content, now);
        Json::Value ev;
        ev["type"] = "notification";
        ev["id"] = (Json::Int64)id;
        ev["kind"] = kind;
        ev["actorId"] = (Json::Int64)actorId;
        ev["actorName"] = actorName;
        ev["threadId"] = (Json::Int64)threadId;
        ev["threadTitle"] = threadTitle;
        ev["content"] = content;
        ev["createdAt"] = (Json::Int64)now;
        RealtimeHub::instance().sendTo(targetId, ev);
    } catch (...) {
    }
}

} // namespace


namespace {

int parseLimit(const drogon::HttpRequestPtr& req, int fallback, int maxLimit) {
    const std::string value = req->getParameter("limit");
    if (value.empty()) return fallback;
    try {
        int limit = std::stoi(value);
        if (limit < 1) return 1;
        if (limit > maxLimit) return maxLimit;
        return limit;
    } catch (...) {
        return fallback;
    }
}

int viewerRoleOf(const drogon::HttpRequestPtr& req) {
    if (!req->attributes()->find("role")) return 0;
    try {
        return std::stoi(req->attributes()->get<std::string>("role"));
    } catch (...) {
        return 0;
    }
}

std::optional<Cursor> parseCursor(const drogon::HttpRequestPtr& req) {
    const std::string timeText = req->getParameter("cursorTime");
    const std::string idText = req->getParameter("cursorId");
    if (timeText.empty() || idText.empty()) return std::nullopt;
    try {
        return Cursor{std::stoll(timeText), std::stoll(idText)};
    } catch (...) {
        return std::nullopt;
    }
}

Json::Value buildReplyJson(const std::vector<ReplyItemDTO>& replies) {
    Json::Value arr(Json::arrayValue);
    for (const auto& item : replies) {
        Json::Value v;
        v["id"] = (Json::Int64)item.id;
        v["userId"] = (Json::Int64)item.userId;
        v["authorName"] = item.authorName;
        v["authorAvatarUrl"] = item.authorAvatarUrl;
        v["isAnonymous"] = item.isAnonymous;
        v["canDelete"] = item.canDelete;
        if (item.parentReplyId.has_value()) {
            v["parentReplyId"] = (Json::Int64)*item.parentReplyId;
        } else {
            v["parentReplyId"] = Json::Value(Json::nullValue);
        }
        v["content"] = item.content;
        v["createdAt"] = (Json::Int64)item.createdAt;
        arr.append(v);
    }
    return arr;
}

}  // namespace

int64_t ThreadController::getViewerId(const drogon::HttpRequestPtr &req){
    if (req->attributes()->find("userId")) return std::stoll(req->attributes()->get<std::string>("userId"));
    return 0;
}

bool publicUserVisible(IDatabase& db, int64_t userId) {
    if (userId <= 0) return false;
    auto user = db.users().findById(userId);
    return user.has_value() && user->id > 0 && user->status != 2;
}

Json::Value ThreadController::buildListJson(const std::vector<ThreadItemDTO> &items){
   Json::Value arr(Json::arrayValue);
   for (const auto& item : items){
        Json::Value v;
        v["id"] = (Json::Int64)item.id;
        v["forumId"] = (Json::Int64)item.forumId;
        v["authorId"] = (Json::Int64)item.authorId;
        v["authorName"] = item.authorName;
        v["authorAvatarUrl"] = item.authorAvatarUrl;
        v["title"] = item.title;
        v["contentPreview"] = item.contentPreview;
        v["isAnonymous"] = item.isAnonymous;
        v["isAdminAuthor"] = item.isAdminAuthor;
        v["replyCount"] = (Json::Int64)item.replyCount;
        v["likeCount"] = (Json::Int64)item.likeCount;
        v["isLiked"] = item.isLiked;
        v["isFavorited"] = item.isFavorited;
        v["coverUrl"] = item.coverUrl;
        v["createdAt"] = (Json::Int64)item.createdAt;
        arr.append(v);
   }
   return arr;
}

void ThreadController::list(const drogon::HttpRequestPtr &req, CallBack &&callback){
    int64_t viewerId = getViewerId(req);
    int64_t forumId  = -1;
    const std::string forumText = req->getParameter("forumId");
    if (!forumText.empty()) {
        try {
            forumId = std::stoll(forumText);
        } catch (...) {
            callback(Response::badRequest("forumId 参数格式错误"));
            return;
        }
    }

    try {
        ThreadService svc(db_,url_);
        auto items = svc.listThreads(forumId, viewerId, parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::internalError(e.what()));
    } catch (...) {
        callback(Response::internalError());
    }
}


void ThreadController::search(const drogon::HttpRequestPtr &req, CallBack &&callback){
    std::string keyword = req->getParameter("keyword");
    int64_t viewerId = getViewerId(req);
    try{
        ThreadService svc(db_,url_);
        auto items = svc.searchThreads(keyword, viewerId, parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void ThreadController::detail(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId) {
    int64_t viewerId = getViewerId(req);

    try {
        ThreadService svc(db_,url_);
        auto dto = svc.getThreadDetail(threadId, viewerId, viewerRoleOf(req));
        
        Json::Value res;
        res["id"]          = (Json::Int64)dto.id;
        res["forumId"]     = (Json::Int64)dto.forumId;
        res["title"]       = dto.title;
        res["content"]     = dto.content;
        res["authorId"]    = (Json::Int64)dto.authorId;
        res["authorName"]  = dto.authorName;
        res["authorAvatarUrl"] = dto.authorAvatarUrl;
        res["isAnonymous"] = dto.isAnonymous;
        res["isAdminAuthor"] = dto.isAdminAuthor;
        res["likeCount"]   = (Json::Int64)dto.likeCount;
        res["replyCount"]  = (Json::Int64)dto.replyCount;
        res["favoriteCount"] = (Json::Int64)dto.favoriteCount;
        res["isLiked"]     = dto.isLiked;
        res["isFavorited"] = dto.isFavorited;
        res["createdAt"]   = (Json::Int64)dto.createdAt;
        res["canDelete"]   = dto.canDelete;
        
        Json::Value atts(Json::arrayValue);
        std::string fileBase = url_.empty() ? "/files/" : url_;
        if (!fileBase.empty() && fileBase.back() != '/') fileBase.push_back('/');
        for (const auto& a : dto.attachments) {
            Json::Value av;
            av["id"]   = (Json::Int64)a.id;
            av["url"]  = fileBase + a.storageKey;
            av["mime"] = a.mimeType;
            av["filename"] = a.realFilename;
            av["size"] = (Json::Int64)a.fileSize;
            atts.append(av);
        }
        res["attachments"] = atts;
        
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::notFound(e.what()));
    }
}

void ThreadController::create(const drogon::HttpRequestPtr &req, CallBack &&callback){
    // userId = 0 表示游客发帖；AuthFilter 仅在未携带 Token 时放行游客。
    int64_t userId = getViewerId(req);
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }

    try {
        int64_t forumId      = (*json)["forumId"].asInt64();
        std::string title    = (*json)["title"].asString();
        std::string content  = (*json)["content"].asString();
        bool isAnonymous     = json->isMember("isAnonymous") && (*json)["isAnonymous"].asBool();
        
        std::vector<int64_t> attachmentIds;
        if (json->isMember("attachmentIds") && (*json)["attachmentIds"].isArray()) {
            for (const auto& id : (*json)["attachmentIds"]) {
                attachmentIds.push_back(id.asInt64());
            }
        }

        ThreadService svc(db_,url_);
        int64_t threadId = svc.createThread(userId, forumId, title, content, isAnonymous, attachmentIds);
        
        Json::Value res;
        res["threadId"] = (Json::Int64)threadId;
        res["message"] = "发帖成功";
        callback(Response::created(res));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    }
}

void ThreadController::listMine(const drogon::HttpRequestPtr& req, CallBack&& callback) {
    int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录")); return; }
    try {
        ThreadService svc(db_,url_);
        auto items = svc.listUserThreads(userId, userId, parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::listLiked(const drogon::HttpRequestPtr& req,CallBack&& callback) {
    int64_t userId = getViewerId(req); 
    if (userId <= 0) { callback(Response::unauthorized("请先登录")); return; }
    try {
        ThreadService svc(db_,url_);
        auto items = svc.listLikedThreads(userId, userId, parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}


void ThreadController::listFavorited(const drogon::HttpRequestPtr& req, CallBack&& callback) {
    int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录")); return; }
    try {
        ThreadService svc(db_,url_);
        auto items = svc.listFavoritedThreads(userId, userId, parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::listUserPostsPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId) {
    if (!publicUserVisible(db_, targetUserId)) { callback(Response::notFound("用户不存在")); return; }
    try {
        ThreadService svc(db_, url_);
        auto items = svc.listPublicUserThreads(targetUserId, getViewerId(req), parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::listUserLikesPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId) {
    if (!publicUserVisible(db_, targetUserId)) { callback(Response::notFound("用户不存在")); return; }
    try {
        ThreadService svc(db_, url_);
        auto items = svc.listLikedThreads(targetUserId, getViewerId(req), parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::listUserFavoritesPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId) {
    if (!publicUserVisible(db_, targetUserId)) { callback(Response::notFound("用户不存在")); return; }
    try {
        ThreadService svc(db_, url_);
        auto items = svc.listFavoritedThreads(targetUserId, getViewerId(req), parseCursor(req), parseLimit(req, 20, 50));
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::toggleLike(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId) {
    int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录后再点赞")); return; }
    try {
        ThreadService svc(db_,url_);
        auto result = svc.toggleLike(userId, threadId);
        if (result.liked) {
            try {
                auto detail = svc.getThreadDetail(threadId, 0, 0);
                if (!detail.isAnonymous) {
                    pushInboxNotification(db_, detail.authorId, userId, usernameOfUser(db_, userId), "like", threadId, detail.title, "");
                }
            } catch (...) {}
        }
        Json::Value res;
        res["liked"] = result.liked;
        res["likeCount"] = (Json::Int64)result.likeCount;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    }
}

void ThreadController::toggleFavorite(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId) {
    int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录后再收藏")); return; }
    try {
        ThreadService svc(db_,url_);
        auto result = svc.toggleFavorite(userId, threadId);
        if (result.favorited) {
            try {
                auto detail = svc.getThreadDetail(threadId, 0, 0);
                if (!detail.isAnonymous) {
                    pushInboxNotification(db_, detail.authorId, userId, usernameOfUser(db_, userId), "favorite", threadId, detail.title, "");
                }
            } catch (...) {}
        }
        Json::Value res;
        res["favorited"] = result.favorited;
        res["favoriteCount"] = (Json::Int64)result.favoriteCount;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    }
}

void ThreadController::listReplies(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId) {
    int64_t viewerId = getViewerId(req);
    try {
        ThreadService svc(db_,url_);
        auto replies = svc.listReplies(threadId, viewerId, parseCursor(req), parseLimit(req, 50, 100), viewerRoleOf(req));
        Json::Value res;
        res["replies"] = buildReplyJson(replies);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::notFound(e.what()));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::createReply(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId) {
    int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录后再评论")); return; }
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }

    try {
        std::string content = (*json)["content"].asString();
        bool isAnonymous = json->isMember("isAnonymous") && (*json)["isAnonymous"].asBool();
        std::optional<int64_t> parentReplyId;
        if (json->isMember("parentReplyId") && !(*json)["parentReplyId"].isNull()) {
            int64_t parentId = (*json)["parentReplyId"].asInt64();
            if (parentId > 0) parentReplyId = parentId;
        }

        ThreadService svc(db_,url_);
        int64_t replyId = svc.createReply(userId, threadId, content, isAnonymous, parentReplyId);
        try {
            auto detail = svc.getThreadDetail(threadId, 0, 0);
            const std::string actorName = isAnonymous ? std::string("匿名同学") : usernameOfUser(db_, userId);
            const std::string snippet = cutUtf8(content, 120);
            if (!detail.isAnonymous) {
                pushInboxNotification(db_, detail.authorId, userId, actorName, "comment", threadId, detail.title, snippet);
            }
            if (parentReplyId) {
                auto parent = db_.replies().findById(*parentReplyId);
                if (parent && parent->userId > 0 && parent->userId != detail.authorId && parent->userId != userId) {
                    pushInboxNotification(db_, parent->userId, userId, parent->isAnonymous ? std::string("匿名同学") : actorName, "comment", threadId, detail.title, snippet);
                }
            }
        } catch (...) {}
        Json::Value res;
        res["replyId"] = (Json::Int64)replyId;
        res["message"] = "评论成功";
        callback(Response::created(res));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    }
}

void ThreadController::deleteReply(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t replyId) {
    const int64_t userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录后再删除评论")); return; }
    const int role = viewerRoleOf(req);
    try {
        ThreadService svc(db_, url_);
        const auto result = svc.deleteReply(userId, role, replyId);
        Json::Value res;
        res["message"] = "删除成功";
        res["replyId"] = (Json::Int64)result.replyId;
        res["threadId"] = (Json::Int64)result.threadId;
        res["replyCount"] = (Json::Int64)result.replyCount;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    } catch (...) {
        callback(Response::internalError());
    }
}

void ThreadController::deleteT(const drogon::HttpRequestPtr &req, CallBack &&callback, int64_t threadId){
    auto userId = getViewerId(req);
    if (userId <= 0) { callback(Response::unauthorized("请先登录后再删除帖子")); return;}
    int role = viewerRoleOf(req);
    try {
        ThreadService svc(db_,url_);
        svc.deleteThread(userId, role, threadId);
        Json::Value res;
        res["message"] = "删除成功";
        callback(Response::ok(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
        return;
    }
}
