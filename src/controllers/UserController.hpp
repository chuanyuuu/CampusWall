#pragma once
#include "common/Config.hpp"
#include "db/IDatabase.hpp"
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>
#include <functional>
using Callback = std::function<void(const drogon::HttpResponsePtr&)>;
class UserController : public drogon::HttpController<UserController,false>{
    public:
        METHOD_LIST_BEGIN
        ADD_METHOD_TO(UserController::getUserDetail,    "/api/user/{1}",             drogon::Get, "AuthFilter");
        ADD_METHOD_TO(UserController::getPublicUser,    "/api/users/{1}",            drogon::Get, "AuthFilter");
        ADD_METHOD_TO(UserController::modifyPassword,   "/api/user/modify/password", drogon::Post,"AuthFilter");
        ADD_METHOD_TO(UserController::modifyUserName,   "/api/user/modify/username", drogon::Post,"AuthFilter");
        ADD_METHOD_TO(UserController::modifyBio,        "/api/user/modify/bio",      drogon::Post,"AuthFilter");
        ADD_METHOD_TO(UserController::modifyAvatar,     "/api/user/avatar",          drogon::Post,"AuthFilter");
        ADD_METHOD_TO(UserController::modifyAvatar,     "/api/user/modify/avatar",   drogon::Post,"AuthFilter");
        ADD_METHOD_TO(UserController::searchUsers,      "/api/user-search",          drogon::Get, "AuthFilter");
        ADD_METHOD_TO(UserController::toggleFollow,     "/api/users/{1}/follow",     drogon::Post, "AuthFilter");
        METHOD_LIST_END
        explicit UserController(IDatabase& db, const MinioConfig& minio) : db_(db), minio_(minio){}

        void getUserDetail(const drogon::HttpRequestPtr& req,Callback&& callback,int64_t userId);
        void getPublicUser(const drogon::HttpRequestPtr& req,Callback&& callback,int64_t userId);
        void modifyPassword(const drogon::HttpRequestPtr& req,Callback&& callback);
        void modifyUserName(const drogon::HttpRequestPtr& req,Callback&& callback);
        void modifyBio(const drogon::HttpRequestPtr& req,Callback&& callback);
        void modifyAvatar(const drogon::HttpRequestPtr& req,Callback&& callback);
        void searchUsers(const drogon::HttpRequestPtr& req,Callback&& callback);
        void toggleFollow(const drogon::HttpRequestPtr& req, Callback&& callback, int64_t targetId);
        
    private:
        IDatabase& db_;
        MinioConfig minio_;
};