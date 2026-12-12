#pragma once
#include <sqlite3.h>
#include <optional>
#include <cstdint>
#include "models/User.hpp"
#include "repo/IUserRepository.hpp"

class SqliteUserRepository : public IUserRepository {
public:
    explicit SqliteUserRepository(sqlite3* db) : db_(db) {}

    std::optional<User> findById(int64_t id) override;
    std::optional<User> findByUsername(const std::string& username) override;
    int64_t create(const User& u, ITransaction* tx) override;
    bool updateAvatar(int64_t userId, const std::string& key) override;
    bool updatePassword(int64_t userId, const std::string& hash,
                        const std::string& salt) override;
private:
    sqlite3* db_;
};