#include "common/ImageUtils.h"

#include <algorithm>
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

namespace {

bool isMp4Brand(const std::string& brand) {
    static const char* kBrands[] = {
        "isom", "iso2", "iso3", "iso4", "iso5", "iso6",
        "mp41", "mp42", "avc1", "hvc1", "hev1", "av01",
        "M4V ", "M4VH", "M4VP", "MSNV", "mmp4", "dash",
        "f4v ", "F4V ", "3gp4", "3gp5", "3gp6", "3gp7"
    };
    for (const char* known : kBrands) {
        if (brand == known) return true;
    }
    return brand.rfind("iso", 0) == 0 || brand.rfind("mp4", 0) == 0 ||
           brand.rfind("3gp", 0) == 0 || brand.rfind("M4V", 0) == 0 ||
           brand.rfind("f4v", 0) == 0;
}

}  // namespace

std::string detectVideoMime(const std::string& data) {
    // ISO Base Media File Format: [4-byte box size]["ftyp"][major brand]...
    if (data.size() >= 12 && data.compare(4, 4, "ftyp") == 0) {
        const std::string major = data.substr(8, 4);
        if (major == "qt  ") return "video/quicktime";
        if (isMp4Brand(major)) return "video/mp4";
        std::size_t scanEnd = data.size();
        if (data.size() >= 4) {
            const std::size_t boxSize =
                (static_cast<std::size_t>(static_cast<unsigned char>(data[0])) << 24) |
                (static_cast<std::size_t>(static_cast<unsigned char>(data[1])) << 16) |
                (static_cast<std::size_t>(static_cast<unsigned char>(data[2])) << 8) |
                static_cast<std::size_t>(static_cast<unsigned char>(data[3]));
            if (boxSize >= 16 && boxSize < scanEnd) scanEnd = boxSize;
        }
        for (std::size_t offset = 16; offset + 4 <= scanEnd; offset += 4) {
            const std::string brand = data.substr(offset, 4);
            if (brand == "qt  ") return "video/quicktime";
            if (isMp4Brand(brand)) return "video/mp4";
        }
        return {};
    }
    // EBML/WebM: 1A 45 DF A3 ... document type "webm" appears in the header.
    if (data.size() >= 4 &&
        static_cast<unsigned char>(data[0]) == 0x1A &&
        static_cast<unsigned char>(data[1]) == 0x45 &&
        static_cast<unsigned char>(data[2]) == 0xDF &&
        static_cast<unsigned char>(data[3]) == 0xA3) {
        const std::size_t probeSize = std::min<std::size_t>(data.size(), 4096);
        if (data.substr(0, probeSize).find("webm") != std::string::npos) {
            return "video/webm";
        }
    }
    return {};
}

std::string extensionForVideoMime(const std::string& mime) {
    if (mime == "video/mp4") return "mp4";
    if (mime == "video/webm") return "webm";
    if (mime == "video/quicktime") return "mov";
    return "bin";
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
