#pragma once
#include "db/IDatabase.hpp"
#include "service/ThreadService.hpp"
#include <cstdint>
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>
#include <functional>
#include <json/value.h>
#include <vector>

using CallBack = std::function<void(const drogon::HttpResponsePtr&)>;
class ThreadController : public drogon::HttpController<ThreadController,false>{
    public:
        METHOD_LIST_BEGIN
        ADD_METHOD_TO(ThreadController::list,           "/api/threads",                drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::create,         "/api/threads",                drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::deleteT,         "/api/threads/delete/{1}",    drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::search,         "/api/threads/search",         drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::listMine,       "/api/threads/me",             drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::listLiked,      "/api/threads/me/likes",       drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::listFavorited,  "/api/threads/me/favorites",   drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::listUserPostsPublic,    "/api/users/{1}/threads",   drogon::Get, "AuthFilter");
        ADD_METHOD_TO(ThreadController::listUserLikesPublic,    "/api/users/{1}/likes",     drogon::Get, "AuthFilter");
        ADD_METHOD_TO(ThreadController::listUserFavoritesPublic,"/api/users/{1}/favorites", drogon::Get, "AuthFilter");
        ADD_METHOD_TO(ThreadController::detail,         "/api/threads/{1}",            drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::toggleLike,     "/api/threads/{1}/like",       drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::toggleFavorite, "/api/threads/{1}/favorite",   drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::listReplies,    "/api/threads/{1}/replies",    drogon::Get,  "AuthFilter");
        ADD_METHOD_TO(ThreadController::createReply,    "/api/threads/{1}/replies",    drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::deleteReply,    "/api/replies/delete/{1}",     drogon::Post, "AuthFilter");
        ADD_METHOD_TO(ThreadController::deleteReply,    "/api/replies/{1}",            drogon::Delete, "AuthFilter");
        METHOD_LIST_END
    
        explicit ThreadController(IDatabase& db,std::string& url) : db_(db),url_(url){}

        void list(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void search(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void detail(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void create(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void deleteT(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void listMine(const drogon::HttpRequestPtr& req, CallBack&& callback);
        void listLiked(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void listFavorited(const drogon::HttpRequestPtr& req, CallBack&& callback);
        void listUserPostsPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId);
        void listUserLikesPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId);
        void listUserFavoritesPublic(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t targetUserId);
        void toggleLike(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void toggleFavorite(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void listReplies(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void createReply(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t threadId);
        void deleteReply(const drogon::HttpRequestPtr& req, CallBack&& callback, int64_t replyId);
    private:
        IDatabase& db_;
        std::string& url_;

        int64_t getViewerId(const drogon::HttpRequestPtr& req);
        Json::Value buildListJson(const std::vector<ThreadItemDTO>& items);
};
