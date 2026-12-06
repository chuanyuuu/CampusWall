#include "ForumService.hpp"
#include "common/Time.hpp"
#include <stdexcept>

int64_t ForumService::createForum(int64_t userId, const std::string& name,
                                  const std::string& description) {
    auto user = db_.users().findById(userId);
    if (!user) {
        throw std::invalid_argument("用户不存在");
    }
    if (user->role < 2) {
        throw std::runtime_error("没有权限创建板块");
    }

    // 2. 基础参数校验
    if (name.empty() || name.length() > 50) {
        throw std::invalid_argument("板块名称不能为空且不能超过50字");
    }
    if (description.length() > 200) {
        throw std::invalid_argument("板块描述不能超过200字");
    }

    // 3. 查重（事务外）
    if (db_.forums().findByName(name).has_value()) {
        throw std::runtime_error("该板块名称已存在");
    }

    // 4. 组装实体（拒绝聚合初始化，防止顺序错乱）
    Forum f;
    f.name = name;
    f.description = description;
    f.createdAt = timeutil::now();
    f.updatedAt = timeutil::now();

    // 5. 事务包裹写操作
    auto tx = db_.beginTransaction();
    try {
        int64_t newForumId = db_.forums().create(f, tx.get());
        
        // （可选）如果你有版块操作日志表，也可以在这里插入日志
        // db_.logs().insert("create_forum", userId, tx.get());

        tx->commit();
        return newForumId; // 关键：一定要返回 ID
    } catch (...) {
        tx->rollback();
        throw; // 原样抛出异常，让 Controller 去处理
    }
}