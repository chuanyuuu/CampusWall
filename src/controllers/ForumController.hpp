#pragma once

#include "db/IDatabase.hpp"
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>
#include <cstdint>

using CallBack = std::function<void(const drogon::HttpResponsePtr&)>;

class ForumController : public drogon::HttpController<ForumController,false>{
    public:
        METHOD_LIST_BEGIN
        ADD_METHOD_TO(ForumController::list,        "/api/forums",     drogon::Get,    "AuthFilter");
        ADD_METHOD_TO(ForumController::createForum, "/api/forums",     drogon::Post,   "AuthFilter");
        ADD_METHOD_TO(ForumController::deleteForum, "/api/forums/{1}", drogon::Delete, "AuthFilter");
        METHOD_LIST_END
        explicit ForumController(IDatabase& db) : db_(db){}

        void list(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void createForum(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void deleteForum(const drogon::HttpRequestPtr& req,CallBack&& callback,int64_t forumId);
    private:
        IDatabase& db_;
};