#pragma once

#include <cstdint>
#include <optional>
#include <string>


struct Reply {
    int64_t                id             = 0;
    int64_t                threadId       = 0;
    int64_t                userId         = 0;
    std::optional<int64_t> parentReplyId;
    std::string            content;
    int                    isAnonymous    = 0;
    int                    isDeleted      = 0;
    int64_t                createdAt      = 0;
};

struct Cursor {
    int64_t createdAt;
    int64_t id;
};

struct ReplyListItem {
    int64_t                id;
    int64_t                userId;
    std::string            username;      
    std::string            avatarKey;
    std::optional<int64_t> parentReplyId;
    std::string            content;
    int                    isAnonymous;
    int64_t                createdAt;
};