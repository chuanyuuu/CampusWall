#include "service/AttachmentService.hpp"
#include "common/Logger.hpp"
#include "common/ImageUtils.h"
#include "common/MinioClient.h"
#include "common/Time.hpp"
#include "models/Attachment.hpp"

#include <iomanip>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <sstream>
#include <stdexcept>

namespace {

std::string trimCopy(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

std::string sanitizeFilename(const std::string& raw, const std::string& extension) {
    std::string name = trimCopy(raw);
    const auto slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    std::string cleaned;
    cleaned.reserve(name.size());
    for (unsigned char ch : name) {
        if (ch < 0x20 || ch == 0x7F) continue;
        cleaned.push_back(static_cast<char>(ch));
    }
    if (cleaned.empty()) cleaned = "attachment." + extension;
    if (cleaned.size() > 160) cleaned = cleaned.substr(0, 160);
    return cleaned;
}

std::string sha256Hex(const std::string& data) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest);
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (unsigned char byte : digest) out << std::setw(2) << static_cast<int>(byte);
    return out.str();
}

std::string joinUrl(const std::string& baseUrl, const std::string& objectKey) {
    std::string base = trimCopy(baseUrl);
    if (base.empty()) base = "/files/";
    if (base.back() != '/') base.push_back('/');
    return base + objectKey;
}

}  // namespace

UploadedAttachmentDTO AttachmentService::uploadAttachment(
    int64_t userId,
    const std::string& clientFilename,
    const std::string& contentType,
    const std::string& data) {

    (void)contentType;
    if (userId <= 0) throw std::invalid_argument("请先登录后再上传图片或视频");
    if (data.empty()) throw std::invalid_argument("文件内容为空");

    std::string mimeType = campuswall::image::detectImageMime(data);
    bool isVideo = false;
    if (!mimeType.empty()) {
        if (data.size() > campuswall::image::kMaxPostImageBytes) {
            throw std::invalid_argument("单张图片不能超过 20MB");
        }
    } else {
        mimeType = campuswall::image::detectVideoMime(data);
        isVideo = !mimeType.empty();
        if (mimeType.empty()) {
            throw std::invalid_argument("仅支持 JPG、PNG、GIF、WebP 图片或 MP4、WebM、MOV 视频");
        }
        if (data.size() > campuswall::image::kMaxVideoBytes) {
            throw std::invalid_argument("单个视频不能超过 100MB");
        }
    }

    const std::string extension = isVideo
        ? campuswall::image::extensionForVideoMime(mimeType)
        : campuswall::image::extensionForMime(mimeType);
    const std::string filename = sanitizeFilename(clientFilename, extension);
    const std::string storageKey = campuswall::image::makeStorageKey(extension);
    Attachment attachment;
    attachment.userId = userId;
    attachment.realFilename = filename;
    attachment.storageKey = storageKey;
    attachment.mimeType = mimeType;
    attachment.fileSize = static_cast<int64_t>(data.size());
    attachment.sha256 = sha256Hex(data);
    attachment.createdAt = timeutil::now();
    attachment.updatedAt = attachment.createdAt;

    const int64_t attachmentId = db_.attachments().createPlaceholder(attachment);
    if (attachmentId <= 0) throw std::runtime_error("创建附件记录失败");

    campuswall::MinioClient client(minio_);
    std::string uploadError;
    if (!client.uploadObject(storageKey, mimeType, data, uploadError)) {
        db_.attachments().hardDelete(attachmentId);
        LOG_ERROR << "Attachment upload to MinIO failed: " << uploadError;
        if (uploadError.find("未配置") != std::string::npos) {
            throw std::runtime_error("媒体存储服务尚未配置");
        }
        throw std::runtime_error("文件上传失败，请稍后重试");
    }

    if (db_.attachments().markReady(userId, {attachmentId}, timeutil::now()) != 1) {
        db_.attachments().hardDelete(attachmentId);
        std::string cleanupError;
        client.deleteObject(storageKey, cleanupError);
        LOG_ERROR << "Attachment markReady failed after upload: attachmentId=" << attachmentId;
        throw std::runtime_error("附件上传状态更新失败，请稍后重试");
    }

    UploadedAttachmentDTO dto;
    dto.id = attachmentId;
    dto.url = joinUrl(minio_.baseUrl, storageKey);
    dto.mimeType = mimeType;
    dto.fileSize = static_cast<int64_t>(data.size());
    dto.filename = filename;
    return dto;
}
