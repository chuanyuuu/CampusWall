#include "common/ImageUtils.h"

#include <cstring>
#include <ctime>
#include <openssl/rand.h>
#include <stdexcept>

namespace campuswall::image {

std::string detectImageMime(const std::string& data) {
    if (data.size() >= 3 &&
        static_cast<unsigned char>(data[0]) == 0xFF &&
        static_cast<unsigned char>(data[1]) == 0xD8 &&
        static_cast<unsigned char>(data[2]) == 0xFF) {
        return "image/jpeg";
    }
    static const unsigned char kPngSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (data.size() >= 8 && std::memcmp(data.data(), kPngSignature, 8) == 0) {
        return "image/png";
    }
    if (data.size() >= 6 &&
        (data.compare(0, 6, "GIF87a") == 0 || data.compare(0, 6, "GIF89a") == 0)) {
        return "image/gif";
    }
    if (data.size() >= 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0) {
        return "image/webp";
    }
    return {};
}

std::string extensionForMime(const std::string& mime) {
    if (mime == "image/jpeg") return "jpg";
    if (mime == "image/png") return "png";
    if (mime == "image/gif") return "gif";
    if (mime == "image/webp") return "webp";
    return "img";
}

std::string randomHex(std::size_t bytes) {
    std::string buffer(bytes, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char*>(buffer.data()),
                   static_cast<int>(buffer.size())) != 1) {
        throw std::runtime_error("无法生成存储名");
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (unsigned char ch : buffer) {
        out.push_back(kHex[(ch >> 4) & 0x0F]);
        out.push_back(kHex[ch & 0x0F]);
    }
    return out;
}

std::string makeStorageKey(const std::string& extension) {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    char prefix[16] = {0};
    std::strftime(prefix, sizeof(prefix), "%Y/%m", &utc);
    return std::string(prefix) + "/" + randomHex(16) + "." + extension;
}

}  // namespace campuswall::image
