#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>

namespace timeutil {
    inline int64_t now() {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    inline int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    inline std::string formatMs(int64_t msTs) {
        int64_t sec = msTs / 1000;
        int milli = msTs % 1000;
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%s.%03d",
                    format(sec).c_str(), milli);
        return std::string(buf);
    }

    inline std::string format(int64_t ts,
                            const char* fmt = "%Y-%m-%d %H:%M:%S") {
        std::time_t t = static_cast<std::time_t>(ts);
        std::tm tm{};
        #if defined(_WIN32)
            localtime_s(&tm, &t);
        #else
            localtime_r(&t, &tm);
        #endif
            char buf[64];
            std::strftime(buf, sizeof(buf), fmt, &tm);
            return std::string(buf);
    }

    inline std::string formatUtc(int64_t ts) {
        std::time_t t = static_cast<std::time_t>(ts);
        std::tm tm{};
        #if defined(_WIN32)
            gmtime_s(&tm, &t);
        #else
            gmtime_r(&t, &tm);
        #endif
            char buf[64];
            std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
            return std::string(buf);
    }
} // namespace timeutil
