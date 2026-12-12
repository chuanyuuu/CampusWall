#pragma once
#include <drogon/HttpResponse.h>
#include <json/json.h>

namespace Response {
    inline drogon::HttpResponsePtr json(int code, const Json::Value& body) {
        auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(static_cast<drogon::HttpStatusCode>(code));
        return resp;
    }

    inline drogon::HttpResponsePtr ok(const Json::Value& body) {
        auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(drogon::k200OK);
        return resp;
    }

    inline drogon::HttpResponsePtr created(const Json::Value& body) {
        auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(drogon::k201Created);
        return resp;
    }
    
    inline drogon::HttpResponsePtr unauthorized(const std::string& message = "未授权，请先登录") {
        Json::Value err;
        err["code"] = 401;
        err["message"] = message;
        return json(401, err);
    }
    
    inline drogon::HttpResponsePtr forbidden(const std::string& message = "权限不足") {
        Json::Value err;
        err["code"] = 403;
        err["message"] = message;
        return json(403, err);
    }

    inline drogon::HttpResponsePtr notFound(const std::string& message = "资源不存在") {
        Json::Value err;
        err["code"] = 404;
        err["message"] = message;
        return json(404, err);
    }

    inline drogon::HttpResponsePtr conflict(const std::string& message = "资源冲突") {
        Json::Value err;
        err["code"] = 409;
        err["message"] = message;
        return json(409, err);
    }

    inline drogon::HttpResponsePtr internalError(const std::string& message = "服务器开小差了,请稍后再试") {
        Json::Value err;
        err["code"] = 500;
        err["message"] = message;
        return json(500, err);
    }

    inline drogon::HttpResponsePtr badRequest(const std::string& msg) {
        Json::Value err;
        err["code"] = 400;
        err["message"] = msg;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k400BadRequest);
        return resp;
    }
}