#include "controllers/ThreadController.hpp"
#include "common/Response.hpp"
#include "models/Cursor.hpp"
#include "service/ThreadService.hpp"
#include <cstdint>
#include <exception>
#include <json/value.h>
#include <optional>
#include <string>

int64_t ThreadController::getViewerId(const drogon::HttpRequestPtr &req){
    if (req->attributes()->find("userId")) return std::stoll(req->attributes()->get<std::string>("userId"));
    return 0;
}

Json::Value ThreadController::buildListJson(const std::vector<ThreadItemDTO> &items){
   Json::Value arr;
   for (const auto& item : items){
        Json::Value v;
        v["id"] = item.id;
        v["authorId"] = item.authorId;
        v["authorName"] = item.authorName;
        v["title"] = item.title;
        v["isAnonymous"] = item.isAnonymous;
        v["replyCount"] = item.replyCount;
        v["isLiked"] = item.isLiked;
        v["isFavorited"] = item.isFavorited;
        v["coverUrl"] = item.coverUrl;
        v["createdAt"] = item.createdAt;
        arr.append(v);
   }
   return arr;
}

void ThreadController::list(const drogon::HttpRequestPtr &req, CallBack &&callback){
    int64_t viewerId = getViewerId(req);
    int64_t forumId  = req->getParameter("forumId").empty() ? -1 : std::stoll(req->getParameter("forumId"));
    int     limit    = req->getParameter("limit").empty() ? 20 : std::stoi(req->getParameter("limit"));
    std::optional<Cursor> cursor = std::nullopt;
    if (!req->getParameter("cursorTime").empty() && !req->getParameter("cursorId").empty()){
        cursor = Cursor{
            std::stoll(req->getParameter("cursorTime")),
            std::stoll(req->getParameter("cursorId"))
        };
    }
    try {
        ThreadService svc(db_,url_);
        auto items = svc.listThreads(forumId, viewerId, cursor, limit);
        Json::Value res;
        res["threads"] = buildListJson(items);
        callback(Response::ok(res));
    }catch(...){
        callback(Response::internalError());
    }
}


void ThreadController::search(const drogon::HttpRequestPtr &req, CallBack &&callback){
    std::string keyword = req->getParameter("keyword");
    int64_t viewerId = getViewerId(req);
    int     limit    = req->getParameter("limit").empty() ? 20 : std::stoi(req->getParameter("limit"));
    std::optional<Cursor> cursor = std::nullopt;
    if (!req->getParameter("cursorTime").empty() && !req->getParameter("cursorId").empty()){
        cursor = Cursor{
            std::stoll(req->getParameter("cursorTime")),
            std::stoll(req->getParameter("cursorId"))
        };
    }
    try{
        ThreadService svc(db_,url_);
        auto items = svc.searchThreads(keyword, viewerId, cursor, limit);
        Json::Value res = buildListJson(items);
        callback(Response::ok(res));
    }catch(const std::exception& e){
        callback(Response::badRequest(e.what()));
    }

}
