#include "ForumService.hpp"
#include "common/Time.hpp"
#include "common/Logger.hpp"
#include <stdexcept>

namespace {
std::size_t utf8Length(const std::string& text) {
    std::size_t count = 0;
    for (unsigned char ch : text) {
        if ((ch & 0xC0) != 0x80) ++count;
    }
    return count;
}
}  // namespace

int64_t ForumService::createForum(int64_t userId, const std::string& name,
                                  const std::string& description, int postRoleMin) {
    auto user = db_.users().findById(userId);
    if (!user) {
        throw std::invalid_argument("用户不存在");
    }
    if (user->role < 2) {
        throw std::runtime_error("没有权限创建板块");
    }

    if (name.empty() || utf8Length(name) > 50) {
        throw std::invalid_argument("板块名称不能为空且不能超过50字");
    }
    if (utf8Length(description) > 200) {
        throw std::invalid_argument("板块描述不能超过200字");
    }
    if (postRoleMin < 0 || postRoleMin > 2) {
        throw std::invalid_argument("发帖最低角色参数不合法");
    }

    if (db_.forums().findByName(name).has_value()) {
        throw std::runtime_error("该板块名称已存在");
    }

    Forum f;
    f.name = name;
    f.description = description;
    f.postRoleMin = postRoleMin;
    f.createdAt = timeutil::now();
    f.updatedAt = timeutil::now();

    auto tx = db_.beginTransaction();
    LOG_INFO << "User " << userId << " is creating forum: " << name;
    try {
        int64_t newForumId = db_.forums().create(f, tx.get());
        tx->commit();
        LOG_INFO << "Forum created with ID: " << newForumId;
        return newForumId;
    } catch (...) {
        LOG_ERROR << "Failed to create forum: " << name << " by user " << userId << ". Rolling back transaction.";
        tx->rollback();
        throw; 
    }
}

int64_t ForumService::deleteForum(int64_t userId, const std::string& name) {
    // 1. 权限校验
    auto user = db_.users().findById(userId);
    if (!user) throw std::invalid_argument("用户不存在");
    if (user->role < 2) throw std::runtime_error("没有权限删除板块");

    // 2. 查板块是否存在
    auto forumOpt = db_.forums().findByName(name);
    if (!forumOpt.has_value()) throw std::invalid_argument("板块不存在");
    int64_t forumId = forumOpt->id;

    // 3. 🚨 所有删除操作包在一个事务里
    auto tx = db_.beginTransaction();
    LOG_INFO << "User " << userId << " is deleting forum: " << name 
             << " (ID=" << forumId << ")";

    try {
        int64_t nowTs = timeutil::now();

        int threadCount = db_.threads().softDeleteByForum(forumId, nowTs, tx.get());
        
        int replyCount = db_.replies().softDeleteByForum(forumId, tx.get());
        
        int attachmentCount = db_.attachments().softDeleteByForum(forumId, nowTs, tx.get());

        bool success = db_.forums().softDelete(forumId, tx.get());
        if (!success) throw std::runtime_error("删除板块失败");

        tx->commit();

        LOG_INFO << "删除板块: " << name 
                 << " threads =" << threadCount 
                 << " replies =" << replyCount 
                 << " attachments =" << attachmentCount;
        return forumId;

    } catch (const std::exception& e) {
        tx->rollback();
        LOG_ERROR << "无法删除板块: " << name 
                  << " userId = " << userId << " error = : " << e.what();
        throw;
    }
}