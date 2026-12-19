#include "controllers/ForumController.hpp"
#include "common/Response.hpp"
#include "service/ForumService.hpp"
#include <cstdint>
#include <drogon/HttpRequest.h>
#include <exception>
#include <json/value.h>
#include <string>
#include <jsoncpp/json/json.h>

void ForumController::list(const drogon::HttpRequestPtr&, CallBack &&callback){
    try{
        auto forums = db_.forums().listAll();
        Json::Value arr(Json::arrayValue);
        for (const auto& f : forums){
            Json::Value v;
            v["id"] = f.id;
            v["name"] = f.name;
            v["description"] = f.description;
            v["postRoleMin"] = f.postRoleMin;
            v["threadCount"] = (Json::Int64)f.threadCount;
            v["postCount"] = (Json::Int64)f.postCount;
            v["sortOrder"] = f.sortOrder;
            arr.append(v);
        }
        Json::Value res;
        res["forums"] = arr;
        callback(Response::ok(res));

    }catch(...){
        callback(Response::internalError());
    }
}

void ForumController::createForum(const drogon::HttpRequestPtr &req, CallBack &&callback){
    int64_t userId = std::stoll(req->attributes()->get<std::string>("userId"));
    auto json = req->getJsonObject();
    if (!json) { callback(Response::badRequest("JSON格式错误")); return; }
    std::string name = (*json)["name"].asString();
    std::string desc = (*json)["description"].asString();
    int postRoleMin = 0;
    if (json->isMember("postRoleMin") && (*json)["postRoleMin"].isNumeric()) {
        postRoleMin = (*json)["postRoleMin"].asInt();
    }

    try{
        ForumService svc(db_);
        int64_t forumId = svc.createForum(userId, name, desc, postRoleMin);
        Json::Value res;
        res["forumId"] = forumId;
        callback(Response::created(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}

void ForumController::deleteForum(const drogon::HttpRequestPtr &req, CallBack &&callback, int64_t forumId){
    int64_t userId = std::stoll(req->attributes()->get<std::string>("userId"));
    auto forum = db_.forums().findById(forumId);
    if (!forum) {callback(Response::notFound("板块未找到")); return;}
    try{
        ForumService svc(db_);
        svc.deleteForum(userId, forum->name);
        callback(Response::ok(Json::Value()));
    }catch (const std::exception& e){
        callback(Response::badRequest(e.what()));
    }
}