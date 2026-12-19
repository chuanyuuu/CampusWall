#include "service/UserService.hpp"
#include "auth/PasswordHash.hpp"
#include "common/Logger.hpp"
#include "models/User.hpp"
#include <cstddef>
#include <exception>
#include <optional>
#include <stdexcept>

namespace {

std::size_t utf8Length(const std::string& text) {
    std::size_t count = 0;
    for (unsigned char ch : text) {
        if ((ch & 0xC0) != 0x80) ++count;
    }
    return count;
}

}

std::optional<UserDetailDTO> UserService::getUserDetail(int64_t userId){
    LOG_INFO << "获取用户详细信息请求: userId=" << userId;
    auto user = db_.users().findById(userId);
    if (!user.has_value()) throw std::runtime_error("用户不存在或已注销");
    UserDetailDTO dto;
    dto.username = user->username;
    dto.bio = user->bio;
    dto.createdAt = user->createdAt;
    dto.role = user->role;
    dto.id = user->id;
    if (!user->avatarKey.empty()) dto.avatarUrl = "files/" + user->avatarKey;
    return dto;
}

bool UserService::modifyPassword(int64_t userId, const std::string& oldPassword, const std::string& newPassword){
    LOG_INFO << "修改用户密码请求: userId=" << userId;
    auto user = db_.users().findById(userId);
    if (!user.has_value()) throw std::runtime_error("用户不存在或已注销");
    if (oldPassword.empty() || newPassword.empty()) throw std::invalid_argument("原密码和新密码不能为空");
    if (!PasswordHash::verifyPassword(oldPassword, user->salt, user->passwordHash)) {
        throw std::runtime_error("原密码不正确");
    }
    if (newPassword.length() < 6) throw std::invalid_argument("新密码长度至少为 6 位");
    if (PasswordHash::verifyPassword(newPassword, user->salt, user->passwordHash)) {
        throw std::runtime_error("新密码不能与原密码相同");
    }
    std::string salt = PasswordHash::generateSalt();
    std::string pwdHash = PasswordHash::hashPassword(newPassword, salt);
    auto tx = db_.beginTransaction();
    try {
        if (!db_.users().updatePassword(userId, pwdHash, salt)) throw std::runtime_error("密码更新失败");
        db_.refreshTokens().revokeAllByUser(userId, tx.get());
        tx->commit();
        LOG_INFO << "密码修改成功: userId=" << userId;
        return true;
    }catch(const std::exception& e){
        tx->rollback();
        LOG_ERROR << "修改用户密码异常回滚: userId=" << userId << ", error=" << e.what();
        throw;
    }
}

bool UserService::modifyUserName(int64_t userId, const std::string& newName){
    LOG_INFO << "修改用户名请求: userId=" << userId << ", newName=" << newName;
    auto user = db_.users().findById(userId);
    if (!user.has_value()) throw std::runtime_error("用户不存在或已注销");
    if (utf8Length(newName) < 3 || utf8Length(newName) > 20) {
        throw std::invalid_argument("用户名长度需在 3-20 个字符之间");
    }
    if (user->username == newName) throw std::runtime_error("新用户名不能与原用户名相同");
    if (db_.users().findByUsername(newName).has_value()) throw std::runtime_error("用户名已被占用");
    auto tx = db_.beginTransaction();
    try {
        if (!db_.users().updateUserName(userId, newName)) throw std::runtime_error("用户名更新失败");
        tx->commit();
        LOG_INFO << "用户名修改成功: userId=" << userId << ", " << user->username << " -> " << newName;
        return true;
    }catch(const std::exception& e){
        tx->rollback();
        if (std::string(e.what()).find("UNIQUE") != std::string::npos) {
            throw std::runtime_error("用户名已被占用");
        }
        LOG_ERROR << "修改用户名异常回滚: userId=" << userId << ", error=" << e.what();
        throw;
    }
}

bool UserService::modifyBio(int64_t userId, const std::string& newBio){
    LOG_INFO << "修改用户简介请求: userId=" << userId;
    auto user = db_.users().findById(userId);
    if (!user.has_value()) throw std::runtime_error("用户不存在或已注销");
    if (utf8Length(newBio) > 200) throw std::invalid_argument("个人简介不能超过200字");
    if (user->bio == newBio) throw std::runtime_error("原简介和新简介不能相同");
    auto tx = db_.beginTransaction();
    try {
        if (!db_.users().updateBio(userId, newBio)) throw std::runtime_error("用户简介更新失败");
        tx->commit();
        LOG_INFO << "用户简介修改成功: userId=" << userId;
        return true;
    }catch(const std::exception& e){
        tx->rollback();
        LOG_ERROR << "修改用户简介异常回滚: userId=" << userId << ", error=" << e.what();
        throw;
    }
}
