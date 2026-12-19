#include "controllers/UserController.hpp"
#include "common/Response.hpp"
#include "service/UserService.hpp"
#include "models/User.hpp"
#include <cstdint>
#include <exception>
#include <json/value.h>
#include <string>


void UserController::getUserDetail(const drogon::HttpRequestPtr &req, Callback &&callback, int64_t userId){
    try {
        UserService svc(db_);
        auto item = svc.getUserDetail(userId);
        if (!item.has_value()){ callback(Response::notFound()); return;}
        Json::Value res;
        res["avatarUrl"] = item->avatarUrl;
        res["bio"] = item->bio;
        res["id"]        = (Json::Int64)item->id;
        res["createdAt"] = (Json::Int64)item->createdAt;
        res["username"] = item->username;
        res["role"] = item->role;
        callback(Response::ok(res));
    }catch(const std::exception& e){
        LOG_ERROR << "getUserDetail error: userId=" << userId << ", err=" << e.what();
        callback(Response::internalError());
    }
}

void UserController::getPublicUser(const drogon::HttpRequestPtr &req, Callback &&callback, int64_t userId){
    (void)req;
    if (userId <= 0) { callback(Response::notFound("用户不存在")); return; }
    try {
        auto user = db_.users().findById(userId);
        if (!user || user->id == 0 || user->status == 2) { callback(Response::notFound("用户不存在")); return; }
        UserService svc(db_);
        auto item = svc.getUserDetail(userId);
        if (!item.has_value()) { callback(Response::notFound("用户不存在")); return; }
        Json::Value res;
        res["id"] = (Json::Int64)item->id;
        res["username"] = item->username;
        res["bio"] = item->bio;
        res["role"] = item->role;
        res["createdAt"] = (Json::Int64)item->createdAt;
        res["avatarUrl"] = item->avatarUrl;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::notFound(e.what()));
    }
}

void UserController::modifyUserName(const drogon::HttpRequestPtr &req, Callback &&callback){
    auto json = req->getJsonObject();
    if (!json) { callback(Response::badRequest("Json格式错误")); return;}
    if (!req->attributes()->find("userId")){ callback(Response::badRequest("无法获取userId")); return;}
    std::string newName = (*json)["username"].asString();
    try{
        UserService svc(db_);
        int64_t userId = std::stoll(req->attributes()->get<std::string>("userId"));
        svc.modifyUserName(userId,newName);
        Json::Value res;
        res["message"] = "用户名修改成功";
        res["username"] = newName;
        callback(Response::ok(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void UserController::modifyPassword(const drogon::HttpRequestPtr &req,Callback &&callback) {
    auto json = req->getJsonObject();
    if (!json) {callback(Response::badRequest("Json格式错误"));return;}

    if (!req->attributes()->find("userId")) { callback(Response::badRequest("无法获取userId")); return; }

    int64_t userId = 0;
    std::string oldPassword;
    std::string newPassword;

    try {
        userId      = std::stoll(req->attributes()->get<std::string>("userId"));
        oldPassword = (*json)["oldPassword"].asString();
        newPassword = (*json)["newPassword"].asString();
    } catch (...) {callback(Response::badRequest("参数格式错误"));return; }

    if (oldPassword.empty() || newPassword.empty()) {callback(Response::badRequest("原密码和新密码不能为空"));return; }

    try {
        UserService svc(db_);
        svc.modifyPassword(userId, oldPassword, newPassword);

        Json::Value res;
        res["message"] = "密码修改成功，请重新登录";
        callback(Response::ok(res));
    } catch (const std::exception &e) {
        LOG_WARN << "modifyPassword failed: userId=" << userId << ", err=" << e.what();
        callback(Response::badRequest(e.what()));
    }
}

void UserController::modifyBio(const drogon::HttpRequestPtr &req,Callback &&callback) {
    auto json = req->getJsonObject();
    if (!json) { callback(Response::badRequest("Json格式错误")); return;}

    if (!req->attributes()->find("userId")) {callback(Response::badRequest("无法获取userId")); return;}

    int64_t userId = 0;
    std::string bio;

    try {
        userId = std::stoll(req->attributes()->get<std::string>("userId"));
        bio    = (*json)["bio"].asString();
    } catch (...) { callback(Response::badRequest("参数格式错误"));return;}

    try {
        UserService svc(db_);
        svc.modifyBio(userId, bio);

        Json::Value res;
        res["message"] = "个人简介修改成功";
        res["bio"]     = bio;
        callback(Response::ok(res));
    } catch (const std::exception &e) {
        LOG_WARN << "modifyBio failed: userId=" << userId
                 << ", err=" << e.what();
        callback(Response::badRequest(e.what()));
    }
}