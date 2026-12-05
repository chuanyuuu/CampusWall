#include "common/Logger.hpp"
#include "common/Time.hpp"

#include <cstdio>
#include <sstream>

namespace log{

const char* levelName(LogLevel l) {
    switch (l) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO ";
        case LogLevel::Warn:  return "WARN ";
        case LogLevel::Error: return "ERROR";
        default:              return "?????";
    }
}

std::string timestamp() {
    return timeutil::formatMs(timeutil::nowMs());
}


std::string shortFile(const char* file) {
    std::string s(file);
    auto pos = s.find_last_of("/\\");
    return pos == std::string::npos ? s : s.substr(pos + 1);
}

} 
Logger& Logger::instance() {
    static Logger l;
    return l;
}

Logger::~Logger() {
    if (file_.is_open()) file_.close();
}

void Logger::setLevel(LogLevel level) {
    std::lock_guard<std::mutex> lk(mtx_);
    level_ = level;
}

void Logger::setFile(const std::string& path, size_t maxBytes, int maxFiles) {
    std::lock_guard<std::mutex> lk(mtx_);
    path_     = path;
    maxBytes_ = maxBytes;
    maxFiles_ = maxFiles;
    openFile();
}

void Logger::openFile() {
    if (path_.empty()) return;
    file_.open(path_, std::ios::app);
    if (!file_.is_open()) {
        std::fprintf(stderr, "[Logger] cannot open %s (directory must exist)\n",
                     path_.c_str());
    }
}

void Logger::rotateIfNeeded() {
    if (!file_.is_open() || path_.empty()) return;
    file_.flush();
    if (file_.tellp() < static_cast<std::streampos>(maxBytes_)) return;

    file_.close();
    for (int i = maxFiles_ - 1; i >= 1; --i) {
        std::string src = path_ + "." + std::to_string(i);
        std::string dst = path_ + "." + std::to_string(i + 1);
        std::rename(src.c_str(), dst.c_str());
    }
    std::rename(path_.c_str(), (path_ + ".1").c_str());
    openFile();
}

void Logger::log(LogLevel level, const char* file, int line,
                 const std::string& msg) {
    if (level < level_) return;

    std::ostringstream oss;
    // 格式：2026-12-06 14:30:00.123 [INFO ] ThreadController.cpp:42 消息
    oss << log::timestamp()
        << " [" << log::levelName(level) << "] "
        << log::shortFile(file) << ":" << line << " "
        << msg;

    std::string lineStr = oss.str();

    std::lock_guard<std::mutex> lk(mtx_);

    std::FILE* out = (level >= LogLevel::Warn) ? stderr : stdout;
    std::fprintf(out, "%s\n", lineStr.c_str());

    if (file_.is_open()) {
        file_ << lineStr << "\n";
        if (level >= LogLevel::Error) file_.flush();
        rotateIfNeeded();
    }
}