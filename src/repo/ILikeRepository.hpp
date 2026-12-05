#pragma once

#include <cstdint>

#include "models/Like.hpp"
#include "db/ITransaction.hpp"

/**
 * 点赞 Repo 接口（多态：targetType 1=帖子 2=评论）。
 *
 * add / remove 靠 UNIQUE 约束和 sqlite3_changes 判断是否真的变更：
 *   add    : INSERT OR IGNORE，changes=1 新点赞，0 已赞过
 *   remove : DELETE，changes=1 取消成功，0 本来就没赞
 */
class ILikeRepository {
    public:
        virtual ~ILikeRepository() = default;

        virtual bool exists(int64_t userId, int targetType, int64_t targetId) = 0;

        virtual bool add(int64_t userId, int targetType,
                        int64_t targetId, int64_t now) = 0;

        virtual bool remove(int64_t userId, int targetType, int64_t targetId) = 0;

        virtual int64_t countByTarget(int targetType, int64_t targetId) = 0;
};