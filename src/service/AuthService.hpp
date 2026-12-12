#pragma once

#include <auth/JwtUtil.hpp>
#include <auth/PasswordHash.hpp>
#include <db/IDatabase.hpp>

class AuthService {
    public:
        explicit AuthService(IDatabase& db) : db_(db) {}

        std::pair<std::string, std::string> login(const std::string& username, const std::string& password);
        void logout(const std::string& refreshToken);
        std::pair<std::string, std::string> refreshTokens(const std::string& refreshToken);


    private:
        IDatabase& db_;
};