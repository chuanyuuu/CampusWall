#pragma once

#include <cstdint>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

enum class LogLevel : int {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error =3,
    Off = 4,
};

class Logger {
    public:
        static Logger& instance();

        void setLevel(LogLevel level);
        void setFile(const std::string& path,
                     size_t maxBytes = 10 * 1024 * 1024,
                     int maxFiles = 5);
        
        void log(LogLevel level, const char* file,int line,
                 const std::string& msg);
        
        bool enabled(LogLevel level) const { return level >= level_; }

    private:
      Logger() = default;
      ~Logger();

    void rotateIfNeeded();
    void openFile();

    std::mutex   mtx_;
    LogLevel     level_ = LogLevel::Info;
    std::ofstream file_;
    std::string  path_;
    size_t       maxBytes_ = 10 * 1024 * 1024;
    int          maxFiles_ = 5;
};
