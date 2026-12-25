#pragma once

#include <cstdint>
#include <string>

#include "common/Config.hpp"
#include "db/IDatabase.hpp"

struct UploadedAttachmentDTO {
    int64_t id = 0;
    std::string url;
    std::string mimeType;
    int64_t fileSize = 0;
    std::string filename;
};

class AttachmentService {
public:
    AttachmentService(IDatabase& db, const MinioConfig& minioConfig)
        : db_(db), minio_(minioConfig) {}

    /** Validate an uploaded image/video and store it in MinIO + attachments metadata. */
    UploadedAttachmentDTO uploadAttachment(int64_t userId,
                                           const std::string& clientFilename,
                                           const std::string& contentType,
                                           const std::string& data);

private:
    IDatabase& db_;
    MinioConfig minio_;
};
