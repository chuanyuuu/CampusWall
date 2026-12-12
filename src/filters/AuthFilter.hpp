#pragma once

#include <drogon/HttpFilter.h>

class AuthFilter : public drogon::HttpFilter<AuthFilter, false> {
    public:
        void doFilter(const drogon::HttpRequestPtr& req,
                  drogon::FilterCallback&& fcb,
                  drogon::FilterChainCallback&& fccb) override;
    private:
        bool isPublic(const drogon::HttpRequestPtr& req);
        bool tryParseToken(const drogon::HttpRequestPtr& req);
};