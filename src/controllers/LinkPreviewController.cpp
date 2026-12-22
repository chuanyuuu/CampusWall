#include "controllers/LinkPreviewController.hpp"
#include "common/Response.hpp"

#include <drogon/HttpAppFramework.h>
#include <curl/curl.h>
#include <json/json.h>
#include <jsoncpp/json/json.h>

#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <regex>
#include <string>
#include <thread>
#include <unordered_map>

namespace {

Json::Value errBody(int code, const std::string& message) {
    Json::Value e;
    e["code"] = code;
    e["message"] = message;
    return e;
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string decodeEntities(std::string s) {
    struct Pair { const char* name; const char* value; };
    static const Pair pairs[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
        {"&#39;", "'"}, {"&apos;", "'"}, {"&nbsp;", " "}
    };
    for (const auto& p : pairs) {
        const std::string name = p.name;
        size_t pos = 0;
        while ((pos = s.find(name, pos)) != std::string::npos) {
            s.replace(pos, name.size(), p.value);
            pos += std::strlen(p.value);
        }
    }
    // numeric entities &#123; / &#x1F600;
    size_t pos = 0;
    while ((pos = s.find("&#", pos)) != std::string::npos) {
        const size_t semi = s.find(';', pos);
        if (semi == std::string::npos || semi - pos > 10) { pos += 2; continue; }
        std::string num = s.substr(pos + 2, semi - pos - 2);
        unsigned long cp = 0;
        try {
            if (!num.empty() && (num[0] == 'x' || num[0] == 'X')) cp = std::stoul(num.substr(1), nullptr, 16);
            else cp = std::stoul(num, nullptr, 10);
        } catch (...) { pos = semi + 1; continue; }
        if (cp >= 32 && cp <= 0x10FFFF) {
            std::string utf8;
            if (cp < 0x80) utf8 += static_cast<char>(cp);
            else if (cp < 0x800) { utf8 += static_cast<char>(0xC0 | (cp >> 6)); utf8 += static_cast<char>(0x80 | (cp & 0x3F)); }
            else if (cp < 0x10000) { utf8 += static_cast<char>(0xE0 | (cp >> 12)); utf8 += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); utf8 += static_cast<char>(0x80 | (cp & 0x3F)); }
            else { utf8 += static_cast<char>(0xF0 | (cp >> 18)); utf8 += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); utf8 += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); utf8 += static_cast<char>(0x80 | (cp & 0x3F)); }
            s.replace(pos, semi - pos + 1, utf8);
            pos += utf8.size();
        } else {
            pos = semi + 1;
        }
    }
    return s;
}

std::string cleanText(std::string s) {
    s = decodeEntities(s);
    // collapse whitespace
    std::string out;
    out.reserve(s.size());
    bool space = false;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f') {
            if (!out.empty()) space = true;
        } else {
            if (space) { out += ' '; space = false; }
            out += c;
        }
    }
    return trim(out);
}

void truncateUtf8(std::string& s, size_t maxChars) {
    // count UTF-8 code points and cut at boundary
    size_t i = 0, count = 0;
    while (i < s.size() && count < maxChars) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        i += len;
        ++count;
    }
    if (i < s.size()) { s.resize(i); s += "…"; }
}

bool isPrivateAddr(const struct sockaddr* sa) {
    if (sa->sa_family == AF_INET) {
        auto* in = reinterpret_cast<const struct sockaddr_in*>(sa);
        uint32_t ip = ntohl(in->sin_addr.s_addr);
        uint8_t a = static_cast<uint8_t>((ip >> 24) & 0xFF);
        uint8_t b = static_cast<uint8_t>((ip >> 16) & 0xFF);
        if (a == 0 || a == 10 || a == 127) return true;
        if (a == 172 && b >= 16 && b <= 31) return true;
        if (a == 192 && b == 168) return true;
        if (a == 169 && b == 254) return true;
        if (a == 100 && b >= 64 && b <= 127) return true;
        if (a >= 224) return true;
        return false;
    }
    if (sa->sa_family == AF_INET6) {
        auto* in6 = reinterpret_cast<const struct sockaddr_in6*>(sa);
        const uint8_t* b = in6->sin6_addr.s6_addr;
        bool allZeroExceptLast = true;
        for (int i = 0; i < 15; ++i) if (b[i] != 0) allZeroExceptLast = false;
        if (allZeroExceptLast && (b[15] == 1 || b[15] == 0)) return true; // ::1 / ::
        if ((b[0] & 0xFE) == 0xFC) return true; // fc00::/7
        if (b[0] == 0xFE && (b[1] & 0xC0) == 0x80) return true; // fe80::/10
        // IPv4-mapped ::ffff:a.b.c.d
        bool mapped = true;
        for (int i = 0; i < 10; ++i) if (b[i] != 0) mapped = false;
        if (mapped && b[10] == 0xFF && b[11] == 0xFF) {
            uint8_t a = b[12], c = b[13];
            if (a == 0 || a == 10 || a == 127) return true;
            if (a == 172 && c >= 16 && c <= 31) return true;
            if (a == 192 && c == 168) return true;
            if (a == 169 && c == 254) return true;
        }
        return false;
    }
    return true;
}

// 解析 URL 的 scheme 和 host（带端口），顺便拒绝非 http(s)
bool parseUrl(const std::string& url, std::string& scheme, std::string& host, std::string& hostPort) {
    const std::string lower = toLower(url.substr(0, std::min<size_t>(url.size(), 8)));
    if (lower.rfind("http://", 0) != 0 && lower.rfind("https://", 0) != 0) return false;
    const size_t schemeEnd = url.find("://");
    scheme = toLower(url.substr(0, schemeEnd));
    const size_t hostStart = schemeEnd + 3;
    size_t hostEnd = url.find_first_of("/?#", hostStart);
    if (hostEnd == std::string::npos) hostEnd = url.size();
    hostPort = url.substr(hostStart, hostEnd - hostStart);
    // strip userinfo
    const size_t at = hostPort.rfind('@');
    if (at != std::string::npos) hostPort = hostPort.substr(at + 1);
    host = hostPort;
    if (!host.empty() && host[0] == '[') {
        const size_t close = host.find(']');
        if (close == std::string::npos) return false;
        host = host.substr(0, close + 1);
    } else {
        const size_t colon = host.find(':');
        if (colon != std::string::npos) host = host.substr(0, colon);
    }
    // strip brackets for getaddrinfo
    if (!host.empty() && host.front() == '[' && host.back() == ']') host = host.substr(1, host.size() - 2);
    return !host.empty();
}

bool hostIsBlocked(const std::string& host) {
    const std::string h = toLower(host);
    if (h == "localhost" || h.rfind("localhost.", 0) == 0) return true;
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* res = nullptr;
    const int rc = getaddrinfo(h.c_str(), nullptr, &hints, &res);
    if (rc != 0 || !res) return true;
    bool blocked = false;
    for (auto* p = res; p; p = p->ai_next) {
        if (isPrivateAddr(p->ai_addr)) { blocked = true; break; }
    }
    freeaddrinfo(res);
    return blocked;
}

size_t curlWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    const size_t n = size * nmemb;
    if (out->size() + n > 512 * 1024) return 0; // 超限中止
    out->append(ptr, n);
    return n;
}

std::string findTagTitle(const std::string& html) {
    const std::string lower = toLower(html.substr(0, std::min<size_t>(html.size(), 200000)));
    size_t pos = lower.find("<title");
    if (pos == std::string::npos) return "";
    const size_t openEnd = lower.find('>', pos);
    if (openEnd == std::string::npos) return "";
    const size_t close = lower.find("</title", openEnd);
    if (close == std::string::npos) return "";
    return cleanText(html.substr(openEnd + 1, close - openEnd - 1));
}

std::string getAttr(const std::string& tag, const std::string& name) {
    const std::string lower = toLower(tag);
    const std::string key = name + "=";
    size_t pos = 0;
    while ((pos = lower.find(key, pos)) != std::string::npos) {
        // ensure attribute boundary
        if (pos > 0) {
            const char prev = lower[pos - 1];
            if (!std::isspace(static_cast<unsigned char>(prev)) && prev != '<') { pos += key.size(); continue; }
        }
        size_t v = pos + key.size();
        while (v < tag.size() && std::isspace(static_cast<unsigned char>(tag[v]))) ++v;
        if (v >= tag.size()) break;
        const char quote = tag[v];
        if (quote == '"' || quote == '\'') {
            const size_t end = tag.find(quote, v + 1);
            if (end == std::string::npos) return "";
            return tag.substr(v + 1, end - v - 1);
        }
        // unquoted
        size_t end = v;
        while (end < tag.size() && !std::isspace(static_cast<unsigned char>(tag[end])) && tag[end] != '>') ++end;
        return tag.substr(v, end - v);
    }
    return "";
}

struct MetaInfo {
    std::string ogTitle, ogDesc, ogImage, ogSite, twitterImage, desc;
};

MetaInfo extractMeta(const std::string& html) {
    MetaInfo info;
    static const std::regex metaRe(R"(<meta\b[^>]*>)", std::regex::icase);
    auto begin = std::sregex_iterator(html.begin(), html.end(), metaRe);
    auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        const std::string tag = it->str();
        const std::string prop = toLower(getAttr(tag, "property"));
        const std::string name = toLower(getAttr(tag, "name"));
        const std::string content = cleanText(getAttr(tag, "content"));
        if (content.empty()) continue;
        if (prop == "og:title" && info.ogTitle.empty()) info.ogTitle = content;
        else if (prop == "og:description" && info.ogDesc.empty()) info.ogDesc = content;
        else if (prop == "og:image" && info.ogImage.empty()) info.ogImage = content;
        else if (prop == "og:site_name" && info.ogSite.empty()) info.ogSite = content;
        else if (name == "twitter:image" && info.twitterImage.empty()) info.twitterImage = content;
        else if (name == "description" && info.desc.empty()) info.desc = content;
    }
    return info;
}

std::string resolveUrl(const std::string& image, const std::string& scheme, const std::string& hostPort, const std::string& pageUrl) {
    if (image.empty()) return "";
    if (image.rfind("http://", 0) == 0 || image.rfind("https://", 0) == 0) return image;
    if (image.rfind("//", 0) == 0) return scheme + ":" + image;
    if (image[0] == '/') return scheme + "://" + hostPort + image;
    // relative path
    size_t q = pageUrl.find_first_of("?#");
    std::string base = q == std::string::npos ? pageUrl : pageUrl.substr(0, q);
    const size_t slash = base.find_last_of('/');
    if (slash == std::string::npos || slash < base.find("://") + 3) return scheme + "://" + hostPort + "/" + image;
    return base.substr(0, slash + 1) + image;
}

struct CacheEntry {
    Json::Value value;
    std::chrono::steady_clock::time_point at;
};
std::mutex cacheMutex;
std::unordered_map<std::string, CacheEntry> previewCache;

bool cacheGet(const std::string& url, Json::Value& out) {
    std::lock_guard<std::mutex> lock(cacheMutex);
    auto it = previewCache.find(url);
    if (it == previewCache.end()) return false;
    if (std::chrono::steady_clock::now() - it->second.at > std::chrono::hours(1)) {
        previewCache.erase(it);
        return false;
    }
    out = it->second.value;
    return true;
}

void cachePut(const std::string& url, const Json::Value& value) {
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (previewCache.size() > 300) previewCache.clear();
    previewCache[url] = CacheEntry{value, std::chrono::steady_clock::now()};
}

} // namespace

void LinkPreviewController::preview(const drogon::HttpRequestPtr& req, LinkPreviewCallBack&& callback) {
    auto cb = std::move(callback);
    const std::string rawUrl = trim(req->getParameter("url"));
    if (rawUrl.empty() || rawUrl.size() > 2048) {
        cb(Response::badRequest("缺少 url 参数"));
        return;
    }
    std::string scheme, host, hostPort;
    if (!parseUrl(rawUrl, scheme, host, hostPort)) {
        cb(Response::badRequest("只支持 http/https 链接"));
        return;
    }

    Json::Value cached;
    if (cacheGet(rawUrl, cached)) {
        cb(Response::ok(cached));
        return;
    }

    std::thread([cb, rawUrl, scheme, host, hostPort]() {
        drogon::HttpResponsePtr out;
        if (hostIsBlocked(host)) {
            out = Response::json(400, errBody(400, "不支持预览该地址"));
            drogon::app().getLoop()->queueInLoop([cb, out]() { cb(out); });
            return;
        }

        static std::once_flag curlInitFlag;
        std::call_once(curlInitFlag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

        std::string body;
        char errBuf[CURL_ERROR_SIZE] = {0};
        long status = 0;
        std::string finalUrl = rawUrl;
        CURL* curl = curl_easy_init();
        if (curl) {
            struct curl_slist* headers = nullptr;
            headers = curl_slist_append(headers, "Accept: text/html,application/xhtml+xml");
            headers = curl_slist_append(headers, "Accept-Language: zh-CN,zh;q=0.9,en;q=0.6");
            curl_easy_setopt(curl, CURLOPT_URL, rawUrl.c_str());
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (compatible; CampusWallPreview/1.0)");
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWrite);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
            curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errBuf);
            curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
            curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
            const CURLcode code = curl_easy_perform(curl);
            if (code == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            char* eff = nullptr;
            if (curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &eff) == CURLE_OK && eff) finalUrl = eff;
            curl_slist_free_all(headers);
            curl_easy_cleanup(curl);
        }

        Json::Value outJson;
        if (status < 200 || status >= 400 || body.empty()) {
            outJson = errBody(502, "无法获取该链接的页面信息");
            out = Response::json(502, outJson);
        } else {
            MetaInfo meta = extractMeta(body);
            std::string title = meta.ogTitle.empty() ? findTagTitle(body) : meta.ogTitle;
            std::string desc = meta.ogDesc.empty() ? meta.desc : meta.ogDesc;
            std::string image = meta.ogImage.empty() ? meta.twitterImage : meta.ogImage;
            if (title.empty()) title = host;
            truncateUtf8(title, 120);
            truncateUtf8(desc, 160);
            std::string site = meta.ogSite.empty() ? host : meta.ogSite;
            truncateUtf8(site, 40);
            std::string scheme2, host2, hostPort2;
            const bool okFinal = parseUrl(finalUrl, scheme2, host2, hostPort2);
            std::string imageAbs;
            if (!image.empty()) {
                imageAbs = resolveUrl(image, okFinal ? scheme2 : scheme, okFinal ? hostPort2 : hostPort, finalUrl);
                if (imageAbs.rfind("http://", 0) != 0 && imageAbs.rfind("https://", 0) != 0) imageAbs.clear();
                if (imageAbs.size() > 2048) imageAbs.clear();
            }
            Json::Value res;
            res["url"] = rawUrl;
            res["title"] = title;
            res["description"] = desc;
            res["image"] = imageAbs;
            res["site"] = site;
            cachePut(rawUrl, res);
            out = Response::ok(res);
        }
        drogon::app().getLoop()->queueInLoop([cb, out]() { cb(out); });
    }).detach();
}
