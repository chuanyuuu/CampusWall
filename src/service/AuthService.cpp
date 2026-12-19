#include "service/AuthService.hpp"
#include "auth/PasswordHash.hpp"
#include "auth/JwtUtil.hpp"
#include "common/Logger.hpp"
#include "common/Time.hpp"
#include "models/User.hpp"

#include <exception>
#include <stdexcept>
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

}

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

TokenPair AuthService::registerUser(const std::string &username, const std::string &password,const std::string &email){
    LOG_INFO << "注册请求: username=" << username;
    if (email.empty()) throw std::invalid_argument("邮箱地址不能为空");
    if (utf8Length(username) < 3 || utf8Length(username) > 20) throw std::invalid_argument("用户名长度需在 3-20 个字符之间");
    if (password.length() < 6) throw std::invalid_argument("密码长度至少为 6 位");
    if (db_.users().findByEmail(email).has_value()) throw std::runtime_error("该邮箱已被绑定");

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
         LOG_WARN << "登录失败: 密码错误, username=" << username;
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