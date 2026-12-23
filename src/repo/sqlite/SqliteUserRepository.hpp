#pragma once
#include <sqlite3.h>
#include <optional>
#include <vector>
#include <cstdint>
#include "models/User.hpp"
#include "repo/IUserRepository.hpp"

class SqliteUserRepository : public IUserRepository {
public:
    explicit SqliteUserRepository(sqlite3* db) : db_(db) {}

    std::optional<User> findById(int64_t id) override;
    std::optional<User> findByUsername(const std::string& username) override;
    std::optional<User> findByEmail(const std::string& email) override;
    std::vector<User> searchByUsername(const std::string& keyword, int limit) override;
    int64_t create(const User& u, ITransaction* tx) override;
    bool updateAvatar(int64_t userId, const std::string& key) override;
    bool updatePassword(int64_t userId, const std::string& hash,const std::string& salt) override;
    bool updateBio(int64_t userId, std::string newBio) override;
    bool updateUserName(int64_t userId, std::string newName) override;

    bool isFollowing(int64_t followerId, int64_t followeeId) override;
    bool insertFollow(int64_t followerId, int64_t followeeId, int64_t createdAt) override;
    bool removeFollow(int64_t followerId, int64_t followeeId) override;
    int64_t countFollowers(int64_t userId) override;
    int64_t countFollowing(int64_t userId) override;
private:
    sqlite3* db_;
};