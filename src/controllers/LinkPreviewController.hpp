#pragma once

#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>
#include <functional>

using LinkPreviewCallBack = std::function<void(const drogon::HttpResponsePtr&)>;

class LinkPreviewController : public drogon::HttpController<LinkPreviewController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(LinkPreviewController::preview, "/api/link-preview", drogon::Get, "AuthFilter");
    METHOD_LIST_END

    void preview(const drogon::HttpRequestPtr& req, LinkPreviewCallBack&& callback);
};
