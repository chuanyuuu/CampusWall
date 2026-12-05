#pragma once
#include <sqlite3.h>
#include <string>
#include <stdexcept>
#include <vector>
#include <fstream>
#include <sstream>

class SqliteMigrator {
public:
    explicit SqliteMigrator(sqlite3* db) : db_(db) {}

    void run(const std::vector<std::string>& files) {
        for (auto& f : files) {
            execFile(f);
        }
    }

private:
    void execFile(const std::string& path) {
        std::string sql = readFile(path);
        char* err = nullptr;
        if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
            std::string msg = err ? err : "migration failed";
            sqlite3_free(err);
            throw std::runtime_error("migrate " + path + ": " + msg);
        }
    }

    std::string readFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot open " + path);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    sqlite3* db_;
};