#pragma once

#include <sqlite3.h>
#include <optional>
#include <string>
#include <vector>

#include "repo/IRefreshTokenRepository.hpp"

class SqliteRefreshTokenRepository : public IRefreshTokenRepository {
public:
    explicit SqliteRefreshTokenRepository(sqlite3* db) : db_(db) {}

    int64_t create(const RefreshToken& rt, ITransaction* tx) override;
    bool revoke(const std::string& tokenHash, ITransaction* tx) override;
    int revokeAllByUser(int64_t userId, ITransaction* tx) override;
    int deleteExpired(int64_t beforeTs) override;
    std::optional<RefreshToken> findByHash(const std::string& tokenHash) override;
    std::vector<RefreshToken> listActiveByUser(int64_t userId) override;

private:
    sqlite3* db_;
};