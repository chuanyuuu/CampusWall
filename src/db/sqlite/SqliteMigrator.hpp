#pragma once
#include <chrono>
#include <sqlite3.h>

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

class SqliteMigrator {
public:
    explicit SqliteMigrator(sqlite3* db) : db_(db) {
        if (!db_) throw std::invalid_argument("SqliteMigrator: null db handle");
    }

    void run(const std::vector<std::string>& files) {
        ensureVersionTable();

        for (const auto& path : files) {
            const std::string version = versionOf(path);
            if (isApplied(version)) {
                continue;
            }
            applyFile(path, version);
        }
    }

private:

    void ensureVersionTable() {
        exec("CREATE TABLE IF NOT EXISTS schema_migrations ("
             "  version    TEXT PRIMARY KEY,"
             "  applied_at INTEGER NOT NULL"
             ")", "create schema_migrations");
    }

    static std::string versionOf(const std::string& path) {
        auto pos = path.find_last_of("/\\");
        return (pos == std::string::npos) ? path : path.substr(pos + 1);
    }

    bool isApplied(const std::string& version) {
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT 1 FROM schema_migrations WHERE version = ?1 LIMIT 1";
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("prepare isApplied: ") + sqlite3_errmsg(db_));
        }
        sqlite3_bind_text(stmt, 1, version.c_str(), -1, SQLITE_TRANSIENT);
        int rc = sqlite3_step(stmt);
        bool applied = (rc == SQLITE_ROW);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_ROW && rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("step isApplied: ") + sqlite3_errmsg(db_));
        }
        return applied;
    }

    void markApplied(const std::string& version, int64_t now) {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO schema_migrations(version, applied_at) VALUES(?1, ?2)";
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("prepare markApplied: ") + sqlite3_errmsg(db_));
        }
        sqlite3_bind_text(stmt, 1, version.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, now);
        int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("markApplied: ") + sqlite3_errmsg(db_));
        }
    }


    static std::string trim(const std::string& s) {
        const auto begin = s.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) return {};
        const auto end = s.find_last_not_of(" \t\r\n");
        return s.substr(begin, end - begin + 1);
    }

    static std::string toUpper(std::string s) {
        for (char& c : s) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return s;
    }

    // PRAGMA statements such as journal_mode/synchronous are connection
    // settings that SQLite refuses to change inside a transaction, so they are
    // pulled out of the script and executed before BEGIN.
    static void splitPragmas(const std::string& sql,
                             std::string& pragmas,
                             std::string& statements) {
        std::istringstream in(sql);
        std::string line;
        bool inPragma = false;
        while (std::getline(in, line)) {
            const std::string trimmed = trim(line);
            if (!inPragma && toUpper(trimmed).rfind("PRAGMA", 0) == 0) {
                inPragma = true;
            }
            if (inPragma) {
                pragmas += line;
                pragmas += '\n';
                if (trimmed.find(';') != std::string::npos) {
                    inPragma = false;
                }
            } else {
                statements += line;
                statements += '\n';
            }
        }
    }

    void applyFile(const std::string& path, const std::string& version) {
        const std::string sql = readFile(path);

        std::string pragmas;
        std::string statements;
        splitPragmas(sql, pragmas, statements);

        if (!pragmas.empty()) {
            exec(pragmas, "pragmas " + path);
        }

        exec("BEGIN", "begin " + path);
        try {
            exec(statements, "migrate " + path);
            markApplied(version, nowUnix());
            exec("COMMIT", "commit " + path);
        } catch (...) {
            char* err = nullptr;
            sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, &err);
            if (err) sqlite3_free(err);
            throw;
        }
    }


    void exec(const std::string& sql, const std::string& stage) {
        char* err = nullptr;
        int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err);
        if (rc != SQLITE_OK) {
            std::string msg = err ? err : sqlite3_errmsg(db_);
            if (err) sqlite3_free(err);
            throw std::runtime_error(stage + ": " + msg);
        }
    }

    static std::string readFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot open migration file: " + path);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    static int64_t nowUnix() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }

    sqlite3* db_;
};