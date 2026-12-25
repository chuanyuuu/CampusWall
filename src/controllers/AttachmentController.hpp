#pragma once

#include "common/Config.hpp"
#include "db/IDatabase.hpp"
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <functional>

using CallBack = std::function<void(const drogon::HttpResponsePtr&)>;

class AttachmentController : public drogon::HttpController<AttachmentController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AttachmentController::uploadAttachment, "/api/attachments/upload", drogon::Post, "AuthFilter");
    ADD_METHOD_TO(AttachmentController::serveFile, "/files/{1}/{2}/{3}", drogon::Get);
    METHOD_LIST_END

    AttachmentController(IDatabase& db, const MinioConfig& minio) : db_(db), minio_(minio) {}

    void uploadAttachment(const drogon::HttpRequestPtr& req, CallBack&& callback);
    void serveFile(const drogon::HttpRequestPtr& req,
                   CallBack&& callback,
                   std::string year,
                   std::string month,
                   std::string filename);

private:
    IDatabase& db_;
    MinioConfig minio_;
};
