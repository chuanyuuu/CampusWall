#pragma once

#include <sqlite3.h>

#include "repo/IFavoriteRepository.hpp"

class SqliteFavoriteRepository : public IFavoriteRepository {
public:
    explicit SqliteFavoriteRepository(sqlite3* db) : db_(db) {}

    bool exists(int64_t userId, int64_t threadId) override;
    bool add(int64_t userId, int64_t threadId, int64_t now) override;
    bool remove(int64_t userId, int64_t threadId) override;
    int64_t countByThread(int64_t threadId) override;

private:
    sqlite3* db_;
};