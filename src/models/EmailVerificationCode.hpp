#pragma once

#include <cstdint>
#include <string>

struct EmailVerificationCode {
    int64_t id = 0;
    std::string email;
    std::string purpose;   // e.g. "register"
    std::string codeHash;  // SHA-256 of purpose:email:code
    int attempts = 0;
    int64_t expiresAt = 0;
    bool used = false;
    int64_t createdAt = 0;
};
