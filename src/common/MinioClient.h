#pragma once

#include <string>

#include "common/Config.hpp"

namespace campuswall {

/**
 * Minimal MinIO / S3 HTTP client using AWS Signature Version 4.
 * Uses libcurl for transport and OpenSSL for SHA-256 / HMAC-SHA256.
 *
 * Supported operations:
 *   - ensureBucket(): create bucket if missing and make objects public-read
 *     (needed by the nginx /files/ reverse proxy)
 *   - uploadObject(): single PUT object upload
 *   - deleteObject(): delete one object (best-effort cleanup)
 */
class MinioClient {
public:
    explicit MinioClient(const MinioConfig& config);

    bool ensureBucket(std::string& error);
    bool uploadObject(const std::string& objectKey,
                      const std::string& contentType,
                      const std::string& data,
                      std::string& error);
    bool getObject(const std::string& objectKey,
                   std::string& data,
                   std::string& contentType,
                   long& httpStatus,
                   std::string& error);
    bool deleteObject(const std::string& objectKey, std::string& error);

private:
    struct Response {
        long httpStatus = 0;
        std::string body;
        std::string error;
        std::string contentType;
    };

    Response signedRequest(const std::string& method,
                           const std::string& path,
                           const std::string& query,
                           const std::string& payload,
                           const std::string& contentType,
                           bool hasPayload);

    MinioConfig config_;
    std::string scheme_;
    std::string host_;
    std::string region_ = "us-east-1";
};

}  // namespace campuswall
