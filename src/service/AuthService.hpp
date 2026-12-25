#pragma once

#include <auth/JwtUtil.hpp>
#include <auth/PasswordHash.hpp>
#include <db/IDatabase.hpp>

#include <stdexcept>
#include <string>

struct TokenPair {
    std::string accessToken;
    std::string refreshToken;
};

struct RateLimitError : std::runtime_error {
    int retryAfter = 0;
    RateLimitError(const std::string& message, int retryAfterSeconds)
        : std::runtime_error(message), retryAfter(retryAfterSeconds) {}
};

struct MailDeliveryError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class AuthService {
    public:
        static constexpr int kEmailCodeExpireSeconds = 300;
        static constexpr int kEmailCodeCooldownSeconds = 60;
        static constexpr int kEmailCodeMaxAttempts = 5;

        explicit AuthService(IDatabase& db, bool requireEmailCode = true)
            : db_(db), requireEmailCode_(requireEmailCode) {}

        TokenPair registerUser(const std::string& username, const std::string& password,
                               const std::string& email, const std::string& emailCode);

        void sendRegisterEmailCode(const std::string& email);

        TokenPair login(const std::string& username, const std::string& password);

        TokenPair refreshToken(const std::string& rawRefreshToken);

        void logout(const std::string& rawRefreshToken);
    private:
        IDatabase& db_;
        bool requireEmailCode_ = true;
        std::string issueAndSaveRefreshToken(int64_t userId);
        static std::string sha256(const std::string& input);
};
