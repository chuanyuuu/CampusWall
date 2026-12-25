#pragma once
#include "db/IDatabase.hpp"
#include <cstdint>

struct MinioConfig;

struct UserDetailDTO {
    int64_t     id;
    std::string username;
    std::string avatarUrl;   
    std::string bio;
    int         role;       
    int64_t     createdAt;
};

class UserService{
    public:
        explicit UserService(IDatabase& db) : db_(db){}
        std::optional<UserDetailDTO> getUserDetail(int64_t userId);
        bool modifyPassword(int64_t userId,const std::string& oldPassword,const std::string& newPassword);
        bool modifyUserName(int64_t userId,const std::string& newName);
        bool modifyBio(int64_t userId,const std::string& newBio);
        std::string updateAvatar(int64_t userId,const std::string& imageData,const MinioConfig& minioConfig);
    private:
        IDatabase& db_;
};