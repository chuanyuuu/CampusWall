#include "common/MinioClient.h"
#include "common/Logger.hpp"

#include <curl/curl.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>
#include <utility>
#include <vector>

namespace campuswall {

namespace {

constexpr const char* kRegion = "us-east-1";
constexpr const char* kService = "s3";

std::string trim(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

std::string hexEncode(const unsigned char* bytes, std::size_t length) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.resize(length * 2);
    for (std::size_t i = 0; i < length; ++i) {
        out[i * 2] = kHex[(bytes[i] >> 4) & 0x0F];
        out[i * 2 + 1] = kHex[bytes[i] & 0x0F];
    }
    return out;
}

std::string sha256Hex(const std::string& data) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest);
    return hexEncode(digest, sizeof(digest));
}

std::string hmacSha256Raw(const std::string& key, const std::string& data) {
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    HMAC(EVP_sha256(),
         key.data(), static_cast<int>(key.size()),
         reinterpret_cast<const unsigned char*>(data.data()), data.size(),
         out, &length);
    return std::string(reinterpret_cast<const char*>(out), length);
}

/** RFC 3986 percent-encoding; '/' is preserved when encodeSlash is false. */
std::string uriEncode(const std::string& value, bool encodeSlash) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size());
    for (unsigned char ch : value) {
        if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~' ||
            (!encodeSlash && ch == '/')) {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(kHex[(ch >> 4) & 0x0F]);
            out.push_back(kHex[ch & 0x0F]);
        }
    }
    return out;
}

std::string httpDateNow() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_r(&t, &utc);
    char buf[24] = {0};
    std::strftime(buf, sizeof(buf), "%Y%m%dT%H%M%SZ", &utc);
    return std::string(buf);
}

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t total = size * nmemb;
    auto* output = static_cast<std::string*>(userdata);
    output->append(ptr, total);
    return total;
}

void ensureCurlGlobalInit() {
    static std::once_flag once;
    std::call_once(once, [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

std::string truncateBody(const std::string& text, std::size_t maxLength = 240) {
    if (text.size() <= maxLength) return text;
    return text.substr(0, maxLength) + "...";
}

struct CurlEasyDeleter {
    void operator()(CURL* handle) const { if (handle) curl_easy_cleanup(handle); }
};

struct CurlHeadersDeleter {
    void operator()(curl_slist* list) const { if (list) curl_slist_free_all(list); }
};

}  // namespace

MinioClient::MinioClient(const MinioConfig& config) : config_(config) {
    scheme_ = config_.useHttps ? "https" : "http";
    std::string endpoint = trim(config_.endpoint);
    if (endpoint.rfind("http://", 0) == 0) {
        scheme_ = "http";
        endpoint = endpoint.substr(7);
    } else if (endpoint.rfind("https://", 0) == 0) {
        scheme_ = "https";
        endpoint = endpoint.substr(8);
    }
    while (!endpoint.empty() && endpoint.back() == '/') endpoint.pop_back();
    const auto slash = endpoint.find('/');
    if (slash != std::string::npos) endpoint = endpoint.substr(0, slash);
    host_ = endpoint;
    region_ = kRegion;
}

MinioClient::Response MinioClient::signedRequest(
    const std::string& method,
    const std::string& path,
    const std::string& query,
    const std::string& payload,
    const std::string& contentType,
    bool hasPayload) {

    Response response;
    if (host_.empty()) {
        response.error = "MinIO endpoint is not configured";
        return response;
    }
    if (config_.accessKey.empty() || config_.secretKey.empty()) {
        response.error = "MinIO accessKey/secretKey is not configured";
        return response;
    }
    if (config_.bucket.empty()) {
        response.error = "MinIO bucket is not configured";
        return response;
    }

    ensureCurlGlobalInit();
    std::unique_ptr<CURL, CurlEasyDeleter> curlHandle(curl_easy_init());
    if (!curlHandle) {
        response.error = "curl_easy_init failed";
        return response;
    }
    CURL* curl = curlHandle.get();

    const std::string amzDate = httpDateNow();
    const std::string date = amzDate.substr(0, 8);
    const std::string payloadHash = sha256Hex(payload);

    // Headers are added in alphabetical order for the canonical request.
    std::vector<std::pair<std::string, std::string>> signedHeaderList;
    const std::string cleanContentType = trim(contentType);
    if (hasPayload && !cleanContentType.empty()) {
        signedHeaderList.emplace_back("content-type", cleanContentType);
    }
    signedHeaderList.emplace_back("host", host_);
    signedHeaderList.emplace_back("x-amz-content-sha256", payloadHash);
    signedHeaderList.emplace_back("x-amz-date", amzDate);

    std::string canonicalHeaders;
    std::string signedHeaders;
    for (const auto& header : signedHeaderList) {
        canonicalHeaders += header.first + ":" + header.second + "\n";
        if (!signedHeaders.empty()) signedHeaders += ";";
        signedHeaders += header.first;
    }

    const std::string canonicalUri = uriEncode(path, /*encodeSlash=*/false);
    const std::string canonicalRequest =
        method + "\n" + canonicalUri + "\n" + query + "\n" +
        canonicalHeaders + "\n" + signedHeaders + "\n" + payloadHash;

    const std::string credentialScope = date + "/" + region_ + "/" + kService + "/aws4_request";
    const std::string stringToSign =
        "AWS4-HMAC-SHA256\n" + amzDate + "\n" + credentialScope + "\n" +
        sha256Hex(canonicalRequest);

    const std::string kDate = hmacSha256Raw("AWS4" + config_.secretKey, date);
    const std::string kRegion = hmacSha256Raw(kDate, region_);
    const std::string kServiceKey = hmacSha256Raw(kRegion, kService);
    const std::string kSigning = hmacSha256Raw(kServiceKey, "aws4_request");
    const std::string signatureRaw = hmacSha256Raw(kSigning, stringToSign);
    const std::string signature = hexEncode(
        reinterpret_cast<const unsigned char*>(signatureRaw.data()), signatureRaw.size());

    const std::string authorization =
        "AWS4-HMAC-SHA256 Credential=" + config_.accessKey + "/" + credentialScope +
        ", SignedHeaders=" + signedHeaders + ", Signature=" + signature;

    struct curl_slist* rawHeaders = nullptr;
    for (const auto& header : signedHeaderList) {
        rawHeaders = curl_slist_append(rawHeaders, (header.first + ": " + header.second).c_str());
    }
    rawHeaders = curl_slist_append(rawHeaders, ("Authorization: " + authorization).c_str());
    rawHeaders = curl_slist_append(rawHeaders, "Expect:");
    std::unique_ptr<curl_slist, CurlHeadersDeleter> headers(rawHeaders);

    const std::string url =
        scheme_ + "://" + host_ + canonicalUri + (query.empty() ? "" : "?" + query);

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);

    if (method == "HEAD") {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    }
    if (hasPayload) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE,
                         static_cast<curl_off_t>(payload.size()));
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.data());
    } else if (method == "PUT" || method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(0));
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "");
    }

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        response.error = curl_easy_strerror(rc);
        return response;
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.httpStatus);
    char* responseContentType = nullptr;
    if (curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &responseContentType) == CURLE_OK &&
        responseContentType != nullptr) {
        response.contentType = responseContentType;
    }
    return response;
}

bool MinioClient::ensureBucket(std::string& error) {
    if (host_.empty() || config_.bucket.empty() || config_.accessKey.empty() || config_.secretKey.empty()) {
        error = "MinIO 未配置（endpoint/access_key/secret_key/bucket）";
        return false;
    }
    const std::string bucketPath = "/" + uriEncode(config_.bucket, true);

    auto head = signedRequest("HEAD", bucketPath, "", "", "", false);
    if (!head.error.empty()) {
        error = "连接 MinIO 失败: " + head.error;
        return false;
    }
    if (head.httpStatus == 404) {
        auto create = signedRequest("PUT", bucketPath, "", "", "", false);
        if (!create.error.empty()) {
            error = "创建 MinIO bucket 失败: " + create.error;
            return false;
        }
        if (create.httpStatus != 200 && create.httpStatus != 204) {
            error = "创建 MinIO bucket 失败 (HTTP " + std::to_string(create.httpStatus) + "): " +
                    truncateBody(create.body);
            return false;
        }
    } else if (head.httpStatus != 200 && head.httpStatus != 204) {
        error = "检查 MinIO bucket 失败 (HTTP " + std::to_string(head.httpStatus) + "): " +
                truncateBody(head.body);
        return false;
    }

    // Allow anonymous read for the nginx /files/ proxy. Uploads still require the signed API.
    const std::string policy =
        "{\"Version\":\"2012-10-17\",\"Statement\":[{\"Effect\":\"Allow\","
        "\"Principal\":{\"AWS\":[\"*\"]},\"Action\":[\"s3:GetObject\"],"
        "\"Resource\":[\"arn:aws:s3:::" + config_.bucket + "/*\"]}]}";
    auto setPolicy = signedRequest("PUT", bucketPath, "policy=", policy, "application/json", true);
    if (!setPolicy.error.empty()) {
        error = "设置 MinIO bucket 访问策略失败: " + setPolicy.error;
        return false;
    }
    if (setPolicy.httpStatus != 200 && setPolicy.httpStatus != 204) {
        error = "设置 MinIO bucket 访问策略失败 (HTTP " +
                std::to_string(setPolicy.httpStatus) + "): " + truncateBody(setPolicy.body);
        return false;
    }
    return true;
}

bool MinioClient::uploadObject(const std::string& objectKey,
                               const std::string& contentType,
                               const std::string& data,
                               std::string& error) {
    if (objectKey.empty()) {
        error = "对象名称不能为空";
        return false;
    }
    const std::string path = "/" + uriEncode(config_.bucket, true) + "/" +
                             uriEncode(objectKey, false);
    auto result = signedRequest("PUT", path, "", data, contentType, true);
    if (!result.error.empty()) {
        error = "上传图片到 MinIO 失败: " + result.error;
        LOG_ERROR << "MinIO upload error: " << result.error;
        return false;
    }
    if (result.httpStatus == 404) {
        // The bucket may have been removed after startup: recreate it and retry once.
        std::string ensureError;
        if (ensureBucket(ensureError)) {
            result = signedRequest("PUT", path, "", data, contentType, true);
        } else {
            error = "上传图片到 MinIO 失败: " + ensureError;
            return false;
        }
    }
    if (result.error.empty() && result.httpStatus >= 200 && result.httpStatus < 300) {
        return true;
    }
    error = "上传图片到 MinIO 失败 (HTTP " + std::to_string(result.httpStatus) + ")";
    if (!result.body.empty()) error += ": " + truncateBody(result.body);
    LOG_ERROR << "MinIO upload failed: " << error;
    return false;
}

bool MinioClient::getObject(const std::string& objectKey,
                            std::string& data,
                            std::string& contentType,
                            long& httpStatus,
                            std::string& error) {
    data.clear();
    contentType.clear();
    httpStatus = 0;
    if (objectKey.empty()) {
        error = "对象名称不能为空";
        return false;
    }
    const std::string path = "/" + uriEncode(config_.bucket, true) + "/" +
                             uriEncode(objectKey, false);
    auto result = signedRequest("GET", path, "", "", "", false);
    httpStatus = result.httpStatus;
    if (!result.error.empty()) {
        error = "读取 MinIO 对象失败: " + result.error;
        return false;
    }
    if (result.httpStatus == 200) {
        data = std::move(result.body);
        contentType = result.contentType;
        return true;
    }
    if (result.httpStatus == 404) {
        error = "not found";
        return false;
    }
    error = "读取 MinIO 对象失败 (HTTP " + std::to_string(result.httpStatus) + ")";
    if (!result.body.empty()) error += ": " + truncateBody(result.body);
    return false;
}

bool MinioClient::deleteObject(const std::string& objectKey, std::string& error) {
    if (objectKey.empty()) return true;
    const std::string path = "/" + uriEncode(config_.bucket, true) + "/" +
                             uriEncode(objectKey, false);
    auto result = signedRequest("DELETE", path, "", "", "", false);
    if (!result.error.empty()) {
        error = result.error;
        return false;
    }
    if (result.httpStatus == 404) return true;
    if (result.httpStatus < 200 || result.httpStatus >= 300) {
        error = "MinIO delete failed (HTTP " + std::to_string(result.httpStatus) + ")";
        return false;
    }
    return true;
}

}  // namespace campuswall
