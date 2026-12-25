#include "repo/sqlite/SqliteEmailVerificationRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

namespace {

constexpr const char* kSelect =
    "SELECT id,email,purpose,code_hash,attempts,expires_at,used,created_at "
    "FROM email_verification_codes ";

EmailVerificationCode mapRow(SqliteStmt& s) {
    EmailVerificationCode code;
    code.id        = s.colInt64(0);
    code.email     = s.colText(1);
    code.purpose   = s.colText(2);
    code.codeHash  = s.colText(3);
    code.attempts  = s.colInt(4);
    code.expiresAt = s.colInt64(5);
    code.used      = s.colInt(6) != 0;
    code.createdAt = s.colInt64(7);
    return code;
}

}  // namespace

std::optional<EmailVerificationCode> SqliteEmailVerificationRepository::findByEmail(
    const std::string& email, const std::string& purpose) {
    SqliteStmt s(db_, std::string(kSelect) + "WHERE email=? AND purpose=?");
    s.bindText(1, email).bindText(2, purpose);
    if (!s.stepRow()) return std::nullopt;
    return mapRow(s);
}

bool SqliteEmailVerificationRepository::upsert(const EmailVerificationCode& code) {
    SqliteStmt s(db_,
        "INSERT INTO email_verification_codes(email,purpose,code_hash,attempts,"
        "expires_at,used,created_at) VALUES(?,?,?,0,?,0,?) "
        "ON CONFLICT(email,purpose) DO UPDATE SET "
        "  code_hash=excluded.code_hash, attempts=0, expires_at=excluded.expires_at, "
        "  used=0, created_at=excluded.created_at");
    s.bindText(1, code.email)
     .bindText(2, code.purpose)
     .bindText(3, code.codeHash)
     .bindInt64(4, code.expiresAt)
     .bindInt64(5, code.createdAt);
    s.stepDone();
    return true;
}

bool SqliteEmailVerificationRepository::incrementAttempts(int64_t id) {
    SqliteStmt s(db_,
        "UPDATE email_verification_codes SET attempts=attempts+1 WHERE id=?");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteEmailVerificationRepository::markUsed(int64_t id) {
    SqliteStmt s(db_,
        "UPDATE email_verification_codes SET used=1 WHERE id=? AND used=0");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteEmailVerificationRepository::remove(int64_t id) {
    SqliteStmt s(db_, "DELETE FROM email_verification_codes WHERE id=?");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

int SqliteEmailVerificationRepository::deleteExpired(int64_t beforeTs) {
    SqliteStmt s(db_, "DELETE FROM email_verification_codes WHERE expires_at < ?");
    s.bindInt64(1, beforeTs);
    s.stepDone();
    return sqlite3_changes(db_);
}
