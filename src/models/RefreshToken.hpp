#pragma once

#include <cstdint>
#include <string>

/**
 * Refresh Token 记录（存哈希，不存明文）。
 */
struct RefreshToken {
    int64_t     id         = 0;
    int64_t     userId     = 0;
    std::string tokenHash;     // SHA-256(token)
    std::string deviceInfo;
    int64_t     expiresAt  = 0;
    int         revoked    = 0;
    int64_t     createdAt  = 0;
};