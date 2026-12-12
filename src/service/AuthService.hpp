#pragma once

#include <auth/JwtUtil.hpp>
#include <auth/PasswordHash.hpp>
#include <db/IDatabase.hpp>

struct TokenPair {
    std::string accessToken;
    std::string refreshToken;
};

class AuthService {
    public:
        explicit AuthService(IDatabase& db) : db_(db) {}

        TokenPair registerUser(const std::string& username, const std::string& password,const std::string& email);

        TokenPair login(const std::string& username, const std::string& password);

        TokenPair refreshToken(const std::string& rawRefreshToken);

        void logout(const std::string& rawRefreshToken);
    private:
        IDatabase& db_;
        std::string issueAndSaveRefreshToken(int64_t userId);
        static std::string sha256(const std::string& input);
};