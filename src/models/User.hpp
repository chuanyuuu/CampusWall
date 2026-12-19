#pragma once

#include <cstdint>
#include <string>

struct User {
    int64_t     id           = 0;
    std::string username;
    std::string bio;
    std::string passwordHash;
    std::string salt;
    std::string email;
    std::string avatarKey;
    int         role         = 0;
    int         status       = 0;
    int64_t     usedBytes    = 0;    
    int64_t     createdAt    = 0;
    int64_t     updatedAt    = 0;
};

struct UserPublic {
    int64_t     id;
    std::string username;
    std::string bio;
    std::string avatarKey;
    int         role;
    int64_t     createdAt;
};