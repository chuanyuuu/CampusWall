#pragma once

#include <cstdint>

/**
 * 点赞实体。
 * targetType: 1=帖子 2=评论（多态）
 */
struct Like {
    int64_t id         = 0;
    int64_t userId     = 0;
    int     targetType = 0;
    int64_t targetId   = 0;
    int64_t createdAt  = 0;
};

/** 点赞目标类型常量 */
enum class LikeTarget : int {
    Thread = 1,
    Reply  = 2,
};