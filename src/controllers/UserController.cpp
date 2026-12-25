#include "controllers/UserController.hpp"
#include "common/Response.hpp"
#include "common/Time.hpp"
#include "service/UserService.hpp"
#include "models/User.hpp"
#include <cstdint>
#include <exception>
#include <json/value.h>
#include <string>
#include <algorithm>
#include <cctype>


void UserController::getUserDetail(const drogon::HttpRequestPtr&, Callback &&callback, int64_t userId){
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
    if (userId <= 0) { callback(Response::notFound("用户不存在")); return; }
    try {
        auto user = db_.users().findById(userId);
        if (!user || user->id == 0 || user->status == 2) { callback(Response::notFound("用户不存在")); return; }
        UserService svc(db_);
        auto item = svc.getUserDetail(userId);
        if (!item.has_value()) { callback(Response::notFound("用户不存在")); return; }
        int64_t viewerId = 0;
        if (req && req->attributes()->find("userId")) {
            try { viewerId = std::stoll(req->attributes()->get<std::string>("userId")); } catch (...) { viewerId = 0; }
        }
        bool isFollowing = viewerId > 0 && viewerId != userId && db_.users().isFollowing(viewerId, userId);
        bool followsMe = viewerId > 0 && viewerId != userId && db_.users().isFollowing(userId, viewerId);
        Json::Value res;
        res["id"] = (Json::Int64)item->id;
        res["username"] = item->username;
        res["bio"] = item->bio;
        res["role"] = item->role;
        res["createdAt"] = (Json::Int64)item->createdAt;
        res["avatarUrl"] = item->avatarUrl;
        res["isFollowing"] = isFollowing;
        res["followsMe"] = followsMe;
        res["isMutual"] = isFollowing && followsMe;
        res["followerCount"] = (Json::Int64)db_.users().countFollowers(userId);
        res["followingCount"] = (Json::Int64)db_.users().countFollowing(userId);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        callback(Response::notFound(e.what()));
    }
}

void UserController::toggleFollow(const drogon::HttpRequestPtr& req, Callback&& callback, int64_t targetId) {
    try {
        int64_t userId = 0;
        if (req && req->attributes()->find("userId")) {
            try { userId = std::stoll(req->attributes()->get<std::string>("userId")); } catch (...) { userId = 0; }
        }
        if (userId <= 0) { callback(Response::unauthorized()); return; }
        if (targetId <= 0) { callback(Response::notFound("用户不存在")); return; }
        if (targetId == userId) { callback(Response::badRequest("不能关注自己")); return; }
        auto target = db_.users().findById(targetId);
        if (!target || target->id == 0 || target->status == 2) { callback(Response::notFound("用户不存在")); return; }

        bool following = db_.users().isFollowing(userId, targetId);
        if (following) db_.users().removeFollow(userId, targetId);
        else db_.users().insertFollow(userId, targetId, timeutil::now());
        following = !following;

        bool followsMe = db_.users().isFollowing(targetId, userId);
        Json::Value res;
        res["following"] = following;
        res["followsMe"] = followsMe;
        res["mutual"] = following && followsMe;
        res["followerCount"] = (Json::Int64)db_.users().countFollowers(targetId);
        res["followingCount"] = (Json::Int64)db_.users().countFollowing(targetId);
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        LOG_ERROR << "toggleFollow error: " << e.what();
        callback(Response::internalError());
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
void UserController::modifyAvatar(const drogon::HttpRequestPtr& req, Callback&& callback) {
    if (!req->attributes()->find("userId")) { callback(Response::badRequest("无法获取userId")); return; }
    int64_t userId = 0;
    try {
        userId = std::stoll(req->attributes()->get<std::string>("userId"));
    } catch (...) {
        callback(Response::badRequest("参数格式错误"));
        return;
    }
    try {
        const auto bodyView = req->getBody();
        const std::string data(bodyView.data(), bodyView.size());
        UserService svc(db_);
        const std::string avatarUrl = svc.updateAvatar(userId, data, minio_);
        Json::Value res;
        res["message"] = "头像上传成功";
        res["avatarUrl"] = avatarUrl;
        callback(Response::ok(res));
    } catch (const std::invalid_argument& e) {
        callback(Response::badRequest(e.what()));
    } catch (const std::exception& e) {
        LOG_ERROR << "modifyAvatar failed: userId=" << userId << ", err=" << e.what();
        Json::Value err;
        err["code"] = 502;
        err["message"] = e.what();
        callback(Response::json(502, err));
    } catch (...) {
        callback(Response::internalError());
    }
}

void UserController::searchUsers(const drogon::HttpRequestPtr& req, Callback&& callback) {
    try {
        std::string kw = req->getParameter("keyword");
        kw.erase(kw.begin(), std::find_if(kw.begin(), kw.end(), [](unsigned char c) { return !std::isspace(c); }));
        while (!kw.empty() && std::isspace(static_cast<unsigned char>(kw.back()))) kw.pop_back();
        if (kw.size() > 30) kw = kw.substr(0, 30);
        Json::Value arr(Json::arrayValue);
        auto users = db_.users().searchByUsername(kw, 8);
        for (const auto& u : users) {
            Json::Value v;
            v["id"] = (Json::Int64)u.id;
            v["username"] = u.username;
            v["avatarUrl"] = u.avatarKey.empty() ? std::string() : "/files/" + u.avatarKey;
            arr.append(v);
        }
        Json::Value res;
        res["users"] = arr;
        callback(Response::ok(res));
    } catch (const std::exception& e) {
        LOG_ERROR << "searchUsers error: " << e.what();
        callback(Response::internalError());
    }
}
