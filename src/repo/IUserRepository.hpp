#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "models/User.hpp"
#include "db/ITransaction.hpp"

class IUserRepository {
    public:
        virtual ~IUserRepository() = default;

        virtual std::optional<User> findById(int64_t id) = 0;
        virtual std::optional<User> findByUsername(const std::string& username) = 0;
        virtual std::optional<User> findByEmail(const std::string& email) = 0;
        virtual std::vector<User> searchByUsername(const std::string& keyword, int limit) = 0;

        virtual int64_t create(const User& u, ITransaction* tx = nullptr) = 0;

        virtual bool updateAvatar(int64_t userId, const std::string& key) = 0;
        virtual bool updatePassword(int64_t userId, const std::string& hash, const std::string& salt) = 0;
        virtual bool updateBio(int64_t userId,std::string newBio) = 0;
        virtual bool updateUserName(int64_t userId, std::string newName) = 0;

        virtual bool isFollowing(int64_t followerId, int64_t followeeId) = 0;
        virtual bool insertFollow(int64_t followerId, int64_t followeeId, int64_t createdAt) = 0;
        virtual bool removeFollow(int64_t followerId, int64_t followeeId) = 0;
        virtual int64_t countFollowers(int64_t userId) = 0;
        virtual int64_t countFollowing(int64_t userId) = 0;
};