#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>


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
    int64_t     forumId = 0;
    int64_t     userId;
    std::string title;
    int         isAnonymous;
    int         isOfficial;
    int         isPinned;
    int64_t     replyCount;
    int64_t     likeCount;
    std::string coverKey;     
    int64_t     createdAt;
    bool isLiked = false;
    bool isFavorited = false;
};



struct ThreadDetail {
    Thread      thread;
    std::string renderedContent;          
    bool        liked     = false;       
    bool        favorited = false;       
    std::vector<struct Attachment> attachments;
};