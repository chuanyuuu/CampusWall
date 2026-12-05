#pragma once

#include <sqlite3.h>

#include "repo/ILikeRepository.hpp"

class SqliteLikeRepository : public ILikeRepository {
public:
    explicit SqliteLikeRepository(sqlite3* db) : db_(db) {}

    bool exists(int64_t userId, int targetType, int64_t targetId) override;
    bool add(int64_t userId, int targetType, int64_t targetId, int64_t now) override;
    bool remove(int64_t userId, int targetType, int64_t targetId) override;
    int64_t countByTarget(int targetType, int64_t targetId) override;

private:
    sqlite3* db_;
};