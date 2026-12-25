#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "models/EmailVerificationCode.hpp"

class IEmailVerificationRepository {
public:
    virtual ~IEmailVerificationRepository() = default;

    /** Find the current code record for an email + purpose (e.g. "register"). */
    virtual std::optional<EmailVerificationCode> findByEmail(
        const std::string& email, const std::string& purpose) = 0;

    /** Insert or replace the code record for (email, purpose). */
    virtual bool upsert(const EmailVerificationCode& code) = 0;

    virtual bool incrementAttempts(int64_t id) = 0;

    /** Mark a code as consumed; returns false if it was already used / missing. */
    virtual bool markUsed(int64_t id) = 0;

    virtual bool remove(int64_t id) = 0;

    virtual int deleteExpired(int64_t beforeTs) = 0;
};
