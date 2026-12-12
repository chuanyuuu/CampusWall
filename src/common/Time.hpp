#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>
#include <cstdio> // 👈 补上这个头文件，snprintf 需要用到

namespace timeutil {
    inline int64_t now() {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    inline int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    // 👇 必须把 format 放在 formatMs 的前面！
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

    // 👇 现在它在底层可以安全地调用上面的 format 了
    inline std::string formatMs(int64_t msTs) {
        int64_t sec = msTs / 1000;
        int milli = static_cast<int>(msTs % 1000); // 👈 加个强转避免警告
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%s.%03d",
                    timeutil::format(sec).c_str(), milli);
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
} 