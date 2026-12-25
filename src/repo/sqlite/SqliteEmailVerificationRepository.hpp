#pragma once

#include <sqlite3.h>

#include "repo/IEmailVerificationRepository.hpp"

class SqliteEmailVerificationRepository : public IEmailVerificationRepository {
public:
    explicit SqliteEmailVerificationRepository(sqlite3* db) : db_(db) {}

    std::optional<EmailVerificationCode> findByEmail(
        const std::string& email, const std::string& purpose) override;
    bool upsert(const EmailVerificationCode& code) override;
    bool incrementAttempts(int64_t id) override;
    bool markUsed(int64_t id) override;
    bool remove(int64_t id) override;
    int deleteExpired(int64_t beforeTs) override;

private:
    sqlite3* db_;
};
