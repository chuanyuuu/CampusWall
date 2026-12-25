#include "service/AuthService.hpp"
#include "auth/PasswordHash.hpp"
#include "auth/JwtUtil.hpp"
#include "common/Logger.hpp"
#include "common/MailSender.h"
#include "common/Time.hpp"
#include "models/User.hpp"

#include <cstdint>
#include <cstdio>
#include <exception>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <cstddef>
#include <iomanip>
#include <sstream>

namespace {

std::size_t utf8Length(const std::string& text) {
    std::size_t count = 0;
    for (unsigned char ch : text) {
        if ((ch & 0xC0) != 0x80) ++count;
    }
    return count;
}

std::string trimCopy(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

bool isValidEmail(const std::string& email) {
    if (email.empty() || email.size() > 254) return false;
    const auto at = email.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= email.size()) return false;
    if (email.find('@', at + 1) != std::string::npos) return false;
    if (email.find_first_of(" \t\r\n") != std::string::npos) return false;
    const auto dot = email.find('.', at + 1);
    if (dot == std::string::npos || dot == at + 1 || dot + 1 >= email.size()) return false;
    return true;
}

std::string generateEmailCode() {
    unsigned char randomBytes[4] = {0, 0, 0, 0};
    if (RAND_bytes(randomBytes, sizeof(randomBytes)) != 1) {
        throw std::runtime_error("验证码生成失败，请稍后重试");
    }
    const uint32_t value =
        (static_cast<uint32_t>(randomBytes[0]) << 24) |
        (static_cast<uint32_t>(randomBytes[1]) << 16) |
        (static_cast<uint32_t>(randomBytes[2]) << 8) |
        static_cast<uint32_t>(randomBytes[3]);
    char buffer[8] = {0};
    std::snprintf(buffer, sizeof(buffer), "%06u", static_cast<unsigned>(value % 1000000u));
    return std::string(buffer);
}

}  // namespace

std::string AuthService::sha256(const std::string& input) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(input.data()), input.size(), digest);

    std::ostringstream oss;
    for (size_t i = 0; i < sizeof(digest); ++i)
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)digest[i];
    return oss.str();
}

std::string AuthService::issueAndSaveRefreshToken(int64_t userId) {
    std::string rawToken = JwtUtil::generateRefreshToken(userId);

    std::string tokenHash = sha256(rawToken);

    RefreshToken rt;
    rt.userId    = userId;
    rt.tokenHash = tokenHash;
    rt.expiresAt = timeutil::now() + 7 * 24 * 3600;
    rt.createdAt = timeutil::now();

    db_.refreshTokens().create(rt);
    return rawToken;
}

void AuthService::sendRegisterEmailCode(const std::string& rawEmail) {
    if (!requireEmailCode_) throw std::runtime_error("邮箱验证码功能已关闭");
    const std::string email = trimCopy(rawEmail);
    if (!isValidEmail(email)) throw std::invalid_argument("邮箱格式不正确");
    if (db_.users().findByEmail(email).has_value()) throw std::runtime_error("该邮箱已被注册");

    const std::string purpose = "register";
    const int64_t now = timeutil::now();
    auto existing = db_.emailCodes().findByEmail(email, purpose);
    if (existing.has_value()) {
        const int64_t elapsed = now - existing->createdAt;
        if (elapsed >= 0 && elapsed < kEmailCodeCooldownSeconds) {
            const int wait = kEmailCodeCooldownSeconds - static_cast<int>(elapsed);
            throw RateLimitError("验证码发送过于频繁，请 " + std::to_string(wait) + " 秒后再试", wait);
        }
    }

    const std::string code = generateEmailCode();
    EmailVerificationCode entry;
    entry.email = email;
    entry.purpose = purpose;
    entry.codeHash = sha256(purpose + ":" + email + ":" + code);
    entry.attempts = 0;
    entry.expiresAt = now + kEmailCodeExpireSeconds;
    entry.used = false;
    entry.createdAt = now;
    db_.emailCodes().upsert(entry);

    const std::map<std::string, std::string> templateData = {
        {"code", code},
        {"minutes", std::to_string(kEmailCodeExpireSeconds / 60)}
    };
    auto mail = campuswall::MailSender::instance().sendTemplate(
        {email}, templateData, "【南浔高级中学校园墙】注册验证码", 0);
    if (!mail.success) {
        LOG_ERROR << "发送注册验证码失败: email=" << email << ", errorCode=" << mail.errorCode
                  << ", errorMessage=" << mail.errorMessage << ", requestId=" << mail.requestId;
        auto saved = db_.emailCodes().findByEmail(email, purpose);
        if (saved.has_value() && saved->codeHash == entry.codeHash) {
            db_.emailCodes().remove(saved->id);
        }
        if (mail.errorCode == "NotInitialized" || mail.errorCode == "InvalidArgument") {
            throw MailDeliveryError("邮件服务尚未配置，暂时无法发送验证码，请联系管理员");
        }
        throw MailDeliveryError("验证码邮件发送失败，请稍后重试");
    }
    LOG_INFO << "注册验证码已发送: email=" << email << ", messageId=" << mail.messageId;
}

TokenPair AuthService::registerUser(const std::string &username, const std::string &password,
                                    const std::string &rawEmail, const std::string &rawEmailCode){
    LOG_INFO << "注册请求: username=" << username;
    const std::string email = trimCopy(rawEmail);
    if (email.empty()) throw std::invalid_argument("邮箱地址不能为空");
    if (!isValidEmail(email)) throw std::invalid_argument("邮箱格式不正确");
    if (utf8Length(username) < 3 || utf8Length(username) > 20) throw std::invalid_argument("用户名长度需在 3-20 个字符之间");
    if (password.length() < 6) throw std::invalid_argument("密码长度至少为 6 位");
    if (db_.users().findByEmail(email).has_value()) throw std::runtime_error("该邮箱已被绑定");
    if (db_.users().findByUsername(username).has_value()) throw std::runtime_error("用户名已被注册");

    int64_t emailCodeId = 0;
    if (requireEmailCode_) {
        const std::string emailCode = trimCopy(rawEmailCode);
        if (emailCode.empty()) throw std::invalid_argument("请输入邮箱验证码");
        if (emailCode.size() != 6 || emailCode.find_first_not_of("0123456789") != std::string::npos) {
            throw std::runtime_error("邮箱验证码错误");
        }

        const std::string purpose = "register";
        const int64_t now = timeutil::now();
        auto record = db_.emailCodes().findByEmail(email, purpose);
        if (!record.has_value() || record->used) throw std::runtime_error("请先获取邮箱验证码");
        if (record->expiresAt < now) {
            db_.emailCodes().remove(record->id);
            throw std::runtime_error("邮箱验证码已过期，请重新获取");
        }
        if (record->attempts >= kEmailCodeMaxAttempts) {
            throw std::runtime_error("验证码错误次数过多，请重新获取");
        }
        if (record->codeHash != sha256(purpose + ":" + email + ":" + emailCode)) {
            db_.emailCodes().incrementAttempts(record->id);
            throw std::runtime_error("邮箱验证码错误");
        }
        emailCodeId = record->id;
    }

    std::string salt = PasswordHash::generateSalt();
    std::string pwdHash = PasswordHash::hashPassword(password,salt);

    User u;
    u.username = username;
    u.passwordHash = pwdHash;
    u.email = email;
    u.salt = salt;
    u.role = 0;
    u.status = 0;
    u.createdAt = timeutil::now();
    u.updatedAt = timeutil::now();

    try {
        int64_t newUserId = db_.users().create(u);
        if (emailCodeId > 0) db_.emailCodes().markUsed(emailCodeId);
        std::string accessToken = JwtUtil::generateAccessToken(newUserId, u.role);
        std::string refreshToken = issueAndSaveRefreshToken(newUserId);
        LOG_INFO << "注册成功: userId = " << newUserId << " username = " << username;
        return {accessToken,refreshToken};

    }catch(const std::exception& e){
        std::string errMsg = e.what();
         if (errMsg.find("UNIQUE") != std::string::npos) {
            throw std::runtime_error("用户名已被注册");
        }
        LOG_ERROR << "注册异常: username =" << username << " error =" << e.what();
        throw;
    }
}

TokenPair AuthService::login(const std::string &username, const std::string &password){
    LOG_INFO << "登录请求: username = " << username;
    auto userOpt = db_.users().findByUsername(username);
    if (!userOpt.has_value()){
        LOG_WARN << "登录失败: 用户不存在 username = " << username;
        throw std::runtime_error("用户名或密码错误");
    }

    User user = userOpt.value();

    if (!PasswordHash::verifyPassword(password, user.salt, user.passwordHash)){
         LOG_WARN << "登录失败: 密码错误, username = " << username;
        throw std::runtime_error("用户名或密码错误");
    }

     if (user.status == 1) {
        LOG_WARN << "登录失败: 账号被封禁, userId=" << user.id;
        throw std::runtime_error("账号已被封禁");
    }

    std::string accessToken  = JwtUtil::generateAccessToken(user.id, user.role);
    std::string refreshToken = issueAndSaveRefreshToken(user.id);

    LOG_INFO << "登录成功: userId =" << user.id << " username =" << username;
    return { accessToken, refreshToken };
}

TokenPair AuthService::refreshToken(const std::string& rawRefreshToken){
    auto userIdOpt = JwtUtil::verifyRefreshToken(rawRefreshToken);
    if (!userIdOpt.has_value()) {
        LOG_WARN << "Token 刷新失败: Refresh Token 无效或已过期";
        throw std::runtime_error("Refresh Token 无效或已过期");
    }
    int64_t userId = userIdOpt.value();

    std::string tokenHash = sha256(rawRefreshToken);
    auto rtOpt = db_.refreshTokens().findByHash(tokenHash);
    if (!rtOpt.has_value()) {
        throw std::runtime_error("Refresh Token 已被撤销或不存在");
    }

    RefreshToken rt = rtOpt.value();

    if (rt.revoked == 1) {
        LOG_ERROR << "安全警告: 检测到已撤销的 Refresh Token 被重用, userId=" << userId;
        db_.refreshTokens().revokeAllByUser(userId);
        throw std::runtime_error("安全异常: 请重新登录");
    }

    db_.refreshTokens().revoke(tokenHash);

    auto user = db_.users().findById(userId);
    if (!user.has_value()) throw std::runtime_error("用户不存在");

    std::string newAccessToken = JwtUtil::generateAccessToken(user->id, user->role);
    std::string newRefreshToken = issueAndSaveRefreshToken(user->id);

    LOG_INFO << "Token 刷新成功: userId=" << userId;
    return { newAccessToken, newRefreshToken };
}

void AuthService::logout(const std::string& rawRefreshToken) {
    std::string tokenHash = sha256(rawRefreshToken);
    db_.refreshTokens().revoke(tokenHash);
    LOG_INFO << "用户登出: Refresh Token 已撤销";
}
