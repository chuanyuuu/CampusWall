#include "controllers/AuthController.hpp"
#include "common/Response.hpp"
#include "service/AuthService.hpp"
#include <drogon/HttpResponse.h>
#include <exception>
#include <json/value.h>
#include <jsoncpp/json/json.h>
#include <stdexcept>
#include <string>

namespace {

std::string stringField(const Json::Value& json, const char* key) {
    if (!json.isObject() || !json.isMember(key)) return {};
    const Json::Value& value = json[key];
    return value.isString() ? value.asString() : std::string();
}

}

void AuthController::authConfig(const drogon::HttpRequestPtr &req, CallBack &&callback){
    (void)req;
    Json::Value res;
    res["requireEmailCode"] = requireEmailCode_;
    callback(Response::ok(res));
}

void AuthController::registerUser(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string username = stringField(*json, "username");
    std::string password = stringField(*json, "password");
    std::string email    = stringField(*json, "email");
    std::string code     = stringField(*json, "code");
    if (code.empty()) code = stringField(*json, "emailCode");
    try {
        AuthService svc(db_, requireEmailCode_);
        auto token = svc.registerUser(username, password, email, code);
        Json::Value res;
        res["accessToken"] = token.accessToken;
        res["refreshToken"] = token.refreshToken;
        callback(Response::created(res));
    } catch(const std::invalid_argument& e){
        callback(Response::badRequest(e.what()));
    } catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void AuthController::sendRegisterCode(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    const std::string email = stringField(*json, "email");
    try {
        AuthService svc(db_, requireEmailCode_);
        svc.sendRegisterEmailCode(email);
        Json::Value res;
        res["message"] = "验证码已发送，请查收邮箱";
        res["expiresIn"] = AuthService::kEmailCodeExpireSeconds;
        res["retryAfter"] = AuthService::kEmailCodeCooldownSeconds;
        callback(Response::ok(res));
    } catch (const RateLimitError& e) {
        Json::Value err;
        err["code"] = 429;
        err["message"] = e.what();
        err["retryAfter"] = e.retryAfter;
        callback(Response::json(429, err));
    } catch (const MailDeliveryError& e) {
        Json::Value err;
        err["code"] = 503;
        err["message"] = e.what();
        callback(Response::json(503, err));
    } catch (const std::exception& e) {
        callback(Response::badRequest(e.what()));
    }
}

void AuthController::login(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string username = stringField(*json, "username");
    std::string password = stringField(*json, "password");

    try{
        AuthService svc(db_, requireEmailCode_);
        auto token = svc.login(username, password);
        Json::Value res;
        res["accessToken"] = token.accessToken;
        res["refreshToken"] = token.refreshToken;
        callback(Response::created(res));
    }catch(const std::runtime_error& e){
        callback(Response::badRequest(e.what()));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void AuthController::refreshToken(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string refreshToken = stringField(*json, "refreshToken");

    try {
        AuthService svc(db_, requireEmailCode_);
        auto token = svc.refreshToken(refreshToken);
        Json::Value res;
        res["accessToken"]  = token.accessToken;
        res["refreshToken"] = token.refreshToken;
        callback(Response::ok(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void AuthController::logout(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json || !json->isObject()) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string refreshToken = stringField(*json, "refreshToken");

    try {
        AuthService svc(db_, requireEmailCode_);
        svc.logout(refreshToken);
        callback(Response::ok(Json::Value()));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}
