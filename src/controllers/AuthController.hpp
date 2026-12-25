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
        ADD_METHOD_TO(AuthController::registerUser, "/api/auth/register", drogon::Post);
        ADD_METHOD_TO(AuthController::authConfig, "/api/auth/config", drogon::Get);
        ADD_METHOD_TO(AuthController::sendRegisterCode, "/api/auth/send-code", drogon::Post);
        ADD_METHOD_TO(AuthController::login,        "/api/auth/login",    drogon::Post);
        ADD_METHOD_TO(AuthController::refreshToken, "/api/auth/refresh",  drogon::Post);
        ADD_METHOD_TO(AuthController::logout,       "/api/auth/logout",   drogon::Post);
        METHOD_LIST_END
        explicit AuthController(IDatabase& db, bool requireEmailCode = true)
            : db_(db), requireEmailCode_(requireEmailCode) {}
        void registerUser(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void authConfig(const drogon::HttpRequestPtr& req, CallBack&& callback);
        void sendRegisterCode(const drogon::HttpRequestPtr& req, CallBack&& callback);
        void login(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void refreshToken(const drogon::HttpRequestPtr& req,CallBack&& callback);
        void logout(const drogon::HttpRequestPtr& req,CallBack&& callback);
    private:
        IDatabase& db_;
        bool requireEmailCode_ = true;
};