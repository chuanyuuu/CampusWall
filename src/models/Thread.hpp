#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/**
 * 主题（帖子）实体。
 * content 里存 attachment:id 占位，不存 URL。
 * isOfficial / isPinned: 管理员官方帖、置顶帖。
 */
struct Thread {
    int64_t     id             = 0;
    int64_t     forumId        = 0;
    int64_t     userId         = 0;
    std::string title;
    std::string content;
    int         isAnonymous    = 0;
    int         isOfficial     = 0;
    int         isPinned       = 0;
    int64_t     views          = 0;
    int64_t     replyCount     = 0;
    int64_t     likeCount      = 0;
    int64_t     favoriteCount  = 0;
    int         isDeleted      = 0;
    int64_t     createdAt      = 0;
    int64_t     updatedAt      = 0;
};

/** 列表项：轻量字段，不查 content */
struct ThreadListItem {
    int64_t     id;
    int64_t     userId;
    std::string title;
    int         isAnonymous;
    int         isOfficial;
    int         isPinned;
    int64_t     replyCount;
    int64_t     likeCount;
    std::string coverKey;      // 封面 MinIO key，可能为空
    int64_t     createdAt;
};

/** 游标分页 */
struct Cursor {
    int64_t createdAt;
    int64_t id;
};

/** 详情 DTO：正文 + 附件 + 当前用户状态 */
struct ThreadDetail {
    Thread      thread;
    std::string renderedContent;          // 已替换 attachment:id 为 URL
    bool        liked     = false;        // 当前用户是否已赞
    bool        favorited = false;        // 当前用户是否已收藏
    std::vector<struct Attachment> attachments;
};