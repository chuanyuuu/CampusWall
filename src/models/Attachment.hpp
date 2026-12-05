#pragma once

#include <cstdint>
#include <optional>
#include <string>

/**
 * 附件元数据。文件本体在 MinIO。
 * status: 0上传中 1就绪 2已绑定 3失败
 * threadId / replyId 二选一，都为空 = 孤儿。
 */
struct Attachment {
    int64_t                id             = 0;
    int64_t                userId         = 0;
    std::optional<int64_t> threadId;
    std::optional<int64_t> replyId;
    std::string            realFilename;
    std::string            storageKey;     // MinIO objectKey
    std::string            mimeType;
    int64_t                fileSize       = 0;
    std::string            sha256;
    int                    width          = 0;
    int                    height         = 0;
    int                    durationMs     = 0;
    std::string            posterKey;      // 视频封面 key
    int                    status         = 0;
    int                    isDeleted      = 0;
    int64_t                createdAt      = 0;
    int64_t                updatedAt      = 0;
};

/** confirm / bind 校验用的轻量投影 */
struct AttachmentBrief {
    int64_t                id;
    int64_t                userId;
    std::optional<int64_t> threadId;
    std::optional<int64_t> replyId;
    int                    status;
    int                    isDeleted;
};

/** 渲染用：已拼好 URL */
struct AttachmentForRender {
    int64_t     id;
    std::string url;           // 预签名 URL
    std::string mimeType;
    int         width;
    int         height;
    int         durationMs;
    std::string posterUrl;
    std::string realFilename;
};