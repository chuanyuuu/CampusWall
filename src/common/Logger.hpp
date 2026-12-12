#pragma once

#include <cstdint>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

enum class LogLevel : int {
    Debug = 0,
    Info  = 1,
    Warn  = 2,
    Error = 3,
    Off   = 4,
};

class Logger {
public:
    static Logger& instance();

    void setLevel(LogLevel level);
    void setFile(const std::string& path,
                 size_t maxBytes = 10 * 1024 * 1024,
                 int maxFiles = 5);
    
    void log(LogLevel level, const char* file, int line,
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

class LoggerStream {
public:
    LoggerStream(LogLevel level, const char* file, int line)
        : level_(level), file_(file), line_(line) {}

    template<typename T>
    LoggerStream& operator<<(const T& value) {
        oss_ << value;
        return *this;
    }

    ~LoggerStream() {
        Logger::instance().log(level_, file_, line_, oss_.str());
    }

private:
    LogLevel level_;
    const char* file_;
    int line_;
    std::ostringstream oss_;
};

#define LOG_DEBUG LoggerStream(LogLevel::Debug, __FILE__, __LINE__)
#define LOG_INFO  LoggerStream(LogLevel::Info,  __FILE__, __LINE__)
#define LOG_WARN  LoggerStream(LogLevel::Warn,  __FILE__, __LINE__)
#define LOG_ERROR LoggerStream(LogLevel::Error, __FILE__, __LINE__)