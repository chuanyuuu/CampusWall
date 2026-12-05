#pragma once

#include <cstdint>
#include <optional>
#include <string>

/**
 * 举报实体。
 * targetType: 1=帖子 2=评论 3=用户
 * status: 0待处理 1已处理 2驳回
 */
struct Report {
    int64_t                id          = 0;
    int64_t                reporterId  = 0;
    int                    targetType  = 0;
    int64_t                targetId    = 0;
    std::string            reason;
    int                    status      = 0;
    std::optional<int64_t> handledBy;
    int64_t                createdAt   = 0;
    std::optional<int64_t> handledAt;
};

/** 举报目标类型常量 */
enum class ReportTarget : int {
    Thread = 1,
    Reply  = 2,
    User   = 3,
};

/** 举报状态常量 */
enum class ReportStatus : int {
    Pending  = 0,
    Handled  = 1,
    Rejected = 2,
};