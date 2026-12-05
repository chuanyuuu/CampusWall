#pragma once
#include <string>
#include <sqlite3.h>
#include <stdint.h>
#include <optional>
#include <cassert>
#include <stdexcept>

class SqliteStmt{
    public:
        SqliteStmt(sqlite3* db,const std::string& sql) : db_(db) {
            if(sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK){
                throw std::runtime_error("Failed to prepare statement: " + sql);
            }
        }

        ~SqliteStmt() {
            if (stmt_) sqlite3_finalize(stmt_);
        }

        SqliteStmt(const SqliteStmt&) = delete;
        SqliteStmt& operator=(const SqliteStmt&) = delete;
        SqliteStmt(SqliteStmt&& o) noexcept : db_(o.db_), stmt_(o.stmt_) {
            o.stmt_ = nullptr;
        }

        SqliteStmt& bindInt(int i,int v){
            assertValidIndex(i);
            sqlite3_bind_int(stmt_,i,v);
            return *this;
        }

        SqliteStmt& bindInt64(int i,int64_t v){
            assertValidIndex(i);
            sqlite3_bind_int64(stmt_,i,v);
            return *this;
        }

        SqliteStmt& bindText(int i,const std::string& v){
            assertValidIndex(i);
            sqlite3_bind_text(stmt_,i,v.c_str(),-1,SQLITE_TRANSIENT);
            return *this;
        }

        SqliteStmt& bindNull(int i){
            assertValidIndex(i);
            sqlite3_bind_null(stmt_,i);
            return *this;
        }

        SqliteStmt& bindOptInt64(int i, const std::optional<int64_t>& v) {
            assertValidIndex(i);
            return v ? bindInt64(i, *v) : bindNull(i);
        }

        int64_t colInt64(int i){
            assertValidIndex(i);
            return sqlite3_column_int64(stmt_,i);
        }

        void stepDone() {
            int rc = sqlite3_step(stmt_);
            if (rc != SQLITE_DONE)
                throw std::runtime_error(sqlite3_errmsg(db_));
        }

        bool stepRow() {
            int rc = sqlite3_step(stmt_);
            if (rc == SQLITE_ROW) return true;
            if (rc == SQLITE_DONE) return false;
            throw std::runtime_error(sqlite3_errmsg(db_));
        }

        void reset() {
            sqlite3_reset(stmt_);
            sqlite3_clear_bindings(stmt_);
        }

        int64_t colInt64(int c) {
            return sqlite3_column_int64(stmt_, c);
        }

        int colInt(int c) {
            return sqlite3_column_int(stmt_, c);
        }

        std::string colText(int c) {
            auto p = sqlite3_column_text(stmt_, c);
            return p ? reinterpret_cast<const char*>(p) : "";
        }

        std::optional<int64_t> colOptInt64(int c) {
            if (sqlite3_column_type(stmt_, c) == SQLITE_NULL) return std::nullopt;
            return sqlite3_column_int64(stmt_, c);
        }

        std::optional<std::string> colOptText(int c) {
            if (sqlite3_column_type(stmt_, c) == SQLITE_NULL) return std::nullopt;
            return colText(c);
        }

        bool colBool(int c) {
            return sqlite3_column_int(stmt_, c) != 0;
        }


    private:
        void assertValidIndex(int i) {
            assert(i >= 1 && i <= sqlite3_bind_parameter_count(stmt_));
        }

        sqlite3*      db_;
        sqlite3_stmt* stmt_ = nullptr;
};