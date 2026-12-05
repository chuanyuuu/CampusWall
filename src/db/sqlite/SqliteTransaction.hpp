#pragma once

#include <sqlite3.h>
#include "db/ITransaction.hpp"

class SqliteTransaction : public ITransaction {
public:
    explicit SqliteTransaction(sqlite3* db);
    ~SqliteTransaction() override;

    SqliteTransaction(const SqliteTransaction&) = delete;
    SqliteTransaction& operator=(const SqliteTransaction&) = delete;

    void commit() override;
    void rollback() override;

private:
    void exec(const char* sql);

    sqlite3* db_;
    bool     active_ = true;
};