#pragma  once
#include "db/IDatabase.hpp"
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpTypes.h>
#include <functional>
#include <drogon/HttpResponse.h>
using CallBack = std::function<void(const drogon::HttpResponsePtr&)>;


class AuthController : public drogon::HttpController<AuthController,false>{
    public:
        METHOD_LIST_BEGIN
        METHOD_ADD(AuthController::registerUser, "/api/auth/register", drogon::Post);
        METHOD_ADD(AuthController::login,        "/api/auth/login",    drogon::Post);
        METHOD_ADD(AuthController::refreshToken, "/api/auth/refresh",  drogon::Post);
        METHOD_ADD(AuthController::logout,       "/api/auth/logout",   drogon::Post);
        METHOD_LIST_END
        explicit AuthController(IDatabase& db) : db_(db){}
        void registerUser(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void login(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void refreshToken(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void logout(const drogon::HttpRequestPtr& req,CallBack&& callback);
    private:
        IDatabase& db_;
};