#pragma once
#include <cstdint>
#include <optional>
#include <string>

class JwtUtil {
    public:
        struct Claims{
            int64_t userId;
            int role;
        };

        static void init(const std::string& secret, const std::string& issuer);
        static std::string generateAccessToken(int64_t userId, int role);
        static std::string generateRefreshToken(int64_t userId);
        static std::optional<Claims> verifyAccessToken(const std::string& token);   
        static std::optional<int64_t> verifyRefreshToken(const std::string& token);
    private:
        static std::string secret_;
        static std::string issuer_;
    
};