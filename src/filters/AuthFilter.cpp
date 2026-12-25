#include "filters/AuthFilter.hpp"

#include "auth/JwtUtil.hpp"
#include <jsoncpp/json/json.h>
#include <drogon/HttpResponse.h>


static drogon::HttpResponsePtr makeUnauthorizedResp(const std::string& msg = "未登录或 Token 已过期") {
    Json::Value err;
    err["code"] = 401;
    err["message"] = msg;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k401Unauthorized);
    return resp;
}

void AuthFilter::doFilter(const drogon::HttpRequestPtr& req, drogon::FilterCallback&& fcb, drogon::FilterChainCallback&& fccb) {
     if (isPublic(req)) {
        // 发帖接口允许游客访问；如果请求携带了 Token，则必须是有效 Token，
        // 避免登录过期后静默降级成游客发帖。
        const bool guestPost = (req->path() == "/api/threads" && req->method() == drogon::Post);
        const bool hasAuthHeader = !req->getHeader("Authorization").empty();
        if (guestPost && hasAuthHeader) {
            if (!tryParseToken(req)) {
                fcb(makeUnauthorizedResp("Token 无效或已过期"));
                return;
            }
        } else {
            tryParseToken(req);
        }
        fccb();
        return;
    }

    auto authHeader = req->getHeader("Authorization");
    if (authHeader.empty() || authHeader.rfind("Bearer ", 0) != 0) {
        fcb(makeUnauthorizedResp("缺少 Bearer Token"));
        return;
    }

    std::string token = authHeader.substr(7);
    auto claims = JwtUtil::verifyAccessToken(token);

    if (!claims){
        fcb(makeUnauthorizedResp("Token 无效或已过期"));
        return;
    }

    req->attributes()->insert("userId", std::to_string(claims->userId));
    req->attributes()->insert("role", std::to_string(claims->role));
    
    fccb();

}

bool AuthFilter::isPublic(const drogon::HttpRequestPtr& req) {
    const std::string path = req->path();
    const auto method = req->method();
    // 登出和刷新令牌由请求体中的 refreshToken 自身完成校验，
    // 不应因为 accessToken 过期而被拦住，否则刷新/登出流程无法工作。
    if (path == "/api/auth/login" || path == "/api/auth/register" ||
        path == "/api/auth/refresh" || path == "/api/auth/logout" ||
        path == "/api/auth/send-code" || path == "/api/auth/config") return true;

    // 游客可以发帖（服务层会自动匿名），点赞、收藏、评论等写操作仍需登录。
    if (method == drogon::Post && path == "/api/threads") return true;

    if (method == drogon::Get) {
        if (path.rfind("/files/", 0) == 0) return true;
        if (path == "/api/threads" || path.rfind("/api/threads/", 0) == 0) return true;
        if (path == "/api/link-preview") return true;
        if (path == "/api/user-search") return true;
        if (path == "/api/forums" || path == "/api/categories") return true;
        if (path.rfind("/api/users/", 0) == 0 && path != "/api/users/me") return true;
    }

    return false;
}

bool AuthFilter::tryParseToken(const drogon::HttpRequestPtr& req) {
    auto authHeader = req->getHeader("Authorization");
    if (authHeader.empty() || authHeader.rfind("Bearer ", 0) != 0) return false;

    auto claims = JwtUtil::verifyAccessToken(authHeader.substr(7));
    if (!claims) return false;

    req->attributes()->insert("userId", std::to_string(claims->userId));
    req->attributes()->insert("role", std::to_string(claims->role));
    return true;
}