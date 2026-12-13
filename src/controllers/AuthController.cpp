#include "controllers/AuthController.hpp"
#include "common/Response.hpp"
#include "service/AuthService.hpp"
#include <drogon/HttpResponse.h>
#include <exception>
#include <json/value.h>
#include <jsoncpp/json/json.h>
#include <stdexcept>
#include <string>


void AuthController::registerUser(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string username = (*json)["username"].asString();
    std::string password = (*json)["password"].asString();
    std::string email    = (*json)["email"].asString();
    try{
        AuthService svc(db_);
        auto token = svc.registerUser(username, password,email);
        Json::Value res;
        res["accessToken"] = token.accessToken;
        res["refreshToken"] = token.refreshToken;
        callback(Response::created(res));
    }catch(const std::invalid_argument& e){
        callback(Response::badRequest(e.what()));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void AuthController::login(const drogon::HttpRequestPtr &req, CallBack &&callback){
    auto json = req->getJsonObject();
    if (!json) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string username = (*json)["username"].asString();
    std::string password = (*json)["password"].asString();

    try{
        AuthService svc(db_);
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
    if (!json) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string refreshToken = (*json)["refreshToken"].asString();

    try {
        AuthService svc(db_);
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
    auto json = *req->getJsonObject();
    if (!json) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string refreshToken = json["refreshToken"].asString();

    try {
        AuthService svc(db_);
        svc.logout(refreshToken);
        callback(Response::ok(Json::Value()));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}