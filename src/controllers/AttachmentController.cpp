#include "controllers/AttachmentController.hpp"
#include "common/MinioClient.h"
#include "common/Response.hpp"
#include "service/AttachmentService.hpp"

#include <cctype>
#include <exception>
#include <iostream>
#include <string>
#include <json/value.h>
#include <stdexcept>
#include <string>

namespace {

bool isSafePathSegment(const std::string& segment) {
    if (segment.empty() || segment == "." || segment == "..") return false;
    for (unsigned char ch : segment) {
        if (!(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.')) return false;
    }
    return true;
}

}

void AttachmentController::uploadAttachment(const drogon::HttpRequestPtr& req, CallBack&& callback) {
    int64_t userId = 0;
    try {
        if (req->attributes()->find("userId")) {
            userId = std::stoll(req->attributes()->get<std::string>("userId"));
        }
    } catch (...) {
        userId = 0;
    }
    if (userId <= 0) {
        callback(Response::unauthorized("请先登录后再上传图片或视频"));
        return;
    }

    try {
        const auto bodyView = req->getBody();
        const std::string data(bodyView.data(), bodyView.size());
        const std::string filename = req->getParameter("filename");
        const std::string contentType = req->getHeader("content-type");

        AttachmentService svc(db_, minio_);
        auto uploaded = svc.uploadAttachment(userId, filename, contentType, data);
        Json::Value res;
        res["attachmentId"] = (Json::Int64)uploaded.id;
        res["url"] = uploaded.url;
        res["mime"] = uploaded.mimeType;
        res["size"] = (Json::Int64)uploaded.fileSize;
        res["filename"] = uploaded.filename;
        callback(Response::created(res));
    } catch (const std::invalid_argument& e) {
        callback(Response::badRequest(e.what()));
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] Attachment upload failed: userId=" << userId << ", error=" << e.what() << '\n';
        Json::Value err;
        err["code"] = 502;
        err["message"] = e.what();
        callback(Response::json(502, err));
    } catch (...) {
        std::cerr << "[ERROR] Attachment upload failed: unknown error" << '\n';
        Json::Value err;
        err["code"] = 502;
        err["message"] = "附件上传失败，请稍后重试";
        callback(Response::json(502, err));
    }
}

void AttachmentController::serveFile(const drogon::HttpRequestPtr& req,
                                     CallBack&& callback,
                                     std::string year,
                                     std::string month,
                                     std::string filename) {
    (void)req;
    if (!isSafePathSegment(year) || !isSafePathSegment(month) || !isSafePathSegment(filename)) {
        callback(Response::notFound("文件不存在"));
        return;
    }
    const std::string objectKey = year + "/" + month + "/" + filename;
    try {
        campuswall::MinioClient client(minio_);
        std::string data;
        std::string contentType;
        std::string error;
        long httpStatus = 0;
        if (!client.getObject(objectKey, data, contentType, httpStatus, error)) {
            if (httpStatus == 404) {
                callback(Response::notFound("文件不存在"));
                return;
            }
            std::cerr << "[ERROR] Serve attachment failed: key=" << objectKey
                      << ", status=" << httpStatus << ", error=" << error << '\n';
            Json::Value err;
            err["code"] = 502;
            err["message"] = "文件读取失败，请稍后重试";
            callback(Response::json(502, err));
            return;
        }
        auto resp = drogon::HttpResponse::newHttpResponse();
        resp->setStatusCode(drogon::k200OK);
        resp->setContentTypeString(contentType.empty() ? "application/octet-stream" : contentType);
        resp->addHeader("Cache-Control", "public, max-age=2592000, immutable");
        resp->setBody(std::move(data));
        callback(resp);
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] Serve attachment exception: key=" << objectKey
                  << ", error=" << e.what() << '\n';
        Json::Value err;
        err["code"] = 502;
        err["message"] = "文件读取失败，请稍后重试";
        callback(Response::json(502, err));
    } catch (...) {
        std::cerr << "[ERROR] Serve attachment exception: unknown error\n";
        Json::Value err;
        err["code"] = 502;
        err["message"] = "文件读取失败，请稍后重试";
        callback(Response::json(502, err));
    }
}
